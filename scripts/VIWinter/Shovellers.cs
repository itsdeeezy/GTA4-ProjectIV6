// People who shovel snow in front of shops and stoops. A passer-by who is out of sight gets a snow shovel (our own model, iv6life.img) and
// works his way along the pavement: the clip iv6@shovel / stroke pushes the blade forward, lifts, throws to the left. Each stroke takes the
// snow out of the ground field where the blade really goes and lays the same amount on the heap at the kerb (winter\Scrape.h, record 29).
// Never mission people; not during missions, not in a blizzard. VIWinter.ini Shovellers = 0 switches it off and keeps the models unread.
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using GTA;
using GTA.Native;
public partial class VIWinter {
    [DllImport("VIMinimap.asi",CallingConvention=CallingConvention.Cdecl)] static extern float IV6Kerb(float x,float y,float z);
    [DllImport("VIMinimap.asi",CallingConvention=CallingConvention.Cdecl)] static extern int IV6Life();
    const string shovelDict="iv6@shovel",shovelClip="stroke";const float strokeLong=3.3333f,stepOn=.42f;
    // state: 1 goes to his place, 2 turns, 3 works, 4 one step on, 5 rests, 6 through: carries the shovel until nobody looks
    sealed class Digger{public Ped ped;public int id,who,kind,tool,load,state,strokes,steps,stalls,phase,dry,hold;public bool walks;public float from,last,face,feet,blockedAt,turned,carryAt,crumbAt;public float[] lie;public Vector3 spot,along;public bool own,near,full,threw,landed;}
    readonly List<Digger> diggers=new List<Digger>(3);bool lifeRead,shovellers,ploughs,balls;int lifeFaults,strokesDone,oneKind=-1;readonly int[] shovelNear=new int[3],shovelFar=new int[3];readonly int[] scoops=new int[3];float diggerAt=12;
    void LifeError(string where,Exception e){if(lifeFaults++<5)Log(where+": "+e.GetType().Name+" "+e.Message);}
    static int HashOf(string s){return Function.Call<int>("GET_HASH_KEY",s);}
    static bool HasModel(int h){if(Function.Call<bool>("HAS_MODEL_LOADED",h))return true;Function.Call("REQUEST_MODEL",h);return false;}
    static int Prop(int model,Vector3 at){GTA.Native.Pointer o=typeof(int);Function.Call("CREATE_OBJECT_NO_OFFSET",model,at.X,at.Y,at.Z,o,true);int i=(int)o;if(i!=0)Function.Call("SET_OBJECT_COLLISION",i,false);return i;}
    // An object goes out of sight at once and is deleted a few frames later: never in the frame in which a clip ends, a hand lets go or a car is deleted.
    static readonly List<KeyValuePair<int,float>> goingProps=new List<KeyValuePair<int,float>>();static float goingNow;
    static void PropOff(ref int o){if(o==0)return;int i=o;o=0;if(!Function.Call<bool>("DOES_OBJECT_EXIST",i))return;Function.Call("SET_OBJECT_VISIBLE",i,false);goingProps.Add(new KeyValuePair<int,float>(i,goingNow+.12f));}
    static void PropsGone(bool all){for(int i=goingProps.Count-1;i>=0;i--){if(!all&&goingNow<goingProps[i].Value)continue;int o=goingProps[i].Key;goingProps.RemoveAt(i);if(!Function.Call<bool>("DOES_OBJECT_EXIST",o))continue;GTA.Native.Pointer p=typeof(int);p.Value=o;Function.Call("DELETE_OBJECT",p);}}
    bool Seen(Vector3 p,float r){return p.DistanceTo(camera)<90&&Function.Call<bool>("CAM_IS_SPHERE_VISIBLE",ViewCam(),p.X,p.Y,p.Z,r);}
    static int ViewCam(){GTA.Native.Pointer h=typeof(int);Function.Call("GET_ROOT_CAM",h);if((int)h==0)Function.Call("GET_GAME_CAM",h);return (int)h;}
    void LifeRead(){if(lifeRead)return;lifeRead=true;shovellers=PeopleOption("Shovellers");ploughs=PeopleOption("SnowPloughs");balls=PeopleOption("SnowballFights");for(int i=0;i<3;i++){scoops[i]=HashOf("iv6_scoop"+(i+1));shovelNear[i]=HashOf("iv6_shovel"+(i+1));shovelFar[i]=HashOf("iv6_shovel"+(i+1)+"_far");}
        bool models=false;try{models=IV6Life()!=0;}catch(Exception e){LifeError("life models",e);}
        if(!models){shovellers=ploughs=false;}Log("life: shovellers "+shovellers+", ploughs "+ploughs+", snowball fights "+balls+(models?"":" (models not read)"));}
    // Three kinds of shovel: red, blue, old steel. Each is there twice, with large pictures for the eye close by and as a simple one with small pictures;
    // the large ones are only in memory while somebody works within thirty metres.
    const float closeTool=26;
    int Kind(int id){return oneKind>=0?oneKind:(int)((unchecked((uint)id*2654435761u)>>16)%3);}
    void Tool(Digger d){
        bool near=d.ped.Position.DistanceTo(camera)<(d.near?closeTool+5:closeTool);if(d.tool!=0&&near==d.near)return;
        int m=(near?shovelNear:shovelFar)[d.kind];if(!HasModel(m))return;int o=Prop(m,d.ped.Position),old=d.tool;if(o==0)return;
        d.tool=o;bool was=d.near;d.near=near;if(d.lie!=null)InHand(d);PropOff(ref old);if(was)ToolFree(d.kind);
    }
    void ToolFree(int kind){foreach(Digger o in diggers)if(o.near&&o.kind==kind)return;Function.Call("MARK_MODEL_AS_NO_LONGER_NEEDED",shovelNear[kind]);}
    bool AllTools(){bool all=true;for(int i=0;i<3;i++)all&=HasModel(shovelNear[i])&HasModel(shovelFar[i]);return all;}
    void InHand(Digger d){Function.Call("ATTACH_OBJECT_TO_PED",d.tool,d.ped,1232,d.lie[0],d.lie[1],d.lie[2],d.lie[3],d.lie[4],d.lie[5],0);}
    bool Scoops(){return HasModel(scoops[0])&HasModel(scoops[1])&HasModel(scoops[2]);}
    // Who may shovel: these own a parka, a padded jacket or a thick coat, looked at one by one (agents/people/coatsheet.py), and wear it now.
    static readonly HashSet<uint> parkas=new HashSet<uint>{0x89bc811fu/*m_m_midtown_01*/,0x0c717bceu/*m_m_peasteuro_01*/,0xc3306a8cu/*m_m_pharbron_01*/,0x301d7295u/*m_m_pindus_01*/,0x9ef053d9u/*m_m_pitalian_02*/,0x450e5dbfu/*m_m_platin_01*/,0x2bc50fd3u/*m_m_porient_01*/,0x907af88du/*m_m_securityman*/,0x0085dceeu/*m_m_taxidriver*/,0xfd3979fdu/*m_m_trucker_01*/,0x793f36b1u/*m_o_peasteuro_02*/,
        0x031ee9e3u/*m_y_bronx_01*/,0x2dcd7f4cu/*m_y_chinvend_01*/,0xd56ddb14u/*m_y_construct_03*/,0xd7a357edu/*m_y_genstreet_11*/,0x3af39d6cu/*m_y_genstreet_20*/,0xcb77889eu/*m_y_gjam_lo_02*/,0xab537ad4u/*m_y_hardman_01*/,0x7d701bd4u/*m_y_harlem_04*/,0xc1181556u/*m_y_leastside_01*/,0xeaba11b9u/*m_y_mechanic_02*/,0x01961e02u/*m_y_pharlem_01*/,0x1ddebbcfu/*m_y_pindus_01*/,0xf958f2c4u/*m_y_pindus_03*/,
        0x5bf734c6u/*m_y_pjersey_01*/,0xc30777a4u/*m_y_platin_02*/,0x0d55caacu/*m_y_pvillbo_01*/,0x03b99de1u/*m_y_street_01*/,0x8d1cbd36u/*m_y_streetpunk_04*/,0x51e946d0u/*m_y_streetpunk_05*/,0x303963d0u/*m_y_tourist_02*/};
    static bool Wrapped(Ped p){uint m=unchecked((uint)p.Model.Hash);Layers l;return parkas.Contains(m)&&winterFits.TryGetValue(m,out l)&&Function.Call<int>("GET_CHAR_DRAWABLE_VARIATION",p,1)==l.coat;}
    // The snow of a piece of pavement, every 15 cm: how deep on average, and how many places are bare (a grate, a cellar door, a trodden hole).
    float Bed(Vector3 from,Vector3 way,float length,float half,out int bare){
        Vector3 side=new Vector3(way.Y,-way.X,0);float sum=0;int n=0;bare=0;
        for(float a=0;a<=length;a+=.15f)for(float b=-half;b<=half+.01f;b+=.15f){Vector3 q=from+way*a+side*b;float h=IV6Powder(q.X,q.Y,from.Z,activeDepth);sum+=h;n++;if(h<.04f)bare++;}
        return n>0?sum/n:0;
    }
    const float worthIt=.10f;
    // A place on the pavement with the kerb one and a half to two and a half metres to his left, and ten centimetres of snow or more all the way.
    bool Stretch(Vector3 near,out Vector3 spot,out Vector3 along){
        spot=along=Vector3.Zero;float z=IV6Ground(near.X,near.Y,near.Z,1.6f);if(z<-900||IV6Footway(near.X,near.Y,z)!=1)return false;
        float k=IV6Kerb(near.X,near.Y,z);if(k<-6||k>-.4f)return false;
        Vector3 g=new Vector3(IV6Kerb(near.X+.5f,near.Y,z)-IV6Kerb(near.X-.5f,near.Y,z),IV6Kerb(near.X,near.Y+.5f,z)-IV6Kerb(near.X,near.Y-.5f,z),0);if(g.Length()<.6f||g.Length()>1.5f)return false;g.Normalize();
        spot=near+g*(-1.95f-k);spot.Z=z;along=new Vector3(g.Y,-g.X,0);
        for(int i=0;i<=6;i++){Vector3 q=spot+along*(i*.75f);float y=IV6Ground(q.X,q.Y,z+.4f,1f);if(Math.Abs(y-z)>.45f||IV6Footway(q.X,q.Y,y)!=1||IV6Powder(q.X,q.Y,y,activeDepth)<.07f)return false;float d=IV6Kerb(q.X,q.Y,y);if(d>-1.2f||d<-2.9f)return false;}
        int bare;return Bed(spot-along*.45f,along,4.8f,.45f,out bare)>=worthIt&&bare<=2;
    }
    Digger Employ(Ped p,Vector3 spot,Vector3 along,bool own){
        int kind=Kind(WalkerId(p));bool near=p.Position.DistanceTo(camera)<closeTool;if(!(HasModel((near?shovelNear:shovelFar)[kind])&Scoops())||!Clips(shovelDict))return null;
        Digger d=new Digger{ped=p,id=WalkerId(p),kind=kind,near=near,spot=spot,along=along,own=own,from=tickTime,feet=spot.Z,face=(float)(Math.Atan2(along.Y,along.X)*180/Math.PI)-90};
        d.face=(d.face+360)%360;for(int w=0;w<6;w++){bool used=false;foreach(Digger o in diggers)used|=o.who==w;if(!used){d.who=w;break;}}
        Vector3 at=p.Position;d.tool=Prop((near?shovelNear:shovelFar)[kind],at);if(d.tool==0)return null;
        Lie(d,3,true);d.state=1;Function.Call("TASK_GO_STRAIGHT_TO_COORD",p,spot.X,spot.Y,spot.Z+1,2,12000);
        diggers.Add(d);if(qa)Log("shoveller "+d.id+" at "+spot+" facing "+d.face.ToString("0")+", snow "+IV6Powder(spot.X,spot.Y,spot.Z,activeDepth).ToString("0.000"));return d;
    }
    // How the shovel lies in his right hand: 1 the grip of the stroke, 2 over the shoulder, 3 in the hanging hand. It turns there within half a second.
    void Lie(Digger d,int how,bool now){
        float[] to=how==1?shovelGrip:how==2?shovelOver:shovelTrail;bool fresh=d.lie==null;if(fresh)d.lie=(float[])to.Clone();if(!fresh&&d.hold==how&&d.turned>=1)return;
        if(d.hold!=how){d.hold=how;d.turned=0;}float left=1-d.turned;d.turned=now||fresh?1:Math.Min(1,d.turned+lifeStep/.45f);float k=left<=0?1:(d.turned-(1-left))/left;
        for(int i=0;i<6;i++){float w=to[i]-d.lie[i];if(i>2)w-=6.28318f*(float)Math.Round(w/6.28318f);d.lie[i]+=w*k;}
        InHand(d);
    }
    float lifeStep;
    // On the way he has it over his shoulder: an own clip for the right arm, the legs keep walking.
    void Shoulder(Digger d){
        // The pose was made on the walk most men of the city have; a man with a stoop would carry the blade straight up over his head.
        if(!d.walks&&Clips("move_m@generic")){d.walks=true;Function.Call("SET_ANIM_GROUP_FOR_CHAR",d.ped,"move_m@generic");}
        bool up=Function.Call<bool>("IS_CHAR_PLAYING_ANIM",d.ped,shovelDict,"carry");if(!up&&tickTime>d.carryAt){d.carryAt=tickTime+1.5f;Function.Call("TASK_PLAY_ANIM_SECONDARY_UPPER_BODY",d.ped,"carry",shovelDict,4f,1,0,0,0,-1);}
        Lie(d,up?2:3,false);
    }
    // One of three shapes, another one each time.
    void Scoop(Digger d,bool on){
        PropOff(ref d.load);if(!on)return;d.load=Prop(scoops[(strokesDone+d.who)%3],d.ped.Position);if(d.load!=0)Function.Call("ATTACH_OBJECT_TO_PED",d.load,d.ped,1232,shovelGrip[0],shovelGrip[1],shovelGrip[2],shovelGrip[3],shovelGrip[4],shovelGrip[5],0);
    }
    void Dismiss(Digger d,bool dropped){
        try{
            if(d.walks&&d.ped.Exists()){string own=OwnWalk(d.ped);if(own!=null)Function.Call("SET_ANIM_GROUP_FOR_CHAR",d.ped,own);}
            if(dropped&&d.tool!=0&&d.ped.Exists()){        // he lets go of it: it lies in the snow until nobody is near
                Vector3 q=d.ped.Position+d.along*.5f;float z=IV6Ground(q.X,q.Y,q.Z,2);if(z>-900){int lies=Prop((d.near?shovelNear:shovelFar)[d.kind],new Vector3(q.X,q.Y,z+.5f*IV6Powder(q.X,q.Y,z,activeDepth)+.05f));if(lies!=0){Function.Call("SET_OBJECT_ROTATION",lies,0f,90f,d.face);leftTools.Add(new KeyValuePair<int,Vector3>(lies,q));}}}      // another object on the ground; the one in his hand has no body the game could let fall
            PropOff(ref d.tool);PropOff(ref d.load);if(d.near){d.near=false;ToolFree(d.kind);}
            if(d.ped.Exists()&&!dropped&&d.ped.isAlive){Function.Call("CLEAR_CHAR_SECONDARY_TASK",d.ped);Function.Call("TASK_WANDER_STANDARD",d.ped);if(d.own)d.ped.NoLongerNeeded();}
        }catch(Exception e){LifeError("shoveller",e);}
    }
    readonly List<KeyValuePair<int,Vector3>> leftTools=new List<KeyValuePair<int,Vector3>>();
    bool Fit(Ped p,bool own){return p.isAlive&&!p.isInCombat&&!p.isRagdoll&&!p.isInVehicle()&&!Function.Call<bool>("IS_PED_FLEEING",p)&&(own||!p.isRequiredForMission);}
    void Shovellers(float dt){
        goingNow=tickTime;PropsGone(false);LifeRead();if(!shovellers||IV6Life()==0)return;lifeStep=dt;bool mission=Function.Call<bool>("GET_MISSION_FLAG");
        for(int i=leftTools.Count-1;i>=0;i--){Vector3 q=leftTools[i].Value;if(q.DistanceTo(centre)>45&&!Seen(q,1)||q.DistanceTo(centre)>90){int o=leftTools[i].Key;PropOff(ref o);leftTools.RemoveAt(i);}}
        for(int i=diggers.Count-1;i>=0;i--){Digger d=diggers[i];bool gone=!d.ped.Exists();
            if(gone||mission||!Fit(d.ped,d.own)){Dismiss(d,!gone&&!mission);diggers.RemoveAt(i);continue;}
            float far=d.ped.Position.DistanceTo(centre);if(far>95||d.state==6&&(far>60||far>18&&!Seen(d.ped.Position,1.2f))){Dismiss(d,false);diggers.RemoveAt(i);continue;}
            try{Tool(d);Dig(d,dt);}catch(Exception e){LifeError("shoveller",e);Dismiss(d,false);diggers.RemoveAt(i);}}
        if(mission||tickTime<diggerAt||diggers.Count>=2||activeDepth<.09f||blizzard>.5f)return;diggerAt=tickTime+4;
        if(lastHour<6.5f||lastHour>21.5f)return;
        Ped[] all=World.GetPeds(centre,75);if(all==null)return;int from=(int)(Random01()*Math.Max(1,all.Length)),looks=0;
        for(int k=0;k<all.Length&&looks<5;k++){Ped p=all[(from+k)%all.Length];if(p==null||!p.Exists())continue;float r=p.Position.DistanceTo(centre);if(r<16||p==Game.LocalPlayer.Character||!OrdinaryWalker(p)||!Fit(p,false)||!Wrapped(p))continue;
            if(r<62&&Seen(p.Position,1.3f))continue;looks++;Vector3 s,a;if(!AtEase(p)||!OnStreet(p)||!Stretch(p.Position-new Vector3(0,0,1),out s,out a))continue;
            bool close=false;foreach(Digger o in diggers)close|=o.spot.DistanceTo(s)<14;if(close)continue;
            if(Employ(p,s,a,false)!=null)diggerAt=tickTime+45+60*Random01();else diggerAt=tickTime+.4f;return;}
    }
    // Where the blade is at t = 0..1 of the stroke: rear edge and tip.
    static void Blade(Digger d,Vector3 body,Vector3 f,float t,out Vector3 heel,out Vector3 tip){
        float q=t*20;int i=Math.Min(19,Math.Max(0,(int)q));q-=i;int a=i*6,b=Math.Min(shovelPath.Length/6-1,i+1)*6;float[] v=new float[6];for(int k=0;k<6;k++)v[k]=shovelPath[a+k]+(shovelPath[b+k]-shovelPath[a+k])*q;
        Vector3 r=new Vector3(f.Y,-f.X,0);heel=body+r*v[0]+f*v[1];heel.Z+=v[2];tip=body+r*v[3]+f*v[4];tip.Z+=v[5];
    }
    // Both hands are busy: no blowing on fingers, no snowballs.
    bool Digs(int id){foreach(Digger d in diggers)if(d.id==id)return true;return false;}
    void Dig(Digger d,float dt){
        Ped p=d.ped;Vector3 at=p.Position;float held=tickTime-d.from;
        switch(d.state){
        case 1:{float far=Flat(at-d.spot).Length();Shoulder(d);if(far<.45f){d.state=2;d.from=tickTime;Function.Call("CLEAR_CHAR_SECONDARY_TASK",p);Function.Call("TASK_ACHIEVE_HEADING",p,Facing(d),1300);}else if(held>14||p.Velocity.Length()<.2f&&held>5)Through(d);return;}
        case 2:{Lie(d,3,false);float off=Math.Abs((p.Heading-Facing(d)+540)%360-180);if(off<4||held>(d.strokes>0?.8f:1.7f)){if(off>35)Through(d);else Begin(d);}return;}
        case 4:Lie(d,3,false);if(Flat(at-d.spot).Length()<.14f||held>1.5f){d.state=2;d.from=tickTime;Function.Call("TASK_ACHIEVE_HEADING",p,Facing(d),500);}return;
        case 5:Lie(d,3,false);if(held>d.last){d.state=2;d.from=tickTime;}return;
        case 6:Shoulder(d);return;}
        Lie(d,1,false);
        GTA.Native.Pointer u=typeof(float);float t=0;if(Function.Call<bool>("IS_CHAR_PLAYING_ANIM",p,shovelDict,shovelClip)){Function.Call("GET_CHAR_ANIM_CURRENT_TIME",p,shovelDict,shovelClip,u);t=(float)u;d.blockedAt=tickTime;}
        else if(held<.4f)return;
        else if(d.phase<6){if(tickTime-d.blockedAt<.3f)return;if(++d.stalls>3){Through(d);return;}Begin(d);return;}      // bumped into: he starts the stroke again
        else t=1;
        float a=p.Heading*(float)Math.PI/180;Vector3 f=new Vector3(-(float)Math.Sin(a),(float)Math.Cos(a),0),heel,tip;Blade(d,at,f,t,out heel,out tip);float feet=IV6Ground(at.X,at.Y,at.Z,2);if(feet<-900)feet=at.Z-1;bool close=at.DistanceTo(camera)<45;
        // the push: three bites along the way of the blade
        if(d.phase<4&&t>=.05f+.085f*d.phase&&t<.45f){
            Vector3 m=(heel+tip)*.5f;m.Z=feet;float snow=IV6Powder(m.X,m.Y,feet,activeDepth);if(d.phase==0){d.full=snow>.02f;Sound(6,m,.55f+.35f*Clamp01(1-snow*7),1f);}
            AddFx(29,m,f,.47f,.36f,.92f,d.who,0);d.phase++;if(close&&snow>.015f){PowderAir(tip+new Vector3(0,0,.05f),f*.9f+new Vector3(0,0,.35f),.05f,.45f,.35f,true);clouds[nextCloud++%clouds.Length]=new Effect{kind=17,p=new Vector3(tip.X,tip.Y,feet+.06f),v=f*.8f+new Vector3(0,0,.5f),time=tickTime,life=.42f,w=.05f,alpha=.4f};}
        }
        bool carries=d.full&&t>.27f&&t<.60f;if(carries!=d.landed){d.landed=carries;Scoop(d,carries);}
        // crumbs roll off the edges of the blade while it is up, with a breath of powder
        if(carries&&close&&t>.33f&&tickTime>d.crumbAt){d.crumbAt=tickTime+.045f+.07f*Random01();Vector3 e=heel+(tip-heel)*Random01()+new Vector3(f.Y,-f.X,0)*(Random01()<.5f?-.21f:.21f)+new Vector3(0,0,.05f);
            clouds[nextCloud++%clouds.Length]=new Effect{kind=17,p=e,v=new Vector3(Random01()-.5f,Random01()-.5f,.1f)*.5f,time=tickTime,life=.5f,w=.012f+.022f*Random01(),alpha=1f};if(Random01()<.4f)PowderAir(e,new Vector3(0,0,-.15f),.03f,.5f,.28f,true);}
        if(!d.threw&&t>=.60f){d.threw=true;d.phase=6;
            if(d.full){Vector3 left=new Vector3(-f.Y,f.X,0),q=at+left*1.52f+f*.30f;q.Z=IV6Ground(q.X,q.Y,feet+.3f,1.2f);if(q.Z<-900)q.Z=feet;AddFx(29,q,left,.40f,.33f,1,d.who,1);Sound(2,q,.42f,.86f);
                if(close)for(int i=0;i<6;i++){Vector3 v=left*(1.3f+1.1f*Random01())+f*(.5f*Random01()-.25f)+new Vector3(0,0,.3f+.5f*Random01());PowderAir(tip,v,.06f+.05f*Random01(),.75f,.42f,true);if(i<4)clouds[nextCloud++%clouds.Length]=new Effect{kind=17,p=tip,v=v,time=tickTime,life=.6f,w=.07f+.04f*Random01(),alpha=.6f};}
            }
            strokesDone++;d.strokes++;
        }
        if(t>=.985f&&d.threw){
            d.stalls=0;if(d.full)d.dry=0;else d.dry++;            // dry: this stroke found nothing. (Looking at the snow before him now does not tell: he has just taken it away.)
            if(d.strokes%2!=0){d.state=2;d.from=tickTime;Function.Call("TASK_ACHIEVE_HEADING",p,Facing(d),450);return;}
            if(d.strokes>0&&d.strokes%9==0&&Random01()<.6f){d.state=5;d.from=tickTime;d.last=4+6*Random01();Function.Call("TASK_STAND_STILL",p,(int)(d.last*1000));return;}
            Vector3 n=d.spot+d.along*stepOn;float k=IV6Kerb(n.X,n.Y,d.feet),z=IV6Ground(n.X,n.Y,d.feet+.4f,1);Vector3 ahead=n+d.along*1.6f,bite=n+d.along*1.20f;bite.Z=z;int bare;float deep=Bed(bite,d.along,.60f,.30f,out bare);      // beyond what he has cleared, which reaches 1.1 m from the next place
            if(d.dry>1||deep<.075f||bare>2||++d.steps>26||Math.Abs(z-d.feet)>.3f||!d.own&&(k>-1f||k<-3.4f||IV6Footway(ahead.X,ahead.Y,z)!=1)){if(qa)Log("shoveller "+d.id+" stops: dry "+d.dry+", snow "+deep.ToString("0.000")+", bare "+bare+", height "+(z-d.feet).ToString("0.00")+", kerb "+k.ToString("0.0"));Through(d);return;}
            d.spot=n;d.spot.Z=d.feet=z;d.state=4;d.from=tickTime;Function.Call("TASK_GO_STRAIGHT_TO_COORD",p,n.X,n.Y,z+1,2,1600);
        }
    }
    // One stroke to the left, one to the right of his way: a path as wide as two blades.
    static float Facing(Digger d){return (d.face+(d.strokes%2==0?11.7f:-11.7f)+360)%360;}
    void Begin(Digger d){d.state=3;d.from=d.blockedAt=tickTime;d.phase=0;d.threw=false;Function.Call("TASK_PLAY_ANIM",d.ped,shovelClip,shovelDict,6f,0,0,0,0,(int)(strokeLong*1000));}
    void Through(Digger d){d.state=6;d.from=tickTime;Scoop(d,false);Function.Call("TASK_WANDER_STANDARD",d.ped);d.carryAt=tickTime+.25f;if(qa)Log("shoveller "+d.id+" is through: "+d.strokes+" strokes, "+d.steps+" steps on");}
    // Test runs only, through winter_people.txt: life show | life dig | life through (he goes, shovel over the shoulder) | life truck fwd right turn | life plough | life go | life look me|dig|place|truck | life end
    readonly List<KeyValuePair<float,string[]>> lifeOrders=new List<KeyValuePair<float,string[]>>();readonly List<int> shown=new List<int>();string lookOn="me";int testMen,testTries;Vector3 digAt,digWay;
    void LookAt(Ped me,out Vector3 p,out float h){
        p=me.Position;h=me.Heading;if(lookOn=="place"&&digAt!=Vector3.Zero){p=digAt+digWay*1.2f+new Vector3(0,0,1);h=(float)(Math.Atan2(digWay.Y,digWay.X)*180/Math.PI)-90;}      // the place itself, also when he has moved on
        else if(lookOn=="dig"&&diggers.Count>0&&diggers[0].ped.Exists()){p=diggers[0].ped.Position;h=diggers[0].face;}else if(lookOn=="fight"&&foeA!=null&&foeB!=null&&foeA.Exists()&&foeB.Exists()){p=(foeA.Position+foeB.Position)*.5f;Vector3 q=me.Position-p;if(q.Length()<1.5f){q=foeA.Position-foeB.Position;q=new Vector3(q.Y,-q.X,0);}h=(float)(Math.Atan2(q.Y,q.X)*180/Math.PI)-90;}else if(lookOn=="car"&&aimedCar!=null&&aimedCar.Exists()){p=aimedCar.Position;Vector3 q=me.Position-p;h=(float)(Math.Atan2(q.Y,q.X)*180/Math.PI)-90;}else if(lookOn=="truck"&&plough!=null&&plough.Exists()){p=plough.Position;h=plough.Heading;}
    }
    void LifeOrders(Ped me){
        for(int i=0;i<lifeOrders.Count;i++){bool done=true;string[] v=lifeOrders[i].Value;try{done=LifeOrder(me,v);}catch(Exception e){Log("life test: "+e.Message);}
            if(!done&&tickTime>lifeOrders[i].Key){Log("life test: "+string.Join(" ",v)+" gave up, models "+Function.Call<bool>("HAS_MODEL_LOADED",shovelNear[0])+" "+Function.Call<bool>("HAS_MODEL_LOADED",scoops[0])+" clip "+Function.Call<bool>("HAVE_ANIMS_LOADED",shovelDict));done=true;}
            if(done)lifeOrders.RemoveAt(i--);else break;}
    }
    bool LifeOrder(Ped me,string[] v){
        LifeRead();if(IV6Life()==0&&v[1]!="ball"&&v[1]!="look"&&v[1]!="end"){Log("life test: the models are not defined, "+string.Join(" ",v)+" left out");return true;}Vector3 at=me.Position,f=me.Direction;f.Z=0;f.Normalize();Vector3 r=new Vector3(f.Y,-f.X,0);float feet=IV6Ground(at.X,at.Y,at.Z,2);if(feet<-900)feet=at.Z-1;
        Func<int,float> N=delegate(int i){return float.Parse(v[i],System.Globalization.CultureInfo.InvariantCulture);};
        if(v[1]=="look"){lookOn=v[2];return true;}
        if(v[1]=="end"){foreach(int k in shown){int o=k;PropOff(ref o);}shown.Clear();LifeEnd();return true;}
        if(v[1]=="show"){
            PloughModels(true);bool ready=PloughReady();if(!(AllTools()&Scoops()&ready&HasModel(bladeNear)&HasModel(kitNear)))return false;
            int[] m={shovelNear[0],shovelNear[1],shovelNear[2],scoops[0],scoops[1],scoops[2],bladeNear,rollModel,bitsModel,kitNear};float[] y={1.6f,1.6f,1.6f,1.5f,1.5f,1.5f,-2.0f,3.0f,2.2f,9f},x={-1.7f,-.9f,-.1f,-1.9f,-1.3f,-.7f,0,1.4f,1.4f,-3f},z={1.1f,1.1f,1.1f,.9f,.9f,.9f,.05f,.4f,.1f,1.1f};
            for(int i=0;i<m.Length;i++){Vector3 q=at+f*y[i]+r*x[i];q.Z=feet+z[i];int o=Prop(m[i],q);if(o!=0){Function.Call("SET_OBJECT_ROTATION",o,0f,0f,me.Heading);shown.Add(o);}Log("life test: object "+i+(o!=0?" made at ":" NOT made at ")+q);}
            return true;}
        if(v[1]=="dig"){
            string name=new string[]{"M_M_MIDTOWN_01","M_M_PEASTEURO_01","M_Y_GENSTREET_20"}[testMen%3];int man=HashOf(name);if(!(HasModel(man)&AllTools()&Scoops()&Clips(shovelDict)))return false;Vector3 s=Vector3.Zero,a=f;bool found=false;
            for(int i=0;i<60&&!found;i++){double b=Random01()*6.283;float q=2.5f+14*Random01();found=Stretch(new Vector3(at.X+(float)Math.Cos(b)*q,at.Y+(float)Math.Sin(b)*q,feet),out s,out a);}
            if(!found){if(testTries++<150)return false;s=at+f*2.5f;s.Z=feet;a=r;}int bare;Log("life test: place "+(found?"at the kerb ":"free ")+s+", snow "+Bed(s-a*.45f,a,4.8f,.45f,out bare).ToString("0.000")+", bare "+bare+", "+name+", tries "+testTries);testTries=0;
            Ped p=World.CreatePed(new Model(name),s+new Vector3(0,0,1),RelationshipGroup.Civillian_Male);if(p==null||!p.Exists())return false;testMen++;Layers l;if(winterFits.TryGetValue(unchecked((uint)man),out l)){Function.Call("SET_CHAR_COMPONENT_VARIATION",p,1,l.coat,0);if(l.hat>=0)Function.Call("SET_CHAR_PROP_INDEX",p,0,l.hat);}digAt=s;digWay=a;oneKind=(testMen-1)%3;p.Heading=(float)(Math.Atan2(a.Y,a.X)*180/Math.PI)-90;Employ(p,s,a,true);oneKind=-1;return true;}
        if(v[1]=="truck"){
            PloughModels(true);if(!PloughReady())return false;Vector3 q=at+f*N(2)+r*N(3);q.Z=feet+1;PloughMake(q,(me.Heading+N(4)+360)%360);ploughGoal=q;arrive=tickTime+9999;return true;}
        if(v[1]=="go"){if(ploughMan!=null&&ploughMan.Exists()){ploughPhase=1;ploughMan.Task.CruiseWithVehicle(plough,8.5f,true);}return true;}
        if(v[1]=="through"){foreach(Digger d in diggers)if(d.state!=6)Through(d);return true;}
        if(v[1]=="ball")return BallTest(me,v);
        if(v[1]=="plough"){ploughTest=true;ploughAt=0;ploughTries=0;return true;}
        return true;
    }
    void LifeEnd(){foreach(Digger d in diggers)Dismiss(d,false);diggers.Clear();foreach(KeyValuePair<int,Vector3> k in leftTools){int o=k.Key;PropOff(ref o);}leftTools.Clear();PloughEnd();}
}
