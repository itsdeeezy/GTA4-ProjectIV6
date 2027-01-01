// The cars around the camera. Positions of all of them come from one native call per tick; what only the game's script
// functions know (who sits in it, mission car, lids) is asked rarely and one car at a time.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Runtime.InteropServices;
using GTA;
using GTA.Native;

public partial class VIWinter {
    [StructLayout(LayoutKind.Sequential)]
    struct CarRow{public int handle,index;public float px,py,pz,xx,xy,xz,yx,yy,yz,zx,zy,zz;}
    [DllImport("VIMinimap.asi",CallingConvention=CallingConvention.Cdecl)]
    static extern int IV6Cars(float x,float y,float z,float r,[Out] CarRow[] rows,int room);
    internal sealed class Traffic{
        public int id,index,model,seen,movedTick,velTick;
        public bool car,mission,empty,still=true;
        public Vector3 p,x,y,vel,mark,gone;public float markAt,askAt,goneAt;
    }
    readonly Dictionary<int,TyreRig> bikeRigs=new Dictionary<int,TyreRig>();
    TyreRig BikeGeometry(int model){
        TyreRig rig;
        if(bikeRigs.TryGetValue(model,out rig))return rig;
        if(Function.Call<bool>("IS_THIS_MODEL_A_BIKE",model)){
            // Bikes have one contact per axle. Keep this out of car handling.
            rig=new TyreRig{frontY=.72f,rearY=-.72f,width=.15f};
            try {
                Vector3 a=new Vector3(),b=new Vector3();
                new Model(model).GetDimensions(ref a,ref b);
                float len=b.Y-a.Y;
                if(len>1.3f && len<4f){
                    rig.frontY=b.Y-.16f*len;
                    rig.rearY=a.Y+.16f*len;
                }
            }catch{}
        }
        bikeRigs[model]=rig;
        return rig;
    }
    readonly CarRow[] rows=new CarRow[160];
    readonly Dictionary<int,Traffic> traffic=new Dictionary<int,Traffic>(200);
    readonly Dictionary<int,int> modelOf=new Dictionary<int,int>();readonly Dictionary<int,bool> isCar=new Dictionary<int,bool>();
    readonly List<Traffic> street=new List<Traffic>(160);readonly List<int> gone=new List<int>();
    int streetTick,askCursor;bool carSnow=true,carGrime=true,wipers=true,glassFrost=true,drivingOwn,slowRoad,slowSaid;Vehicle ownCar;

    bool CarAlive(Traffic t){return t.seen==streetTick||Function.Call<bool>("DOES_VEHICLE_EXIST",t.id);}
    readonly Traffic[] rowCar=new Traffic[160];      // who was in this row a tick ago: the game's list hardly changes, so nobody has to be looked up
    Traffic Meet(int id,int index,Vector3 p,Vector3 x,Vector3 y,Traffic t){
        if(t==null||t.id!=id||t.index!=index||t.seen!=streetTick-1)if(!traffic.TryGetValue(id,out t)||t.index!=index){
            int model;
            if(index<0||!modelOf.TryGetValue(index,out model)){
                GTA.Native.Pointer m=typeof(int);Function.Call("GET_CAR_MODEL",id,m);model=(int)m;if(index>=0)modelOf[index]=model;
            }
            bool car;if(!isCar.TryGetValue(model,out car))isCar[model]=car=Function.Call<bool>("IS_THIS_MODEL_A_CAR",model);
            traffic[id]=t=new Traffic{id=id,index=index,model=model,car=car,mark=p,markAt=tickTime,empty=true};
            Ask(t);
            TyreRig rig=BikeGeometry(model)??(car?TyreGeometry(model):null);          // the renderer cuts the tracks of every car itself (Rolling.h)
            if(rig!=null)IV6Wheels(id,rig.frontX,rig.frontY,rig.rearX,rig.rearY,rig.width);
        }
        t.p=p;t.x=x;t.y=y;t.seen=streetTick;
        // Standing still = less than 12 cm/s over a fifth of a second.
        if(tickTime-t.markAt>.2f){t.still=t.mark.DistanceTo(p)<.12f*(tickTime-t.markAt);t.mark=p;t.markAt=tickTime;}
        else if(t.still&&t.mark.DistanceTo(p)>.06f)t.still=false;
        street.Add(t);return t;
    }
    void Ask(Traffic t){
        t.askAt=tickTime+.8f;t.mission=Function.Call<bool>("IS_CAR_A_MISSION_CAR",t.id);
        GTA.Native.Pointer d=typeof(int);Function.Call("GET_DRIVER_OF_CAR",t.id,d);int who=(int)d;t.empty=who==0||who==-1;
    }
    void ReadStreet(){
        streetTick++;street.Clear();
        int n=slowRoad?0:IV6Cars(camera.X,camera.Y,camera.Z,64f,rows,rows.Length);
        bool was=Was(4);for(int i=0;i<n;i++){var r=rows[i];rowCar[i]=Meet(r.handle,r.index,new Vector3(r.px,r.py,r.pz),new Vector3(r.xx,r.xy,r.xz),new Vector3(r.yx,r.yy,r.yz),was?null:rowCar[i]);}
        if(n>0&&!slowSaid){
            // One check against the game's own answer: another exe layout must never move snow to the wrong place.
            slowSaid=true;GTA.Native.Pointer a=typeof(float),b=typeof(float),c=typeof(float);Function.Call("GET_CAR_COORDINATES",street[0].id,a,b,c);
            slowRoad=new Vector3((float)a,(float)b,(float)c).DistanceTo(street[0].p)>.6f;
            Log("cars from the pool "+n+(slowRoad?" do not match the game: asking per car":" match the game"));
        }
        if(slowRoad||(n==0&&(streetTick&31)==0))foreach(Vehicle v in World.GetVehicles(camera,64f)){
            if(v==null||!v.Exists())continue;Vector3 o=v.Position;
            Meet(TyreHandle(v),-1-v.Model.Hash%30000,o,v.GetOffsetPosition(new Vector3(1,0,0))-o,v.GetOffsetPosition(new Vector3(0,1,0))-o,null);
            if(!slowRoad){slowRoad=true;Log("vehicle pool not readable: asking per car");}
        }
        for(int k=0;k<street.Count&&k<12;k++){
            if(askCursor>=street.Count)askCursor=0;Traffic t=street[askCursor++];
            if(tickTime>=t.askAt){Ask(t);break;}
        }
        if((streetTick&127)==0){
            gone.Clear();foreach(var e in traffic)if(streetTick-e.Value.seen>400)gone.Add(e.Key);foreach(int id in gone)traffic.Remove(id);
        }
    }
    // Speed from the game, direction from the last frame's travel. GET_CAR_SPEED_VECTOR answers 0 0 0 to .NET scripts: its vector
    // stays in the native context.
    Vector3 Going(Traffic t){
        if(t.velTick==streetTick)return t.vel;
        float dt=tickTime-t.goneAt;Vector3 d=t.p-t.gone;bool next=(t.velTick==streetTick-1||t.velTick>0&&!Old(4))&&dt>.0005f&&dt<.2f;
        t.velTick=streetTick;t.gone=t.p;t.goneAt=tickTime;
        if(t.still)return t.vel=Vector3.Zero;
        if(!next)return t.vel;
        float moved=d.Length();if(moved<.0004f)return t.vel=Vector3.Zero;
        GTA.Native.Pointer s=typeof(float);Function.Call("GET_CAR_SPEED",t.id,s);float speed=(float)s;
        if(moved/dt>speed*3f+6f)return t.vel;                 // set down somewhere else
        return t.vel=d*(speed/moved);
    }
    static bool LidOpen(int car,int door){
        if(Function.Call<bool>("IS_CAR_DOOR_DAMAGED",car,door))return true;
        GTA.Native.Pointer a=typeof(float);Function.Call("GET_DOOR_ANGLE_RATIO",car,door,a);return (float)a>.03f;
    }
    // Test runs: where the script's own time goes, every 5 s.
    readonly double[] laps=new double[8];long lapAt;int lapCount;
    void Lap(int part){if(!qa)return;long t=Stopwatch.GetTimestamp();if(part>=0)laps[part]+=(t-lapAt)*1000.0/Stopwatch.Frequency;else lapCount++;lapAt=t;}
    // The same, function by function, and every tick over 1.5 ms by itself.
    static readonly string[] partName={"start+bed","standing","cars","people","peoplesnow","cold+habits","shovellers","ploughs","steps+ball","blow+react","ice","shake+knock","send"};
    readonly double[] partNow=new double[13],partSum=new double[13],partTop=new double[13];long partAt;int partTicks,slowTicks,slowLines;
    void Part(int n){if(!qa)return;long t=Stopwatch.GetTimestamp();if(n>=0)partNow[n]=(t-partAt)*1000.0/Stopwatch.Frequency;partAt=t;}
    static readonly string[] subName={"gather","people test","coats 1","coats 2","coats send","street","rescan","parked","tyres","car log","wardrobe","look for people","look at two","breath","footprints"};
    readonly double[] subNow=new double[15];long subAt;
    void Sub(int n){if(!qa)return;long t=Stopwatch.GetTimestamp();if(n>=0)subNow[n]+=(t-subAt)*1000.0/Stopwatch.Frequency;subAt=t;}
    // Test runs: both ways in one drive (IV6Prof, "2=1" = the old way). A player's game always takes the new one.
    int[] abWord;int abAsk=-1;bool Old(int k){if(!rest)return true;if(!qa)return false;if(abWord==null&&abAsk!=frameTime/500){abAsk=frameTime/500;abWord=AppDomain.CurrentDomain.GetData("IV6.ab") as int[];}return abWord!=null&&abWord[k]!=0;}      // the question stands in line at a lock: twice a second is enough
    readonly double[] subSum=new double[15];
    void PartEnd(){
        if(!qa)return;for(int i=0;i<15;i++)subSum[i]+=subNow[i];double all=0;for(int i=0;i<13;i++){all+=partNow[i];partSum[i]+=partNow[i];if(partNow[i]>partTop[i])partTop[i]=partNow[i];}partTicks++;
        if(all<1.5){Array.Clear(subNow,0,15);return;}slowTicks++;if(slowLines++>=400){Array.Clear(subNow,0,15);return;}string s="slow tick "+all.ToString("0.00")+" ms:";for(int i=0;i<13;i++)if(partNow[i]>.12)s+=" "+partName[i]+" "+partNow[i].ToString("0.00");s+=" |";for(int i=0;i<15;i++)if(subNow[i]>.1)s+=" "+subName[i]+" "+subNow[i].ToString("0.00");Log(s+" | undressed "+undressed.Count+" walkers "+numNear);Array.Clear(subNow,0,15);
    }
    void LapReport(){
        if(qa&&partTicks>0){string q="parts mean/worst ms:";for(int i=0;i<13;i++){q+=" "+partName[i]+" "+(partSum[i]/partTicks).ToString("0.000")+"/"+partTop[i].ToString("0.00");partSum[i]=partTop[i]=0;}q+=" | slow ticks "+slowTicks+" | inside:";for(int i=0;i<15;i++){q+=" "+subName[i]+" "+(subSum[i]/partTicks).ToString("0.0000");subSum[i]=0;}Log(q);partTicks=slowTicks=0;}
        if(!qa||lapCount==0)return;string[] name={"camera","props","cars","people","steps","ball","react","send"};string s="script ms/tick";double sum=0;
        for(int i=0;i<8;i++){s+=" "+name[i]+" "+(laps[i]/lapCount).ToString("0.000");sum+=laps[i];laps[i]=0;}
        Log(s+" | all "+(sum/lapCount).ToString("0.000")+" cars "+street.Count);lapCount=0;
    }
}
