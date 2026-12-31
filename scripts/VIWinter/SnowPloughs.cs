// New York's snow ploughs are its garbage trucks with a blade in front. After heavy snowfall one of the game's own Trashmasters comes through
// the streets round Niko: blade, spreader, two amber beacons and the rolling snow are our own objects (iv6life.img) fixed to the car, no
// vehicle table is touched. Where the blade goes the lane is cleared to wet asphalt and the snow lies as a bank on the right (winter\Scrape.h,
// record 29). Never during a mission, one at a time, made and taken away out of sight. If Niko takes it, it ploughs for him.
// VIWinter.ini SnowPloughs = 0 switches it off.
using System;
using System.Runtime.InteropServices;
using GTA;
using GTA.Native;
public partial class VIWinter {
    [DllImport("VIMinimap.asi",CallingConvention=CallingConvention.Cdecl)] static extern float IV6Carried(int who);
    readonly int[] ploughNo=new int[4];Vehicle plough;Ped ploughMan;int bladeProp,kitProp,rollProp,bitsProp,bitsModel,rollShape,ploughModel,manModel,bladeModel,kitModel,bladeNear,kitNear,rollModel,ploughTries,ploughPhase;bool ploughAsked,ploughTest,rolls,truckNear;
    float ploughAt=200,ploughSince,ploughLaid,ploughStill,bladeUp=.34f,bladeSet=-9,rollTurn,scrapeSound,saltAt,snowSeen,rideLow,arrive,ploughRun,ploughAsk=-9;bool ploughMission,ploughHis,ploughManned,ploughRuns;Vector3 bladeLast,ploughGoal;
    void Fix(int o,float x,float y,float z,float rx,float ry,float rz){if(o!=0)Function.Call("ATTACH_OBJECT_TO_CAR",o,plough,0,x,y,z,rx,ry,rz);}
    bool AtWork(int model,Vector3 p){return model==ploughModel&&plough!=null&&plough.Exists()&&plough.Position.DistanceTo(p)<2.5f;}
    void PloughModels(bool on){
        if(on==ploughAsked)return;ploughAsked=on;if(ploughModel==0){ploughModel=HashOf("trash");manModel=HashOf("m_y_garbage");bladeModel=HashOf("iv6_plough_far");kitModel=HashOf("iv6_saltkit_far");bladeNear=HashOf("iv6_plough");kitNear=HashOf("iv6_saltkit");bitsModel=HashOf("iv6_snowbits");}if(on)rollModel=HashOf("iv6_snowroll"+(1+rollShape++%3));      // another heap of snow for every plough
        if(!on)foreach(int m in new int[]{ploughModel,manModel,bladeModel,kitModel,bladeNear,kitNear,rollModel,bitsModel})Function.Call("MARK_MODEL_AS_NO_LONGER_NEEDED",m);
    }
    bool PloughReady(){bool all=true;foreach(int m in new int[]{ploughModel,manModel,bladeModel,kitModel,rollModel,bitsModel})all&=HasModel(m);return all;}
    bool PloughMake(Vector3 at,float heading){
        plough=World.CreateVehicle(new Model("TRASH"),at);if(plough==null||!plough.Exists()){plough=null;return false;}
        plough.Heading=heading;Function.Call("SET_CAR_ON_GROUND_PROPERLY",plough);ploughMan=plough.CreatePedOnSeat(VehicleSeat.Driver,new Model("M_Y_GARBAGE"));plough.EngineRunning=true;
        Vector3 q=plough.Position;bladeProp=Prop(bladeModel,q);kitProp=Prop(kitModel,q);rollProp=Prop(rollModel,q);bitsProp=Prop(bitsModel,q);truckNear=false;rideLow=-1.0f;bladeUp=.34f;bladeSet=-9;Fix(kitProp,0,0,0,0,0,0);
        foreach(int o in new int[]{rollProp,bitsProp})if(o!=0)Function.Call("SET_OBJECT_VISIBLE",o,false);rolls=false;bladeLast=Vector3.Zero;ploughStill=0;ploughSince=tickTime;ploughPhase=0;ploughRun=0;snowSeen=-9;
        Log("snow plough at "+at+", "+at.DistanceTo(centre).ToString("0")+" m away, objects "+(bladeProp!=0)+" "+(kitProp!=0)+" "+(rollProp!=0));return true;
    }
    // Far away blade and spreader are simple copies with small pictures; the full ones come in when he is within fifty metres.
    void TruckLevel(Vector3 at){
        bool near=at.DistanceTo(camera)<(truckNear?58:50);if(near==truckNear||!(HasModel(near?bladeNear:bladeModel)&HasModel(near?kitNear:kitModel)))return;
        int b=Prop(near?bladeNear:bladeModel,at),k=Prop(near?kitNear:kitModel,at);if(b==0||k==0){PropOff(ref b);PropOff(ref k);return;}
        PropOff(ref bladeProp);PropOff(ref kitProp);bladeProp=b;kitProp=k;truckNear=near;Fix(kitProp,0,0,0,0,0,0);bladeSet=-9;
        if(!near)foreach(int m in new int[]{bladeNear,kitNear})Function.Call("MARK_MODEL_AS_NO_LONGER_NEEDED",m);
    }
    void PloughEnd(){
        try{PropOff(ref bladeProp);PropOff(ref kitProp);PropOff(ref rollProp);PropOff(ref bitsProp);
            if(ploughMan!=null&&ploughMan.Exists())ploughMan.NoLongerNeeded();if(plough!=null&&plough.Exists())plough.NoLongerNeeded();}catch(Exception e){LifeError("plough",e);}
        plough=null;ploughMan=null;truckNear=false;PloughModels(false);
    }
    // Out of sight and through: car, man and objects go together.
    void PloughAway(){
        try{if(ploughMan!=null&&ploughMan.Exists())ploughMan.Delete();if(plough!=null&&plough.Exists())plough.Delete();}catch(Exception e){LifeError("plough",e);}
        if(qa)Log("snow plough gone after "+ploughRun.ToString("0")+" m of lane");PloughEnd();
    }
    void PloughStart(bool mission){
        if(tickTime<ploughAt)return;bool wanted=ploughTest||!mission&&activeDepth>.07f&&laid-ploughLaid>.035f&&Game.LocalPlayer.WantedLevel==0;
        if(!wanted){ploughAt=tickTime+5;PloughModels(false);return;}
        PloughModels(true);if(!PloughReady()){ploughAt=tickTime+.5f;return;}ploughAt=tickTime+1.5f;
        // Several places at once: in dense traffic most of them are taken.
        GTA.Native.Pointer x=typeof(float),y=typeof(float),z=typeof(float),h=typeof(float);Vector3 n=Vector3.Zero;bool found=false;
        for(int k=0;k<8&&!found;k++){
            double a=Random01()*6.283;float r=ploughTest?34+14*Random01():105+45*Random01();Vector3 far=centre+new Vector3((float)Math.Cos(a)*r,(float)Math.Sin(a)*r,0);ploughTries++;
            if(!Function.Call<bool>("GET_CLOSEST_CAR_NODE_WITH_HEADING",far.X,far.Y,far.Z,x,y,z,h)){ploughNo[0]++;continue;}
            n=new Vector3((float)x,(float)y,(float)z);float d=n.DistanceTo(centre);if(d<(ploughTest?22:85)||d>190||Math.Abs(n.Z-centre.Z)>9){ploughNo[1]++;continue;}
            if(!ploughTest&&Seen(n+new Vector3(0,0,1.5f),5)){ploughNo[2]++;continue;}
            if(ploughTest)Function.Call("CLEAR_AREA_OF_CARS",n.X,n.Y,n.Z,8f);else if(Function.Call<bool>("IS_AREA_OCCUPIED",n.X-3.8f,n.Y-3.8f,n.Z-1,n.X+3.8f,n.Y+3.8f,n.Z+3,false,true,true,false,false)){ploughNo[3]++;continue;}
            found=true;}
        if(!found){if(ploughTries>160){if(qa)Log("snow plough: no place, no road "+ploughNo[0]+", wrong distance "+ploughNo[1]+", in sight "+ploughNo[2]+", taken "+ploughNo[3]);ploughTries=0;Array.Clear(ploughNo,0,4);ploughAt=tickTime+60;}return;}
        if(!PloughMake(n+new Vector3(0,0,1),(float)h))return;ploughAsk=ploughTries=0;Array.Clear(ploughNo,0,4);ploughLaid=laid;ploughGoal=centre;arrive=tickTime+90;
        if(ploughMan!=null&&ploughMan.Exists())ploughMan.Task.DriveTo(plough,centre,8.5f,true);ploughAt=tickTime+(ploughTest?20:600+420*Random01());ploughTest=false;
    }
    void SnowPloughs(float dt){
        LifeRead();if(!ploughs||IV6Life()==0)return;if(plough==null&&tickTime<ploughAt&&!Old(5))return;bool old=Old(5),ask=old||tickTime>=ploughAsk||tickTime<ploughAsk-1;if(ask)ploughAsk=tickTime+.1f;bool mission=!ask?ploughMission:ploughMission=Function.Call<bool>("GET_MISSION_FLAG");
        try{
            if(plough==null){PloughStart(mission);return;}
            if(!plough.Exists()){PloughEnd();return;}
            // Where it is the table of cars knows already (this tick); who sits in it and whether it still runs is asked ten times a second.
            Traffic row=null;if(!old&&traffic.TryGetValue(TyreHandle(plough),out row)&&row.seen!=streetTick)row=null;
            Vector3 at=row!=null?row.p:plough.Position,going=plough.Velocity;float far=at.DistanceTo(centre),speed=going.Length();
            if(ask){Ped me=Game.LocalPlayer.Character;ploughHis=me.isInVehicle()&&me.CurrentVehicle==plough;ploughManned=ploughMan!=null&&ploughMan.Exists()&&ploughMan.isAlive&&ploughMan.isInVehicle(plough);ploughRuns=plough.isAlive;}
            bool his=ploughHis,manned=ploughManned;
            ploughStill=speed<.4f&&!his?ploughStill+dt:0;bool over=mission||!manned||ploughStill>30||tickTime-ploughSince>280||!ploughRuns;
            if(!his&&(far>200||over&&far>40&&!Seen(at,6))){PloughAway();return;}
            if(!his&&over&&ploughPhase<2){ploughPhase=2;if(manned)ploughMan.Task.CruiseWithVehicle(plough,11,true);}
            if(ploughPhase==0&&manned&&(at.DistanceTo(ploughGoal)<24||tickTime>arrive)){ploughPhase=1;ploughMan.Task.CruiseWithVehicle(plough,8.5f,true);}
            // the frame of the car: the blade follows the street under its front axle
            Vector3 f=row!=null?row.y:plough.Direction,r=new Vector3(f.Y,-f.X,0);r.Normalize();float street=IV6Ground(at.X+f.X*3,at.Y+f.Y*3,at.Z+f.Z*3,3);bool known=street>-900;if(known)rideLow+=(Math.Max(-1.6f,Math.Min(-.6f,street-(at.Z+f.Z*3)))-rideLow)*Math.Min(1,dt*3);
            Vector3 blade=at+f*5.38f;if(known)blade.Z=street;if(ask){float before=known?Powder(blade.X+f.X*1.2f,blade.Y+f.Y*1.2f,street,-1):0;if(before>.02f)snowSeen=tickTime;}
            bool forward=Vector3.Dot(going,f)>.35f,down=forward&&tickTime-snowSeen<4;bladeUp+=Math.Max(-dt*.42f,Math.Min(dt*.42f,(down?.012f:.34f)-bladeUp));
            TruckLevel(at);float set=rideLow+bladeUp;if(Math.Abs(set-bladeSet)>.012f){bladeSet=set;Fix(bladeProp,0,0,set,0,0,0);}
            bool works=down&&bladeUp<.07f;float load=works?IV6Carried(7):0;
            if(works&&deform){
                if(bladeLast==Vector3.Zero||bladeLast.DistanceTo(blade)>3){bladeLast=blade;}
                Vector3 way=blade-bladeLast;way.Z=0;float len=way.Length();if(len>.62f){way.Normalize();Vector3 mid=(blade+bladeLast)*.5f;mid.Z=blade.Z;AddFx(29,mid,way,2.78f,len+.14f,1,7,2);bladeLast=blade;ploughRun+=len;}
                if(far<70&&tickTime>scrapeSound){scrapeSound=tickTime+1.12f;Sound(7,blade,1.5f+.10f*speed,.86f+.018f*speed);}
            }else bladeLast=Vector3.Zero;
            // the bow: snow turns over in front of the blade and falls off its right end
            bool show=works&&load>.02f&&far<130;if(show!=rolls&&rollProp!=0){rolls=show;Function.Call("SET_OBJECT_VISIBLE",rollProp,show);if(bitsProp!=0)Function.Call("SET_OBJECT_VISIBLE",bitsProp,show);}
            if(show){rollTurn-=speed*dt/.24f;if(rollTurn<-6.2832f)rollTurn+=6.2832f;Fix(rollProp,.14f,5.645f,set+.16f,rollTurn,0,-.4887f);
                // the crumbs before the edge shiver along the blade
                float j=.030f*(float)(Math.Sin(tickTime*7.3f)+.6*Math.Sin(tickTime*12.7f+1));Fix(bitsProp,.113f+.883f*j,5.592f-.469f*j,set+.004f*(float)Math.Sin(tickTime*19),0,0,-.4887f);
                if(at.DistanceTo(camera)<65){float s=Clamp01(speed/9);
                    // lumps jump off the rolling snow all along the edge and fall back
                    {float e=1.45f-2.9f*Random01();Vector3 q=blade+r*(e*.883f+.17f)+f*(.36f-e*.469f)+new Vector3(0,0,.16f+.16f*Random01());clouds[nextCloud++%clouds.Length]=new Effect{kind=17,p=q,v=f*(speed*(1.02f+.12f*Random01()))+r*(.2f+.7f*Random01())+new Vector3(0,0,.5f+1.1f*s*Random01()),time=tickTime,life=.5f,w=.022f+.045f*Random01()*Random01(),alpha=1f};}for(int i=0;i<2;i++){Vector3 q=blade+r*(1.42f-.5f*Random01())+f*(-.55f+.3f*Random01())+new Vector3(0,0,.28f+.35f*Random01()),v=f*(speed*.62f)+r*(1.2f+2.3f*s)+new Vector3(0,0,.7f+1.3f*s*Random01());
                        PowderAir(q,v,.11f+.12f*s,.8f,.45f,true);if(i==0)clouds[nextCloud++%clouds.Length]=new Effect{kind=17,p=q,v=v,time=tickTime,life=.7f,w=.13f+.08f*Random01(),alpha=.7f};}
                    PowderAir(blade+r*(2.4f*Random01()-1.2f)+f*.3f+new Vector3(0,0,.45f),f*(speed*.85f)+new Vector3(0,0,.5f+.6f*s),.10f,.55f,.3f,true);}}
            // salt off the turning plate at the tail
            if(speed>1&&tickTime>saltAt&&manned&&at.DistanceTo(camera)<45){saltAt=tickTime+.05f;Vector3 q=at-f*5.36f;q.Z=known?street+.42f:at.Z-.55f;double b=Random01()*3.1416;PowderAir(q,f*(speed*.45f)-f*(float)(Math.Sin(b)*2.4)+r*(float)(Math.Cos(b)*3.2)+new Vector3(0,0,.25f),.02f,.45f,.55f,false);}
            // four beacons, two on the cab and two at the back of the roof: a beam that turns, so each side brightens in its time. The light on
            // walls and cars is the game's; the lamp's own glow and the light on the snow come from the renderer (record 29, last = 3).
            if(far<140&&ploughRuns){float dark=.35f+.65f*packet[7];for(int i=0;i<4;i++){float w=(float)Math.Sin(tickTime*8.4f+(i==1||i==2?2.1f:0)),g=Math.Max(0,w);g*=g;if(g<.05f)continue;bool back=i>1;
                Vector3 b=at+r*((i&1)==0?-(back?1.10f:.52f):(back?1.10f:.52f))+f*(back?-3.30f:3.22f)+Vector3.Normalize(Vector3.Cross(r,f))*(back?2.93f:1.91f);AddFx(29,b,f,.42f*(.6f+.4f*g),13,g*dark,0,3);
                Function.Call("DRAW_LIGHT_WITH_RANGE",b.X+f.X*(back?-.5f:.4f),b.Y+f.Y*(back?-.5f:.4f),b.Z+.35f,255,138,20,4.5f*g*dark,13f);}}
        }catch(Exception e){LifeError("plough",e);PloughEnd();ploughAt=tickTime+120;}
    }
}
