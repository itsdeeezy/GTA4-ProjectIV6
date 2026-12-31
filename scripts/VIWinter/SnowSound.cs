// What is to be heard of the snow: footprints and landings, the driven car's tyres, walls between Niko and people nearby, wind. The mixer
// (winter\SnowSound.h) plays real recordings; here only where and how strong. WinterSounds = 0 off / 1 on, WinterSoundVolume = 0 .. 100.
// Calm snowfall makes no sound. Deep snow also slows Niko's walk a little (DeepSnowWalk).
using System;
using System.Runtime.InteropServices;
using GTA;
using GTA.Native;
public partial class VIWinter {
    [DllImport("VIMinimap.asi",CallingConvention=CallingConvention.Cdecl)] static extern void IV6Hear([In] float[] data,int n);
    const int HeardHead=19;readonly float[] houses=new float[8];int houseTurn;float houseAt,streetWalls,rpmSaid;readonly float[] heard=new float[HeardHead+6*16];int wallTurn;float wallAt;int heardCount;float snowVolume=-1,tyreAt=-9,tyreDepth,tyreSpeed,tyreSpin,airAt,fallSpeed,wade=1;bool inAir,deepWalk;
    void Sound(int kind,Vector3 p,float gain,float pitch){
        if(snowVolume<=0||heardCount>=16||gain<=.02f)return;int j=HeardHead+6*heardCount++;
        heard[j]=p.X;heard[j+1]=p.Y;heard[j+2]=p.Z;heard[j+3]=kind;heard[j+4]=gain;heard[j+5]=pitch*(.95f+.10f*Random01());
    }
    // The step itself is heard when the game plays its own. This is for a game whose step could not be hooked.
    void StepSound(Ped ped,Vector3 foot,float speed){Sound(0,foot,Math.Max(.1f,speed),1);}
    float SoundVolume(){return Setting("WinterSounds","0")=="0"?0:Slider("WinterSoundVolume",50,0,100)*.02f;}
    // One walker in turn, ten times a second: is there a wall between them and Niko?
    void Walls(Ped p){
        if(tickTime<wallAt&&tickTime>wallAt-1||numNear<=0)return;wallAt=tickTime+.1f;
        try{Walker w=nearWalkers[wallTurn++%Math.Min(numNear,12)];if(w==null||w.ped==null||!w.ped.Exists()||w.range>26*26)return;
            Sound(20,w.ped.Position,Function.Call<bool>("HAS_CHAR_SPOTTED_CHAR",p,w.ped)||Function.Call<bool>("IS_CHAR_ON_SCREEN",w.ped)&&w.range<6*6?.021f:1,1);}catch{}
    }
    // Are there tall houses around? One look down a quarter of a second, eight directions, near and far in turn.
    void Houses(Vector3 p,float dt){
        float n=0;for(int i=0;i<8;i++)n+=houses[i];streetWalls+=(Clamp01((n-1.4f)/3f)-streetWalls)*Math.Min(1,dt*1.2f);
        if(tickTime<houseAt&&tickTime>houseAt-1)return;houseAt=tickTime+.25f;int k=houseTurn++,d=k&7;bool far=(k&8)!=0;double a=d*Math.PI/4;float r=far?22:12;
        try{float z=World.GetGroundZ(new Vector3(p.X+r*(float)Math.Sin(a),p.Y+r*(float)Math.Cos(a),p.Z+300),GroundType.NextBelowCurrent);bool wall=z>p.Z+9;
            if(!far)houses[d]=wall?1:houses[d]==1?0:houses[d];else if(houses[d]<1)houses[d]=wall?.75f:0;}catch{}
    }
    void SnowEars(Ped p,float dt,bool inside){
        if(snowVolume<0){snowVolume=SoundVolume();deepWalk=Setting("DeepSnowWalk","1")!="0";}
        if(!inside&&!apart&&tickTime>airAt&&!Riding(p)){
            airAt=tickTime+.05f;bool up=Function.Call<bool>("IS_CHAR_IN_AIR",p);
            if(up)fallSpeed=Math.Max(fallSpeed,-p.Velocity.Z);
            else if(inAir){
                Vector3 q=p.Position;q.Z-=1f;float snow=IV6Powder(q.X,q.Y,q.Z,activeDepth);
                if(snow>.012f&&fallSpeed>1.6f){
                    float hard=Clamp01((fallSpeed-1.2f)/6f),loose=Clamp01(snow*9f);
                    Sound(8,q,1,1);
                    if(stepKick)for(int i=0;i<4;i++){double a=i*1.571+.6;Vector3 o=new Vector3((float)Math.Cos(a),(float)Math.Sin(a),0);
                        clouds[nextCloud++%clouds.Length]=new Effect{kind=17,p=q+o*.16f+new Vector3(0,0,.05f),v=o*(.8f+1.3f*hard)+new Vector3(0,0,.8f+.9f*hard),time=tickTime,life=.55f,w=.07f+.09f*loose,alpha=.25f+.4f*loose};}
                }
                fallSpeed=0;
            }
            inAir=up;
        }
        if(deepWalk){
            float m=1;
            if(!Old(3)){m=inside||apart?1:wadeGoal;if(!inside&&!apart&&(tickTime>=wadeAsk||tickTime<wadeAsk-1)){wadeAsk=tickTime+.05f;m=wadeGoal=Wading(p);}}
            else{
            if(!inside&&!apart&&!p.isInVehicle()&&!p.isRagdoll&&!Function.Call<bool>("GET_MISSION_FLAG"))m=1-.26f*Clamp01((Math.Max(Ahead(p),IV6Powder(p.Position.X,p.Position.Y,p.Position.Z-1f,activeDepth))-.15f)/.22f);
            // Running on trodden snow costs a little pace.
            if(icySteps&&m==1&&!inside&&!apart&&!p.isInVehicle()&&p.Velocity.Length()>3.4f&&!Function.Call<bool>("GET_MISSION_FLAG"))m=1-.07f*Clamp01((Density(p.Position)-260f)/120f);
            }
            if(Math.Abs(m-wade)>.02f||m==1&&wade!=1){wade+=Math.Max(-dt*.8f,Math.Min(dt*.8f,m-wade));if(Math.Abs(wade-1)<.01f)wade=1;Function.Call("SET_CHAR_MOVE_ANIM_SPEED_MULTIPLIER",p,wade);}
        }
        if(snowVolume<=0){if(heard[6]>0){heard[6]=0;IV6Hear(heard,0);}return;}
        heard[0]=camera.X;heard[1]=camera.Y;heard[2]=camera.Z;heard[3]=aim.X;heard[4]=aim.Y;heard[5]=aim.Z;heard[6]=snowVolume;
        bool driving=!inside&&tickTime-tyreAt<.25f;
        if(driving&&tyreSpeed<3f&&ownCar!=null)try{                       // a high engine in a car that hardly moves: the wheels spin on the spot
            float rpm=(float)ownCar.CurrentRPM;if(rpm>500f)rpm/=7000f;if(qa&&tickTime>rpmSaid){rpmSaid=tickTime+.5f;Log("engine "+rpm.ToString("0.00")+" at "+tyreSpeed.ToString("0.0")+" m/s, wheels "+tyreSpin.ToString("0.0"));}
            tyreSpin=Math.Max(tyreSpin,Math.Min(11f,(rpm-.55f)*28f)*(1-tyreSpeed/3f));}catch{}
        heard[7]=inside?1:0;heard[8]=air.Length();heard[9]=gust;heard[10]=storm>0?blizzard:0;
        heard[11]=driving?tyreDepth:0;heard[12]=driving?tyreSpeed:0;heard[13]=driving?tyreSpin:0;heard[14]=centre.X;heard[15]=centre.Y;heard[16]=centre.Z;heard[17]=Riding(p)?1:0;
        if(inside)heardCount=0;else{Walls(p);Houses(centre,dt);}heard[18]=streetWalls;
        IV6Hear(heard,heardCount);heardCount=0;
    }
}
