// What people do about the snow, only with movements the game itself has:
//   PeopleHabits  brush the snow off, shake it out of the hair, wipe the face, stamp the boots (playidles_cold, amb@preen_bsness), turn up the
//                 collar when a blizzard starts (amb@cold). There are no hoods in GTA IV.
//   Shelter       in heavy snow somebody now and then waits it out under an awning or a bridge beside his way.
//   BlizzardWalk  in a blizzard passers-by change to the walks that lean furthest forward: measured in the clips, 10 degrees instead of 4,
//                 the head down. IV has no walk that fights the wind.
//   IcySteps      on snow trodden to ice people walk slower, take corners carefully, now and then stumble, seldom fall. Niko only loses a little pace when he runs.
// Never police, mission people or anybody who fights, flees, talks or carries something; every task given is handed back.
using System;
using System.Collections.Generic;
using System.IO;
using System.Runtime.InteropServices;
using GTA;
using GTA.Native;
public partial class VIWinter {
    [DllImport("VIMinimap.asi",CallingConvention=CallingConvention.Cdecl)] static extern int IV6Footway(float x,float y,float z);
    [DllImport("VIMinimap.asi",CallingConvention=CallingConvention.Cdecl)] static extern float IV6Shelter(float x,float y);
    sealed class Habit {
        public Ped ped;public int id,state,ice=-1;public float seen,next,till,from,shake,collar,look,look2,later,heading=-999,turn,slow=1,slipAt,deep=-9;public Vector3 goal;public float face;public string walk,clip,dict;public bool bent,stands;
    }
    readonly Dictionary<int,Habit> habits=new Dictionary<int,Habit>(48);readonly List<int> parted=new List<int>(16);
    readonly Dictionary<string,float> clipAsked=new Dictionary<string,float>();
    Dictionary<int,string> walkOf;bool habitsRead,peopleHabits,shelter,blizzardWalk,icySteps;int habitTurn,sheltered,slips,brushes;float clipFree,shelterFree,slipFree,habitLog,ownBrush;
    const string rainDict="playidles_cold",preenDict="amb@preen_bsness",tripDict="amb@tripup";
    static readonly string[] shakeClips={"shake_rain_a","rub_head","wipe_face"};static readonly float[] shakeLong={4.7f,5.6f,6.9f};
    bool Clips(string dict){
        if(Function.Call<bool>("HAVE_ANIMS_LOADED",dict))return true;float t;
        if(!clipAsked.TryGetValue(dict,out t)||tickTime>t){clipAsked[dict]=tickTime+4;Function.Call("REQUEST_ANIMS",dict);}
        return false;
    }
    [System.Runtime.ExceptionServices.HandleProcessCorruptedStateExceptions,System.Security.SecurityCritical]
    void DropClips(){foreach(string d in clipAsked.Keys)try{Function.Call("REMOVE_ANIMS",d);}catch(Exception e){PeopleError(e);}clipAsked.Clear();}
    bool AtEase(Ped p){
        if(!p.Exists()||!p.isAlive||Digs(WalkerId(p))||!OrdinaryWalker(p)||p.isInCombat||p.isRagdoll||p.isInVehicle()||p.isSwimming||(int)p.Weapons.Current.Type!=0)return false;
        if(Function.Call<bool>("GET_MISSION_FLAG")||Function.Call<bool>("IS_PED_FLEEING",p)||Function.Call<bool>("IS_CHAR_IN_AIR",p)||Function.Call<bool>("IS_CHAR_GETTING_IN_TO_A_CAR",p)||Function.Call<bool>("IS_AMBIENT_SPEECH_PLAYING",p))return false;
        int held=Function.Call<int>("GET_MODEL_PED_IS_HOLDING",p);return held==0||held==-1;
    }
    // The walk each model has from the game (peds.ide, fourth column), to give it back.
    [System.Runtime.ExceptionServices.HandleProcessCorruptedStateExceptions,System.Security.SecurityCritical]
    string OwnWalk(Ped p){
        if(walkOf==null){walkOf=new Dictionary<int,string>(512);
            try{string f=Path.Combine(Game.InstallFolder,@"common\data\peds.ide");bool on=false;
                foreach(string l in File.ReadAllLines(f)){string s=l.Trim();if(s=="peds"){on=true;continue;}if(s=="end")on=false;if(!on||s.Length<8||s[0]=='#')continue;string[] c=s.Split(',');if(c.Length>4)walkOf[TyreHash(c[0].Trim())]=c[3].Trim().ToLowerInvariant();}
            }catch(Exception e){PeopleError(e);}}
        string w;return walkOf.TryGetValue(p.Model.Hash,out w)?w:null;
    }
    static string BentWalk(string own){
        if(own==null)return null;
        if(own.StartsWith("move_f@"))return own.Contains("old")||own.Contains("fat")||own.Contains("cower")?null:own.EndsWith("bness_e")||own.EndsWith("bness_b")?"move_f@bness_e":"move_f@puffer";
        if(own.StartsWith("move_m@"))return own.Contains("old")||own.Contains("fat")||own.Contains("cower")||own.Contains("swat")||own.Contains("cuffed")||own.Contains("inj")||own.Contains("bum")||own.EndsWith("bness_a")||own.EndsWith("@casual")?null:own.Contains("bness")||own.EndsWith("case")?"move_m@bness_a":"move_m@casual";
        return own.StartsWith("move_gng@")?"move_m@casual":null;
    }
    void WalkAs(Habit h,string walk,bool bent){if(!h.ped.Exists())return;Function.Call("SET_ANIM_GROUP_FOR_CHAR",h.ped,walk);h.bent=bent;}
    [System.Runtime.ExceptionServices.HandleProcessCorruptedStateExceptions,System.Security.SecurityCritical]
    void HandBack(Habit h){
        try{
            if(!h.ped.Exists())return;if(h.bent&&h.walk!=null)WalkAs(h,h.walk,false);
            if(h.slow!=1){h.slow=1;Function.Call("SET_CHAR_MOVE_ANIM_SPEED_MULTIPLIER",h.ped,1f);}
            if(h.state>0&&h.ped.isAlive&&!h.ped.isInCombat)Function.Call("TASK_WANDER_STANDARD",h.ped);
        }catch(Exception e){PeopleError(e);}
        if(h.state>0){sheltered--;h.later=tickTime+(h.state==2?240:60);}h.state=0;
    }
    void HabitsEnd(){foreach(Habit h in habits.Values)HandBack(h);habits.Clear();sheltered=0;DropClips();}
    // The snow that comes down when somebody shakes himself: a little of it at a time, from head, shoulders and sleeves.
    void Shed(Ped p,Coated c,float dt){
        float keep=c==ownCoat?.40f:.10f,off=peopleTest?0:Math.Min(c.a-keep,dt*(c==ownCoat?.10f:.30f));      // Niko loses the loose part only: he is the one that is looked at
        if(off>0)c.a-=off;c.b=Math.Max(0,c.b-dt*.22f);if(off<=.004f||p.Position.DistanceTo(camera)>22)return;
        Vector3 head=p.GetBonePosition(Bone.Head),d=p.Direction,r=new Vector3(d.Y,-d.X,0);float side=(Random01()-.5f)*.44f;Vector3 q=head+r*side+new Vector3(0,0,Math.Abs(side)>.1f?-.22f:.08f);
        Vector3 v=p.Velocity+r*(side*2.2f)+d*(.5f*Random01())+new Vector3(0,0,.35f*Random01());
        PowderAir(q,v,.045f+.03f*Random01(),.7f,.30f,true);PowderAir(q,v*.7f,.022f,.6f,.7f,false);
    }
    void Play(Habit h,Ped p,string dict,string clip,float seconds,bool whole){
        if(whole)Function.Call("TASK_PLAY_ANIM",p,clip,dict,4f,0,0,0,0,(int)(seconds*1000));else Function.Call("TASK_PLAY_ANIM_SECONDARY_UPPER_BODY",p,clip,dict,4f,0,0,0,0,(int)(seconds*1000));
        h.clip=clip;h.dict=dict;h.from=tickTime;h.till=tickTime+seconds;clipFree=tickTime+2.2f;brushes++;if(qa)Log("habit: "+clip+" "+h.id+(whole?" whole body":""));
    }
    [System.Runtime.ExceptionServices.HandleProcessCorruptedStateExceptions,System.Security.SecurityCritical]
    void Habits(Ped player,float dt){
        if(!habitsRead){habitsRead=true;peopleHabits=PeopleOption("PeopleHabits");shelter=PeopleOption("Shelter");blizzardWalk=PeopleOption("BlizzardWalk");icySteps=PeopleOption("IcySteps");}
        if(!(peopleHabits||shelter||blizzardWalk||icySteps))return;
        try{
            // clips under way: the snow comes off in their middle part
            foreach(Habit h in habits.Values){if(h.till<=0)continue;if(tickTime>h.till){h.till=0;if(h.clip=="stamp_feet"&&h.state==2)h.stands=false;h.clip=null;continue;}if(!h.ped.Exists())continue;
                float t=(tickTime-h.from)/Math.Max(1f,h.till-h.from);Coated c;if(t>.18f&&t<.82f&&h.clip!="pull_up_collar"&&h.clip!="trip_up"&&coated.TryGetValue(h.id,out c)){if(h.clip=="stamp_feet")c.c=Math.Max(.12f,c.c-dt*.16f);else Shed(h.ped,c,dt);}}
            int n=Math.Min(numNear,16);if(n>0&&(tickTime>=habitAt||Old(8))){habitAt=tickTime+.0166f;Walker w=nearWalkers[habitTurn++%n];if(!Lost(w.id))OneSafe(w);}
            if(tickTime>habitLog){habitLog=tickTime+10;parted.Clear();foreach(KeyValuePair<int,Habit> k in habits)if(Lost(k.Key)||!k.Value.ped.Exists()||tickTime-k.Value.seen>8)parted.Add(k.Key);foreach(int k in parted){HandBack(habits[k]);habits.Remove(k);}
                if(qa)Log("habits: "+habits.Count+" people, "+brushes+" gestures, "+sheltered+" under a roof, "+slips+" slips");}
        }catch(Exception e){PeopleError(e);}
    }
    [System.Runtime.ExceptionServices.HandleProcessCorruptedStateExceptions,System.Security.SecurityCritical]
    void OneSafe(Walker w){try{if(w.ped.Exists()&&w.outside&&w.range<34f*34f)One(w);}catch(Exception e){Drop(w.id,e);habits.Remove(w.id);}}
    void One(Walker w){
        Ped p=w.ped;Habit h;if(!habits.TryGetValue(w.id,out h))habits[w.id]=h=new Habit{ped=p,id=w.id,seen=tickTime,look=tickTime,next=tickTime+4+20*Random01(),walk=OwnWalk(p),slipAt=tickTime};
        float dt=Math.Min(2f,tickTime-h.look);h.look=h.seen=tickTime;Vector3 at=p.Position;float speed=p.Velocity.Length();
        if(h.state>0){Sheltering(h,p,at,speed);if(h.state>0&&h.state<2)return;}
        bool ease=w.ambient&&AtEase(p);
        // the walk for a blizzard
        if(blizzardWalk){string bent=!h.bent&&blizzard>.45f&&ease?BentWalk(h.walk):null;if(bent!=null){if(Clips(bent))WalkAs(h,bent,true);}else if(h.bent&&blizzard<.25f&&h.walk!=null)WalkAs(h,h.walk,false);}
        if(icySteps)Icy(h,p,at,speed,dt,ease,w.ambient&&OrdinaryWalker(p)&&!p.isInCombat&&!Function.Call<bool>("GET_MISSION_FLAG")&&!Function.Call<bool>("IS_PED_FLEEING",p));
        if(!ease||h.till>0||tickTime<clipFree)return;
        Coated c;coated.TryGetValue(w.id,out c);
        if(peopleHabits&&tickTime>h.next&&w.range<24f*24f){
            h.next=tickTime+3+3*Random01();bool stands=speed<.35f,roof=h.state==2;
            if(blizzard>.35f&&tickTime>h.collar){if(Clips(coldDict)){h.collar=tickTime+240;h.next=tickTime+20;Play(h,p,coldDict,"pull_up_collar",9f,false);}return;}
            if(c==null)return;
            if(stands&&c.c>.42f&&Random01()<.6f){if(Clips(rainDict)){h.next=tickTime+30+40*Random01();Play(h,p,rainDict,"stamp_feet",7f,true);}return;}
            float want=(c.a-.34f)*1.5f+(c.b>.3f?.8f:0)+(roof?.4f:0);if(Random01()>want||c.a<.24f&&c.b<.3f)return;
            if(stands&&Random01()<.35f){if(Clips(preenDict)){h.next=tickTime+35+40*Random01();Play(h,p,preenDict,"brushoff_suit_stand",4.5f,false);}return;}
            if(Clips(rainDict)){int i=Math.Min(2,(int)(3*Random01()));h.next=tickTime+35+40*Random01();Play(h,p,rainDict,shakeClips[i],shakeLong[i],false);}
        }
        else if(shelter&&h.state==0&&tickTime>h.later&&tickTime>shelterFree&&sheltered<3&&storm*(.45f+blizzard)>.62f&&speed>.5f&&speed<2.4f&&w.range<32f*32f&&Random01()<.15f)Seek(h,p,at);
    }
    // --- under a roof
    void Seek(Habit h,Ped p,Vector3 at){
        if(IV6Footway(at.X,at.Y,at.Z-1f)==0||IV6Shelter(at.X,at.Y)>-999)return;float feet=at.Z-1f;Vector3 d=p.Direction;double a0=Math.Atan2(d.Y,d.X);
        for(int i=0;i<7;i++){
            double a=a0+(Random01()-.5f)*2.6;float r=2f+5.5f*Random01();float x=at.X+(float)Math.Cos(a)*r,y=at.Y+(float)Math.Sin(a)*r,z=IV6Shelter(x,y);
            if(z<feet-.09f||z>feet+.35f)continue;                 // on his level: no roadway, no loading ramp
            // He looks out: to the nearest snow on the same level, so never at the wall, and stays within two and a half metres of it.
            float best=9,face=0;for(int k=0;k<8;k++){double b=k*Math.PI/4;for(float q=.6f;q<best;q+=.4f)if(IV6Ground(x+(float)Math.Cos(b)*q,y+(float)Math.Sin(b)*q,z,.3f)>-999){best=q;face=(float)(b*180/Math.PI)-90;break;}}
            if(best>2.5f)continue;
            h.goal=new Vector3(x,y,z+1);h.face=(face+360)%360;h.state=1;h.from=tickTime;sheltered++;shelterFree=tickTime+7+9*Random01();
            Function.Call("TASK_GO_STRAIGHT_TO_COORD",p,x,y,z+1,2,9000);if(qa)Log("habit: "+h.id+" goes under a roof at "+h.goal);return;
        }
    }
    void Sheltering(Habit h,Ped p,Vector3 at,float speed){
        if(!AtEase(p)){if(h.state==2||p.isInCombat||p.isRagdoll||Function.Call<bool>("IS_PED_FLEEING",p)){sheltered--;h.state=0;h.later=tickTime+240;}return;}
        float far=Flat(at-h.goal).Length();
        if(h.state==1){
            // A wall or a shop window in the way: he is under the roof already, or it was no place to stand.
            if(speed>.3f||tickTime-h.from<1.5f)h.look2=tickTime;bool stuck=tickTime-h.look2>.9f;if(stuck&&IV6Shelter(at.X,at.Y)>-999){h.goal=at;far=0;}else if(stuck){HandBack(h);return;}
            if(far<.7f){h.state=2;h.from=tickTime;h.shake=tickTime+14+16*Random01();h.next=tickTime+4;h.stands=false;Function.Call("TASK_ACHIEVE_HEADING",p,h.face,1200);}
            else if(tickTime-h.from>9)HandBack(h);
        }else if(!h.stands&&h.till<=0&&tickTime-h.from>1.3f){h.stands=true;Function.Call("TASK_STAND_STILL",p,Math.Max(1500,(int)((h.shake-tickTime+3)*1000)));}
        else if(h.till<=0&&(tickTime>h.shake||storm*(.45f+blizzard)<.4f)||far>1.6f)HandBack(h);
    }
    // --- trodden to ice
    void Icy(Habit h,Ped p,Vector3 at,float speed,float dt,bool ease,bool calm){
        float ice=0;if(calm&&speed>.3f&&!p.isRagdoll){float under=h.deep=Powder(at.X,at.Y,at.Z-1f,h.deep);if(under>.002f&&under<.06f)ice=Clamp01((Density(at)-240f)/130f);if(ice<.35f&&under>.002f&&under<.035f&&IV6Footway(at.X,at.Y,at.Z-1f)==1)ice=.35f;}
        float now=p.Heading,bend=h.heading<-900||dt<=.02f?0:Math.Abs(((now-h.heading+540)%360)-180)/dt;h.heading=now;if(bend>32&&speed>.6f)h.turn=tickTime+.8f;
        float m=ice<=0||!calm?1:1-.13f*ice-(tickTime<h.turn?.17f*(.5f+.5f*ice):0);
        if(Math.Abs(m-h.slow)>.035f||m==1&&h.slow!=1){h.slow=m;Function.Call("SET_CHAR_MOVE_ANIM_SPEED_MULTIPLIER",p,m);}
        if(ice<=0||!ease||h.till>0||h.state>0||tickTime<slipFree||speed<.9f)return;
        // about once in five minutes for a careful walker, three times as often in a corner or at a run
        float risk=dt*ice*.0033f*(tickTime<h.turn?3f:1f)*(speed>2.6f?3f:1f);if(Random01()>risk)return;
        if(Random01()<.22f)Slip(h,p);else Stumble(h,p);
    }
    void Stumble(Habit h,Ped p){if(!Clips(tripDict))return;slipFree=tickTime+22;slips++;Function.Call("TASK_PLAY_ANIM",p,"trip_up",tripDict,4f,0,1,1,0,3100);h.clip="trip_up";h.from=tickTime;h.till=tickTime+3.1f;h.next=tickTime+12;if(qa)Log("habit: "+h.id+" stumbles");}
    void Slip(Habit h,Ped p){slipFree=tickTime+45;slips++;Function.Call("SWITCH_PED_TO_RAGDOLL",p,900,1900,0,1,1,0);h.next=tickTime+5;if(qa)Log("habit: "+h.id+" slips and falls");}
    // Niko shakes himself too, when he stands about with a lot of snow on him. His own idle movements; any button ends them (Cold.cs).
    bool OwnShake(Ped p){
        if(!habitsRead||!peopleHabits||ownCoat==null||tickTime<ownBrush||ownCoat.a<.62f&&ownCoat.b<.45f)return false;if(!Clips(rainDict))return false;
        int i=Math.Min(2,(int)(3*Random01()));ownBrush=tickTime+240+180*Random01();gesture=shakeClips[i];gestureDict=rainDict;gestureTill=tickTime+shakeLong[i];gestureNext=gestureTill+6;
        Function.Call("TASK_PLAY_ANIM_SECONDARY_UPPER_BODY",p,gesture,rainDict,4f,0,0,0,0,(int)(shakeLong[i]*1000));if(qa)Log("habit: Niko "+gesture);return true;
    }
}
