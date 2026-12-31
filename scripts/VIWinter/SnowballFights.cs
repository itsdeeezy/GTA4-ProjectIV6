// Snowballs. Niko's own throw (Winter.cs) and those of other people fly here: they scoop up snow, take aim and throw at each other, now and
// then at Niko; whoever is hit by him throws back, threatens him or shakes his head. A hit leaves a splat on clothes (SnowCloth.h), walls, car doors and
// windows (Splat.h). Never in missions, never mission people. VIWinter.ini SnowballFights = 0: only Niko throws and nobody answers.
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using GTA;
using GTA.Native;
public partial class VIWinter {
    [DllImport("VIMinimap.asi",CallingConvention=CallingConvention.Cdecl)] static extern void IV6Splat(float x,float y,float z,float nx,float ny,float nz,float size,int car,float life);
    sealed class Ball{public Vector3 p,v,from;public float till;public int by;public Ped who;}
    // state: 0 turns to the other, 1 scoops up snow, 2 takes aim, 3 throws, 4 looks how it went
    sealed class Thrower{public Ped p,foe;public int id,left,state;public float from;public bool atMe,own;}
    readonly List<Ball> flying=new List<Ball>(8);readonly List<Thrower> throwers=new List<Thrower>(4);Vehicle[] ballCars;Ped foeA,foeB;readonly List<Ped> fightTest=new List<Ped>();float ballCarsAt=-9,fightAt=45,teaseAt=150,fightLook;int thrown,ballHits;
    const string scoopDict="pickup_object",throwDict="amb@rubbish";
    void ClearBalls(){flying.Clear();}
    void Throw(Ped who,Vector3 p,Vector3 v){if(flying.Count<8){flying.Add(new Ball{p=p,v=v,from=p,till=tickTime+3.5f,by=WalkerId(who),who=who});thrown++;}}
    static bool Filled(Vector3 p,float r,bool cars){return Function.Call<bool>("IS_AREA_OCCUPIED",p.X-r,p.Y-r,p.Z-r,p.X+r,p.Y+r,p.Z+r,!cars,cars,false,!cars,false);}
    static bool Building(Vector3 p,float r){return Function.Call<bool>("IS_AREA_OCCUPIED",p.X-r,p.Y-r,p.Z-r,p.X+r,p.Y+r,p.Z+r,true,false,false,false,false);}
    // The way out of a surface: which of the small boxes round the point are free.
    Vector3 WayOut(Vector3 c,Vector3 v,bool car){
        Vector3 n=Vector3.Zero;for(int i=0;i<8;i++){double a=i*Math.PI/4;Vector3 d=new Vector3((float)Math.Cos(a),(float)Math.Sin(a),0);if(!Filled(c+d*.13f,.03f,car))n+=d;}
        if(!Filled(c+new Vector3(0,0,.13f),.03f,car))n.Z+=2.2f;if(!Filled(c-new Vector3(0,0,.13f),.03f,car))n.Z-=2.2f;
        Vector3 back=v*-1;back.Normalize();if(n.Length()<.8f||Vector3.Dot(n,back)<0)n=back;n.Normalize();if(!car&&Math.Abs(n.Z)<.5f)n.Z=0;n.Normalize();return n;
    }
    void Crumbs(Vector3 p,Vector3 n,Vector3 v,float much){
        if(p.DistanceTo(camera)>45)return;Vector3 slow=v*.10f;
        for(int i=0;i<(int)(9*much);i++){Vector3 k=n*(1f+1.6f*Random01())+slow+new Vector3(Random01()*2.6f-1.3f,Random01()*2.6f-1.3f,Random01()*2.2f-.5f);PowderAir(p+n*.05f,k,.04f+.05f*Random01(),.55f,.42f,true);if(i<5)clouds[nextCloud++%clouds.Length]=new Effect{kind=17,p=p+n*.05f,v=k*.8f,time=tickTime,life=.65f,w=.05f+.04f*Random01(),alpha=.6f};}
    }
    // Where on the body: SnowCloth.h burst().
    static int Place(Ped p,Vector3 at,Vector3 v){
        Vector3 f=p.Direction,r;f.Z=0;f.Normalize();r=new Vector3(f.Y,-f.X,0);Vector3 d=v*-1;d.Z=0;d.Normalize();Vector3 o=at-p.Position;float x=Vector3.Dot(o,r),side=Vector3.Dot(d,r);bool front=Vector3.Dot(d,f)>0;
        if(o.Z<-.05f)return front?(x>0?10:11):12;if(Math.Abs(side)>.80f&&o.Z>.2f)return side>0?8:9;if(!front&&o.Z>.55f)return 7;if(o.Z<.21f)return front?3:6;return front?(x>0?1:2):(x>0?4:5);
    }
    static void Mark(Coated c,int spot,float life){c.hit=spot;c.wear=0;c.hitAt=Now;c.hitTill=Now+life;coatNow=true;}
    static float Now;static bool coatNow;
    // The lump on his clothes gets smaller and slides, stage by stage; at each a little of it falls. Running shakes it off sooner.
    void Wears(Coated c,float dt){
        if(c.hit<=0)return;bool there=c.ped!=null&&c.ped.Exists();if(there&&c.ped.Velocity.Length()>4.4f)c.hitTill-=dt*.9f;if(tickTime>c.hitTill){SplatOff(c);return;}
        int w=Math.Min(7,(int)(8*(tickTime-c.hitAt)/Math.Max(.1f,c.hitTill-c.hitAt)));if(w<=c.wear)return;c.wear=w;if(there)Falls(c,1+w/3);
    }
    void Falls(Coated c,int n){
        Vector3 f=c.ped.Direction,r=new Vector3(f.Y,-f.X,0),q=c.ped.Position;if(q.DistanceTo(camera)>20)return;int s=c.hit;Vector3 o=s==8?r*.24f:s==9?r*-.24f:(s<4||s==10||s==11?f*.17f:f*-.17f)+r*(s==1||s==4||s==10?.07f:s==2||s==5||s==11?-.07f:0);o.Z=s==7?.66f:s>9?-.24f:s==3||s==6?.12f:.30f;o.Z-=.03f*c.wear;
        for(int i=0;i<n;i++){Vector3 e=new Vector3(Random01()*.08f-.04f,Random01()*.08f-.04f,-.03f*i);clouds[nextCloud++%clouds.Length]=new Effect{kind=17,p=q+o+e,v=c.ped.Velocity*.8f+o*.4f+new Vector3(0,0,-.2f),time=tickTime,life=.55f,w=.012f+.014f*Random01(),alpha=.9f};if(i==0)PowderAir(q+o+e,new Vector3(0,0,-.25f),.03f,.6f,.22f,true);}
    }
    void HitPed(Ped p,Ball b,Vector3 at){
        ballHits++;int id=WalkerId(p);bool me=p==Game.LocalPlayer.Character;Coated c=null;if(me)c=ownCoat;else coated.TryGetValue(id,out c);int spot=Place(p,at,b.v);
        if(c!=null)Mark(c,spot,(me?25:21)+13*Random01());
        Vector3 n=b.v*-1;n.Normalize();Crumbs(at,n,b.v,1.2f);Sound(2,at,.85f,1.28f);if(qa)Log("snowball hits "+(me?"Niko":id.ToString())+" at "+spot);
        if(me||!balls||!OrdinaryWalker(p)||!Fit(p,false)||b.who==null||!b.who.Exists())return;Thrower t=throwers.Find(delegate(Thrower q){return q.id==id;});if(t!=null){t.left=Math.Min(3,t.left+1);return;}
        if(!AtEase(p)||Function.Call<bool>("GET_MISSION_FLAG"))return;foreach(Digger d in diggers)if(d.id==id)return;
        if(throwers.Count<4&&!Elder(p)&&Random01()<.6f)Join(p,b.who,1+(int)(2*Random01()));
        else{string dict=p.Gender==Gender.Female?"gestures@female":"gestures@male",clip=Random01()<.4f?"shock":Random01()<.5f?"threaten":"oh_shit";Function.Call("TASK_TURN_CHAR_TO_FACE_CHAR",p,b.who);if(Clips(dict))Function.Call("TASK_PLAY_ANIM_SECONDARY_UPPER_BODY",p,clip,dict,4f,0,0,0,0,1900);p.SayAmbientSpeech("SURPRISED");}
    }
    bool Elder(Ped p){string w=OwnWalk(p);return w==null||w.Contains("old")||w.Contains("fat")||w.Contains("cower");}
    void Join(Ped p,Ped foe,int left){Clips(scoopDict);Clips(throwDict);bool me=foe==Game.LocalPlayer.Character;throwers.Add(new Thrower{p=p,foe=foe,id=WalkerId(p),left=left,from=tickTime,atMe=me});Function.Call("TASK_TURN_CHAR_TO_FACE_CHAR",p,foe);if(!me){foeA=p;foeB=foe;}if(qa)Log("snowball fight: "+WalkerId(p)+" against "+(me?"Niko":WalkerId(foe).ToString())+", "+left+" throws");}
    bool FlyOn(Ball b,Ped me,float dt){
        int sub=Math.Max(1,(int)Math.Ceiling(dt/.018f));float h=dt/sub;
        for(int i=0;i<sub;i++){
            b.v.Z-=9.81f*h;b.v*=1-.19f*h;Vector3 to=b.p+b.v*h;float z;Vector3 way=to-b.p;float len=way.Length();
            if(Ground(to+new Vector3(0,0,.34f),out z)&&to.Z<z+.052f){
                Vector3 q=new Vector3(to.X,to.Y,z);if(deform)AddFx(9,q,new Vector3(1,0,0),.19f,.22f,.71f,0,0);Crumbs(q+new Vector3(0,0,.05f),new Vector3(0,0,1),b.v,1);Sound(1,q,.4f,1.2f);return false;}
            // people: a body is a post 30 cm wide
            int close=Math.Min(numNear,20);for(int k=-1;k<close+throwers.Count;k++){
                Ped p=k<0?me:k<close?nearWalkers[k].ped:throwers[k-close].p;int id=k<0?WalkerId(me):k<close?nearWalkers[k].id:throwers[k-close].id;if(id==b.by||!p.Exists()||p.isInVehicle())continue;Vector3 c=p.Position,o=c-b.p;if(o.Length()>3)continue;
                float along=len>.001f?Math.Max(0,Math.Min(1,(o.X*way.X+o.Y*way.Y)/Math.Max(.0001f,way.X*way.X+way.Y*way.Y))):0;Vector3 q=b.p+way*along,s=q-c;float up=s.Z;s.Z=0;if(up<-.98f||up>.84f||s.Length()>(up>.55f?.17f:.27f))continue;HitPed(p,b,q);return false;}
            if(to.DistanceTo(b.from)>.8f){
                bool car=false,wall=false;Vehicle hit=null;
                foreach(Vehicle v in ballCars)if(v!=null&&v.Exists()&&v.Position.DistanceTo(to)<6.5f){hit=v;if(Filled((b.p+to)*.5f,Math.Max(.05f,len*.5f),true)){car=true;break;}}
                if(!car)wall=Filled((b.p+to)*.5f,Math.Max(.05f,len*.5f),false);
                if(car||wall){
                    Vector3 a=b.p,c=to;for(int k=0;k<5;k++){Vector3 m=(a+c)*.5f;if(Filled(m,.025f,car))c=m;else a=m;}
                    Vector3 n=WayOut(c,b.v,car),at=a-n*.015f;float size=.24f+.09f*Random01();Crumbs(at,n,b.v,1);Sound(2,at,.6f,1.35f);
                    if(car){float best=99;foreach(Vehicle v in ballCars)if(v!=null&&v.Exists()){float d=v.Position.DistanceTo(at);if(d<best){best=d;hit=v;}}
                        Vector3 f=hit.Direction,r=new Vector3(f.Y,-f.X,0);r.Normalize();Vector3 roll=hit.Rotation;float g=roll.Y*(float)Math.PI/180;Vector3 u=Vector3.Cross(r,f);Vector3 r2=r*(float)Math.Cos(g)-u*(float)Math.Sin(g),u2=Vector3.Cross(r2,f),o=at-hit.Position;
                        IV6Splat(Vector3.Dot(o,r2),Vector3.Dot(o,f),Vector3.Dot(o,u2),Vector3.Dot(n,r2),Vector3.Dot(n,f),Vector3.Dot(n,u2),size,TyreHandle(hit),40+20*Random01());}
                    else{      // only on what stays: a sign or a bin can be knocked over, and the snow would hang in the air
                        Vector3 up=Math.Abs(n.Z)>.7f?new Vector3(1,0,0):new Vector3(0,0,1),along=Vector3.Cross(up,n);along.Normalize();int holds=0;for(int k=0;k<4;k++)if(Building(at-n*.05f+along*((k&1)==0?.07f:-.07f)+up*((k&2)==0?.07f:-.07f),.045f))holds++;
                        if(holds>=3)IV6Splat(at.X,at.Y,at.Z,n.X,n.Y,n.Z,size*1.1f,0,70+40*Random01());else if(qa)Log("snowball: nothing to stick to, "+holds);}
                    if(qa)Log("snowball on "+(car?"a car":"a wall")+" at "+at+", way out "+n);return false;}
            }
            b.p=to;
        }
        return tickTime<b.till;
    }
    // Speed and lift so that it comes down where he aims; nobody aims perfectly.
    static Vector3 Aim(Vector3 from,Vector3 to,Vector3 moves,float miss,Random r){
        float d=(to-from).Length(),V=11.5f+.35f*d,t=d/V;to+=moves*t*.7f;Vector3 e=new Vector3((float)r.NextDouble()-.5f,(float)r.NextDouble()-.5f,.7f*(float)r.NextDouble()-.35f)*(miss*d);Vector3 v=(to+e-from)*((1+.095f*t)/t);v.Z+=.5f*9.81f*t;return v;
    }
    void SnowballFights(Ped me,float dt){
        LifeRead();Now=tickTime;if(coatNow){coatNow=false;coatSend=0;}
        try{
            if(tickTime>ballCarsAt&&(flying.Count>0||ballCars==null)){ballCarsAt=tickTime+.3f;ballCars=World.GetVehicles(flying.Count>0?flying[0].p:centre,32)??new Vehicle[0];}
            for(int i=flying.Count-1;i>=0;i--){Ball b=flying[i];if(!FlyOn(b,me,dt))flying.RemoveAt(i);else AddFx(3,b.p,aim,0,0,1,0,0);}
            // a splat on clothes stays a while, then the rest of it is brushed off
            if(ownCoat!=null)Wears(ownCoat,dt);foreach(Coated c in coated.Values)Wears(c,dt);
            if(!balls||throwers.Count==0&&tickTime<fightLook&&!Old(8))return;bool mission=Function.Call<bool>("GET_MISSION_FLAG");
            for(int i=throwers.Count-1;i>=0;i--){Thrower t=throwers[i];bool ok=!mission&&t.p.Exists()&&t.foe.Exists()&&Fit(t.p,t.own)&&t.foe.isAlive&&!t.foe.isRagdoll&&!t.foe.isInVehicle()&&t.p.Position.DistanceTo(centre)<60;
                if(ok){float d=t.p.Position.DistanceTo(t.foe.Position);ok=d>2.2f&&d<19&&Math.Abs(t.p.Position.Z-t.foe.Position.Z)<2.2f&&(!t.atMe||(int)me.Weapons.Current.Type==0&&Game.LocalPlayer.WantedLevel==0);}
                if(!ok||!Play(t)){if(qa)Log("snowball fight: "+t.id+(ok?" has had enough":" breaks off, "+(t.p.Exists()&&t.foe.Exists()?t.p.Position.DistanceTo(t.foe.Position).ToString("0.0")+" m apart":"one is gone"))+", "+t.left+" left");if(t.p.Exists()&&t.p.isAlive&&!mission&&!t.p.isInCombat&&!t.p.isRagdoll)Function.Call("TASK_WANDER_STANDARD",t.p);if(t.own&&t.p.Exists()&&fightTest.Remove(t.p)){t.p.BlockPermanentEvents=false;t.p.NoLongerNeeded();}throwers.RemoveAt(i);}}
            if(tickTime<fightLook)return;fightLook=tickTime+2.5f;if(mission||throwers.Count>0||activeDepth<.045f||blizzard>.6f||Game.LocalPlayer.WantedLevel>0||numNear<1)return;
            if(tickTime>teaseAt&&!apart&&!me.isInVehicle()&&(int)me.Weapons.Current.Type==0){
                Walker w=nearWalkers[(int)(Random01()*numNear)%numNear];if(Player2(w)&&w.range>36&&w.range<196){teaseAt=tickTime+260+260*Random01();Join(w.ped,me,Random01()<.5f?1:2);return;}}
            if(tickTime<fightAt||numNear<2)return;
            for(int k=0;k<6;k++){Walker a=nearWalkers[(int)(Random01()*numNear)%numNear],b=nearWalkers[(int)(Random01()*numNear)%numNear];if(a==b||!Player2(a)||!Player2(b))continue;float d=a.ped.Position.DistanceTo(b.ped.Position);if(d<4.2f||d>12.5f)continue;
                fightAt=tickTime+95+130*Random01();Pair(a.ped,b.ped,3+(int)(2*Random01()));return;}
        }catch(Exception e){LifeError("snowballs",e);throwers.Clear();flying.Clear();}
    }
    // Both take part: each stands where he is until he has had enough.
    void Pair(Ped a,Ped b,int n){Join(a,b,n);Join(b,a,n);throwers[throwers.Count-1].from+=.9f;Function.Call("TASK_STAND_STILL",b,900);}
    bool Player2(Walker w){if(w==null||!w.ped.Exists()||!w.outside||!w.ambient||w.range>36*36||!AtEase(w.ped)||Elder(w.ped))return false;foreach(Digger d in diggers)if(d.id==w.id)return false;Habit h;if(habits.TryGetValue(w.id,out h)&&(h.state>0||h.till>0))return false;Vector3 q=w.ped.Position;return IV6Powder(q.X,q.Y,q.Z-1,activeDepth)>.02f;}
    void SplatOff(Coated c){c.hit=0;coatSend=0;if(c.ped==null||!c.ped.Exists())return;Vector3 q=c.ped.Position+new Vector3(0,0,.2f);if(q.DistanceTo(camera)<25)for(int i=0;i<4;i++)PowderAir(q+c.ped.Direction*.15f,new Vector3(Random01()-.5f,Random01()-.5f,.1f),.04f,.6f,.3f,true);}
    // One throw after the other. False: he has had enough.
    bool Play(Thrower t){
        Ped p=t.p;float since=tickTime-t.from;Vector3 hand;
        switch(t.state){
        case 0:if(since<.75f)return true;if(!Clips(scoopDict)||!Clips(throwDict))return since<8;t.state=1;t.from=tickTime;Function.Call("TASK_PLAY_ANIM",p,"pickup_low",scoopDict,5f,0,0,0,0,1050);return true;
        case 1:if(since>.45f&&since-.05f<.45f+.05f){hand=p.GetBonePosition(Bone.RightHand);if(hand.DistanceTo(camera)<30)PowderAir(hand,new Vector3(0,0,.7f),.06f,.4f,.35f,true);}
            if(since>.5f)Held(p);if(since<1.05f)return true;t.state=2;t.from=tickTime;Function.Call("TASK_TURN_CHAR_TO_FACE_CHAR",p,t.foe);return true;
        case 2:Held(p);if(since<.55f)return true;t.state=3;t.from=tickTime;Function.Call("TASK_PLAY_ANIM_SECONDARY_UPPER_BODY",p,"throw_right",throwDict,5f,0,0,0,0,1050);return true;
        case 3:if(since<.37f){Held(p);return true;}
            hand=p.GetBonePosition(Bone.RightHand);Vector3 to=t.foe.Position+new Vector3(0,0,.28f),way=to-hand;way.Z=0;way.Normalize();Throw(p,hand+way*.3f,Aim(hand+way*.3f,to,t.foe.Velocity,t.atMe?.075f:.06f,snowRand));t.left--;t.state=4;t.from=tickTime;return true;
        default:if(since<1.3f+.4f*(t.id&3))return true;if(t.left<=0)return false;t.state=0;t.from=tickTime;Function.Call("TASK_TURN_CHAR_TO_FACE_CHAR",p,t.foe);return true;}
    }
    // Test: two men of our own a little way in front of Niko, on snow and in sight of each other.
    bool FightTest(Ped me){
        string[] name={"M_M_MIDTOWN_01","M_Y_GENSTREET_20"};bool there=true;foreach(string s in name)there&=HasModel(HashOf(s));if(!there||!Clips(scoopDict)||!Clips(throwDict))return false;
        Vector3 f=me.Direction,r=new Vector3(f.Y,-f.X,0),at=me.Position;Ped[] p=new Ped[2];
        for(int k=0;k<40&&p[1]==null;k++){float d=4.5f+(k%8)*.8f,s=(k/8)*1.2f*((k&1)==0?1:-1);Vector3 a=at+f*d+r*(s-3.1f),b=at+f*d+r*(s+3.1f);float za=IV6Ground(a.X,a.Y,at.Z,1.6f),zb=IV6Ground(b.X,b.Y,at.Z,1.6f);
            if(za<-900||zb<-900||Math.Abs(za-zb)>.5f||IV6Powder(a.X,a.Y,za,activeDepth)<.03f||IV6Powder(b.X,b.Y,zb,activeDepth)<.03f)continue;a.Z=za+1;b.Z=zb+1;if(Filled(a,.4f,false)||Filled(b,.4f,false)||Building((a+b)*.5f+new Vector3(0,0,.4f),.4f))continue;
            for(int i=0;i<2;i++){p[i]=World.CreatePed(new Model(name[i]),i==0?a:b,RelationshipGroup.Civillian_Male);if(p[i]==null||!p[i].Exists())return false;Layers l;if(winterFits.TryGetValue(unchecked((uint)HashOf(name[i])),out l))Function.Call("SET_CHAR_COMPONENT_VARIATION",p[i],1,l.coat,0);p[i].BlockPermanentEvents=true;fightTest.Add(p[i]);coated[WalkerId(p[i])]=new Coated{ped=p[i],id=WalkerId(p[i]),at=tickTime,a=.5f,c=.3f,seen=tickTime,p=p[i].Position};}}
        if(p[1]==null){Log("life test: no room for a snowball fight");return false;}
        throwers.Clear();Pair(p[0],p[1],6);foreach(Thrower t in throwers)t.own=true;return true;
    }
    void Held(Ped p){AddFx(3,p.GetBonePosition(Bone.RightHand),aim,0,0,1,0,0);}
    Vehicle aimedCar;
    // Tests: life ball fight | life ball me | life ball hit N | life ball at fwd right up | life ball car up along
    bool BallTest(Ped me,string[] v){
        if(v[2]=="hit"){Mark(ownCoat,int.Parse(v[3]),30);if(v.Length>4){float k=(int.Parse(v[4])+.5f)/8;ownCoat.hitAt=tickTime-1000*k;ownCoat.hitTill=tickTime+1000*(1-k);ownCoat.wear=int.Parse(v[4]);}return true;}      // the fifth word: how far it has worn off, and there it stays
        if(v[2]=="pair")return FightTest(me);
        if(v[2]=="me"){teaseAt=0;fightLook=0;for(int i=0;i<numNear;i++){Walker w=nearWalkers[i];if(Player2(w)&&w.range>9&&w.range<230){Join(w.ped,me,2);return true;}}return false;}
        if(v[2]=="car"){
            System.Globalization.CultureInfo c=System.Globalization.CultureInfo.InvariantCulture;float best=18;aimedCar=null;foreach(Vehicle q in World.GetVehicles(me.Position,18)??new Vehicle[0]){float d=q!=null&&q.Exists()&&q.Speed<.5f?q.Position.DistanceTo(me.Position):99;if(d<best&&d>2){best=d;aimedCar=q;}}
            if(aimedCar==null)return false;Vector3 to=aimedCar.Position+aimedCar.Direction*float.Parse(v[4],c)+new Vector3(0,0,float.Parse(v[3],c)),way=to-me.Position;way.Z=0;way.Normalize();Vector3 h=me.Position+way*.6f+new Vector3(0,0,.55f);Throw(me,h,Aim(h,to,Vector3.Zero,0,snowRand));Log("life test: ball at car "+aimedCar.Model.Hash.ToString("x8")+", "+best.ToString("0.0")+" m");return true;}
        if(v[2]=="at"){System.Globalization.CultureInfo c=System.Globalization.CultureInfo.InvariantCulture;Vector3 h=me.GetBonePosition(Bone.Head)+me.Direction*.5f,q=me.Position+me.Direction*float.Parse(v[3],c)+new Vector3(me.Direction.Y,-me.Direction.X,0)*float.Parse(v[4],c)+new Vector3(0,0,float.Parse(v[5],c));Throw(me,h,Aim(h,q,Vector3.Zero,0,snowRand));return true;}
        if(throwers.Count>0)return true;fightAt=0;fightLook=0;return false;
    }
}
