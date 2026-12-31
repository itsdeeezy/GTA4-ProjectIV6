// How much snow each person carries. a = fallen on hat, shoulders, back and sleeves, b = picked up in a fall (knees, sleeves, front),
// c = powder on boots and trousers, all 0..1. It grows in about a minute of snowfall, is shaken off by running, falling and fighting,
// and melts indoors, in a car and near a fire. The renderer (winter\People.h) puts it on the clothes and follows the bodies itself.
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Runtime.InteropServices;
using GTA;
using GTA.Native;
public partial class VIWinter {
    [DllImport("VIMinimap.asi",CallingConvention=CallingConvention.Cdecl)] static extern void IV6People([In] float[] rows,int n);
    [DllImport("VIMinimap.asi",CallingConvention=CallingConvention.Cdecl)] static extern int IV6Roofed(float x,float y,float z);
    sealed class Coated {public Ped ped;public int id;public float a,b,c,at,seen,knee,rest,deep,show,underLast=-9,aheadLast=-9;public int pose,hit,wear;public float hitAt,hitTill;public bool down;public Vector3 p;}
    readonly Dictionary<int,Coated> coated=new Dictionary<int,Coated>(32);
    readonly List<int> bare=new List<int>(16);
    const int Rows=64,Carriers=20;readonly float[] coatRows=new float[10*Rows];int poses;bool highKnees,legSnow;
    Coated ownCoat;bool peopleSnow,peopleSnowRead,peopleTest;float coatSend,coatFile,ownAt,turnAt;int coatTurn,coatCount;bool coatHalf;
    // The snow a step ahead: under the body itself it has already been trodden down.
    float Ahead(Ped p){Vector3 q=p.Position,d=p.Direction;return IV6Powder(q.X+d.X*.75f,q.Y+d.Y*.75f,q.Z-1f,activeDepth);}
    float Ahead(Ped p,ref float last){Vector3 q=p.Position,d=p.Direction;return last=Powder(q.X+d.X*.75f,q.Y+d.Y*.75f,q.Z-1f,last);}
    // A person the game has just taken away can still say Exists() and then throw an access violation (Snow1216: GET_CHAR_COORDINATES). Under .NET 4 that passes a plain catch and SHDN ended the whole winter script.
    // So every reading of another person goes through here, guarded: that person is left out for ten seconds, the snow goes on.
    readonly Dictionary<int,float> lostPeople=new Dictionary<int,float>();int lostSaid;
    bool Lost(int id){float t;if(!lostPeople.TryGetValue(id,out t))return false;if(tickTime<t)return true;lostPeople.Remove(id);return false;}
    void Drop(int id,Exception e){lostPeople[id]=tickTime+10;if(lostSaid++<5)Log("Winter pedestrians: person "+id+" left out, "+e.GetType().Name);}
    [System.Runtime.ExceptionServices.HandleProcessCorruptedStateExceptions,System.Security.SecurityCritical]
    bool PedAt(Ped p,int id,ref Vector3 q){if(Lost(id))return false;try{if(!p.Exists())return false;q=p.Position;return true;}catch(Exception e){Drop(id,e);return false;}}
    [System.Runtime.ExceptionServices.HandleProcessCorruptedStateExceptions,System.Security.SecurityCritical]
    bool Take(Coated f,Walker w){try{Gather(f,false,!w.outside&&!w.ped.isRagdoll&&!w.ped.isDead);return true;}catch(Exception e){Drop(f.id,e);return false;}}
    void Gather(Coated f,bool own,bool inside){
        float dt=Math.Min(3f,tickTime-f.at);f.at=tickTime;if(dt<=0||!f.ped.Exists())return;
        Ped p=f.ped;f.p=p.Position;bool dead=p.isDead;float speed=p.Velocity.Length();f.down=p.isRagdoll||dead;
        // A body that lies still gets a number: the renderer then snows it over in just that pose.
        if(dead&&speed<.10f)f.rest+=dt;else if(speed>.25f){f.rest=0;f.pose=0;}if(f.rest>1.6f&&f.pose==0)f.pose=2+(++poses%4000);
        bool rides=p.isInVehicle(),swims=p.isSwimming;float under=inside||rides?0:f.underLast=Powder(f.p.X,f.p.Y,f.p.Z-(f.down?.2f:1f),f.underLast);
        float deep=f.deep=f.down||under<=0&&!own?under:Math.Max(under,Ahead(p,ref f.aheadLast));
        f.knee=highKnees&&deep>.25f&&!f.down&&!swims&&!Function.Call<bool>("IS_CHAR_IN_AIR",p)&&!Function.Call<bool>("IS_CHAR_DUCKING",p)?.40f+.60f*Clamp01((deep-.25f)/.14f):0;
        if(peopleTest)return;
        if(inside||rides){f.a-=dt/75f;f.b-=dt/55f;f.c-=dt/60f;}
        else if(swims){f.a-=dt/4f;f.b=f.c=0;}
        else{
            float fall=storm*(1+2.6f*blizzard),cap=dead?1.17f:.66f+.34f*blizzard;
            bool roof=IV6Roofed(f.p.X,f.p.Y,f.p.Z+1.1f)!=0,down=f.down&&f.pose==0;
            if(!roof&&fall>.05f&&f.a<cap)f.a=Math.Min(cap,f.a+dt*fall*(dead?.0065f:.0092f));else if(!dead)f.a-=dt/(roof||fall<.05f?210f:90f);
            // A run must shed powder even during the strongest snowfall.
            if(!dead&&speed>3.5f)f.a-=dt*(.042f+.036f*Clamp01((speed-3.5f)/2f));
            if(down){if(f.a>.12f&&speed>.4f)f.a-=dt*.55f;if(under>.015f)f.b=Math.Min(1f,f.b+dt*.75f);f.c=Math.Max(f.c,.5f);}
            else if(!dead)f.b-=dt/(speed>4.4f?30f:75f);
            if(own&&p.isInMeleeCombat&&f.a>.15f)f.a-=dt*.05f;
            float reach=legSnow&&under>.012f?Clamp01((under+.05f)/.44f):0;
            if(reach>f.c&&speed>.4f)f.c=Math.Min(reach,f.c+dt*.35f);else if(reach<f.c)f.c-=dt/80f;
            foreach(Hot h in hot){float d=(h.p-f.p).Length();if(d<4.5f){float k=dt*(4.5f-d)/30f;f.a-=k;f.b-=k;f.c-=k;break;}}
        }
        f.a=Math.Max(0,Math.Min(dead?1.17f:1f,f.a));f.b=Clamp01(f.b);f.c=Clamp01(f.c);
    }
    void CoatRow(Coated f,bool own,ref int n){
        float k=!peopleSnow?0:own?1:f.show;
        int j=10*n++;coatRows[j+8]=f.knee;coatRows[j+9]=f.pose>0?f.pose:f.down?1:0;coatRows[j]=f.p.X;coatRows[j+1]=f.p.Y;coatRows[j+2]=f.p.Z;coatRows[j+3]=f.a*k;coatRows[j+4]=f.b*k+2*f.hit+(f.hit>0?32*Math.Max(0,Math.Min(63,(int)(64*(tickTime-f.hitAt)/Math.Max(.1f,f.hitTill-f.hitAt)))):0);coatRows[j+5]=legSnow?f.c*k:0;coatRows[j+6]=f.id;coatRows[j+7]=own?1:0;
    }
    [System.Runtime.ExceptionServices.HandleProcessCorruptedStateExceptions,System.Security.SecurityCritical]
    void PeopleSnow(Ped player,bool inside){
        if(!peopleSnowRead){peopleSnowRead=true;peopleSnow=PeopleOption("PeopleSnow");highKnees=PeopleOption("HighKnees");legSnow=PeopleOption("LegSnow");}
        if(!peopleSnow&&!highKnees&&skaters.Count==0)return;
        try{
            int me=WalkerId(player);
            if(ownCoat==null||ownCoat.id!=me)ownCoat=new Coated{ped=player,id=me,at=tickTime};
            // The renderer hears of it five times a second, so nobody has to be looked at in every tick: Niko 25 times a second and with every report, the others all once in half a second.
            bool each=Old(2),own=inside||apart;if(inside)coatHalf=false;
            Sub(-1);if(each||tickTime>=ownAt||tickTime>=coatSend||own!=ownInside){ownAt=tickTime+(Was(2)?.04f:.1f);ownInside=own;Gather(ownCoat,true,own);}
            int near=inside?0:numNear,go=near>14?2:1;
            if(!each&&near>0){go=0;float step=.5f/near;if(turnAt<tickTime-.1f)turnAt=tickTime;while(turnAt<=tickTime&&go<2){go++;turnAt+=step;}}
            // one other person a tick is enough, two in a crowd: everybody is through in half a second
            for(int turns=go;turns>0&&near>0;turns--){
                int i=coatTurn++%near;Walker w=nearWalkers[i];Coated c;
                Vector3 here=Vector3.Zero;if(w==null||w.range>=34f*34f||!PedAt(w.ped,w.id,ref here))continue;
                if(!coated.TryGetValue(w.id,out c)){
                    if(i>=Carriers)continue;
                    // Whoever walks here has been out for a while; somebody from a doorway or a car has less.
                    float t=(float)peopleRng.NextDouble();coated[w.id]=c=new Coated{ped=w.ped,id=w.id,at=tickTime-.1f,a=storm>.05f?(t<.2f?.1f:.28f+.42f*t):.15f*t,c=.25f};
                }
                c.seen=tickTime;if(!Take(c,w)){coated.Remove(w.id);continue;}if(w.range>400)c.knee=0;
            }
            Sub(0);if(qa)PeopleTest(player);Sub(1);
            int n=coatCount;if(!coatHalf){
            if(tickTime<coatSend)return;coatSend=tickTime+.2f;
            // Who is among the twenty nearest carries snow, and keeps it until eight more have come nearer. It comes and goes within a second, never at once: a crowd changes places all the time.
            foreach(Coated c in coated.Values)c.show-=.2f;
            for(int i=0;i<near;i++){Coated c;if(nearWalkers[i]!=null&&coated.TryGetValue(nearWalkers[i].id,out c)&&nearWalkers[i].range<34f*34f&&i<(c.show>-.19f?Carriers+8:Carriers))c.show+=.4f;}
            n=0;CoatRow(ownCoat,true,ref n);bare.Clear();if(!inside)SkateRows(ref n);
            foreach(KeyValuePair<int,Coated> kv in coated){Coated c=kv.Value;c.show=Clamp01(c.show);if(tickTime-c.seen>4f&&c.show<=0)bare.Add(kv.Key);else if(n<Rows&&(c.show>0||c.knee>0||c.hit>0)&&!Skates(kv.Key)){PedAt(c.ped,kv.Key,ref c.p);CoatRow(c,false,ref n);}}
            coatCount=n;coatHalf=!each&&!inside;Sub(2);if(coatHalf)return;}      // the other half of the crowd in the next tick
            coatHalf=false;
            // Everybody else near is told too, without snow: the renderer knows a person by his place, and would give the snow of his neighbour to one it has not heard of.
            for(int i=0;i<near&&n<Rows;i++){Walker w=nearWalkers[i];Coated c;if(w==null||coated.TryGetValue(w.id,out c)&&(c.show>0||c.knee>0||c.hit>0)||Skates(w.id))continue;
                Vector3 q=Vector3.Zero;if(!PedAt(w.ped,w.id,ref q))continue;int j=10*n++;Array.Clear(coatRows,j,10);coatRows[j]=q.X;coatRows[j+1]=q.Y;coatRows[j+2]=q.Z;coatRows[j+6]=w.id;}
            if(tickTime-ownCoat.at<30)foreach(int id in bare){Coated gone;if(coated.TryGetValue(id,out gone)&&tickTime-gone.seen>40f)coated.Remove(id);}
            Sub(3);IV6People(coatRows,n);Sub(4);
            if(qa&&tickTime>coatLog){coatLog=tickTime+5;Log("coats="+n+" own="+ownCoat.a.ToString("0.00")+"/"+ownCoat.b.ToString("0.00")+"/"+ownCoat.c.ToString("0.00")+" knee="+ownCoat.knee.ToString("0.00")+" deep="+ownCoat.deep.ToString("0.000")+" wade="+wade.ToString("0.00"));}
        }catch(Exception e){PeopleError(e);}
    }
    float coatLog;bool ownInside;

    // Test runs only: winter_people.txt, one order a line. set a b c [freeze] | storm v | fall | walk x y [speed] | crowd n | follow fwd right up look fov | follow off
    int followCam,coatSubject;bool wrongWho;float stillAt=-1;float holdAt=-1,moodNext;string mood,moodSet="facials@m_lo";float[] follow;readonly List<Ped> stand=new List<Ped>();
    // QA: a person sent off by "subject N dx dy". In Snow1367 she got the order and stood still all the same, unseen until the film was looked at: whoever has not moved after a second and a half gets the next kind of order, and the log says how far everybody came
    sealed class Goer{public Ped q;public Vector3 to,from;public float at;public int way;public bool told;}
    readonly List<Goer> goers=new List<Goer>();
    void Go(Goer g){
        Function.Call("CLEAR_CHAR_TASKS",g.q);
        if(g.way==0)Function.Call("TASK_GO_STRAIGHT_TO_COORD",g.q,g.to.X,g.to.Y,g.to.Z,2,30000);
        else if(g.way==1){g.q.BlockPermanentEvents=false;Function.Call("CLEAR_CHAR_TASKS_IMMEDIATELY",g.q);Function.Call("TASK_FOLLOW_NAV_MESH_TO_COORD",g.q,g.to.X,g.to.Y,g.to.Z,2,-1,1f);}
        else Function.Call("TASK_WANDER_STANDARD",g.q);
    }
    void Goers(){
        for(int i=goers.Count-1;i>=0;i--){Goer g=goers[i];if(!g.q.Exists()){goers.RemoveAt(i);continue;}
            float t=tickTime-g.at,d=g.q.Position.DistanceTo(g.from);
            if(t>1.5f&&d<.3f&&g.way<2){g.way++;g.at=tickTime;Log("test: a person sent off has not moved, order "+g.way);Go(g);}
            else if(t>3&&!g.told){g.told=true;Log("test: a person sent off came "+d.ToString("0.0")+" m in 3 s, order "+g.way);}
            else if(t>30)goers.RemoveAt(i);}
    }
    void PeopleTest(Ped me){
        if(tickTime>coatFile){coatFile=tickTime+.2f;
            if(TestFile("winter_people.txt")){string[] all=File.ReadAllText("winter_people.txt").Trim().Split(';','\n');File.Delete("winter_people.txt");
                foreach(string line in all)try{
                    string[] v=line.Trim().Split(' ');Func<int,float> N=delegate(int i){return float.Parse(v[i],CultureInfo.InvariantCulture);};
                    if(v[0]=="set"){peopleTest=v.Length>4;foreach(Coated c in coated.Values)if(v.Length>4){c.a=N(1);c.b=N(2);c.c=N(3);}ownCoat.a=N(1);ownCoat.b=N(2);ownCoat.c=N(3);}
                    else if(v[0]=="storm")storm=N(1);
                    else if(v[0]=="fall")Function.Call("SWITCH_PED_TO_RAGDOLL",me,1500,2500,0,1,1,0);
                    else if(v[0]=="walk"){Vector3 q=me.Position+new Vector3(N(1),N(2),0);Function.Call("TASK_GO_STRAIGHT_TO_COORD",me,q.X,q.Y,q.Z,v.Length>3?(int)N(3):2,-1);}
                    // QA only. Follow the selected walker from the crowd command,
                    // using the same camera offsets as for the player.
                    else if(v[0]=="subject"){
                        coatSubject=(int)N(1);if(coatSubject<0||coatSubject>stand.Count){coatSubject=0;throw new InvalidOperationException("walker missing");}
                        if(coatSubject>0){
                            Ped q=stand[coatSubject-1];
                            if(!q.Exists())throw new InvalidOperationException("walker unavailable");
                            if(v.Length>=4){
                                Vector3 target=q.Position+new Vector3(N(2),N(3),0);
                                goers.RemoveAll(g=>g.q==q);goers.Add(new Goer{q=q,to=target,from=q.Position,at=tickTime});Go(goers[goers.Count-1]);
                            }
                        }
                    }
                    else if(v[0]=="habit"){foreach(Habit q in habits.Values){q.next=0;q.collar=0;}clipFree=0;}
                    else if(v[0]=="slip"){int k=0;foreach(Walker q in nearWalkers)if(q!=null&&q.ped.Exists()&&habits.ContainsKey(q.id)&&k<N(1)){k++;if(v.Length>2)Slip(habits[q.id],q.ped);else Stumble(habits[q.id],q.ped);}}
                    else if(v[0]=="life")lifeOrders.Add(new KeyValuePair<float,string[]>(tickTime+12,v));
                    else if(v[0]=="duck")Function.Call("SET_CHAR_DUCKING",me,N(1)>0);
                    else if(v[0]=="chill"){chill=N(1);coldHold=v.Length>2;gestureNext=0;}
                    else if(v[0]=="wear")Function.Call("SET_CHAR_COMPONENT_VARIATION",me,1,(int)N(1),0,0);
                    else if(v[0]=="kill"){for(int i=0;i<stand.Count&&i<N(1);i++)if(stand[i].Exists())stand[i].Health=-10;}
                    else if(v[0]=="push"){foreach(Ped q in stand)if(q.Exists()&&(q.isDead||q.isRagdoll))q.Velocity=new Vector3(N(1),N(2),.1f);}
                    else if(v[0]=="stop")Function.Call("CLEAR_CHAR_TASKS",me);
                    else if(v[0]=="crowd"){int n=(int)N(1);float h=me.Heading*(float)Math.PI/180f;
                        for(int i=0;i<n;i++){float r=2.6f+.9f*(i%3),k=(i-.5f*(n-1))*.75f;Ped q=World.CreatePed(me.Position+new Vector3(-(float)Math.Sin(h)*r+(float)Math.Cos(h)*k,(float)Math.Cos(h)*r+(float)Math.Sin(h)*k,0));if(q==null)continue;q.Heading=me.Heading+180+20*(i%3-1);q.Task.StandStill(-1);stand.Add(q);}}
                    // QA only: person MODEL [part drawable picture]... : one named person in front of the player, added to the crowd (subject finds them by number)
                    else if(v[0]=="person"){float h=me.Heading*(float)Math.PI/180f,r=2.4f+.5f*(stand.Count%2),k=(stand.Count-1.5f)*.9f;Ped q=World.CreatePed(new Model(v[1]),me.Position+new Vector3(-(float)Math.Sin(h)*r+(float)Math.Cos(h)*k,(float)Math.Cos(h)*r+(float)Math.Sin(h)*k,0));if(q==null||!q.Exists())throw new InvalidOperationException("no such person");
                        for(int i=0;i<3;i++)Function.Call("SET_CHAR_COMPONENT_VARIATION",q,i,0,0);for(int i=2;i+2<v.Length;i+=3)Function.Call("SET_CHAR_COMPONENT_VARIATION",q,(int)N(i),(int)N(i+1),(int)N(i+2));q.Heading=me.Heading+180;q.BlockPermanentEvents=true;q.Task.StandStill(-1);stand.Add(q);}
                    // QA only: gone: every test person leaves, the next "person" is number 1 again. who MODEL: is the subject really this model? If not, the picture is black: no picture is better than the wrong one
                    else if(v[0]=="gone"){foreach(Ped q in stand)if(q.Exists())q.Delete();stand.Clear();coatSubject=0;}
                    else if(v[0]=="who"){Ped q=coatSubject>0&&coatSubject<=stand.Count?stand[coatSubject-1]:null;bool right=q!=null&&q.Exists()&&q.Model.Hash==new Model(v[1]).Hash;if(!right)Function.Call("DO_SCREEN_FADE_OUT",0);else if(wrongWho)Function.Call("DO_SCREEN_FADE_IN",0);wrongWho=!right;int t=-1,m=-1;if(q!=null&&q.Exists()){m=Function.Call<int>("GET_CHAR_DRAWABLE_VARIATION",q,0);t=Function.Call<int>("GET_CHAR_TEXTURE_VARIATION",q,0);}Log("who: subject "+coatSubject+" of "+stand.Count+" is "+(right?"right: ":"WRONG, wanted ")+v[1]+", head "+m+" picture "+t);}
                    // QA only: beside N SIDE [AHEAD]: test person N stands beside the player (metres to the right and ahead), both looking the same way
                    else if(v[0]=="beside"){Ped q=stand[(int)N(1)-1];float h=me.Heading*(float)Math.PI/180f,r=N(2),k=v.Length>3?N(3):0;Vector3 z=me.Position+new Vector3((float)Math.Cos(h)*r-(float)Math.Sin(h)*k,(float)Math.Sin(h)*r+(float)Math.Cos(h)*k,0);Function.Call("SET_CHAR_COORDINATES",q,z.X,z.Y,z.Z-1f);q.Heading=me.Heading;Function.Call("SET_CHAR_HEADING",me,me.Heading);q.Task.StandStill(-1);}
                    // QA only: hold DEGREES|off: player and test persons keep looking that way (they turn towards each other otherwise), hands empty
                    else if(v[0]=="still"){stillAt=v[1]=="off"?-1:N(1);if(stillAt<0){Function.Call("SET_TIME_SCALE",1f);foreach(Ped q in stand)if(q.Exists())Function.Call("SET_CHAR_ALL_ANIMS_SPEED",q,1f);Function.Call("SET_CHAR_ALL_ANIMS_SPEED",me,1f);}}      // two pictures of the same moment: "still 0.02", then "still off"
                    else if(v[0]=="mood"){mood=v[1]=="off"?null:v[1];moodSet=v.Length>2?v[2]:"facials@m_lo";moodNext=0;}      // a face of the game for the test persons: shocked, mood_scared, pain_a, angry_a ... (facials@m_lo; women: mood yawn facials@f_lo)
                    // QA only: glance N SIDE: test person N looks at a place SIDE metres to their right, 1.2 m ahead, for 8 s
                    else if(v[0]=="glance"){Ped q=stand[(int)N(1)-1];float h=q.Heading*(float)Math.PI/180f,r=N(2);Function.Call("TASK_LOOK_AT_COORD",q,q.Position.X+(float)Math.Cos(h)*r-(float)Math.Sin(h)*1.2f,q.Position.Y+(float)Math.Sin(h)*r+(float)Math.Cos(h)*1.2f,q.Position.Z+(v.Length>3?N(3):.6f),8000,0);}
                    else if(v[0]=="say"){Ped q=stand[(int)N(1)-1];Function.Call("SAY_AMBIENT_SPEECH",q,v[2],1,1,0);}      // say 1 GENERIC_HI: a line of the game, to see the mouth move
                    else if(v[0]=="hold"){holdAt=v[1]=="off"?-1:N(1);if(holdAt>=0)Function.Call("SET_CURRENT_CHAR_WEAPON",me,0,true);}
                    else if(v[0]=="follow"){
                        if(v[1]=="off"){if(followCam!=0){Function.Call("SET_CAM_ACTIVE",followCam,false);Function.Call("SET_CAM_PROPAGATE",followCam,false);Function.Call("ACTIVATE_SCRIPTED_CAMS",false,false);Function.Call("DESTROY_CAM",followCam);}followCam=0;follow=null;}
                        else{follow=new float[]{N(1),N(2),N(3),N(4),N(5),v.Length>6?N(6):0};if(followCam==0){GTA.Native.Pointer cp=typeof(int);Function.Call("CREATE_CAM",14,cp);followCam=(int)cp;}}}
                    Log("test: "+line+(v[0]=="crowd"?" -> "+stand.Count:""));
                }catch(Exception e){Log("test: "+line+" "+e.Message);}}}
        if(mood!=null&&tickTime>moodNext){if(!Function.Call<bool>("HAVE_ANIMS_LOADED",moodSet))Function.Call("REQUEST_ANIMS",moodSet);else{moodNext=tickTime+2;foreach(Ped q in stand)if(q.Exists())Function.Call("TASK_PLAY_ANIM_FACIAL",q,mood,moodSet,8f,1,0,0,0,-1);}}
        if(goers.Count>0&&stillAt<0)Goers();
        if(holdAt>=0){if(Math.Abs((me.Heading-holdAt+540)%360-180)>1.5f)Function.Call("SET_CHAR_HEADING",me,holdAt);foreach(Ped q in stand)if(q.Exists()&&Math.Abs((q.Heading-holdAt+540)%360-180)>1.5f)Function.Call("SET_CHAR_HEADING",q,holdAt);}
        if(stillAt>=0){Function.Call("SET_TIME_SCALE",stillAt);foreach(Ped q in stand)if(q.Exists())Function.Call("SET_CHAR_ALL_ANIMS_SPEED",q,.001f);Function.Call("SET_CHAR_ALL_ANIMS_SPEED",me,.001f);}      // every tick: another script set the speed of time back, and people moved between two pictures of one moment (Snow1213)
        LifeOrders(me);
        if(follow!=null&&followCam!=0){Vector3 p;float h;LookAt(me,out p,out h);
            if(coatSubject>0&&coatSubject<=stand.Count&&stand[coatSubject-1].Exists()){
                Ped q=stand[coatSubject-1];p=q.Position;h=q.Heading;
            }
            h*=(float)Math.PI/180f;float fx=-(float)Math.Sin(h),fy=(float)Math.Cos(h);
            Function.Call("SET_CAM_POS",followCam,p.X+fx*follow[0]+fy*follow[1],p.Y+fy*follow[0]-fx*follow[1],p.Z+follow[2]);Function.Call("POINT_CAM_AT_COORD",followCam,p.X+fy*follow[5],p.Y-fx*follow[5],p.Z+follow[3]);
            Function.Call("SET_CAM_FOV",followCam,follow[4]);Function.Call("SET_CAM_ACTIVE",followCam,true);Function.Call("SET_CAM_PROPAGATE",followCam,true);Function.Call("ACTIVATE_SCRIPTED_CAMS",true,true);}
    }
}
