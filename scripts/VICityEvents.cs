using System;
using System.IO;
using System.Collections.Generic;
using System.Globalization;
#if !RACE_TEST
using System.Runtime.InteropServices;
using System.Windows.Forms;
using GTA;
using GTA.Native;
#endif

// Project IV6 | Liberty Street Series. All times use the game clock.
// This scoring layer has no game dependencies so the offline runner tests the actual rules.
internal static class SprintRules {
    public sealed class Run {
        public int slot, next=1;
        public double finish=-1, distance=double.MaxValue;
        public bool retired;
        public readonly List<double> splits=new List<double>();
        public Run(int id){slot=id;}
        public void Cross(int total,double at){
            if(retired || finish>=0)return;
            splits.Add(at);
            if(++next==total)finish=at;
        }
    }
    public static int Rank(Run a,Run b){
        if(a.retired!=b.retired)return a.retired?1:-1;
        if((a.finish>=0)!=(b.finish>=0))return a.finish>=0?-1:1;
        if(a.finish>=0 && a.finish!=b.finish)return a.finish.CompareTo(b.finish);
        if(a.next!=b.next)return b.next.CompareTo(a.next);
        if(a.distance!=b.distance)return a.distance.CompareTo(b.distance);
        return a.slot.CompareTo(b.slot);
    }
    // Coordinates are relative to the checkpoint. Time the entrance into the gate
    // instead of awarding a close finish to whichever driver was processed first.
    public static double Entry(double x,double y,double z,double dx,double dy,double dz) {
        const double radius=21;
        z*=3;dz*=3;  // a nearby elevated highway must not count
        double c=x*x+y*y+z*z-radius*radius;
        if(c<=0)return 0;
        double a=dx*dx+dy*dy+dz*dz,b=x*dx+y*dy+z*dz;
        double d=b*b-a*c;
        if(a<.000001 || b>=0 || d<0)return -1;
        double t=(-b-Math.Sqrt(d))/a;
        return t<=1?t:-1;
    }
    public static int Prize(int place,int field){
        if(place<1 || place>=field)return 0;
        return place==1?1500:place==2?750:350;
    }
    public static string Clock(double s){
        int cs=(int)Math.Floor(Math.Max(0,s)*100+.000001);
        return string.Format(CultureInfo.InvariantCulture,"{0:00}:{1:00}.{2:00}",cs/6000,(cs/100)%60,cs%100);
    }
    // Fixed-route times only. Rolling challenges have variable starts.
    public sealed class Board {
        public readonly List<int>[] times;
        public Board(int count){
            times=new List<int>[count];
            for(int i=0;i<count;i++)times[i]=new List<int>();
        }
        public bool Add(int id,int ms){
            if(id<0 || id>=times.Length || ms<=0 || ms>(id<4?150000:300000))return false;
            var row=times[id]; bool pb=row.Count==0 || ms<row[0];
            row.Add(ms); row.Sort(); if(row.Count>5)row.RemoveAt(5);
            return pb;
        }
        public void Read(string path){
            if(!File.Exists(path))return;
            foreach(string s in File.ReadAllLines(path)){
                string[] a=s.Split('|'); int id,t;
                if(a.Length==2 && int.TryParse(a[0],out id) && int.TryParse(a[1],out t))Add(id,t);
            }
        }
        public void Write(string path){
            var lines=new List<string>();
            for(int i=0;i<times.Length;i++)foreach(int t in times[i])lines.Add(i+"|"+t);
            string tmp=path+".tmp";
            File.WriteAllLines(tmp,lines.ToArray());
            if(File.Exists(path))File.Replace(tmp,path,null);else File.Move(tmp,path);
        }
    }
}

#if !RACE_TEST
public class VIRaces : Script {
    static Vector3 P(float x,float y,float z){return new Vector3(x,y,z);}
    static readonly Vector3[][] Courses={
        new[]{P(972.6f,-303.3f,19.6f),P(985.4f,-161.4f,22.9f),P(962.5f,-3.7f,23.1f),P(1015.3f,114.3f,31.2f),P(1098.1f,198.4f,30.4f),P(1244.4f,259.9f,31.2f),P(1466.7f,311.0f,17.9f)},
        new[]{P(494.9f,1501.7f,11.2f),P(629.7f,1536.9f,19.3f),P(741.5f,1503.0f,13.3f),P(820.4f,1589.9f,17.0f),P(941.3f,1536.4f,15.8f),P(1134.9f,1526.9f,15.8f)},
        new[]{P(-221.6f,543.6f,13.9f),P(-203.5f,396.7f,13.9f),P(-208.4f,231.2f,13.9f),P(-203.6f,58.6f,13.8f),P(-203.6f,-110.6f,13.6f),P(-240.9f,-234.0f,13.6f),P(-226.1f,-433.5f,11.1f)},
        new[]{P(-1584.5f,491.9f,24.5f),P(-1584.7f,657.3f,24.5f),P(-1584.7f,820.6f,18.6f),P(-1548.7f,957.8f,25.7f),P(-1494.1f,1077.8f,22.8f),P(-1440.0f,1193.5f,22.1f),P(-1342.5f,1316.4f,20.7f),P(-1100.3f,1326.9f,23.5f)}
    };
    static readonly string[] Runs={"Broker to Dukes","Bohan Rush","Algonquin South","Alderney Heights"};
    // The four fixed meets share their start nodes with the sprints. A lap ends at the fixed node.
    static readonly Vector3[][] Loops={
        new[]{P(972.6f,-303.3f,19.6f),P(1122.6f,-270.3f,19.7f),P(1125.3f,-130.4f,32.1f),P(1098.0f,-7.1f,33.1f),P(966.1f,-7.1f,23.1f),P(924.0f,-85.1f,27.0f),P(912.0f,-232.4f,17.9f),P(972.6f,-303.3f,19.6f)},
        new[]{P(494.9f,1501.7f,11.2f),P(494.9f,1609.7f,19.2f),P(580.6f,1622.0f,26.1f),P(549.0f,1783.7f,31.5f),P(350.1f,1782.8f,16.7f),P(353.0f,1653.7f,15.0f),P(425.9f,1498.1f,14.3f),P(494.9f,1501.7f,11.2f)},
        new[]{P(-221.6f,543.6f,13.9f),P(-49.1f,543.6f,13.7f),P(-49.3f,675.6f,13.7f),P(-49.3f,809.6f,13.8f),P(-49.3f,933.6f,13.8f),P(-206.4f,948.3f,9.9f),P(-363.7f,933.6f,13.8f),P(-363.7f,801.6f,13.8f),P(-363.7f,669.6f,13.7f),P(-363.7f,543.6f,13.8f),P(-221.6f,543.6f,13.9f)},
        new[]{P(-1584.5f,491.9f,24.5f),P(-1497.2f,517.4f,18.6f),P(-1497.2f,381.3f,18.6f),P(-1497.5f,244.8f,10.0f),P(-1587.0f,229.4f,11.9f),P(-1585.7f,115.0f,11.5f),P(-1710.4f,114.9f,11.0f),P(-1727.0f,235.3f,19.7f),P(-1654.7f,363.9f,24.5f),P(-1584.5f,491.9f,24.5f)}
    };
    static readonly string[] LoopNames={"Broker Bend","Bohan Switchback","Middle Park Loop","Alderney Run"};
    static readonly int[] LapMeters={1021,1061,1412,1159};
    static string Title(int id){return id<Courses.Length?Runs[id]:LoopNames[id-Courses.Length];}
    bool Circuit {get{return course>=Courses.Length;}}
    int LapSize {get{return Circuit?(road.Length-1)/2:road.Length-1;}}
    int RaceLimit {get{return Circuit?300:150;}}
    static Vector3[] Route(int id){
        if(id<Courses.Length)return (Vector3[])Courses[id].Clone();
        var loop=Loops[id-Courses.Length];
        Vector3[] plan=new Vector3[1+2*(loop.Length-1)];
        Array.Copy(loop,plan,loop.Length);
        Array.Copy(loop,1,plan,loop.Length,loop.Length-1);
        return plan;
    }
    sealed class Entry {
        public SprintRules.Run run;
        public Vehicle car;
        public Ped driver;
        public Blip blip;
        public Vector3 prev;
        public double progressAt,lastTask,best=double.MaxValue;
        public int retryGate=-1,retries,stage;
        public double nextPlan,nextScan,passEnd,coolUntil;
        public bool passing;
        public Vector3 line,passPoint;
        public bool rejoining;
        public double rejoinAt=-99;
        public Vector3 temp;
        public Entry(int slot,Vehicle v){run=new SprintRules.Run(slot);car=v;prev=v.Position;}
    }
    static readonly string[] Callsigns={"YOU","FINCH","MICA","LENNY"};
    static readonly string[] Models={"SULTAN","SENTINEL","COMET"};
    static readonly float[] Speeds={49f,46f,52f};
    static readonly float[] BrakeBias={0f,3f,-2f};
    static readonly float[] TurnBias={.35f,-.35f,.85f};
    static readonly string Root=Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"scripts");
    static readonly string records=Path.Combine(Root,"VIRaces.times");
    readonly List<Entry> field=new List<Entry>();
    readonly List<SprintRules.Run> order=new List<SprintRules.Run>();
    readonly List<int> markers=new List<int>();
    readonly List<int> future=new List<int>();
    readonly SprintRules.Board board=new SprintRules.Board(Courses.Length+Loops.Length);
    readonly Random rng=new Random();
    readonly int[] models=new int[3];
    enum Phase {Idle,Grid,Countdown,Racing,Results}
    Phase phase;
    bool enabled=true,races=true,cops=true,rollingEnabled=true,rolling,heat,wasJoin,failed;
    bool circuits=true,wasSwitch;
    int loopMeet=-1;
    double splitUntil;
    // Display-only progress. The checkpoint and timing rules still own scoring.
    int shownPercent;
    bool padHints,inkWritten;
    string splitLabel="";
    int count=3,course,driverModel,offer=-1,lastClock,pin,prize;
    string notice="",headline="";
    Vector3[] road;
    double now,deadline,started,lastFrame,policeAt,nextRun,nextOffer=90,offerUntil,noticeUntil,nextGrid,checkIni;
    DateTime stamp;
    string configPath;
    public VIRaces(){
        ReadOptions();
        try{board.Read(records);}catch(Exception e){Log(e);}
        Tick+=Frame;
        PerFrameDrawing+=new GTA.GraphicsEventHandler(CardFrame);
    }
    void Log(Exception e){
        try{File.AppendAllText(Path.Combine(Root,"VIRaces.log"),DateTime.Now+" "+e+Environment.NewLine);}catch{}
    }
    void ReadOptions(){
        if(phase==Phase.Grid)return;
        try{
            string path=Path.Combine(Root,"VICityEvents.ini");
            DateTime t=File.GetLastWriteTimeUtc(path);
            if(configPath==path && t==stamp)return;
            if(File.Exists(path))foreach(string line in File.ReadAllLines(path)){
                string[] kv=line.Split(';')[0].Split('=');if(kv.Length!=2)continue;
                string value=kv[1].Trim().ToLowerInvariant();
                bool yes=value=="1" || value=="on" || value=="true";
                switch(kv[0].Trim().ToLowerInvariant()){
                    case "enabled":enabled=yes;break;
                    case "races":races=yes;break;
                    case "racepolice":cops=yes;break;
                    case "circuits":circuits=yes;cached=-1;break;
                    case "rolling":rollingEnabled=yes;break;
                    case "rivals":int n;if(int.TryParse(value,out n))count=Math.Min(3,Math.Max(1,n));break;
                }
            }
            configPath=path;stamp=t;
        }catch(IOException){}
    }
    static bool Flag(string id){
        object v=AppDomain.CurrentDomain.GetData(id);
        return v is bool && (bool)v;
    }
    void Note(string s){notice=s;noticeUntil=now+3.2;}
    int Mark(Vector3 p,string label,int colour){
        GTA.Native.Pointer result=typeof(int);
        Function.Call("ADD_BLIP_FOR_COORD",p.X,p.Y,p.Z,result);
        int h=(int)result;
        if(h!=0) {
            Function.Call("CHANGE_BLIP_COLOUR",h,colour);
            Function.Call("CHANGE_BLIP_NAME_FROM_ASCII",h,label);
            Function.Call("SET_BLIP_AS_SHORT_RANGE",h,false);
        }
        return h;
    }
    void Drop(int id){try{if(id>0)Function.Call("REMOVE_BLIP",id);}catch{}}
    void ClearStarts(){
        foreach(int h in markers)Drop(h);
        if(markers.Count!=0)AppDomain.CurrentDomain.SetData("VI.RaceStarts",null);
        markers.Clear();
    }
    void ClearGoal(){
        AppDomain.CurrentDomain.SetData("VI.RaceGoal",null);
        if(pin!=0){try{Function.Call("SET_ROUTE",pin,false);}catch{} Drop(pin);pin=0;}
    }
    void Goal(){
        ClearGoal();
        int gate=field[0].run.next;
        // Show one copy of each physical checkpoint. Refresh the route when lap two starts.
        if(gate==1 || (Circuit && gate==LapSize+1)){
            ClearFuture();
            int last=gate+LapSize-1;
            for(int i=gate+1;i<=last;i++)
                future.Add(Mark(road[i],i==road.Length-1?"Finish":i==LapSize?"Lap line":"Checkpoint "+((i-1)%LapSize+1),0));
        }else if(future.Count>0){Drop(future[0]);future.RemoveAt(0);}
        pin=Mark(road[gate],gate==road.Length-1?"Finish":gate==LapSize?"Lap line":"Checkpoint "+((gate-1)%LapSize+1),5);
        AppDomain.CurrentDomain.SetData("VI.RaceGoal",new float[]{road[gate].X,road[gate].Y,road[gate].Z});
        if(pin!=0)Function.Call("SET_ROUTE",pin,true);
    }
    void ReleaseModels(){
        for(int i=0;i<models.Length;i++){
            if(models[i]!=0)try{Function.Call("MARK_MODEL_AS_NO_LONGER_NEEDED",models[i]);}catch{}
            models[i]=0;
        }
        if(driverModel!=0)try{Function.Call("MARK_MODEL_AS_NO_LONGER_NEEDED",driverModel);}catch{}
        driverModel=0;
    }
    void Release(Entry r){
        if(r.run.slot==0)return;
        if(r.blip!=null){try{r.blip.Delete();}catch{}r.blip=null;}
        try{
            if(r.driver!=null && r.driver.Exists()){
                r.driver.BlockPermanentEvents=false;
                if(r.driver.isAlive && r.car!=null && r.car.Exists() && r.car.GetPedOnSeat(VehicleSeat.Driver)==r.driver)
                    r.driver.Task.CruiseWithVehicle(r.car,13f,true);
            }
        }catch{}
        try{if(r.driver!=null && r.driver.Exists())r.driver.NoLongerNeeded();}catch{}
        try{if(r.car!=null && r.car.Exists())r.car.NoLongerNeeded();}catch{}
        r.car=null;r.driver=null;
    }
    void ClearFuture(){foreach(int h in future)Drop(h);future.Clear();}
    void End(string msg){
        ClearRaceUi();
        phase=Phase.Idle;heat=false;offer=-1;
        AppDomain.CurrentDomain.SetData("VI.RaceActive",false);
        AppDomain.CurrentDomain.SetData("VI.RaceResults",null);
        ClearGoal();ClearFuture();
        foreach(Entry r in field)Release(r);
        field.Clear();order.Clear();ReleaseModels();
        if(msg!="")Note(msg);
    }
    void Wanted(int n){
        if(Player.WantedLevel<n){
            Function.Call("ALTER_WANTED_LEVEL",Player,n);
            Function.Call("APPLY_WANTED_LEVEL_CHANGE_NOW",Player);
        }
    }
    void Start(Vehicle v,int run,bool onRoad){
        course=run;rolling=onRoad;
        road=Route(run);
        splitLabel="";splitUntil=0;shownPercent=0;
        // The Algonquin route follows one-way streets. Rolling starts keep that direction.
        road[0]=v.Position;
        if(rolling && road[0].DistanceTo(road[1])<85){Note("Too close to the first gate");offer=-1;return;}
        AppDomain.CurrentDomain.SetData("VI.RaceActive",true);
        phase=Phase.Grid;deadline=now+8;nextGrid=now;settleGrid=-1;offer=-1;
        ClearStarts();noticeUntil=0;
        field.Add(new Entry(0,v));
        driverModel=new Model("M_Y_BUSINESS_01").Hash;
        Function.Call("REQUEST_MODEL",driverModel);
        for(int i=0;i<count;i++){
            models[i]=new Model(Models[i]).Hash;
            Function.Call("REQUEST_MODEL",models[i]);
        }
    }
    bool Spawn(Vector3 point,float heading){
        int i=field.Count-1;
        Vehicle v=World.CreateVehicle(new Model(models[i]),point);
        if(v==null || !v.Exists())return false;
        Entry r=new Entry(i+1,v);
        field.Add(r);
        v.Heading=heading;
        Function.Call("SET_CAR_ON_GROUND_PROPERLY",v);
        r.driver=v.CreatePedOnSeat(VehicleSeat.Driver,new Model(driverModel));
        if(r.driver==null || !r.driver.Exists()){Release(r);field.Remove(r);return false;}
        r.driver.BlockPermanentEvents=true;
        Function.Call("TASK_CAR_TEMP_ACTION",r.driver,v,1,4500);
        r.blip=v.AttachBlip();
        if(r.blip!=null){r.blip.Color=(BlipColor)0;r.blip.Name=Callsigns[r.run.slot];}
        return true;
    }
    // Let moving traffic vacate a lane before accepting a smaller field.
    // Never move a civilian or create a car at an occupied node.
    double settleGrid;
    bool GridValid(){
        for(int i=1;i<field.Count;i++){
            Entry r=field[i];
            if(r.car==null || !r.car.Exists() || r.driver==null || !r.driver.Exists() ||
               !r.driver.isAlive || r.car.GetPedOnSeat(VehicleSeat.Driver)!=r.driver ||
               r.car.Position.DistanceTo(r.prev)>4f)return false;
        }
        return true;
    }
    void Grid(Vehicle v){
        Text("Forming the grid   /   Stay stopped",.793f,.32f,240);
        if(now>=deadline){End("No clear grid. Try a wider stretch of road.");return;}
        if(now<nextGrid || v.Speed>2)return;
        nextGrid=now+.45;
        if(!GridValid()){End("Grid interrupted");return;}
        if(!Function.Call<bool>("HAS_MODEL_LOADED",driverModel))return;
        for(int i=0;i<count;i++)if(models[i]==0 || !Function.Call<bool>("HAS_MODEL_LOADED",models[i]))return;
        // Snap to local traffic lanes, with no traffic deletion or player reposition.
        Vector3 d=v.Direction;
        Vector3 dir=road[1]-road[0];
        if(d.X*dir.X+d.Y*dir.Y<0){End("Turn around to face the first gate");return;}
        // At busy intersections a single line of probes often maps to one
        // occupied lane. Keep the same occupancy tests on adjacent road nodes.
        Vector3 side=P(d.Y,-d.X,0);
        // Offset the rescan by half a node stride so repeated probes can
        // resolve to a different traffic node on curved or divided roads.
        float[] offsets=settleGrid<0 ? new float[]{-8f,7f,-15f,-21f,-28f}
            : new float[]{-11f,6f,-18f,-25f,-31f};
        for(int row=0;row<3 && field.Count<=count;row++){
          float lane=row==0?0:row==1?4.5f:-4.5f;
          foreach(float offset in offsets){
            Vector3 q=v.Position+d*offset+side*lane;
            GTA.Native.Pointer x=typeof(float),y=typeof(float),z=typeof(float);
            Function.Call("GET_CLOSEST_CAR_NODE",q.X,q.Y,q.Z,x,y,z);
            Vector3 n=P(x,y,z);
            if(float.IsNaN(n.X) || float.IsNaN(n.Y) || float.IsNaN(n.Z))continue;
            if((n.X-v.Position.X)*d.X+(n.Y-v.Position.Y)*d.Y>8.5f)continue;
            if(n.DistanceTo(q)>8 || Math.Abs(n.Z-q.Z)>3 || n.DistanceTo(v.Position)<6)continue;
            if(n.DistanceTo(v.Position)>32 || Math.Abs((n.X-v.Position.X)*side.X+(n.Y-v.Position.Y)*side.Y)>7.5f)continue;
            bool close=false;
            foreach(Entry e in field)if(e.car.Position.DistanceTo(n)<6){close=true;break;}
            if(close || World.GetVehicles(n,5.7f).Length!=0 || World.GetPeds(n,4f).Length!=0)continue;
            Spawn(n,v.Heading);
            if(field.Count>count)break;
          }
        }
        if(field.Count<2)return;
        if(field.Count<=count){
            if(settleGrid<0)settleGrid=now+.82;
            if(now<settleGrid && deadline-now>.55)return;
        }
        foreach(Entry r in field)order.Add(r.run);
        phase=Phase.Countdown;deadline=now+3;
        Goal();

        ReleaseModels();
    }
    // A stalled rival may be trying to path from outside the turn. Try a
    // short, verified road target, then resume the original task. Only
    // Advance() can credit the gate, and only real progress buys more time.
    bool TryRejoin(Entry r){
        if(r.run.slot==0 || r.car.Speed>4.5f || r.run.distance<21 ||
           r.run.distance>190 || r.run.retired || r.run.finish>=0)return false;
        int gate=r.run.next;
        if(r.retryGate!=gate){r.retryGate=gate;r.retries=0;}
        if(r.retries>=2 || now-r.rejoinAt<8)return false;
        Vector3 aim=road[gate],here=r.car.Position;
        Vector3 incoming=aim-road[gate-1];
        float len=incoming.Length();
        if(len<45)return false;
        float dist=(float)r.run.distance;
        Vector3 wanted;
        // On the Broker sprint the chord to gate 3 cuts through the block,
        // and the chord to gate 1 cuts across the inside of the bend. When
        // stalled there, follow the outgoing road instead. Keep all regular
        // node, elevation, progress, retry and retirement checks below.
        bool stopped=course==0 && !rolling && r.car.Speed<=2.5f;
        if(stopped && gate==3 && here.X>=934 && here.X<=952 &&
           here.Y>=5 && here.Y<=21 && here.Z>=23 && here.Z<=28){
            wanted=r.retries==0?P(958.72f,31.74f,25.23f):P(970.23f,52.50f,27.67f);
        }else if(stopped && gate==1 && here.X>=988 && here.X<=1004 &&
                 here.Y>=-256 && here.Y<=-237 && here.Z>=19 && here.Z<=24){
            wanted=r.retries==0?P(993.41f,-218.53f,22.93f):P(993.15f,-199.09f,23.15f);
        }else if(dist<=46){
            // A stationary queue can form just short of a junction. Request
            // a node inside the gate instead of stopping at its near edge.
            Vector3 exit=gate+1<road.Length?road[gate+1]-aim:incoming;
            if(exit.Length()<1)return false;
            wanted=aim+exit*((r.retries==0?7f:12f)/exit.Length());
        }else{
            float advance=Math.Min(dist-12,r.retries==0?26f:40f);
            wanted=aim-incoming*(Math.Min(len-5,dist-advance)/len);
            if(wanted.DistanceTo(here)>62)return false;
        }
        GTA.Native.Pointer x=typeof(float),y=typeof(float),z=typeof(float);
        Function.Call("GET_CLOSEST_CAR_NODE",wanted.X,wanted.Y,wanted.Z,x,y,z);
        Vector3 node=P(x,y,z);
        if(!(node.DistanceTo(wanted)<=8 && Math.Abs(node.Z-wanted.Z)<=2.75f &&
             node.DistanceTo(here)>8 && node.DistanceTo(here)<70 &&
             node.DistanceTo(aim)<dist-5 && node.DistanceTo(aim)>3))return false;
        if(dist<=46 && node.DistanceTo(aim)>17)return false;
        Function.Call("TASK_CAR_DRIVE_TO_COORD",r.driver,r.car,node.X,node.Y,node.Z,12f,0,0,2,4f,-1);
        r.retries++;r.rejoinAt=r.lastTask=now;r.rejoining=true;r.temp=node;
        return true;
    }
    // Only ask native drivers for a destination and a speed.
    // The race clock, car transforms, handling and traffic remain untouched.
    static float DotXY(Vector3 a,Vector3 b){return a.X*b.X+a.Y*b.Y;}
    static Vector3 Flat(Vector3 a){
        float length=(float)Math.Sqrt(DotXY(a,a));
        return length<.1f?P(0,0,0):P(a.X/length,a.Y/length,0);
    }
    float Alignment(int gate){
        if(gate+1>=road.Length)return 1;
        return DotXY(Flat(road[gate]-road[gate-1]),Flat(road[gate+1]-road[gate]));
    }
    // An aim hint must stay on the same deck and near an actual road node.
    // Never snap a car. If the query fails, the original gate wins.
    static bool RoadNear(Vector3 wanted,float radius){
        GTA.Native.Pointer x=typeof(float),y=typeof(float),z=typeof(float);
        Function.Call("GET_CLOSEST_CAR_NODE",wanted.X,wanted.Y,wanted.Z,x,y,z);
        Vector3 node=P(x,y,z);
        return Math.Abs(node.Z-wanted.Z)<=1.85f && node.DistanceTo(wanted)<=radius;
    }
    Vector3 TargetLine(Entry r,int gate,float dot){
        Vector3 apex=road[gate],incoming=Flat(apex-road[gate-1]);
        bool finish=gate+1==road.Length;
        Vector3 outLeg=finish?apex-road[gate-1]:road[gate+1]-apex;
        float distance=outLeg.Length();
        if(distance<15 || Math.Abs(outLeg.Z)>.115f*distance)return apex;
        Vector3 delta=apex-r.car.Position;
        if(DotXY(delta,incoming)<0 || Math.Abs(delta.Y*incoming.X-delta.X*incoming.Y)>13f)return apex;
        if(dot>.94f){
            // Don't ask a driver to park on a mid-straight timing gate.
            // Preview at most one third of the following leg.
            float lead=finish?22f:Math.Min(49f,distance*.33f);
            Vector3 ahead=apex+outLeg*(lead/distance);
            if(RoadNear(ahead,5.8f))return ahead;
            ahead=apex+outLeg*(.52f*lead/distance);
            if(RoadNear(ahead,5.2f))return ahead;
        }else if(dot<.72f && dot>-.65f){
            // Bias the target a few metres into the exit, inside the corner.
            // The entry gate still has to be crossed by the actual vehicle.
            Vector3 inside=apex-incoming*1.6f+Flat(outLeg)*(2.1f+.35f*r.run.slot);
            if(RoadNear(inside,4.5f))return inside;
        }
        return apex;
    }
    // Monotonic stages avoid repeated TASK calls as a car loses speed.
    int BrakePhase(Entry r,float dot,float distance,float v){
        if(dot>=.88f)return 0;
        float lead=dot<.3f?65f:dot<.65f?53f:40f;
        float extra=Math.Min(33f,Math.Max(0f,(v*v-900f)/21f));
        if(distance<=lead*.55f+extra*.40f+BrakeBias[r.run.slot-1])return 2;
        return distance<=lead+extra+BrakeBias[r.run.slot-1]?1:0;
    }
    static float RequestSpeed(Entry r,float dot){
        int i=r.run.slot-1;
        if(r.stage==0)return Speeds[i];
        float apex=dot<-.3f?11.8f:dot<.3f?14.7f:dot<.65f?20.8f:29f;
        return apex+TurnBias[i]+(r.stage==1?8.2f:0f);
    }
    static bool ClearLine(Entry r,Vector3 origin,Vector3 dir,Vector3 normal,float lane,Vehicle[] traffic,Ped[] people){
        foreach(Vehicle other in traffic){
            if(other==null || other==r.car || !other.Exists())continue;
            Vector3 delta=other.Position-origin;
            if(Math.Abs(delta.Z)>3.5f)continue;
            float along=DotXY(delta,dir),side=DotXY(delta,normal)-lane;
            if(along < -23 || along > 49)continue;
            if(Math.Abs(side)<2.75f){
                if(along > -9 || other.Speed>r.car.Speed-1f)return false;
            }
            // Veto a converging vehicle, including a car coming the other way.
            float closing=r.car.Speed-DotXY(other.Direction,dir)*other.Speed;
            float dt=Math.Abs(closing)>.1f?along/closing:0;
            if(dt>.05f && dt<1.6f && Math.Abs(side+dt*DotXY(other.Direction,normal)*other.Speed)<2.9f)return false;
        }
        foreach(Ped ped in people){
            if(ped==null || !ped.Exists() || ped.isInVehicle())continue;
            Vector3 delta=ped.Position-origin;
            if(Math.Abs(delta.Z)<3.4f && Math.Abs(DotXY(delta,normal)-lane)<3.1f &&
                DotXY(delta,dir)>-4 && DotXY(delta,dir)<47)return false;
        }
        return true;
    }
    bool TryPass(Entry r,int gate,float distance,float v,Vector3 here){
        if(now<r.nextScan || now-r.rejoinAt<6 || now<r.coolUntil || v<11 || distance<86 || r.stage!=0)return false;
        r.nextScan=now+.34+.025*r.run.slot;
        Vector3 dir=Flat(road[gate]-road[gate-1]),side=P(-dir.Y,dir.X,0);
        if(DotXY(r.car.Direction,dir)<.976f)return false;
        float lane=DotXY(here-road[gate],side);
        if(Math.Abs(lane)>5.2f)return false;
        bool blocked=false;
        foreach(Entry rival in field){
            if(rival==r || rival.run.retired || rival.run.finish>=0 || !rival.car.Exists())continue;
            Vector3 gap=rival.car.Position-here;
            float along=DotXY(gap,dir);
            if(along>=8 && along<33 && Math.Abs(gap.Z)<2.6f && Math.Abs(DotXY(gap,side))<2.25f &&
               DotXY(rival.car.Direction,dir)>.85f && v>rival.car.Speed+1.25f){blocked=true;break;}
        }
        // No world census on the normal driving tick. Only query for a real pass.
        if(!blocked)return false;
        Vector3 scan=here+dir*13f;
        Vehicle[] traffic=World.GetVehicles(scan,39f);
        Ped[] people=World.GetPeds(scan,36f);
        int first=r.run.slot==2?-1:1;
        for(int n=0;n<2;n++){
            float offset=(n==0?first:-first)*3.55f;
            if(Math.Abs(lane+offset)>5.4f || !ClearLine(r,here,dir,side,offset,traffic,people))continue;
            Vector3 move=side*offset;
            Vector3 point=here+dir*48f+move;
            point.Z+=(road[gate].Z-here.Z)*48f/distance;
            if(!RoadNear(here+dir*18f+move,4.6f) || !RoadNear(point,4.6f))continue;
            r.passPoint=point;r.passing=true;
            r.passEnd=now+Math.Min(1.8,36.0/v);
            r.coolUntil=r.passEnd+1.55;
            return true;
        }
        return false;
    }
    void Drive(Entry r){Plan(r,true);}
    void Plan(Entry r,bool forced){
        int gate=r.run.next;
        Vector3 here=r.car.Position;
        float distance=here.DistanceTo(road[gate]),v=r.car.Speed;
        float dot=Alignment(gate);
        if(forced){
            bool recovery=r.rejoining || now-r.rejoinAt<6 || (r.retryGate==gate && r.retries>0);
            r.rejoining=false;r.passing=false;r.stage=0;
            r.line=recovery?road[gate]:TargetLine(r,gate,dot);
        }
        int stage=Math.Max(r.stage,BrakePhase(r,dot,distance,v));
        bool changed=forced || stage!=r.stage;
        r.stage=stage;
        if(r.passing){
            if(stage>0 || now>=r.passEnd || r.passPoint.DistanceTo(here)<16f){
                r.passing=false;changed=true;
            }
        }else if(!forced && TryPass(r,gate,distance,v,here))changed=true;
        r.nextPlan=now+.13+.012*r.run.slot;
        if(!changed)return;
        Vector3 to=r.passing?r.passPoint:r.line;
        float speed=RequestSpeed(r,dot);
        Function.Call("TASK_CAR_DRIVE_TO_COORD",r.driver,r.car,to.X,to.Y,to.Z,speed,0,0,2,3f,-1);
        r.lastTask=now;
    }
    void Advance(Entry r){
        var run=r.run;
        if(run.retired || run.finish>=0)return;
        if(run.slot>0 && (r.driver==null || !r.driver.Exists() || !r.driver.isAlive ||
          !r.car.Exists() || r.car.GetPedOnSeat(VehicleSeat.Driver)!=r.driver)){
            run.retired=true;Release(r);return;
        }
        Vector3 p=r.car.Position,q=r.prev-road[run.next],delta=p-r.prev;
        r.prev=p;
        if(delta.Length()>90f){
            if(run.slot==0)End("Race cancelled   /   Vehicle relocated");
            else{run.retired=true;Release(r);}
            return;
        }
        double t=SprintRules.Entry(q.X,q.Y,q.Z,delta.X,delta.Y,delta.Z);
        // The final frame can straddle the deadline. The same interpolated gate
        // time applies to each competitor, including late arrivals in Results.
        double at=lastFrame-started+(now-lastFrame)*t;
        if(run.slot>0 && now-started>RaceLimit && (t<0 || at>RaceLimit || run.next!=road.Length-1)){
            run.retired=true;Release(r);return;
        }
        if(t>=0){
            run.Cross(road.Length,at);
            r.best=double.MaxValue;
            if(run.finish>=0){
                run.distance=0;
                if(run.slot==0)ClearGoal();else Release(r);
                return;
            }
            if(run.slot==0)Goal();else Drive(r);
        }
        run.distance=p.DistanceTo(road[run.next]);
        if(run.slot==0)return;
        double step=run.distance<=36?1.0:3.0;
        if(run.distance<r.best-step){r.progressAt=now;r.best=run.distance;}
        if(now-r.progressAt>25){run.retired=true;Release(r);return;}
        if(r.rejoining){
            if(now-r.rejoinAt>=4 || p.DistanceTo(r.temp)<11)Drive(r);
            return;
        }
        if(now-r.progressAt>5 && now-r.lastTask>4){
            if(!TryRejoin(r))Drive(r);
            return;
        }
        if(now-r.progressAt<=3 && now>=r.nextPlan)Plan(r,false);
    }
    double resultsAt;
    int boardMode;
    bool wasBoard,lowerBoard;
    string payoutIssue="";
    // Settle once. A failed write must not erase the result or show a
    // fictitious payout. Never issue a second credit after a thrown setter.
    int Award(int due){
        payoutIssue="";
        if(due<=0)return 0;
        int before;
        try{before=Player.Money;}catch{payoutIssue="WALLET UNAVAILABLE";return 0;}
        int grant=(int)Math.Min(due,(long)int.MaxValue-before);
        if(grant<=0){payoutIssue="WALLET FULL";return 0;}
        try{Player.Money=before+grant;}catch{}
        for(int i=0;i<3;i++)try{
            int paid=(int)Math.Max(0L,Math.Min((long)grant,(long)Player.Money-before));
            if(paid==0)payoutIssue="NO CREDIT";
            else if(paid<due)payoutIssue="PARTIAL CREDIT";
            return paid;
        }catch{}
        payoutIssue="CHECK WALLET";
        return 0;
    }
    bool PopupActive(){
        int[] live=AppDomain.CurrentDomain.GetData("VI.RobLayout") as int[];
        return live!=null && live.Length>2 && unchecked((uint)(Environment.TickCount-live[0]))<350u && live[2]!=0;
    }
    bool ShowBoard(){
        if(boardMode==0 && now-resultsAt>=4.35 && (!PopupActive() || now-resultsAt>=4.65))boardMode=1;
        return boardMode>0;
    }
    void ToggleBoard(){
        boardMode=ShowBoard()?-1:1;lowerBoard=false;
        // A deliberate request to inspect the standings buys reading time.
        deadline=Math.Min(resultsAt+24,Math.Max(deadline,now+8));
    }
    void Finish(){
        int place=order.IndexOf(field[0].run)+1;
        int due=SprintRules.Prize(place,field.Count)*(Circuit?2:1);
        boardMode=0;lowerBoard=false;resultsAt=now;
        phase=Phase.Results;deadline=now+9;nextRun=now+75;
        headline=rolling?"ROLLING CHALLENGE":Title(course).ToUpperInvariant();
        prize=Award(due);
        if(!rolling){
            int time=(int)Math.Floor(1000*field[0].run.finish+.00001);
            bool pb=board.Add(course,time);cached=-1;
            try{board.Write(records);if(pb)headline="PERSONAL BEST";}
            catch(Exception e){Log(e);headline="TIMES NOT SAVED";}
        }
    }
    void Race(Ped me,Vehicle v,bool visible){
        if(phase==Phase.Results && now>=deadline){End("");return;}
        if(phase!=Phase.Results && (v==null || v!=field[0].car)){End("Race cancelled   /   Left the car");return;}
        if(phase==Phase.Grid || phase==Phase.Countdown){
            if(v.Position.DistanceTo(road[0])>5){End("False start");return;}
            if(!visible){End("");return;}
            if(phase==Phase.Grid){Grid(v);return;}
            if(now<deadline){
                double remaining=deadline-now,age=Math.Ceiling(remaining)-remaining;
                float pulse=(float)Math.Max(0,Math.Min(1,Math.Min(age/.09,(.56-age)/.22)));
                if(pulse>0)Text(Math.Ceiling(remaining).ToString(),.263f,1.26f+.13f*pulse,(int)(255*pulse));
                return;
            }
            if(!GridValid()){End("Grid interrupted");return;}
            phase=Phase.Racing;started=lastFrame=now;deadline=now+RaceLimit;
            foreach(Entry r in field){
                if(r.run.slot>0 && (!r.driver.Exists() || !r.car.Exists() || !r.driver.isAlive ||
                   r.car.GetPedOnSeat(VehicleSeat.Driver)!=r.driver)){End("Grid interrupted");return;}
                r.prev=r.car.Position;
                if(r.run.slot>0)Drive(r);
            }
        }
        if(phase==Phase.Racing && lastFrame>deadline){End("Time expired");return;}
        int oldGate=field[0].run.next;
        for(int i=0;i<field.Count;i++){Advance(field[i]);if(phase==Phase.Idle)return;}
        lastFrame=now;
        if(phase==Phase.Racing){
            var us=field[0].run;
            if(now>deadline && (us.finish<0 || us.finish>RaceLimit)){End("Time expired");return;}
            if(us.next!=oldGate && us.finish<0){
                // Compare at the same gate after all entrants have advanced this tick.
                double best=double.MaxValue;
                for(int k=1;k<field.Count;k++){
                    var other=field[k].run;
                    if(!other.retired && other.splits.Count>=oldGate)best=Math.Min(best,other.splits[oldGate-1]);
                }
                double at=us.splits[oldGate-1];
                if(Circuit && oldGate==LapSize)splitLabel="LAP 1    "+SprintRules.Clock(at);
                else if(best==double.MaxValue)splitLabel="FIRST THROUGH    "+SprintRules.Clock(at);
                else splitLabel=(at>best?"+":"-")+Math.Abs(at-best).ToString("0.00",CultureInfo.InvariantCulture)+" s    AT GATE "+oldGate;
                splitUntil=now+(splitLabel.StartsWith("FIRST THROUGH")?1.65:2.2);
            }
        }
        order.Sort(SprintRules.Rank);
        if(phase==Phase.Racing && field[0].run.finish>=0)Finish();
        if(phase==Phase.Results){if(visible)Results();return;}
        if(cops && !heat && now>=policeAt && v.Speed>13){
            policeAt=now+.6;
            foreach(Ped q in World.GetPeds(me.Position,55f)){
                if(q!=null && q.Exists() && q.isAlive && q.PedType==PedType.Cop && Function.Call<bool>("HAS_CHAR_SPOTTED_CHAR",q,me)){
                    Wanted(2);heat=true;Note("LCPD joined the chase");break;
                }
            }
        }
        if(visible)Timing();
    }

    bool RaceCar(Vehicle v){
        if(!v.Model.isCar)return false;
        if(!v.isRequiredForMission)return true;
        // The garage also keeps a script reference to registered cars.
        // Story jobs remain blocked by Frame and other script cars are excluded.
        var owned=AppDomain.CurrentDomain.GetData("VI.Garage.IdOf") as Func<Vehicle,int>;
        return owned!=null && owned(v)>0;
    }
    void Free(Vehicle v,Vector3 pos,bool edge,bool recordsHeld,bool swap){
        if(v==null || Player.WantedLevel>0){offer=-1;loopMeet=-1;return;}
        int near=0;
        for(int i=1;i<Courses.Length;i++)if(pos.DistanceTo(Courses[i][0])<pos.DistanceTo(Courses[near][0]))near=i;
        float dist=pos.DistanceTo(Courses[near][0]);
        bool atStart=dist<33;
        if(!atStart || loopMeet!=near || !circuits)loopMeet=-1;
        if(!atStart && offer<0 && (!rollingEnabled || now<nextOffer || dist>=220 || v.Speed<=9))return;
        if(!RaceCar(v)){offer=-1;return;}
        if(atStart && circuits && swap && v.Speed<2)loopMeet=loopMeet==near?-1:near;
        bool loop=loopMeet==near;
        int selected=loop?near+Courses.Length:near;
        if(atStart && recordsHeld){Records(selected);return;}
        if(now<nextRun){
            if(atStart)Text("Next start in "+(int)Math.Ceiling(nextRun-now)+" s",.81f,.31f,238);
            return;
        }
        if(rollingEnabled && now>=nextOffer && v.Speed>9 && dist<220){
            nextOffer=now+rng.Next(100,245);offer=near;offerUntil=now+25;
        }
        if(offer>=0 && (!rollingEnabled || now>=offerUntil || pos.DistanceTo(Courses[offer][0])>300))offer=-1;
        if(!atStart && offer<0)return;
        string title=atStart?Title(selected).ToUpperInvariant():"ROLLING CHALLENGE";
        if(!edge && Invite(title,atStart,loop,near,v.Speed<2))return;
        if(atStart && circuits)Text((loop?"2 LAPS   "+RouteDistance(2*LapMeters[near]):"SPRINT")+"     /     PgDn or LB + X to switch",.714f,.285f,235);
        Text(title+(loop?"     /     WIN $3,000":"     /     WIN $1,500"),.756f,.352f,245);
        Text("Stop and press J or LB + A"+(atStart?"     /     K or LB + RS for times":""),.795f,.293f,225);
        if(edge && !swap && v.Speed<2)Start(v,atStart?selected:offer,!atStart);
    }
    [StructLayout(LayoutKind.Sequential)]struct State{public uint packet;public ushort buttons;public byte lt,rt;public short lx,ly,rx,ry;}
    [DllImport("xinput9_1_0.dll",EntryPoint="XInputGetState")]static extern uint ReadPad(uint i,out State s);
    int padSlot=-1;double scanAt;
    [DllImport("user32.dll")]static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")]static extern uint GetWindowThreadProcessId(IntPtr h,out uint id);
    readonly uint myPid=(uint)System.Diagnostics.Process.GetCurrentProcess().Id;
    bool Foreground(){
        uint id;
        return GetWindowThreadProcessId(GetForegroundWindow(),out id)!=0 && id==myPid;
    }
    int Buttons(){
        try{
            State s;
            if(padSlot>=0 && ReadPad((uint)padSlot,out s)==0)return s.buttons;
            if(now>=scanAt){
                padSlot=-1;scanAt=now+2;
                for(uint i=0;i<4;i++)if(ReadPad(i,out s)==0){padSlot=(int)i;return s.buttons;}
            }
        }catch(DllNotFoundException){scanAt=double.MaxValue;}
        return 0;
    }
    void Frame(object sender,EventArgs e){
        showCard=false;inkWritten=false;
        if(Function.Call<bool>("IS_PAUSE_MENU_ACTIVE")){ClearRaceUi();lastClock=0;wasJoin=wasSwitch=wasBoard=true;return;}
        try{
            GTA.Native.Pointer gameTime=typeof(int);Function.Call("GET_GAME_TIMER",gameTime);
            int clock=gameTime,delta=unchecked(clock-lastClock);lastClock=clock;
            if(delta>0 && delta<1000)now+=delta*.001;
            if(now>=checkIni){checkIni=now+2;ReadOptions();}
            if(!enabled || !races){if(phase!=Phase.Idle)End("");ClearStarts();return;}
            Ped me=Player.Character;
            if(me==null || !me.Exists() || !me.isAlive || Function.Call<bool>("IS_PLAYER_BEING_ARRESTED") ||
               Function.Call<bool>("GET_MISSION_FLAG") || Function.Call<bool>("IS_SCREEN_FADED_OUT") || Flag("VI.RobActive") ||
               Flag("VI.Arrest") || Flag("VI.Cinema") || Flag("CS.Picker")){
                if(phase!=Phase.Idle)End("");
                offer=-1;ClearStarts();return;
            }
            bool focused=Foreground();
            int pad=focused?Buttons():0;
            if(pad!=0)padHints=true;
            if(focused && (Game.isKeyPressed(Keys.J) || Game.isKeyPressed(Keys.PageDown) ||
                           Game.isKeyPressed(Keys.K) || Game.isKeyPressed(Keys.Delete)))padHints=false;
            bool join=focused && Game.isKeyPressed(Keys.J) || (pad&0x1100)==0x1100;
            bool edge=join && !wasJoin;wasJoin=join;
            bool change=focused && (Game.isKeyPressed(Keys.PageDown) || (pad&0x4100)==0x4100);
            bool swap=change && !wasSwitch;wasSwitch=change;
            bool visible=Player.CanControlCharacter && AppDomain.CurrentDomain.GetData("VI.ModShop.Menu")==null
                         && !Flag("VI.Menu") && !Flag("iFruit.Out");
            bool key=focused && (Game.isKeyPressed(Keys.K) || (pad&0x0180)==0x0180);
            if(phase==Phase.Results && visible && focused && key && !wasBoard && now<deadline && custom)ToggleBoard();
            wasBoard=key || !focused || !visible;
            if(!visible)ClearRaceUi();
            Vehicle v=me.isInVehicle()?me.CurrentVehicle:null;
            if(v!=null && (!v.Exists() || v.GetPedOnSeat(VehicleSeat.Driver)!=me))v=null;
            if(visible && now<noticeUntil)Text(notice,.694f,.32f,240);
            if(phase!=Phase.Idle){
                if(visible && focused && (Game.isKeyPressed(Keys.Delete) || (pad&0x2100)==0x2100)){
                    End(phase==Phase.Results?"":"Race cancelled");return;
                }
                Race(me,v,visible);return;
            }
            if(!visible)return;
            if(markers.Count==0)for(int i=0;i<Courses.Length;i++){
                int h=Mark(Courses[i][0],Runs[i],3);markers.Add(h);
                if(h!=0)Function.Call("CHANGE_BLIP_SPRITE",h,65);
                if(i==Courses.Length-1)AppDomain.CurrentDomain.SetData("VI.RaceStarts",markers.ToArray());
            }
            Free(v,me.Position,edge,focused && (Game.isKeyPressed(Keys.K) || (pad&0x0180)==0x0180),swap);
        }catch(Exception ex){
            End("");ClearStarts();
            if(!failed){failed=true;Log(ex);}
        }finally{
            // The invite shares the race slot. Do not leave a cached message after
            // leaving the meet, entering the times card or switching to countdown.
            if(raceShown && !inkWritten)ClearRaceUi();
        }
    }

    // Native text and flat shapes only. No extra texture handles or streamed art.
    void Panel(float x,float y,float w,float h,int r,int g,int b,int a){
        Function.Call("DRAW_RECT",x,y,w,h,r,g,b,a);
    }
    void Label(string s,float x,float y,float size,bool accent){
        Txt(s,x,y,size,accent?115:255,accent?243:248,accent?216:246,250,true);
        Function.Call("SET_TEXT_CENTRE",false);
    }
    // 1280 x 720 layout units. Existing MM_UI vector batches scale with the HUD.
    sealed class Ink {
        readonly System.Text.StringBuilder s;
        static readonly CultureInfo ci=CultureInfo.InvariantCulture;
        readonly float scaleX=1;
        public Ink(System.Text.StringBuilder outbuf){
            s=outbuf;
            try{
                var res=Game.Resolution;
                if(res.Width>0 && res.Height>0)scaleX=(16f/9f)*res.Height/res.Width;
            }catch{}
        }
        // Keep the centre flash centred. Pin the timing and standings to the right edge.
        float anchor=-1;
        public void Project(float u){anchor=u*1280;}
        public void Unproject(){anchor=-1;}
        float X(float x){if(anchor>=0)return anchor+x*scaleX;return x>=760?1280-(1280-x)*scaleX:640+(x-640)*scaleX;}
        static string F(float n){return n.ToString("0.##",ci);}
        static string RGB(int rgb){return ((rgb>>16)&255)+" "+((rgb>>8)&255)+" "+(rgb&255);}
        public void B(float x,float y,float w,float h,int color,float a=1,float rad=0){
            s.Append("P ").Append(F(X(x))).Append(' ').Append(F(y)).Append(' ').Append(F(w*scaleX)).Append(' ').Append(F(h)).Append(' ').Append(RGB(color)).Append(' ').Append(F(a)).Append(' ').Append(F(rad)).Append('\n');
        }
        public void G(float x,float y,float w,float h,int c1,float a1,int c2,float a2){
            s.Append("G ").Append(F(X(x))).Append(' ').Append(F(y)).Append(' ').Append(F(w*scaleX)).Append(' ').Append(F(h)).Append(' ').Append(RGB(c1)).Append(' ').Append(F(a1)).Append(' ').Append(RGB(c2)).Append(' ').Append(F(a2)).Append('\n');
        }
        // Native outlined text, right-anchored at cap centre. No per-frame bitmaps.
        public void N(float x,float y,float size,int color,string text,float alpha=1){
            s.Append("N ").Append(F(X(x))).Append(' ').Append(F(y)).Append(' ').Append(F(size)).Append(' ')
             .Append(RGB(color)).Append(' ').Append(F(alpha)).Append(" 10 255 255 255 0|").Append(text).Append("|\n");
        }
        public void T(float x,float y,float size,int color,string text,int align=0,float alpha=1){
            s.Append("T ").Append(F(X(x))).Append(' ').Append(F(y)).Append(' ').Append(F(size)).Append(' ').Append(RGB(color)).Append(' ').Append(F(alpha)).Append(' ').Append(align).Append('|').Append(text.Replace('\n',' ')).Append('\n');
        }
    }
    [DllImport("VIMinimap.asi", CallingConvention=CallingConvention.Cdecl, CharSet=CharSet.Ansi)]
    static extern void MM_UI(int slot,string cmds);
    const int raceInk=0x0D121A,raceLight=0xFFFCF6,raceMint=0x85E9CA,racePink=0xFF8CA9,raceDim=0xC1C5CF;
    readonly System.Text.StringBuilder raceBuffer=new System.Text.StringBuilder(3000);
    bool custom=true,raceShown;
    void ClearRaceUi(){
        if(custom && raceShown)try{MM_UI(18,"");}catch{custom=false;}
        raceShown=false;
    }
    static void FinishMark(Ink h,float x,float y,float size,int tint){
        for(int j=0;j<3;j++)for(int i=0;i<5;i++)
            if((i+j)%2==0)h.B(x+i*size,y+j*size,size,size,tint);
    }
    bool SendRace(){
        MM_UI(18,raceBuffer.ToString());raceShown=inkWritten=true;
        AppDomain.CurrentDomain.SetData("VI.RacePresent",Environment.TickCount);
        // VIHud.DrawNotices subtracts 14 and divides by 1.5. Renewal expires after 400ms.
        if(phase!=Phase.Results)AppDomain.CurrentDomain.SetData("VI.NoticeFloor",new int[]{Environment.TickCount,766});
        else AppDomain.CurrentDomain.SetData("VI.RaceResults",Environment.TickCount);
        return true;
    }
    bool Invite(string name,bool fixedMeet,bool loop,int near,bool stopped){
        if(!custom)return false;
        try{
            raceBuffer.Length=0;
            var h=new Ink(raceBuffer);
            const int right=1254;
            bool full=stopped && fixedMeet;
            float top=full?567:612;
            // Bring up the expanded choices only when the car is stationary.
            string mode=loop?"2 LAPS    "+RouteDistance(2*LapMeters[near]):"SPRINT";
            if(!fixedMeet)mode="INVITE    "+Math.Max(1,(int)Math.Ceiling(offerUntil-now))+" s";
            h.N(right,top,14,raceLight,name);
            h.N(right,top+23,10.5f,raceLight,mode+(loop?"     WIN $3,000":"     WIN $1,500"));
            h.N(right,top+48,11,raceMint,!stopped?"Stop to enter":padHints?"Join race    LB + A":"Join race    J");
            if(full){
                if(circuits)h.N(right,top+70,10,raceLight,(loop?"Switch to sprint":"Switch to circuit")+(padHints?"    LB + X":"    PgDn"));
                h.N(right,top+(circuits?92:70),10,raceLight,padHints?"Hold for times    LB + RS":"Hold for times    K");
            }
            return SendRace();
        }catch(Exception){custom=false;return false;}
    }
    int Progress(SprintRules.Run us){
        // Straight-line interpolation between ordered gates is only an estimate.
        // Do not regress when the road bends or show 100% before a valid finish.
        float segment=road[us.next].DistanceTo(road[us.next-1]);
        double part=Math.Max(0,Math.Min(.999,1-us.distance/Math.Max(1f,segment)));
        int value=(int)(100*(us.next-1+part)/(road.Length-1));
        return shownPercent=Math.Max(shownPercent,Math.Min(99,value));
    }
    static int DisplayMs(double seconds){
        return (int)Math.Floor(1000*Math.Max(0,seconds)+.00001);
    }
    static string Milli(double seconds){
        int t=DisplayMs(seconds);
        return string.Format(CultureInfo.InvariantCulture,"{0:00}:{1:00}.{2:000}",t/60000,(t/1000)%60,t%1000);
    }
    double BestLap(SprintRules.Run run){
        if(run.retired || run.splits.Count<LapSize)return -1;
        double first=run.splits[LapSize-1];
        return run.finish<0?first:Math.Min(first,run.finish-first);
    }
    static void RaceNumber(Ink h,float x,float y,float cap,string value){
        // Condensed native glyphs need an explicit border on daytime asphalt.
        const int edge=0x07080C;
        h.T(x-1,y,cap,edge,value,12,.91f);
        h.T(x+1,y,cap,edge,value,12,.91f);
        h.T(x,y-1,cap,edge,value,12,.91f);
        h.T(x,y+1,cap,edge,value,12,.91f);
        h.T(x,y,cap,raceLight,value,12);
    }
    static void Flash(Ink h,string heading,string line,float alpha){
        if(alpha<=0)return;
        h.T(641,121,32,0x07080D,heading,11,.8f*alpha);
        h.T(640,120,32,raceLight,heading,11,alpha);
        h.B(553,148,174,27,raceInk,.81f*alpha,1);
        h.T(640,161.5f,12,raceLight,line,11,alpha);
    }
    static readonly int[] teamColour={0x7BDBB9,0xF08D83,0x82BCE7,0xF5C372};
    static void DriverBadge(Ink h,int slot,float x,float y){
        int paint=teamColour[slot];
        h.B(x-1,y-1,21,21,0x090910,.95f);
        h.B(x,y,19,19,paint,.94f);
        // Different racing silks and a small helmet silhouette for each driver.
        h.B(x+2+slot*3,y,2,19,0xFFFFFF,.36f);
        h.B(x+3,y+3,13,13,0x14141B,1,6.5f);
        h.B(x+6,y+10,10,6,0x14141B,1,2);
        h.B(x+8,y+7.6f,8.8f,3.6f,paint,1,1.6f);
        h.B(x+10,y+8,5,.85f,0xFFFFFF,.86f);
        h.B(x+5,y+8.8f,1.5f,1.5f,0xEEEEEE,.65f,1);
    }
    void ResultKey(Ink h,float y,string label,string key){
        float w=padHints?58:33;
        RaceNumber(h,1246-w,y,13,label);
        h.B(1256-w,y-13,w,26,0x13131B,.94f,6);
        h.B(1258-w,y-11,w-4,22,raceLight,.97f,4);
        h.T(1256-w*.5f,y,10.5f,raceInk,key,11);
    }
    void ResultActions(Ink h,bool board){
        ResultKey(h,657,board?"HIDE SCOREBOARD":"SCOREBOARD",padHints?"LB + RS":"K");
        ResultKey(h,691,"QUIT",padHints?"LB + B":"DEL");
    }
    void PlaceBoard(Ink h){
        const int x=779,w=477;
        if(PopupActive())lowerBoard=true;
        int y=lowerBoard?346:182;
        int end=y+75+order.Count*34;
        bool pending=false;
        for(int i=0;i<order.Count;i++)if(!order[i].retired && order[i].finish<0)pending=true;
        h.B(x-1,y-1,w+2,end-y+39,0x101018,.53f);
        h.B(x,y,w,42,0x171723,.91f);
        h.G(x,y+42,w,end-y-42,0x171822,.49f,0x24232F,.34f);
        h.T(x+13,y+21,16,raceLight,rolling?"ROLLING CHALLENGE":Title(course).ToUpperInvariant(),10);
        h.T(x+w-14,y+21,12,0xCDCCD0,Circuit?"CIRCUIT   /   2 LAPS":"STREET SPRINT",12,.8f);
        h.T(x+22,y+59,12,raceLight,"RACERS",10);
        int gapX=x+(Circuit?225:338);
        int quickest=int.MaxValue;
        if(Circuit){
            h.T(x+338,y+59,12,raceLight,"BEST LAP",12);
            for(int i=0;i<order.Count;i++){
                double lap=BestLap(order[i]);
                if(lap>=0)quickest=Math.Min(quickest,DisplayMs(lap));
            }
        }
        h.T(gapX,y+59,12,raceLight,"GAP",12);
        h.T(x+w-27,y+59,12,raceLight,"RACE TIME",12);
        for(int i=0;i<order.Count;i++){
            var run=order[i];
            bool you=run.slot==0;
            int ry=y+75+34*i;
            if(you){
                h.B(x+10,ry,w-20,34,raceLight,.38f);
                h.B(x+11,ry+1,w-22,32,0x181923,.39f);
            }else if(i>0 && order[i-1].slot!=0)h.B(x+10,ry,w-20,.74f,raceLight,.34f);
            h.T(x+28,ry+17,12,raceLight,(i+1).ToString(),11);
            DriverBadge(h,run.slot,x+43,ry+7.5f);
            h.T(x+69,ry+17,12.2f,raceLight,Callsigns[run.slot],10);
            if(Circuit){
                double lap=BestLap(run);
                h.T(x+338,ry+17,12.2f,lap>=0 && DisplayMs(lap)==quickest?raceMint:raceLight,
                    lap>=0?Milli(lap):"--:--.---",12);
            }
            if(i==0 && run.finish>=0)FinishMark(h,gapX-19,ry+11,3.8f,raceLight);
            else if(run.finish>=0 && order[0].finish>=0){
                // Subtract visible milliseconds so all three columns reconcile.
                int behind=DisplayMs(run.finish)-DisplayMs(order[0].finish);
                string gap=behind==0 && run.finish>order[0].finish?"<0.001":"+"+(behind/1000.0).ToString("0.000",CultureInfo.InvariantCulture);
                h.T(gapX,ry+17,12.2f,raceLight,gap,12);
            }
            string t=run.retired?"DNF":run.finish>=0?Milli(run.finish):"GATE "+run.next;
            h.T(x+w-27,ry+17,12.2f,run.finish>=0?raceLight:raceDim,t,12);
        }
        h.B(x,end,w,37,0x171723,.87f);
        bool pb=headline=="PERSONAL BEST",error=headline=="TIMES NOT SAVED";
        h.T(x+15,end+18.5f,10.5f,raceDim,pending?"LIVE STANDINGS":"FINAL STANDINGS",10);
        if(payoutIssue!="")h.T(x+238,end+18.5f,10.5f,racePink,payoutIssue,11);
        else if(pb||error)h.T(x+238,end+18.5f,10.5f,error?racePink:raceMint,headline,11);
        h.T(x+w-15,end+18.5f,13.5f,prize>0?raceMint:raceLight,(prize>0?"+$":"$")+prize.ToString("N0",CultureInfo.InvariantCulture),12);
    }
    static string RouteDistance(double meters){
        meters=Math.Max(0,meters);
        return meters<160.9344?(meters*3.28084).ToString("0",CultureInfo.InvariantCulture)+" ft":
            (meters/1609.344).ToString("0.00",CultureInfo.InvariantCulture)+" mi";
    }
    // Projection returns normalized screen coordinates. Keep the waypoint on
    // this world point, independent of the safe edge used by the timing stack.
    bool GateBeacon(Ink h,SprintRules.Run us){
        if(!projectGate || us.distance>=290 || us.distance<=21 || us.next>=road.Length)return false;
        float a,b;
        try{
            Vector3 g=road[us.next];
            GTA.Native.Pointer x=typeof(float),py=typeof(float),vp=typeof(int);
            Function.Call("GET_GAME_VIEWPORT_ID",vp);
            Function.Call("GET_VIEWPORT_POSITION_OF_COORD",g.X,g.Y,g.Z+.65f,(int)vp,x,py);
            // GTA IV CE returns back-buffer pixels for the game viewport.
            // Compare against the HUD safe area only after normalizing.
            var viewport=Game.Resolution;
            if(viewport.Width<=0 || viewport.Height<=0)return false;
            a=(float)x/viewport.Width;
            b=(float)py/viewport.Height;
        }catch(Exception ex){projectGate=false;Log(ex);return false;}
        if(!(a>.065f && a<.935f && b>.2f && b<.78f))return false;
        if(a>.76f && b>.665f || a<.23f && b>.645f)return false;
        bool finish=us.next==road.Length-1;
        float meters=(float)us.distance;
        float fade=Math.Min(1,(meters-21)/13)*Math.Min(1,(290-meters)/22);
        float foot=b*720;
        float y=Math.Max(74,foot-Math.Min(178,93+5300/meters));
        if(a>.80f && y<155 || a<.225f && y<130)return false;
        // This origin lasts only for the waypoint; timing remains edge aligned.
        h.Project(a);
        try{
            int pink=0xFF609F;
            if(finish && meters<85){
                float w=Math.Min(290,10500/meters);
                float alpha=fade*Math.Min(1,(85-meters)/22);
                for(int i=0;i<7;i++){
                    float width=w*(1-.048f*i);
                    float height=39-i*5;
                    h.B(-width/2,foot-height,width,height+1,pink,(.033f+.011f*i)*alpha,Math.Min(10,height*.5f));
                }
            }
            float stem=foot-y-28;
            if(stem>1){
                float beam=finish?5.4f:3f;
                h.B(-beam,y+28,beam*2,stem,pink,.17f*fade,2);
                float core=finish?2.9f:1.45f;
                h.B(-core,y+28,core*2,stem,pink,.72f*fade,1);
            }
            // Show a chequered flag only at the finish. A tiny painted
            // outline separates the stem and caption from sunset and concrete.
            if(finish){
                h.B(-10,y-10,20,20,0x201622,.95f*fade,4);
                h.B(-8.7f,y-8.7f,17.4f,17.4f,pink,fade,3);
                h.B(-6.3f,y-4.9f,12.6f,9.8f,0x201622,fade,1);
                for(int row=0;row<3;row++)for(int cell=row%2;cell<4;cell+=2)
                    h.B(-6f+cell*3,y-4.5f+row*3,3,3,pink,fade);
            }else{
                h.B(-6.6f,y-6.6f,13.2f,13.2f,0x201622,.96f*fade,6.6f);
                h.B(-5.1f,y-5.1f,10.2f,10.2f,pink,fade,5.1f);
            }
            string label=RouteDistance(meters);
            for(int i=0;i<4;i++)h.T(i==0?-.78f:i==1?.78f:0,y+19+(i==2?-.78f:i==3?.78f:0),10,0x16141F,label,11,.92f*fade);
            h.T(0,y+19,10,raceLight,label,11,fade);
        }finally{h.Unproject();}
        return fade>.4f;
    }
    bool RaceHud(bool results){
        if(!custom)return false;
        try{
            raceBuffer.Length=0;
            var h=new Ink(raceBuffer);
            if(results){
                double age=now-resultsAt;
                int place=order.IndexOf(field[0].run)+1;
                string ordinal=place==1?"1ST":place==2?"2ND":place==3?"3RD":"4TH";
                float a=(float)Math.Min(1,Math.Min(age/.14,(2.6-age)/.38));
                bool board=ShowBoard();
                if(!board && boardMode==0)Flash(h,ordinal,prize==0 && payoutIssue!=""?payoutIssue:"WINNINGS   $"+prize.ToString("N0",CultureInfo.InvariantCulture),a);
                if(board)PlaceBoard(h);
                if(age>=2.65 || boardMode!=0)ResultActions(h,board);
            }
            else{
                // Supplied walkthrough P3 02:52:55 and 02:54:55. Keep three
                // right-aligned readings clear of the centre and below notices.
                var us=field[0].run;
                int pos=order.IndexOf(us)+1;
                int right=1257;
                RaceNumber(h,right-70,588,16.2f,Circuit?"LAP":"PROGRESS");
                h.B(right-57,574,57,28,0x181724,.89f,1);
                string mode=Circuit?((us.next-1)/LapSize+1)+" / 2":Progress(us)+"%";
                h.T(right-28.5f,588,14.7f,raceLight,mode,11);
                h.B(right-87,610,88,44,0x090813,.45f,1);
                h.B(right-86,611,86,42,0x191623,.68f,1);
                for(int row=0;row<2;row++)for(int col=row;col<4;col+=2)
                    h.B(right-86+col*21,611+row*21,21,21,raceLight,.085f);
                h.B(right-3,611,3,42,0xFF68A6);
                h.T(right-65,632,22.4f,raceLight,pos.ToString(),11);
                h.T(right-44,632,24,raceDim,"/",11);
                h.T(right-24,632,22.4f,raceDim,order.Count.ToString(),11);
                RaceNumber(h,right-3,681,26.9f,Milli(now-started));
                if(now<splitUntil && Circuit && splitLabel.StartsWith("LAP 1") && us.splits.Count>=LapSize)
                    Flash(h,"FINAL LAP",Milli(us.splits[LapSize-1]),(float)Math.Min(1,(splitUntil-now)/.35));
                else if(now<splitUntil){
                    float alpha=(float)Math.Min(1,(splitUntil-now)/.35);
                    h.N(right,526,9.6f,splitLabel.StartsWith("+")?racePink:raceMint,splitLabel,alpha);
                }
                bool marked=GateBeacon(h,us);
                if(us.distance<120 || us.next==road.Length-1 || !marked){
                    string toGo=(us.next==road.Length-1?"FINISH":"GATE  "+us.next+" / "+(road.Length-1))+(marked?"":"     "+RouteDistance(us.distance));
                    // Keep a distance when the waypoint leaves the camera.
                    h.N(right,552,10.1f,raceLight,toGo,marked?.86f:.98f);
                }
            }
            return SendRace();
        }catch(Exception){custom=false;return false;}
    }

    void Timing(){
        var us=field[0].run;
        int pos=order.IndexOf(us)+1;
        Function.Call("SET_TEXT_RENDER_ID",ScreenRid());
        if(!RaceHud(false)){
        Panel(.885f,.861f,.170f,.118f,12,17,26,194);
        Panel(.802f,.861f,.003f,.118f,255,131,165,232);
        Label("POS   "+pos+" / "+order.Count,.847f,.813f,.29f,true);
        Label(SprintRules.Clock(now-started),.925f,.81f,.333f,false);
        Label((us.next==road.Length-1?"FINISH":"GATE "+us.next+" / "+(road.Length-1))+"     "+RouteDistance(us.distance),
              .885f,.855f,.296f,false);
        if(Circuit || now<splitUntil){
            Panel(.885f,.774f,.170f,.046f,12,17,26,198);
            Label(now<splitUntil?splitLabel:"LAP  "+((us.next-1)/LapSize+1)+" / 2      "+Title(course).ToUpperInvariant(),.885f,.76f,.237f,true);
        }
        float f=(float)(us.next-1)/(road.Length-1);
        Panel(.886f,.906f,.142f,.004f,245,245,245,70);
        if(f>0)Panel(.815f+.071f*f,.906f,.142f*f,.004f,115,243,216,245);
        }
        if(now-started<1.32)Text("GO!",.264f,1.21f,(int)(255*Math.Min(1,(1.32-(now-started))/.45)));
        if(deadline-now<15)Text("Time left   "+(int)Math.Ceiling(deadline-now)+" s",.75f,.34f,244);
        if(!custom && us.distance<175 && projectGate)try{
            Vector3 g=road[us.next];
            GTA.Native.Pointer x=typeof(float),y=typeof(float),vp=typeof(int);
            Function.Call("GET_GAME_VIEWPORT_ID",vp);
            Function.Call("GET_VIEWPORT_POSITION_OF_COORD",g.X,g.Y,g.Z+3.2f,(int)vp,x,y);
            var viewport=Game.Resolution;
            if(viewport.Width<=0 || viewport.Height<=0)return;
            float a=(float)x/viewport.Width,b=(float)y/viewport.Height;
            if(a>.035f && a<.965f && b>.1f && b<.77f){
                // Compact projected marker. The race route owns turn direction.
                // The world coordinate is the road surface. A vertical marker
                // extends upward from it and fades as the car enters the gate.
                float length=(float)Math.Min(.105,8/Math.Max(1,us.distance));
                float fade=(float)Math.Min(1,Math.Max(0,(us.distance-21)/22));
                float ty=Math.Max(.07f,b-length);
                Panel(a,(ty+b)*.5f,.0024f,b-ty,253,91,154,(int)(156*fade));
                Panel(a,ty,.010f,.0178f,20,14,25,(int)(214*fade));
                Panel(a,ty,.007f,.0125f,255,105,162,(int)(255*fade));
            }
        }catch(Exception ex){projectGate=false;Log(ex);}
    }
    bool projectGate=true;
    void Sheet(string title,int rows){
        Function.Call("SET_TEXT_RENDER_ID",ScreenRid());
        float h=.132f+.038f*rows;
        Panel(.5f,.137f+h/2,.292f,h,12,17,26,215);
        Panel(.5f,.137f,.292f,.003f,255,131,165,249);
        Label(title,.5f,.153f,.33f,true);
        Panel(.5f,.203f,.25f,.0015f,255,255,255,88);
    }
    GTA.Texture boardTexture;
    bool showCard,cardError;
    int cached=-1;
    void CardFrame(object sender,GTA.GraphicsEventArgs e){
        if(!showCard || boardTexture==null || cardError)return;
        var g=e.Graphics;var prior=g.Scaling;
        try{
            var size=Game.Resolution;
            float k=Math.Min(size.Width/1920f,size.Height/1080f);
            if(k<=0)return;
            g.Scaling=GTA.FontScaling.Pixel;
            g.DrawSprite(boardTexture,size.Width*.5f,size.Height*.456f,702*k,366.6f*k,0f,System.Drawing.Color.White);
        }catch(Exception ex){cardError=true;Log(ex);}
        finally{g.Scaling=prior;}
    }
    bool CoursePreview(int id){
        if(cardError)return false;
        try{
            if(cached!=id || boardTexture==null){
                byte[] bytes=LibertySeries.CourseCard.Render(id,Title(id),board.times[id],circuits);
                var next=new GTA.Texture(bytes);var old=boardTexture;
                boardTexture=next;cached=id;
                if(old!=null)old.Dispose();
            }
            showCard=true;
            return true;
        }catch(Exception ex){cardError=true;Log(ex);return false;}
    }
    void Records(int id){
        if(CoursePreview(id))return;
        var times=board.times[id];Sheet(Title(id).ToUpperInvariant(),5);
        for(int i=0;i<5;i++){
            Label((i+1).ToString(),.4f,.212f+i*.038f,.28f,false);
            Label(i<times.Count?SprintRules.Clock(times[i]*.001):"--:--.--",.559f,.212f+i*.038f,.3f,i==0);
        }
        Label("YOUR FIVE FASTEST RUNS",.5f,.414f,.27f,true);
    }
    void Results(){
        if(RaceHud(true))return;
        Sheet(headline,order.Count);
        for(int i=0;i<order.Count;i++){
            var run=order[i];
            string result=run.retired?"DNF":run.finish>=0?SprintRules.Clock(run.finish):"GATE "+run.next;
            float y=.212f+i*.038f;
            bool you=run.slot==0;
            Label((i+1).ToString(),.384f,y,.285f,you);
            Label(Callsigns[run.slot],.454f,y,.285f,you);
            Label(result,.578f,y,.285f,you);
        }
        Label(prize>0?"CASH    +$"+prize.ToString("N0",CultureInfo.InvariantCulture):payoutIssue!=""?payoutIssue:"NO PAYOUT",
              .5f,.224f+order.Count*.038f,.305f,true);
    }
    void Text(string s,float y,float size,int a){
        Function.Call("SET_TEXT_RENDER_ID",ScreenRid());
        Txt(s,.501f,y+.002f,size,12,13,20,a*3/4,true);
        Txt(s,.5f,y,size,250,245,234,a,true);
        Function.Call("SET_TEXT_CENTRE",false);
    }
    static int ridPtr = -1, ridLast = -1;
    // The optional legacy text fallback runs in GTA IV CE only. An unloaded
    // viewport can become invalid during a scene transition. Use checked reads
    // of our own process and keep the previous render target when unavailable.
    [DllImport("kernel32.dll",EntryPoint="ReadProcessMemory")]
    static extern bool ReadLocal(IntPtr process,IntPtr address,out int value,UIntPtr size,out UIntPtr read);
    static bool ReadRenderWord(int address,out int value){
        UIntPtr got;
        value=0;
        return (uint)address>=65536U && ReadLocal(new IntPtr(-1),new IntPtr(address),out value,new UIntPtr(4u),out got) && got.ToUInt64()==4;
    }
    static int ScreenRid(){
        int fallback=ridLast>=0?ridLast:8;
        try {
            if(ridPtr==-1){
                ridPtr=0;
                if(IntPtr.Size!=4)return fallback;
                using(System.Diagnostics.Process process=System.Diagnostics.Process.GetCurrentProcess()){
                    var image=process.MainModule;
                    if(image==null || !String.Equals(image.ModuleName,"GTAIV.exe",StringComparison.OrdinalIgnoreCase) ||
                       image.ModuleMemorySize<0xD8D808)return fallback;
                    int b=image.BaseAddress.ToInt32(),code,target;
                    if(ReadRenderWord(b+0x78286E,out code) && (code&255)==0xA1 &&
                       ReadRenderWord(b+0x78286F,out target) && target==b+0xD8D804)ridPtr=target;
                }
            }
            int vp,id;
            if(ridPtr==0 || !ReadRenderWord(ridPtr,out vp) || (uint)vp<65536U || (uint)vp>0xFFFFFABC ||
                !ReadRenderWord(vp+0x540,out id) || id<0 || id>255)return fallback;
            return ridLast=id;
        } catch { ridPtr=0;return fallback; }
    }

    void Txt(string s, float x, float y, float sc, int r, int g, int b, int a) { Txt(s, x, y, sc, r, g, b, a, false); }
    void Txt(string s, float x, float y, float sc, int r, int g, int b, int a, bool centre)
    {
        if (a <= 0) return;
        Function.Call("SET_TEXT_FONT", 0); Function.Call("SET_TEXT_SCALE", sc, sc); Function.Call("SET_TEXT_COLOUR", r, g, b, Math.Min(255, a));
        Function.Call("SET_TEXT_CENTRE", centre); Function.Call("SET_TEXT_DROPSHADOW", false, 0, 0, 0, 0); Function.Call("SET_TEXT_WRAP", 0.0f, 1.0f);
        Function.Call("DISPLAY_TEXT_WITH_LITERAL_STRING", x, y, "STRING", s);
    }


}
#endif


// The offline road compiler reads VIMR, follows legal directed edges and projects onto a north-up panel.
// Local streets are compressed into the script to keep the optional minimap independent.
namespace LibertySeries {
 using System.Drawing;
 using System.Drawing.Drawing2D;
 using System.Drawing.Imaging;
 using System.Drawing.Text;
 using System.IO.Compression;
 internal static class CourseCard {
    static readonly string[] maps={
"H4sIAAAAAAAC/0WaCZyP9fbHz3l+8xsjQ8ZaQ5asQ9l3BiNkiZoQYyvL2NcR45JtpKz3UulWUiRS6pYWqVQky+SKdNHVv1u3rn0fpRDP/33O73e7L6/P/M73fL/f5/k+Zz/PIy0h1OGyQFrpYrAULHc0AQ3BnaAGqKpPSWVQQZ+UcuAWfUJKgxSQDBJ1mYj+Ra7KEvlZFsl5rnlS5stP8ph8B46Aw+Ag+ArsA38H+WAH2AY+Bh+ATeAdeVQ2yhx5U2bJGzJdXpWZsl5my1rJk9UyT1Zy7WdkoTzB/ZbIUkZPylxZzoqnWb0SrAIvgbVgPXgN2JXeAm+D98BmeUQ+Atsdk8BEMA5kg4EgC/QE98oesB8cBEeku/xLuvF098hx6SJnpJNckI7yi7SXK5IhN6S1BNpSCmkzKaoNpJTWkbKgPKgMaoA7ta40Ai2h79I7pZveIb00TfprDRms1WSE3i5jtZIUcu2YZE0i9mR2IruyzUb8eReAHBD4yJ4mRr0l98cpk0yMegJJJsqd0pt79ufeD4Ih0MO0tkzQ4j5TE9QA1aSPVpZ+WpGVt4Fy0LdKXy0rWeAB0EtvkR5c4XZtLMU4U7IW8iu0BvdKT+0j9+uDcp8Ok+46FhSO3/l+cC937Ky1pCNoB90GCbTSetJYEyRXR0oOGAiyQMQ5uToU9ONJYqOcOH+GjpDZ/BZi/yyuNVPag87gXtADZIEEn20CVQakgKhzMvRh6aTZrB/C7wCubtw7dBXUWXkcrI9TxfXxOLUdROOzM8A0kAOymd8hxbHXonFqu1TglEbtlJtkF7sSfbQX7JMU+VJSQXm8oYIUli/kaviZ/BZ+IpfDj+Tn8AMpCDfLhfB9ORtuklPhe/JTmOCrDsn18F9yIzzPb+CcL+VcmOSU3eVrScIDS2GbpbHNsthmWQnlFs5i3jQFv8jBPxJ8ZD5m1mV+FzhnuqyLU+Z3hWUrmt6M9jdiL+uwl5dkqK4GT2M3T4FlIMFX7cGS98o9+pV01ahz3kcDG+G+jnQ3oO2Ic3fKAN3N1SJiK/8hXfQQiProABZzgPkD8hAYwpWNuw8/2YP+9uA7ATosow1AjCqj6X9QBRKjLovNXpYCopPxjPof74Tx47x/g+/lEjiDXx8Dga+8LOkao74CEWmu+UTFfPw3HwnbqA1oB7qD+zlZgnOb6+dgLVgVX9eM0zfjKk31IChgndlXdVAGpIBCzmkA2oD2oDvoAbLcEm32dt3k9peNJrPj1PegiFNn5CHwgJyWHmg+k+fIlB+JAD9IL5DlKw+AKLuvh2YLSXhvWby6Eog416zpAnYU+KiSXo9ToZwJC2HLNbDZGlz9duR2u/wuVfD4Gpw/DRux2U1gg1SXF8Az0Esljfhcm9hcFx9pwJlt1Xapg+xjVAUstoJb/z6pyPkqcT6TZG/dTqT5BAvYJNP0BSRm3O7Ir6v+C0syjRqnL5ItIk+inaVEl79oMrgZpDAuJcu0jDxPHFvJKV8gzrygTfELW/00VvUs9va8Jsoadr6iReRVcBwk+Irn9JdwhRaEz+vZMLZnsYos1DB8XG+Es5DNdJALxrmcbN1KPRZGnFqmp8PH9EQY9dFqPRdu4Hcz3M9AICbbSlpMYlSGXyHGO4aHZzgvym8KSJUYpwvoC4b46tiaE2FZGednSOC3ECgBjHcrGaKcjCFyj9YKMpJsMYycYjmmtTbBspsQ55qSf5pjoa2wznSQAbqAnuABMIA4Ni5+xyH4wmDONFiT0EoRfLcYOSEFDZREW2Ww1bLE21vRj503dqafw7F6MRyjZ5DKPmzmCDjqnmejffIruIZ3F8E3iruXReMzJ8Fx8B9s41ukZNx8Ma1/5f5oMcCoPe7Re7xSuZOTGbUHq8zHOvO5fj4+kS+nwFGi73fEYFvxlaMx1pRB3Ongsedb8D04SiY4B5Lgp2tHLQdu0fZElIx4zGmgUa2viuXYiq7aSntoC+0Hhjk6ogeb6aB3axcdworh/I4G47WTPowl2WxbkAYSpYn0l4YyQOrJg3jGQ+TIQfjMECzVZppJX2khfaQlvt0KX07Hv1vj23cxG/EVLdjTTUbHRw1Zewd+n4wXZumraPwd4ukH6GUrceVz4tVOnnq3tEVObYjVbZBCa/0Bi4j4jhWSqX/Fw2L7nyXqL0fPM4jHU8nHU8DD6D4HG5iALYwnPo+VbB2FhUV9xypWrJXh3HksMX8C2jFvzdRL2JJRnfQK0k1AKkX1Xi2lvTRVx2htnaj1dLI20VxkMhXpTEXmuUgw4rvuAvVBikeDOfoMvvyovKRzZC1nW69/ktd0svyNanajPiTvUiVsxoK3aA/Zqpmyg2rk79pdDmo3+RZE/CozyGGz9WWs1UZTefJcMlquLsHKvvWVHf6gHkAbRv0IjnOl03qfnOfqBdpLftEs+Z3apBgRrjDVUHGqmxJUUSW1OrVfealNFVUPuh6+V5v5itR9qdqQuNmQqsn2BL6zCRE5RtUjZwXSGQ/sLHXx7BiVCfqAh7GvznFvbUY+aQisbmpA/mhOhZnos/fA7QX64N9Z+HkWGg9kLFFgLLVVjJoN/strhaRnx3P5MpnMVWb7isGgP3Lup3n4+qNo2M5Tl7vXpc6rAyr7Wetyssp+tcpczfJljIr1FGV9ZKdLZ6413UNbZNMOtAddyUPdQG/QDwwAD7LuIdYNQo6DkdVg5DJIFF5IbX6dKrgAK78AzpMz/te3VI33Jsl6U5ybgVY7uE0/gRcspTpZDBZCz8ffH5W7eaL/9jGxfuUwOcU4S8ACavjH0NMczjGTs07n6jmcbayjODjM/W3PbJADjDOcXBaJdz3vyCteWWXx/Fk8W2GnBoLB6G8oGI7ux6DH8egwB+SCQr6qM6hHfK6BzG5HZrchs1uRWeBXyuL0Ead6gAZevVqFnIu9Jjg1Ef2PQfcj+U10vl17BpgDniIDbAARn9ng6OrXNj0v4bmM6qXzqN8eQ1YLOI95h1XPxXU98zHqT2AKGO/yCHzuBpVjglPF9W/gc5DPnPGPe01t1HV5CsrG2329UUepIY7SvRyVd71isLl3mItR/+vRElz3mXIOnAYniDDG6SYXpSt9aFsspg25JR0ttgTWnzRiXJv+qQhPdBNxsRhVRILvzaSfu48qyfq7wDl9QTTe7x3iigew8i+lA7kkwbm94falIxwIEpx/FzmmjXxKnH4f/RknnUq/DpmqNhV5Gutqsqc6GS3ia5rS8dYCgY/qy5/9OlVBeZBKL1kkzrFon0ku6CGmLeNkSDViRTVOaKtaU6Wl0zm0pmtoI+fDxDi3KNmkKPdI5s5JQOGabRIXud4WnmwzXey7PN2bYAP0OuS3Bkm8JCPAzb56JL2vjXIcz4PZ9MsjwTCZLEOp7frSLfSm8+wJMqHbw2vBSc+RH6yG3ydWP9joHJEkEqfGg0lUX8Y7R2Y6T4y6QEa6SDay6jvNc2RH0Mt39yP79oMqx99yOoWMY1QZRy+QCbrGuVVBdVBD+7K/D/ecRQaeod11lE4gOttoNjl6NrlmtrbUR8jrU8lDOVqNXaX0Ab2ZvH4T14zofeSs+/U4He0P9L3f4Lu7ZBAV6nDdIo+RO9boIirIx+V1nStv4hFvkys3kRM3kxU+ImJ9gmdu077yOZ64iyi3F0/7muj8I7//AcfhnWLuDB57TgfKrzoavdoJZ3GG6TpA/6SDOdl4743v5sm7KPlX+5Mxo84Zr92oMDKpPrK0t07ybqhAaoKIU9YDRfG/RM+i9fVnospv4LpYJXMHz5jgM7Xiu2rypIHvKK9m70YJuEa9fpRqrJDzrROqqV/66gr6b+T+A9Hpe85us+XweetZqoM0+sCIR4cUni2FfjvJR7eCOjqG2DWa3mokyPY4luJx0talkGVLkHFLUZmW0bs9+pUk+xTHt5OJilFfZR3RDRkFJhJTJnvkWuUxLNcxH+TxHDHuevAaeIMzHfC3Pdn+lifBR/tlDBiPp07wWJdGvLjD75PGCWqSS9PIHdWJq+XYYXPH8MrDVGj5+HHgnCStz5yN34b/pDSSPO9/jEPPCGXjH8IGcSoP3w787ySQ5NQTeNBG/Jiajau3JRpZJKvn75MS/3irZG+Q7O2RvTWyd0KFfcbeO9l7KHsvZe+pLIbZ+6vtjtassvvM48oL8NXFRJQXiW5rpAv+f4+/OfqYu0V91QhpToXZSvqBC2Er9tqcXcU6uT3gS7AfHKLy/Ik4d4pIk+irVhH5VjFaS3f3Kl3eG/xGxCJUWzkdtpPjdDI2ak6HWcyzj+Wjt8C7xOvNZL8d6DgfXe8B/yQDfovuvyULWnV2VDvKCWwiwXe+Cd7GSt7RTsgym9qzIJyA3xs1ikw4htya5KOFSGoN3vseVewu8ts/0Oc31AffUScE3gOeoPuLUddA4OMT3psZdZbO5iK4pL8SaU3qOVoRf72NrrMCWbUiVWlVfMRmzEom02nPpQZaxu9z9EevsCJKFKglh7Cn7+lOj6G9a+wNnJsPYtRldJngHbp1i+WpyouDGKc2sG6rGx2v9eln6NOPhxGnIvRcxYC9xakP0vzNT31idX26i/rc3UYWo4eBIWAwWi7kK6fT2z+Cnh4hC80kC81Hl4vJHIHPzgdlfZwnV8NZ5Jzp8muYK5fDHDAOepRcCYfJtXCo3Aip2LCdBDqbJPJkEVCM+5cHtYB1Ok39zg/hJQOxhIFYZLJf/Unu+jS7nqNne5Gd9k7tVei1nHKVCL3GtXC5nAqfEOu5rcccoyfDUXo8PsrRU+Fk15jFqyPk4MPA/hVzzjGy8TF4x5g7RtV3zN/9nPb+1N4OnZRf+L3B+AZdqOiPEtGivn8/O/fJN96ZWk+5Vf6PTHpEPsT+P2DmI2LkJ8xslZ34rr3ti+3ai5/sZm4nczt8ZjvrtrPH6psP43XiK/I3YP9WUe+sJCc/i+Q/8zcHx8KoUwd5tsPgG574CE+cKHcT8yzntkNrbUF9MnQdmYOmbOY+rD4T3fdEylZB9KSa6IX0e1GL9ECuPZBpL2TaW34P+6HFB6UgHIJXDpez4Rj8dCJyngJmYllzwFx4j8tPWJddvbvMQKbWsdbiHrWwqDRiRk2icU0iaRrVmlU2jWQJ8WMxp1tENbOYuLSU3c9gG7YzDUsoTq1Rnpq9uFg3OU9GULMPJU4P1E+pb3dh5/ulI91qO3r1Nt6xnpEWZLHm9OPNtAS9d0XqhUZkw8CvcDQcib+bT/9I/3iW2uIK+6LaRlPI+bfRXzbQe7SkrzhCdftPuoJvpLseIsd/Ta3xFXfeT4T4kti6h3olH2wDn3KqLeBD+t5NnPJtGe2d7ptieddy9w0dhr8ZdZ1uWYJcZGzdXTPycAa2lUFczpCzRNDTeN5pNHKG+fNoTPD3iPd/sW7QKpc0Mnohp+pQmdQF9UAD0ITaphmziV5F1gTVqeeqySbqw3elCjVdUZ9JwyarY2upsk1ukc+kDLZXgshdAmsthW2mYtFWlZajcr5NLhMdbK/poiL1eWV8MQ1EnFsBlCKrBWJvnPfLCTzMqB3YxTY5GX5CDErwbDsL5NE95lERRZxj7+zH6yTLdPDm6vQ4NY9VEaQ9QGfqGJ1HZZPgI9Ol6agf1U9s3qg5VD2FxSrKvWjmCzRkb5J3UpFtI6ZvRfNb0chW+uTAV+2Dk+xfPpbgEfOxvzlElZlEkBn+jWgd9BqZKytkIXa5FCr2lcSi8DtaxaO1xfMt9PW76d0jPmPUf+jZEv3vWTLVz3QaV8hQ16lQNLibZ7MZDew9jeU3tBw2IYPGRg2RVQ1kVcTfsedxinmcYj6n+gvespyRfbWx71r2ncu+edm6iH/pyMOy5lI5Jfloro6Qx8EiuH8myz2pE2S5Tpan6csCqvlq9Na3IT+j2oMOjAJ8rRraqBanRpBbAsv2OhxEnJqExwz3twbD8Y5JIOLUcLxxEvVwFKvoSZ3RA/SjJjL09L2jmB/MusF+zVFQo6AmEicn0gfFqJEgQmxYSb+8jrhhXxxsNAUEMlVW02W8wgqj5spr6OotRlvkdfA+UfT9+OgLx8vsOcnfk4wiTl10vI4tn0S6F0EBmj/pyBP7ZjKI/YNYbdQXRIwtIOBvLhXa1Di1RWb7ijywiNEi35kHNdfPO47zjuMe4/xfbvzfLKrHWcw/BhYRUyNOLSHKLiPKBuxpDO74g2oDtRDPXYhvxag8ni9K5O+tq5HpGmS7Avu3cYRrtNVl6OdZEPjoWRBhdX2oNObS4NtoGbBa/LewqkOh1cdRoudvYUeHQquPo3jKb2ROg0Krj6NylSwfUYPSAaiPA1Eio+oOIrhRN4FkRqVBgJYvg7NxagfdeODfWi7SxUWcugauMrLrnAWX4Rt1k+My/INU3AclVWPULqr+KDtL6FVGV+EXOErALUFET3WkkgcMKf72vBl9UjPtTMTP8H8mr2r8VlOzcaPqOJrDtzdNpenBIk4lO0YxagivlfYBgziTjRo51ROqv683qie8Ac5vz9/2zjeqG+jOyNang8a+Pp21hsbwJxHpJxFZIk49AqaTA9AfseM5bQnfqJccNlrH3zcdDVllo1fiVCa8zDi1jm4z4GqZXDWTXUZNhzfJ+ZN0HKOxfs9xIJtRtvMXQM13/gKwjNEyP/s0nnWan30amMvZzf4HsKoXiDg1gLU94+tXsH6Fr18BXmbuZey5Gn/T4DQCdbFqGwfSGItpjPVEnGoN0onsppEV6OB57Muo0qxNdphP/1Uvhs/oiXA1FdCL1Pk2jsoStL5Mr4fPqhABk3xs1jOCLJGtMeqQf3X8FI/aSZ7fJvfCt9GHnDNKFJpIVzhaN5LPN1C32zggHheiFklin1F/pgZ/GkQ571yqj2lUF9M491wfRznhIpDHiQ3T6MWmcQrjllaLH615isb+5Eal82z27edBLQtiVEVyeoC999aSzjPqVucV4POXsOyIU9ccNkr1CsiQwSobpTqFvKme60qMWkltEMh79GWrpV6c+oDqIyAal9CJ+JW9icIvPC+0IVI08VwxlLp1LHWCxdhR+PBIsbgzhew5xePVLHLnLO+5GoPaplNiaivpLybbInSCpTyeVgG1PYJWAbX8uw59DlW98bqCHlAfUznng4AasSU1Ugu/xyGw1/8Xwyg6essnHfCwbsgeO8QK++Fr9rbwdyqRn4lO+4m0BzxOldcyUpXuK0DWZaggS0NdlZLUWSWhBhLThqt1N4eo6A/xL6Cv3oEeLI7twl53EUUD7DVFG6tJqIvWIK7UU/P1c8BiVTutCq+q2t4xWknHQtWhcqkGjHpAa1G92H2rE7NMuiXYl+p76/C3SYziLk39bh2kL8/WF2oEq3I8Cnbib1dsIaB+3ksdbW9TW5MxmshGqJbIthkaNV1eIcNegaqPxpuL2VcLuuimaNN8diiwt7T34HP3+VN+oufCj9V68Z/wmjMgQBadqIo7crfP5Ud0b1/FFxCzl8kl11Yl6sdyYt/eSrK2qOu3ITANvoEu14vFohfJefZel5zPPcbTwaAFuRnbMJ1Xd2sxK6lHbdyA2imQKkTLKh5JhxFThnk8eUrvp5qxyHVYO9Mvd4aaQ2aZ498GL5EVL4n5ySls4JT38PXogRrIo8zeic/WdxncRQWcQW6lm2L1bir4gP2D5Cexu53g7wWnsomF2S6hZGr7Umq1bhq+nOZ+/IZ0pvq9C+oFJP+G5+7dPNtul99xqtGT2JPZZAkd4l8n28otVIdGdeOEmWKa7kz2z3BfyKCLbkEvi47kYphOPR3QEV9DKmLVk3+nWi7/D34y9y6qJQAA",
"H4sIAAAAAAAC/22XC5TPZRrHv8/vP/8hJJekconknoguNkfKZc5GIsTOJDVt5JLoxhKbSnaVrXUtRgjdZGlk5FINZWZXU26VStk92w3TWY3rCNNvP8/7/9fpnN0z5zP/5709v/f3Prf3tyRRrHFqrl1QAkXwjtpCB+gInaErZEEv6AsDIBtug1y4C4bDCBgJ98BouBfGwP0wLs1kbdQUfh/Tu/CeHtdWTVWxntA/YJumwZ/0gf6s7XpSuzVDn+hpfapn9Llmaq9m6ws9qy+1GF6CFbAK1sA62ABvQ1HgM9gJ74P/FcIGeANWwyp4idElPH0RT5zPE+fpY83VHs3habPQMkv/hK/hAE8/RP9R5pzUc6pQnjJssaracp1tL6uGrVAde13n2xrVswI1so1qYm+rqRWqtW1VO3tfV9gH+o39XV1si3rYJvViXj9bpWx7RbfbCxpqeRplc3WfPaPxNl2T7HFNsSl6nN/ptJ+hfy7jecxbYku03JZpBc99neeutbVaZ+u0Cb1b0J8ZLOsn7qfgO+6RHomCnd12Kam5ypQRpFpwMn5Hh+Mt6Z7myoc5MIPZuczMVXNLSeMgEaTaUI2TqZqecQCKwxN+9oxfe8TPnlA12NHt6XZ1G7u93fbuB+4j4/W6HtCrrFrK0xcHy5elJbd5MkiLmLlIb2GPZVqghYy/pkttmtpY9SC9pks4o4vtVWyyTBdybnWxWx2oZYvT7zFO38MB+Ab+ldZRBI3SOq6wlerIbx/oi75+6BuA3QZi/xybrWHYZrj9RSNshkbaJN1j4+FBeID2fYyNZc692HgU3KG7bRDcxFgnbH4V665gThvGWuj31ky51kRDrL4GWSWV48vlWLFcO3SC+DhOvO7WK8F3ozDq3h6l5yUsEaRK9pmqQEI9VR+yiNssnZtuVSGiK+lGRm+SEdk/xf10Jr5Fp+JB+MAQHY9H6Gg8SUfi6fzOpD1P5fFCxpdJPDuJhZuwn9Z4mmt8AZbDK6rHiV2AXfbHqZHO0Br8z6A8ro+nZWPV2YEH8K8J8DBMJvoeJcKm4q8zgjVn6XlNx77jsLX7wUh6RzA6lIyQi7dUDppuhl54WEeN0mV4XXPyUiPdoQuVo3PCjGykbN41O2SzLHymB7u/ihjpAO2gTXibXWqpj1j/sZrijU3w7dTqCfAwOibBZN2qP8IjYQe3kauy2W1/6Avd4HroAG3hPMiAithjyN++PD4Qp6Sv4wa8gUsn4tbQFrmDfoyvxhadFMfXsTILfO2peC6WeVY/xAvQ4z3fBo0uVcS5QcqlLxeNLtXQnew+l+cPCefgmmqqC+1OzD1t1ZQZVUtLp63jL1JpHIV2Ikr1ddSuMDrRJpKZxqLHpSn2ELnodnJRTnrMM1UU/nt+ygiSZzzPfJ4Jo7C6v/XD51zyCMm2J5npOubaAE2zHuQ83533rLZsvMzbjxEfU4mPadaBkStZ4b3j6R1jlxFBLcKKPBWjNSV5NoyCho3WBy0uFbDbdZarzUTgLnuYcR8rtBvYj0tb2MFWojIzvK/3b4S1sNp66lWIwshOu4QTPmnDdNTuVBmxfAi+R/NB2q753/YUOn1Ghd0ji8YQad46ZXfpDPMqbDDnOkjlxP9R+y1zPXvWVZK4r2fJ0EpqP9bertK4QAfifJ0tz2iPqKUNVzP0NDfPxIPVijdrw87boas9e21v3XS5dabdgbFEWPUorYnYIgpZ06tjRpDW4On55JV8fci7papmwjLT0s7/qZGVVBSyYsLKA+fbCfZ7XA3sP+TYqmH0G/gWvqPq7WcHPnKEXR+h74iusjJ1g17sxTW+R9WtEqT/V3t/XXe9glUK8zdSK9YTT+vICwW8XwH3iALuFZXD6GZyxlvkjNWwCr1/Y+8ryUwr9DKZwOetI343aKIqk2GrWGOq90U6xxpSDRpQFepTHerrAqhPuyH9jRi/xq4hc/nqNaxeRTZayc1mpcaifzTtUTxvBOc4TGuJuk0azInerEw7nyfU4W5QUzWtBk+ortp2ts7lrM61s6AyZEKSsYg5Yu5P8WkdjMv1HXHoz70BqyaDdCVe396uxZrXq611x298zCOqhU3Gpt7yaMhlxzl2AZHu/nQpFnBf6MT6LtSwLHWy3upst+hau43fobTJnMFDxnI3Ga2uNkLd8ateNlC9rT8172bqXV/dQpTkwFCrEjS3wBMvZUdtWNlWV1tXZnenOvZgT1lUxixiNCNklM9gjx2MP7IDIbuUxokIiJg5OsbN5pRNxQO99YPNx84ueRR9SWX92BYQVQv1PpW7mAqeEeYcY8aP9lfF9jQrvSemIkch8nfYds4mdSPK11tU7IzQt9f2ap99oZ8gCj37bDOR5RG9kzPbYfW0nXMrwW7bYK3V1Ruwxs5TPrxIflzGuy/BblFY9SHUDu2l2HEp8bYUOy61OF5iFfEiOxPn2en4OZhHew79s800m1OZw/x5rHsOfXnw/C963dP9ZpkI0jH8+Sg+nAx9dblduK2b2QRy6kPkql/fQT3Leka9w2YSDR5lpepJRPayT3Sj7cA627DlZu4tm7BOFGaUYdVk8JZBeOpAqx1GBmKnROgdwLn0tlY8yZ93CR5yOVmuHZ7TEu9oEbK5j1xk9+MR92K70/YuFJHptsEHsB12cOo7lZEe3YDF3yQnFvBeh+Ia3CicVsitQjtBNb1Rt6s3XMeZeGsAUhJpGH3OeOTxoZ0gPywjV8zjjjCX2d56gb8k+eBTYn+PXtRXnOVXoR3xJfA17ElLJfRH4UZVwm0/JRVCAuksK+GmXwhRaBVCgnYz+p32FoVWYZDykV6ElJRPX0LVVUoclnPbdR3eSoZ7c2OkNjoIJ+j3VmPudRH3rfXk+3eY4dKpuEhlcUm4NzwBM+l3yfN6ghtQklVb4U30rIetoe1zhvN/OOsGh7XDYTCzb+VpOTzr7sCJ0I503H6Ij9s3cUqyqCxI7aGzUpJFlyN9ilQCKWlPGF0fKnW/XyS/h7yNlxTjoSmpyHwfn1MXd+IjKWkXXzQRET6HSPda6dIhW4pHzKf/MGflf4kgHebMK8D7d+sMpKTD2ofUk2f3t1vxLJf6kQFvIDt2pVonuCW01xPkvUnUxCi0Hgy3iw+5oRZSH1LSJ3hLhHeU4imlrHJpPueyPJzNGTvMCRxB6oaP9gGXWiG1DP5zBA4GqQ5eUM3clrOwxCz6crDF3RBxc3xPD2KlSIP40h2C5SL9gcp6nxaEE87khDORTlgtpFpIm7gfvEuujai0z6q6LUK6iMhvzbdERMbO5Xvudx4ZxGg2Xyl8k5GPR5rbaTk3oDybFey0nYxWjLSfL6DDVOyICnkevtKQvhnETx5E7PJizrAxoxVEQwXVFy14az5RGak7t8a+4DsdTMcwpN3s43NuUpGe4rxmBN9tYE353m3gmZwMcRKd/wWeQXSVZBAAAA==",
"H4sIAAAAAAAC/02aC5yPVfrAn/P+5jeTDJHbkHFpZjW5bRGGIsTav1kTsSgmt9xCrBhJuymWmjFu0wwqESlJWBPWVlu6rSZjsN03rEsZg2lyv9W73+d5X/Pv4/P9/Z7nOec957znPOc5z/mN9JjnvMlyXhrJVSMJmkAKNIVm0AJ+C7dDK7gD2kIqtIc7oSN0gs7QFe6B7tAD0iAd+kF/+VnuhwdhKDwEo2EcZZPlskyDGfBnmAmzYQ5kyxWZD4shn7ovwApYBa/C6/AmFFC+le93YQd8BJ9iK+J7D3wOX8F/4AAchu/hpFyQUjkL5fAT+k9SBvrvHFyEq+CD58qg1IiBWLgOrofKUAVugOpwI9SEWu4EnJQ6kOBOST3auMn9KImuXBq4n6SROy2NIcmdkWR3Vpq4c3KLOy+3ugvSzF2U5u6StITfustyu7sirRzr4H6RdujtKe9A/btcXLiSaTaLwYwcsBFrqSdd3WRJgYhJ97hpkB9qXdC6oMWEZRPgPuT00NIFS5fQEjXL790U6eumyhIQL7PCOgnrRKwT5RJ49kQKBNKgsMV0WkuD3yA3Ci33YLkntHis2UkoYnyBdB48F2j7WJ1DcE0L1i3QdiK9/SutDE1rqoedlb5yRnQEqqnvBX6po1NLCQRSfZunoNY01jk/1NRH1Qc93ukkFFVInosxKYm1bQB1kSNmaYnWBmJCrZQ1K5WOyNeeKOWJUnsiavaO+EQnVq0T69yRlr3QWsQTKrUPW2yLr0TM0gUt3ZVVaKXSA6IyxLVxI1xbN8a1c9PB88CsQ1zzUOoB12xd3LVnWvNMK55p5S6Dx8o1CldGpUGudoWUKpVMetA1lKEwDIa7BpAYUkVGusv+DWGtxjIKRoeMwTbWaCgPGw0gMaQKdoHLvme9p9gIutpYKtma6N4ts/0aaI5ZqGazrZqEO7Cuzfa1nR7s8jJb65MWH2KsRs3w2WpOPU0tdd33UiNc5aJfSYNcka1ukTR1O+Ejmw21vxlK0yEa2vbAPub1eyi18ny513xKJX3mwfA51f4a2icYOfa+Z/yursS/Jl31Y0zqBQNgJARlbUzS/Vbf9lyK7b5GFdJkibU9qKs20LWX/tAP0iEmLBkAw2GsjSid9Qt2byWerxRKg2z2VdLR9APPSq9KJZuXStarnipeqOm4CtALOD2qmLQeXglZbTQmoge8LDeHJEEytJXg+fcgErbk+wUStNuWNQxqtIV0q9GWHtrKGrPr58sV0hq5jRqBlMoJ0kEqW+nLxM6X5Q/GKullrKY15ZWQtRYttPbzEKXfRkSZhvIB6Nh2MGrPrEVSqUJKD6WDNiM6QrXFmbQ+bHWt9IG+sg7WE5eiVvoWWoFkwETZbPFps/wL3q+Q1M9U2gLvVPCJXFdh3QZ/x/J3RreNJzcbW62FIuAkM2k9rIM1GmvNcsCkHhYlGrMnVPqd64nWywX2O8PokeD+CIE0xKUQDVUaCY/CY78q8+zJXki9QqkH8SaQ7oLrZYiVdnGjYQyMdZ3dRNfRTaJ8MkyBx9xd1qLWHGG99XKj4FF4LGx5hJUFUvsKqQd1tP4IRjeCtkZQfwTvNsTqjwUtf8xG3RBSDM8sT9t7BGX6Hin0dKf1plK1CinFZiWQRph0bQQqVauQUtxUFyvtrfRhGO9S3QTi9CSYzEwEJRkw2HVwD9BXf967n83TnUYborv2Vc36fzSUKrv0ClswkgTqJbiISUlQ39UJ7dfOrgQbdVvjFspysOS4m8krcsI3f9rVgppwI1SH+Ip61UNpkavLG2luomO43t3rYtx95DEPkN8M5nTREqdjgmrG7TypVs2NYkzSjKZEuhEvu9sYPUYbjNFzLXm6A98dLUZXc7WthTrWimq/SO3QXhP0LWPCWtUh3lWzltSubV4Hv1heEVhuggaU61g0bwtOD483UsuPZHDlEvShT2luFdT9gee/JnfbJzpzOm592xiTvpXW7ktp8auy/5InReQ1iWrUdxtFPUm1VWSSsSa9im0N+eYa8o81nFBrOK3irGQdmeabZJkbpap7mxHuIJsslIb0tVNudh8zRx+SN24nV7zeLOvJQteSka6ReGt/FRnrSlpfyUyvpOWVjN+zmv/fSpH8xu0mCy2mJc9qzLdaKq20iKDSKjlpWVYQ9a9KXaKIah/DVlgWxr9KcIYTa5nZEombyRY7Y0NLrCyRC/4SOevny2l/oXxPRNeSPHteT8xxdmqqlF4hDeGcjlp21MlVghp4RB1IsGzJU/9H0s8hFVK6lQaS5gtaMgrGWY0hVveStV/GyVsWSkPwx6hJ6UaQW/VwRyxGloE+rdIayyk2hznntdJSm4V0Yn96KBVxA4rjc7JJO0PegwJ4DTwrfcfifVBvps1ukKOWyGNyXB63/KWRHLMzJbjBpTObgVSX3CcBf0lgvZXaVhLkBfXJ5uuHt4EUl29Pp1tmHGvZ7UU4z/yfhBLkIst4tSTIhK/dwq7YGaK2etaKSvFuK7OlnynQ1P3dsqMkPNMzqz4TMUmzqSvmTWorgliTroTnzn4phA+4re2gjo7usM2gSmXcPT27Ebwd3go8WqvkduHpgf0QVBb16c94113ct3YxSi3/BN6HfxpVIR493l1ntYvx/73hTlb//5zb1lfE4VN4QMRO4HeMkRJoK+BFedRWezLM5e1Vf5mb6yvsmzWSC8+zempdJmNgKAziCbUslSmUPW/5RH+z51mZWp4LMxb1rFLLWMps162xEzvP9kisLGLn5MhJPxpaEnkuGfqHLak1ByrZua7Pvg4bw3vS22EE2kC02SCXrL8iG3EgXdvvKj1PTqHSC7AE8iBXdsFn3M0/5Xsh49FnVxrP4SdjbRTzIcZKXocNsBmiolHyHBnmBe4CF8n3L7LXY8yq8/0T94bTZP+eZevHLQYGN/NgfQ+F1uNYjpPZezLSsuFS7hqBdBkEuRm04N5xm0zB/zNdP87wcTKN2+pUNx1mQBbMh9ywnTEQK+9xi/0bbIQN1N/AntngFrEaWrLLmMETqr1vObNK77mZvN18e/NRzE0mczMdnmB+Amt/WUCWuYBscQH7dT7ZY1A/C+bCX2GWzVq98LZwr1ttxJmlnlsGy2ElvAJrJZHTwbPcfBAZeSSUajOTtS3vp033NGRadj8UJkCclQyGDDebm8gs6j/FDMxkTWZae1f9Qe6YtRfk+v3cJT/OVlCzyLdhB3nmTiiynfys7QYtfVY0m2tuGeFoGANj3a1kc83JcVqQ47QgA2tJNtXSbp7NyXOaufthAPzRNbWcrTE5W4KralJ36AZdoBPZSaprYvlK2zAD7U+OMoCzfwDn/QBO+wHuBsvYNCu8n9M1kH4PnSyvy4RHQUvut0xwBsyC2e4hN5ccMWIlmTAFYkRtOW4QPACaXallEadIRFTXnCk3zJvauHxYAksZ4VKyumWMeJnlrnp3KZAf/KhJ78KHUGSU4MF66x2D945xt0AzGe/aMJJ0bpa95XE8+HFuao+7DJiAfQZkQR7lS5l/fXosd8YqdpJNJneZS+7yDDwLWeytbPbWPHcGzsJ5iHPzXRW3gOzuBntqCrvwSciGRZALee6E5HP+5bvjcAy+gn2wh7Ld1PkX9zs9sWeQw82FZyGLmtnkc/PcUTgCh2AfM7RH5hO5F7hPpao9NYn2n4QsWAS5kEe/+Ywnn5HnM/J8Tup8RpvHaHMZra6d5/4UnuTjKBlHZjeebC8oyYJsF3HzIId8NMfFUqJnvZ7tDxJ97ud7IPQPz/9L8hBarGhNzW1zIR9vWkLbz7uo5bqxbjHS9XbT3wCb4G+cMJuhgFOngHcqcDuxv0P5NiLGdPtdYDfsZV+rbYPbAn+D9fSrlgKrqfonsMu9F2oacz4G8ii8Zxn7ZKl7kBkYwb5Ry4uwgvvACnxshbsNX1SP1PIX2HmeafPw9HjaPOPvdk724KH7OCM/d1Xka1b8OzjILjtEnSNEjqO0/D2xNGJPFLof/U+IAjeaVuzO+3uJAl843/+S1r9kX3zJnH7BKbqPOdkDu2EX7XxGP59qZkm9nfT7Gc/uod1uop62wB3kezd8DDvgfTziXeb3HXgbL9mOL2zDc7fKXzipniD7nU6ce4x4l0ncm+pWwHKL21OI31PYBY+6J2AGTINJMBHGwzh2wjj5k3sYP3vYot8kNwb7GJ4bS3sPcybouTAeJtNHJrtrBjwBMyHYXdPdi/AS+irG8yrjel2eYo2eZmzZroAxv8V7bGPO/yGLeZdcVjGX98vF43PZDbncoPO4FeURsfKIUHnElVxWMzackZ5Ek77Q3y0kxixkrT3RVcwjXgbSciLOdaKfK1jhl90w96ob6v4J7xsD3Ae0HbEaL7mubpW7m9U8GGaLmj0dlw7oHfCng/a7RJBdHSY3ibNsU6P4ZmOubII34Q15xrKumfJviNivOm2MUvv954yfQsSJlW/cBf8/aPvxmQPulH+Q8oPuB7+alXxDZPrGXfG/5ST51v1CTd//jji3H984wPsdZNz/xV8OM+LAB2PlOFzBj7ywhdO+Sqf9r91RbhYqfUtf/3HH4Shln9P7v+m5ukmf0+Pn9PYFvX1JT1/Ry9f08g2tf0vL39HyAebzMB57lB1xHE7DFfAhaO8L2ouI5iOnyFROiMZ71c7gR2fwq1hR23Hi9DEsR2Ui8e5P3Ayn0JuWnMDXKttNKltOMbOnyBB/5Jz/SWaT086Sc/I0mfcs8t9ZZNezyd8jVjuHHDyHdYsxW45Ux8truAXcTCNmeVqce9KyXbUt5G66mHtqLrfSVdIA72zsXiOnfZ2cdh33ujfIa9+U5upr1F5ES4tpMY9ceAm58PNwvWj5m9xYN3CL3Ci3uU1yu9sMBeTCb8EW5G3YY6zmG9KSllvBHcyh2vX2+aF0dh9IV3Z0V3Z0F7jbnvHkJUklI0rFf1R6BV9cLa0lsL8USq1lbYW0GGJEM8OLzO1F5vUiMxk1y2UQ97BzZBUe2cX1NlM53B9yuDvMk+/w2O/w3P3M9Q98HyO/OmZ1Yi27ekoewJMfkCdhPIyVAWHJLKTZ0o/16cezfWmnLyPWDFezuDngmTYbYkR372J23iJ2YxbZTdQsunPnY81hf84i9gZ5eBZoXvQMzJXKUAWa0OYt9JZCazmWsVeHm6ABJ6P+BvuQ60VG9gdygTT8r6c8AhPd75mL30Fn5I7Y2uN7qXhlO7LdtoxYnxzp7oWBjFhtIygLpFHudolY7qm9zOO7imkqZUMWkeFZMtRnJQk5mbJb8Zpm0BxaQiq3F/39/6rfnz3Uj9Ojn6sG1aWvu1HuczWkj6tJ1qpErNYlKIGoaT+TWf7sDyMC6G94I1m/ylLZXfQvygX/gpyDM/55OQ3lUAYnsJX4l5glrRmVakSNGuzrWshqSZCfpQ77p7ZclhvYVzGiZZf82uzgOpxfCfrrFBbfr4u31mXX1GXUdRmxfuvdezW8IEOYhSG89RDW5kHWJQOPGGz+8qQMlL+Qv/9Z7pMZ0hO60nPwZAZPDubeM5hbmWb5DzCPA8x35khvWulFK12Z8yd4+xnyo/847xMbag2tJS1/SuqB/sqvJU8ZJ/yZojl4FWbiBp6sJ8eJc6rFy+lQqgTcstGrcCeMMSlOTpFhnsR+wp4+SxS+yCmudxvVbmCWa/NcQ+o0klIo4Zmf/NEwGR6lbAr9TWX2p1I2Fd8JSnuHUmUZbVJv6BFKJWFpD2gdSqcgzvSf/N9CS2hB681pvTnv1pwbkJZegMtw1b9DfD8Va1WX5moYvV1VI43VTuazhdHbJRtq7cZnT6M39wRFrRl8Djd6uwwjjUg0lc8ZEDFpKvYZoHumMzXvoVY3aqmWAWpvgr0pWlOzN0FqYq3Xxl4LbsKi1MY6FcsMpBlYphq1aCMbKQvrQvBMWwhRSUPvDfei9TO0XK1paBG5k6c7o3VG80y7055rgdQCKdmo7VTXuWmFpLTDqrSyuWnFvCjteDNF/7KXwedwyxhVysA+3LXHXoOoVRUiJtVwo9BGWdtDaVcZRbvKUKxtqXOXQWQxhlmPQ+lNGUVvylCbr2H0oYyiP2WYrcZQ5miUrcZQZk3R/mbxOYe62dzHniHOq+6R8w4nIx8dSs9R25PztHxS9Ld8lc6Q1ZeS3XvkOr8jy9R1VukHTqT93CUj8qX9vpNEvq6/76u2m/mMyL+4TRdLQ1dov9iq9iEnqMeZVC7LIWLSWs7l5ZwkUfKjEu6+SjlyuemevM6ZvEKitKfSGxLHeVwFbZP41FT0HqHaJqQo9+cS2Qv7yAh2GiWiVh+rEuU+EXWqR8jgyoltyjF6Uq0MKSLERjKCY1COXbULolIitpruWCglWmkVPmtUSFWd9pZMaQujHLncdN1/PjWVKD6gBGPw6V/R91CtzCSeIEO6JulYtIWaeJBClDU0e7lCi+KUus4z7SpROMqo9X9J1KL/umRN9Z3qUeJ5W/ptzTmf6n5mB6iuLbeiBaUdrSrq6culmPVRCpELTdd1KmTWlWLkYtN1hguZXWUPcrHpUflUtiMVYFW2m+4h5drvXBGT9soyNL1tr+JzOcSYtNZYbv+010TZCls4RTcZiWZtjbU11vbIqaarNQ2L0ge5j+lR2SiPYFEykTNN99DmUD6Hsai0hZNmE0QYUTYjn8Po5lBLtb2gb/QIkjKN8kzTtXwQlkH23CDsQ9GGWu1ESEJTEk2PUJ6K1BpLa/urQSpSqtVOgz5oSprp3D7oYQW9LZHp1FYtTyZRO5dz4EUjnuwu3nRdhziI5/l49kCc6Wo95+81yv2dxjnOsq1I7DRONJW2ynk0tW/iVNwkR0JpC0TJOxOlu5GEnGR6lNt+IjFCSUJOMl0jU0+kNOiD3Md0bSGNp5U+yH1Mj6I9gjQBpiFPMz2ClouUS5xRv1CtE5L2l0tryjLkpaartRCLsge52PQImXMx/l0sHdA80zq7QhtHud/dOOffbegMDOS+PpDsK8PuR6plgO7+eIizqBDPLlSCGsf9gXZLUinD6RxdYHXFKUnIN5vuySFWcb+tpEqHWNtjoDs/jZtLH2r1weNVE/JSYWYuYdHWHkFTMpEzTY/lM5cYwVrz5pWYgQuy1Gxav4C6ynbk7aZHqVdAdlcgN2K9DlTXuoXUU/YgF5seJYIVEgmKiRPF3H8KTddoVkgkU4qRi01X6zLIxaosM12tmfAIFiXTdLX2QVPSNN8wXc/cREhCUxJNj7JiPuukRF0HUF3PdV96G1HNRFyaWTP4HG5EOf0UX/QEjHICamxV6XFD7ZuYqS0QMWkTO2kLaAQoQHvLIkABbEfTKHWEPXvY9qtKJ41Ee5s4xqrEI8ebrl4VD3F4rRJvelTecePlA2My8mTT6Z+75ybm7Q37lVy1N8CThUTdbIiYtJA4nK3/20jPET/ZvFSlFvhsstN92o1spZvTv9Sq1NPQfCeRDDRBfvAD6WakCB5cmSw9juy8MjUCraqe6v55/weIM4m7gf8jnPYv+Gf9y/453xERooyt1E8iu0ziSZV88Oz/aOj/I6nPd4I4qWn1sugvi3dXqdzPJqrMIxudDwv1lPWPktceDaXzJrVnPTtaLtme7K0T6Cp2YhU7IN3BXKRajtWe2ehoM/ICudUL1NDzbgJn2Bikcu61ZaK5jP6l7FNpgrSNk+5jaeY0bh6HH+ltOzXftfN8OzvpXVHfOIB+xGwH0I+Y7QrnrtivlPX4bGBSMp6UbFILpBZhaU1Ka+msul4unjXQHCeeW73Gj97ssH7sGo/bZi63S13x7u4y0ecXix2XiSIqtWZl2zm9eezH0/4rOr/HpZ2Uyl1IZ2WYnJOHkI4SBUrszElmJyc79VT9O39nV2JSOZK+RxqfvU3KIHsYbllLBvpws21y62CD6C+w490Cp/N3wX6xHYkUy2zH2TzvJ0LstyzkO2LMIdHRH+a8Pghqy8SWKfr3+Ew5ZVJtdnw9p1I9YkCiC87Y12CdvXkOzBbN+8/5w+19C9kXxU7/Rvshu+ATm6G73Rx8eo5J83hino1+I6yz0/YJeNJarspurYq0mjv/amlq/faRBqBr1JS8+lZbrS2ww2ZtNjxl0jDQvxJ3c+PYRxOdSg2RkszrbsLr9JbwJHvqr7a+z7Dmz9iaL6Tdhay6J1n0keUam8cOxmMHmHQbUnO73ZyHK7YyE8nqx5kXp9Cy9rGTCLtT9P987CW73Svr7byZC9lI/2CV/2krnUBsvclOwneI1Tuk2E6VePxUPSyf2P2c7EZaJDn2y4on75G1fGCZS0/8orut/kes90c2f8Wcs4XgsSaOWVVvjyP6VnV6Xv2fO8q5q3+Xr8WdMoHbrSd12K317H+JJZBB1pKrlF727+f+P9D9D/CjWJUALQAA",
"H4sIAAAAAAAC/22ZB3hVVbaA1zr33iREEASDtGhAUIp0gVCkSIexUkUIUqWqQZryQGkWEMdRBAQdEGVAUDrYUMA2KlgHZZAEQg0l1FAS2n3/Wvc673vfe1++/2bttffZZ/e11j5Z4UiwRBZLM10sjSEd6kNtqAk1oBrcDlXgVqgIqVAGboSSUAKuh6KQDEmQAGEIQOAK7ymAfDgFxyEXDkAW7IbfYQf8Cj/Dj7Adtsk78r28K9/JEvlWlsFyWOl8BV/AFvgcNsEn8BFshPWwFlaD/b0Py2EZvAt/hzfgdfgbzIIXYTpMhonwFIyTVTKWWsbIGlgPH8Em2AJfwzYnEx6HkTAchsBgGAj94RHIgN7Qi949JD9IT3raU36BfzndoSs8APfBPdAZOkJ7aAutoRWj1RKay05pJrukqfwhTRjNdMmWRrJXGsg+qc8I15ODUlcOS21GvJYclZqMfg3Jk+pyUqoxG1XlrNwm56SyXJBKclEqMlNpcgmuQaBpzGYaM5vGDKcx02nMeBozn8YKSJMUKAupcAtUhMpwG1SF6nAH1II6UA/uhIbQBJpDS7gb2kA7SIqvSltB232WbJRtJKyVViIiT+of8LuM1h0yXn+QZ3WLhF3bB9pBKwhcMw6SXBqte2C/jNFDMlaPwnHkEzJYL0iilxhFiVGUyCT3cT0mA/SMPKJnJcFzx+tOmQcLkN/U3ZBFW57XVTIChsEjukz66lLaYtrn9W2YDc/SgphmHWygvZu9zU/pJlrxGa3aRAusxEu6Wt7TNbJC18r7uh4+gs3x97ykrFR4B1ZCIDfx5BXWYky6SedS0qSy+gXsgJ3s1z/i2hS0Kfotc7dTSqENuzaVFtSEOhCWfJ0peZCrM2Q/xDT5+lc5p6/LZXoXxDWZcUmCmS5lyjUIuXROB8p5zYin8pzB1HVey0mhlpdLcA2SXFOgJdAmoA1DIFdU5SqwAKnBSuQz76f1dikWT5WTE1pWjsMx5ENaibZWk73aSPboXfxvKfu0lRzQFpDOW+zZU1qDXjWVg9oabQeeuA8mUPIZSfYSx7W6HNE7KFULrdXVUrK0Hdwnu/Up/j/DWrCSx7Q2dTSTHG3D2zpCV8Zgr/b8X9I4Spu0Ls4ceFl7yQyIlZGgp5fpKmvjzIGXtTtlunuZroyG1bjf52OeXBeXJnu7c2h/Di2zd+3h/x7S1sosnQ4zGD0rneXMo5aL+oRGISZd1NGMukkFOkwLNQPuQK5BTjWNeE4+nII8OKaP82QPLQqB/CmVi0udINGlvjBQi8lQvV5GMreP6w3sqxspVzZ+osSkJv+RymppZikmVZfyzEEqVIVqWhPqcZbc6et1LrZoLjnzsFHzfV3PhelSWqeytqewrif7bpjLKTYXqYMOlQyISQ0g4lIHHQT9IQN6UrdpO+lI6agTpb1O4gnbI1fE9olJJTWHttfUCKMWyyvjp4z9VvPdZNJNuk+uo1Qy4xX2mjvog9AJOngrespDEJPuduk8Z39JpESXzstfOI07cxp3kquc+CFWYTFWcdhzD8GuuL0IxctnwGRSW7AAWzj510qUWi31CcSkLE79WInN2JzNWNBAYrY5Ky5NgYhLy+F9+JgN+Cnv/7NkGXr0AjMzlXGYwgk9hfyQa17g7H+BmYnlz4JX3VdI5VnTPC3lKLkZH+NDWAuBpzZLt7j+S/gGEuL62pyPNaGybmU92GkWyHOspEmctDFpjjzI+0x6kRN7JiyEWN401pu9oRtnabe4tJl1EJO+gYhYzpswX7p6XX/HBoVda+1b5v6QtTOmGayJ2FrFOhTRPLlBz9OiC/TqglSA6pSz3J+wkTHJVk5M+gVbGoj17Xev7xvvaQbvikmV9Z9Yz2/ppeVl6EFvp0nfsHtCLm12MknZSHzOTGyAwFPfs95ieqvDWhDy2d4jxyQH2x9L/YG138GeCDyVI6fFxiKTWsdoTPqCMQu59DGs9bG02qz+mLSDfofxKI6I9S6Lfu3Bw4u45jArMxePI5e6c8kv4tpcfI5zvPkafkaYMUvSAknUq7amkEoy21bKWrmfvwOs3QOkDvB8gth7rcU/shu2scK/5f9X/E/2nG+ZB1ubH+GdbMQr2UDbNmDZNnAS2Nis9fEx2/s8+7q4S3+F2bAI3oPlsILT8gNW1Up2/Ur9L1nFCbqKk3SVjic9AobwRnt6KkxgZY3V5xmpGayyl7H8r7Ie58gQVtEQ1l9lP9uHQzfYip+3GT7F59sofdhXg+Qf+IXv4B++KjPkFXkZXpG/ymswF+lN9IvwSJfKHHkPzSpYDx+i20SprZT5mh31A97pbzJB/i3jmYfheHPDGOGhjM4QPLghnI+DWVsDOWEDb5FZk3BcyoBBMNQ13WltN1rbjbHsxv6f4bbnXmgnL3LyvIiVC2SKnopO0dxoQlwK8z8ik5k/O9fHapl4mUwo4dJcPR2d55yFJJmPLViAHVigpZBT5A1O/Ll6kzwN9vw47MhTejPpitRlfsY1PJ6YFNV/uB+QgafQCdrFU4Xal7y+tNp0hVjsQqzEJazFNWx92LX5cBRyISDvEPb0WFw6qdvi0jk9Qp2WzsUjOsipEXjqiP7ISrT0fl3i9jfLWYKlXRfPMekAu+eyXqTuQt6tjIvZyqOQC4fhJ9iuw+M5x7C3x3UIVvVRPamD9TQEckFLqAQltIhL+XAGTusNWOCScCPUpXx9PaF3MgdW6oJyDmkVqErd5u0cZAwOaR05jPU8rrfgeVWgN5ZzBEJitt1Kn+d/MU+ZlK/V9SyW/wwewBmthVwbL6AB3kAjvILG0BTa6S4we38q2kOPRP+ULkZDLmU6h6JhMZ15Cb3gkbi3cDHaDgL3GXpYPOFSL/zAh6EP9IX+MIA2D2A1DNAqcLsM0qryKB7eOJgAgT/fw9emSR3dk7B0h7iuGfU2o7e9XGoHZn0tNcFLWLk2kOyS2WYr0Rv6Qn8You3Z3x3wzjuyQjthna18C7gLL7IZNNUmkM4uq89qs9y2pNriG7bHawm7vkm8dR1Z7yVcUxvuYI7Mo6mqDYixGxJjp2MHmmBBm0olbQ4toR20h45Y106Spp1ZcfZ7C9wMFaA8OSl4tGHPqaT3UNf91PkAu8L0Ubmd07cKVPaYLuzaojyVTNlkykZcn+CeWWm4AYrGtRYJWkRokaFFionuqZWlTDktDtfz/mLY92L0pCijbbkVoAqEXVcL6kETuM41tk5vZ/XexqqogpdfWaPRSnotmqZXozfrlWgFKAMRf6aTk+Lj1wAC1zbhmcB/m7Ciwi41ImBo4FxmNTaJr7Z2nD+xVBM9A7nUu02uRb+Xy5AHx6Lsemoz7XaxiMOkbyQa3QjJYrofee/P5PxKr3YwNr9DLuQxIyfhHPYuwUtup9R3yN9hc/4pJbFYN0opzy+g/5elKD5dUWalqI9yAidjAuORyHgkMR5FGI9k+lKU8bie8SjBOJSMj0cZLYDztMhqO8/bz9O+87T1vFyNnpMr0Xz6dFYuRc9IYfQkmG96nucvxKXyejxanjjvY7/nqYXHYz50bU60OlAfGkATdC11Ab7pm/CWtKZca10ES1jjS2EZa/w91vhyZmWF3AM94CHSD4NFwBmUzcAPDPxtbSAm1XGP2Xz0BPfTTSqFpQ08HVbzYk2K8KxAyHVhHQujKWWpo2JP2u9RLGPIpWzYBWHXmedfiC0txIYGrjkq7/rbxsOTjJ5JpeEmSIOKUIkYqpKOYQ+OhlHUbGVL6XC8imGMtqUiYC0JEyckoE3yvNJQNR5dNKCFDfCQGxCTNMRTiJUoRU5JfRQGu6dvfn8r7G0r9mmyl2uEF9sYL7apvsT5MotzZha5s3wULX4ZB4lesj6edl38j1qUrIUPUltfYYfNZs3ZON8LXfCKuuFp98Az6q3r4zlt8Sfb6nfwPent8AN9tPwMvKW+uprRs1QvbFpPXSnd9QNGyvQDkAYx44/qu+7ljGI1jGFVjGOVPMWKSfZS/allIM8P5q1DePsQ/QQ2odtM3laswFfMgc3SNp+pXT5nE2EQPsxACVy/zWcqJo3xvfiuz95R/J9Y6nO/vXuX0Yjd4/3/d3TheO7a+A2hxTvr43d2IZfWy2MwnJ245T93eP/3bi52L/c/9212zxb2J7bKKLzux9nhj2HJ6sRvnVrh5bfSX5nhn9gxP/got4OO0JlRvxd6Qwb0QxfxJ6s5B1hFuZyJJ2mrtfgrSHLJbj/tFtRuQ+1WNHY7+qvfngZe7nsIufSVfCZfEvkFrsuGiEvb6NN2/PifOMl20KeSnpdNH7Lpzx481b2MbQ5P72OsD0jsZsniX/PH90EOc7UX9hDXZHMGZlNPto/sn7ePJeLSXZS9G4++LbSHjtCZOu7h+ft45n7a/QA1PUAfHmCcH6RlXTgvu3l8ku43mHVdOiAtiA5aEyV0gr/IcZ4/wfOneO40XObZKM+a97qV5zdJd3ztnnjQ/Ri1AfK2DJa/M8sv4zXPwueeiac9E296psyXl+QtdAvJWyx/k2X43ivgA1gF62Ej+k/wuTdRZgvPfCVTGcenafVYxuBRzv9BtGIgJ/IAzvcBzF8/9uIjkq5dORc7cx4G3he7cU1wab80xHI0IzZrQT/a0I/27B/LN/t6UiqhTSN9M1SAclAGXWnyUrAlVvIQJXIosUdSGaNUooBU+QV+hm3ov5dbmJUaRAq1md16xPGNZYM0ZS80p2ct6WEb4vv29LYzK9duSCfoLlkMy/Xf8jP8G12W7pa9moXXuwefch/+5EG84yN4kXl41Kol40/ulumajU+fTQ1Z8g9YDttJ/wz/4unfdS817pPdrPBsvO29elRy9ITs0zPUrti+P78EvAXzPPpbHL+9+Jjefcha2wCrIfD81yiX4NI8RnUeUeQ8RnUuq+N1RrSY578KrzjZzPke2Mss7mMGL8gUZstuL56FcTAGaxP4U6+JxQR2l/E8XsoNLk3DLjyLjRiL59Ufz+sR/mdAb2xHL/QPUaYHfkx3fJp75X6f97s5B5sTGzbwmwir6zmsbTGXplNuIvv8aRgPY0iPQp/JGWAxW0/qaCdDqeMxbSFP+J1GDVrQ0O87anD+1+Tsr83ZX5caTf8iduMNzh27w1jE/7elucbu0ctwksei4TX4amtYoev8tsKeGs2pFIj92h1ZyKVMGCHm45tuDOd+TOotTxKXWNpuYJ7lZJ9MD6eQnoJ9mMwJ/wzn2UT39a3UE7Q9SexG5oP4bYLdoawGsyUrnKGUXej3NmPwgewW5TSchDx6eQyO0NPAc65AWCx9GKt3iFPzIJYw0TUHycuhZ1mM4y7G8zfm41e/jbIyOfGbl9/ZlYFrDmJtTWqE1J5+m3SY8TiG1bZUhutLavt46ggchYiYLoUIqAyUg/KkY9rS2gFtB9dUhGSxJ45BHtbxBONykvE5xTidYrw4M4C4Tx7XsJc8jv90Cs5CIKYv4retJp1m7M03NN2TlDcpWVtALaiuJcRGx6Rk3n2dpmpRosLixI236jm3J9XZacR0rJl8Ru4c6+Y859RFKIBCLNoVH+OmepWVcwXrFfKduY/IcJ924Z2Wsl1/RCsTuT7I3Jp+v/bTAzpID+pQotwR5Fpsm0lcO4rVYiWsbJ72ImLtS+Q6wCPdfOLgi/qYXqa0+c+F0TzIhQNSEM2RC9G9cg4/3XJOyEVyz8NZOIMn+5DfoHaRmNTbb1DtK01f+hSTekPg6X70MeySjW4P5qEL8xFx/UD6ad9+BjAGlg7wevtrS7Wxjkk941JFMKknulZxqSkkiqVbajNoynw01uZwl6ZrHYh4bnvoBPfo3XofqUSxPOI9xjFdK1G+kjbhDU3B3lzHn67lUi2k2/yJWno/dNGa2pUYvSvaLpR/UFO93G2Uq8wcmXQHdVcnVZW5j/jc1lPReloCUrQuqzbJtQ31EufDJXzNS5wXl/FVrnF2JGgb1k+yWH21eUNtvRkq+HN1/X8qpEElf+d17pe+Dkt0iN+VreQEW6l9oIus0gdlvbaClmDRuJUeiw88VgeQskj8GZgDRTw1QW/zG6BJeos8By/Bq/Aaute0CjNnZd+ExbAMVkKia+dyVs4lXp5HzP4GzCduXgBlvcx6pyFUgjTZoDdDOeSbZJ3eCCVlDTHtGnq/ljFay8pcRzS5nkhsIxHlh3op+imR1CY9F/1M86OfE01+rqejm/VkdKseIQa1t3ygjaCWvK81WE8Wb5XSo8SfHnkhVVCLNK9qMU0MirHHTLqipUiV8u9e78hFIqeQS1E87kJ9n3oOEQMcwh7FpF1gX6FekAtQQMxwAUtw2nmBETpNbHLRGY082tP2vaefnMFyhVwq4Dw/qw+jL6APBR4jm3RRT0QvaF7Uvp0el5F4ozHpKaQQ/lkmjMdfs4jNUj/gAwekJ+FvTKKEST/KNFLTSB3m94RjX1Msddils/ye9RImFUAhqYByCygxH71JJ2Q2qdn06Kw8DF0pZTzs6RBxzCA8amMEz1qqLVJEZjJmM7E205z3PR3BIs+Av7HTX4EZnra7/UV4QW9Tm0lr8BpXyFLv2yL6sNT7vIgeGUu9D0vxwJZ635bCIlL2dH3dAJuwRfYt1lI1IcxvNuxEY2STZ5oqEMGuZ8NO9oKR7ekIvuoe2Inv+gfs9XQgy/HlVuCZhFxa45if8im/m0iFXPrC+drvufKiXSHkUi/mtysEnO3noo0g5FJz1nQ6RDgVi0BxSpeAIp4OsIpFoDi1m9TcKS52a1METG9SDcf0N2phNEWj1G5SecfuaUKUKAIhl0K8owgE+O63Qip6k1SNVDFLh+4/UhH0gSRpuhTTOylrUlG9S27Qxt7GOpxhdbyNdaARqUa+HlpAY18nLVgjhpUvTY2lqTHkUipU8Pob8Ztu73WpOdzlLejK27riyYVc6uU0Z54+I3r5kjn6Eo/yM+bJ0uanFeBZFVLapOlEJs+CzWoBs2lEkaOeDkil4LGlcA6YtISWLPSvQEs4fxdCyKUltGiheyxvYVEWc1KHXJpPzxZKB/TT5E68r3roTZqMFZ/gvs5quUT0KOhN2ihXZR3jal+Uiup3kqD/YkQDT/2CDxPgaScQkVp5k3Yj/exfjHayF/cT48Sk3fhcEVZdHdZ6I+ppCLXV0gE+eGv8/DbUYFKudCLVCX0OpXIh5NJ+yubS3kDy8Xrz2RMhlwrx3wrd48uXEdjqEXEp333okdJHh+E/hV16FIveDy9yMJ5oIOOZl/HMccilSU5zmw90z/kqMOklx1bBKNbfY5z6IZfGIY3ybxiT2C3Tfd+YNIk9M933zZtyn86Rv9BOk15nDbyCNxHhfJkoM5ypyFM9HXC2jIDB1G5SP2cwY9aWE7ctkWFn52FPR1glwziLRnK+P8ncPaHT/QvnFXyFIGjvEj5HYH7HMLy4kWorZwQ+4RP4LnanNVvKQcB+WMAKWuD7ajY7yXQl8NZT/Ft2cd6V4id+XdqT7mfmTOKEmbrMz7WNzOyHZieIogPd6tJv1PKbz/rXrAg7b7pwanTlxLAzPMw6T/I7ufqSiGUNmD272a7juyYVbvVWtea97ZG+I6rZBCb1Y83Yl4F9SDkeJeci5boUwY+MqM14aTynFDySgNX2GM/ad/cVzN8qn8M1zOYal1ZrXdkIpkuTD/0LUglaXpy406xwNvt8J1JJ3QjWtxU6HAYhTWMkZvhoPE96FvNkbR7D85n+1bY4/S6G9Blju4WeBOyh0tRT2r8u9uGJPvatSKrIGWL3gF1Slb1dxe9EmrPa070F+dFUPcWoTdAKMlGtnDIrCT4zIeLLJJ3msyoynPUdsKYvRYf6t5JMfjN9xIeTO8xzpxInTif+tHNeIILuPVbfMlbffwM4dt7N2icAAA==",
"H4sIAAAAAAAC/4WXe3BV1RWH1zr3hvdDhFKKQiMFhF4QAgyF8iggIQ1EEuT9KI8USCDIUwKoFCyNODbWUYEQaWGgrQMi1rQi1EJhanl0amlRG5SpxUBKQpIiglFQ4fRb69yRPzvMl/vba++zzz57r8fmZuy4LJLjMlj/Bu/Ch05vPSfdoIPWwmcQ1w7aCjpCAgZAOmTr3ToJZjitIKbT9bpM1zqogDNwSqbpMZmqh2WK7od9sAu2wLPwU5msRTJR18k4XU57EePzZIbO5HeiTNAsydJRkqHpMgyGan9IgwSkSk+4B9pCE4jDLUmVq1AF/4LTcAyOOl0gAf1gCKTDWJgA02AWzIMCeQNeg72wE0rgWSh2lkIhrIUisH/PwwuwC16GA/AmnIIzUAF1cB1iWiwt4evwTegG98Fg3Qa7YA+UwUE4AnZWjfzEbNdtB20H7KtKfEXXvS8me6Sp7JA41i/DuLfKpLUckg4+NnDLS5KSVL+RJqiBukR7aaHGXWXrbB2vP+A0p2mKW7roQv2GztIWOkGb0R898T1dw/ts1BydqvMhas3UuTxdwGzWmqJjNEd7u78EUoN3aFAnkarVIUlbDd8cqd1qvbtpn3Sbqdu2p6CBqz34zG59THbqI7IJNuoaH2Mz2Ky73Q/rJOYetxiK/NnI//a5P0Y+WuHjUpI9t73SPDJw6xhfiY2a4V9hKtvXZF9l0dLIVba+x9jXYR9sgedktD6J/65in7O/ipb72KEMdizbd20ZrGafntDJuhUayJ3yNuMrpJFUys2wSm6El+RS2Fwbe08b+QDOS3OpZ1QoYdhOb4Sd9HLYWSvRgY+6S/4ukWopf0UNl746XFI5o0jlQyHna6006Ch9tDXx35yoauDWTEnT6VhnSz/Nle/CSM7U5ugDCfw2gR8HbhnuKvJr25dIDU7aUpO9UZaJVLHk8vbbWaeJnpUaOSvv4buRNYOTydYLMom3mv2svIUPF3p0NnXLKTgu72P5QPbLRby5Gq+uwffrkrFW4fGa4s+8loxis6yX2XiGWS0qLG/E5JxeD89pHfwnDJKtxkl7LcSD625vLAch7uqctoERMJavNvtmiNRBvcL4zW67mFRPea/9HepzmCrSlvKEtue3E31DvS/1K1UVthXbv25ymcxVI73kkvTlOwfwm45tjHzEt1yRfChAL8a2TGrlYTLgSrkA76D/hO0wfQdlivxSJsp2Mt7P8R6buZXcy4kPwjNGcDaZkIOehE/nwgJ4mBOw8eOlVB6UTfAzfNMsmeTGdHmRVb0tPeSf0o0T6cyJdIS4j3tQfiLj5BGy7DK+ySzz5GlOxNpjWHUGqx/BqgZKFk+YdZYsYEweq52Pxez9eU9Pvvhe6S4N3dJdJkljmUn/HPx/PlGST5Qs57RsTAfWEjjW+ppcDJv6iU+WQaylL88nmPEe3t1ORkkLflNkNPPkkDM3QAMfvUGmi7VKnCtQxSlu9ShdpQ2T6vtaqiN1mw7X7TpULffEgiir7SLT7WJFNclcdtJ9xP5+CnFXh+F3UKTTsNjfh5TvB6uBLdyyUefJk1oAy9CrPNNt1E2ezywfPq0vSbH+AR86JBv0qKyj4jZP1tA8r6mWySwHDdRCYm2pJDRfuutUIj2H2M7EPsrr6x3/p/LerroeMfh+DM9JITYa6tWwmdaETeRRdmGuDqOCDNexOkIz2Z10/g3R0dqV2nAnlSGmK3jORj7PfWKf9tMTcB59k6oS9SzV+5knk9yYQ2seNWglXriSnFlAFZpDdRpFDWrklvXMvYV3vML7TsCH6BvUnQZBDjnGRixmngLevkBzmWsZ77D8sxbyJU/nsONj2fmErPDslEt2epQYsNxTR//HREBDb71P7n+XXXoLTqLtbnNIxpM1Ld92JNP2Jr7S5Bf8bpVvEyvfgg6yRdrLNjz2KJnrmGdkGx/3OGnHPSXGHaYqnKCRpS33hTj91WETVmqefCtMyOdhd/ks7Cr1YSepDCuo7tYThmn09JeKcAhti4EL4U7mM3UpXIg9D7t53C2IufqUjCVBD7ze6v9Bfg/zhjflk/CU/DuMufWP8nH4Zzw+7reFl4mBV+nfL7X0m+VVnnhDLhMRo6UZPvQlc5saAAPlC965DrUVIvW4fI5tK3VlPcRclUo6rXQfMYWxdoMwtU4KaC2kJZxKK1kEaxllLXG1iZy2SXIlUhsgRma5Ghazb2vEdsZaO+Qa6/sV+1NCvoq5+j1R9QqnEZNezNqLvJoFUesByOINATEl0Aq7qe2wg1YgfyGfnOTEInWAfBdw83pIq/CQSN2Ux1h3ObWynC+shsBb1RAjb3dBtebe0Qa7tc5AIEd0MqSzclOnoZxWNQQyW/dCaVLdry+idhDz2/UF1meqDHsZLZunVI5iibk6zS6ephXID6mjc7U+qTJYbwpPVvLUBahH13s7RSqwXINPsFQ4F3iqWj8KyyHuqpr9KHdsT05Th8/jrTFX/6DmngdbYz/dSSTGXP3WsdY1j/W+YCdvrauu6vVH8gVnH6kr3OkCbohLtEZtRyOVp7VEfsCJV8pmsZV1xbfS3Mt64mHt8cMAD8giimeh+uggTnSQ5V1qzUmqBndX7mWZEPA/oCXE/yzUPJ0A+fT+V0dK6PueoW24pXWlt0xb8iXNUefZ6Wu+o0259dztZ/c497ASsb0dxt9R3EMCKtZEauIDqATechcZIKAu9iW6O4utvgy/LUPdgYemehSN04lkqRzmG6Y/JruspncQGTBdl2PrQV9/9iGQE0Rfufya3gP4/+uyAvUMN/ZnyLYBmeVy2EjeCW0F3yEPJegt525XBfa9lbKa+0HA2uz/SHZTy5TnqMp7UYXcoRbIEfkfhRJivhwOAAA=",
"H4sIAAAAAAAC/z2VDZBOZRTH/+e+u2ykVY2vKV9NtVKWlkmpUDtj2kIpX1vtTJMhmhKVkTAIkyYRJgzZ9a3UUNYstQrja4uwjNhK7Ehjy5a1Q2Xj9jvP+2Z2fu/9n+d59t7nnuf8z70t7WVNVGPLtMZWHwQXiX+H0/AzHINy2As74WvYDMVqYht1E7SEVtAGboP20BFy4B64D7pDLvSCR6EPPAmDbYOetfV62j5Rvn2sgbYSVmiALVd/K9JTVghLYBHMgskwHsbCaBgJL8IweB4G6RHoHugHj0Eu9IBu0AXaqAtkQxa0gqbQAAz+URv9DiegHHaorUrgIyiC+TCT8ZnKgs7QDR6CPHgcBuo9FWiWhmi2XtT7Gq15Gq+FjHyoxSrUci3jbiu1Tmu1WZ/xhGJ9wzMO6gsdVamO6yv9om36jZlzKtMlHVC6HVJD+143WIWa23G1tpNk+xfdZWfU2ar1ACfX1f6FyLpaPWgcyIZ2cDu0gqbm552ROvXikHXPiL+V79Cf4HORvBYKIKn8bmlBXdBFHQLfV1pq7nSqMopZXWD3WoGNtKQaB4mgfH++z4apFdkg8ycMg+HwMoyEV2AcTLUaNdQ69r0SiqylLbIWNt+a2BxraLMs3WZYncaThdftB42iTqOweh33T6oySE+N1XGt1Vry+LGVKRHe2uvEa+baEPUgLz3Z7UMWx7lWF/eyv+M8uxD3sfPxE3Yuzrez8QtWFY+2M3G98B8boMRaq9RaaavdrPNXZ7JTVeUV9X8l3RBquMje01KbC4u0jNpeZku13FZpha3VKjzhu1ti32ounhtn34X3GmG7ydBODbEvg18ywp0egZ7cLctmqIVNI/+TVN/GKdar5C3pl9FXfXEMjtsA/WkPq8YeZK/duHYl7qwbU6sXpdxWGNznLnQ3+hPdqU+m3Nsr5eyclOu9C9Rpo05BBUThbct1Ok4LqiTlHHdNRhg5qC5wH7q7DiuXqs/TT3jnlAZRU36PI9T/Iep/N3+JMFIM7pcoRBU4Ki38roAlejN4LCOMnNcE6vNN6nNsyIXftVZ9cXYeK/x9KziVTXY5XsfprrGaeKlVx/Ptt/gdzi89rKixu1Vr2bpgd+ovu0P1w7Pdt+7ppM+7pfyfxQ591l3szk3I67yOPGbaKGrKI3eqO9hd7WtKVMX6atxfI6/Qe6nQobbeRtjn9pJtttesXhh1/7xhOVw7cG3HtS217XVdCWlBldn1tseus93WgLnKMNfvqmoeVD/UmJRS1A9X+Ewl/1VJJ6mks5yxA4rCqKLmuMDjWrrNFfYehehX24fy3xO2S/WCOm/bydFWcvS1LtsWKdpCrnz+MN+Jg1TGfqpnH/19n62BFZyAz/5AlR+hynfCDu6z3fZrmx3WV3aUc/V1+6nAclus2IarURgpY2SHLWDtHJgF7xLP4B7Ttdve0l6bwD1f11m+BooGsFfPfzObaEl1vU1CJft2C/bvaoraaTA8qPacZQddinsrCvPv6lxcP6gpMEg3Ua9t1VG3sjpLlXFfztnXTIcxqo2jEM3UKSpolzLp4k4OOifECbzznJ6Bp+1xnuFRb1Q6agpjbzG3EL0wxAn6QrkKye56shuFaANnkK419PAS2ERPXw0e4wlUBZ0xqaogUhWdvMrapFQFJFD5jOUR5YXxfNRgxs+pk12i852Vj3t0St65r7FOVERH6MG4R9cEtVd/UMcX2aerI/hsD73Hnf8JlDLu6iRUEqUrw65ANX2qmu/XlRAn6AFTWTMNxvCOHh0MqkRbcNpOVrj6lL8i+belkLWz9TbjrhZqFDkfw90HWE/rz96GBnqaxxF1cJw626ukuoj/Iq1mRQkkglrDupKwdhonNE+NWXGPZdLhMoPKQd3tHcfuJ08dQ3ZHoApQGVbK25Qy298uayhEmszvWHIY6Qm6eT7dOtIEvPUq/Tvi7XJ4Rg7qR2tGbd+CWsB5rwXe2RppD1+diO9kX57bl7EP2OMH5Ps/BOMmoqoJAAA=",
"H4sIAAAAAAAC/z2XfWxX5RXHz7m//njrT9yMEDfcGG0F2hKkg1YFlPLimKblJYw3jZuwuTiky1pE1xEHLq5OSbASEmd1owyXOi0OmEBkg5htujriCJNGl98iK0Ip0hbQ0spLefY5597yx6e/7zn3PPd57vOcc+7tU+n35E9yWqZrL6R0ug6HmyAfJsIdMAfmw0pnCtwK42A0jIThkIZ+Wak90AHH4EM4DO/CQdgDO+AVaISXYQtshCehFqrhEXgIHoDFUAFzYBpMhiJZAguhEu6Bu2E2lMOdWixT4Tb0ZJgEE6AQxmqh5MFoHS+jdJzcpGPlRr1FbtAC+RJkNF+Gap4M0jESQZBvyCXogfPQBZ9CO3wiY+R/8LHkSVby5SMpkFa5RY7IWPmXjJN/ynj5hxTK36VI3oYD8BbslWLZze8b8Do0wXbYCi/BC7AZNkGdMxEmw20wDWbAHPg2VMACWAzL4QFYAQ/BKvgx1MKT8DRshOdgC/waXoZGeAX+ADtgF+yB/XAQ/grvwmH4ELJwDE5AB3TCOeiBi9APaa2T4XADjISvwmjIh3FQDLfCFJium+EFeAm2wnZogtdgJ+yFv8A78D78Gz6C/0IbnATL41zP5jhTjyVZVeSnF+/k08mq4+hIskRu0wGVJe8HVI0OdXVCp+ppOEMtdOnt2q1lepYqOEvW9zD3kCTqLu2DL+CS3qlXoB9/YGQk25LqiVUjtZJy9Vu9B9Ym1nas7braow5DrQyok5Ljaj98AD0QX/uFq0avvrTGKuv3N2UjD2k7EXa1VywirtTp15SNn8tezJVqvc5VGeRDHoyhmkbD1+Uu/ZrM0JupsJtllo6i2kZRdaMYFY//gXWQ5E6d/Mb3reZ044hq/LUeUc0M1dSd+e3vsGtqrHz/mlqraT+nWmp5Ndj9H2bmyL11/iyxejRROyV+qribxYqe4vtZC8slVs8mO1vLycWqiN1amKhteiXEyjInVtlE9QT6W4hV9prapp0hnagrYZf2h0OqkhNFYrnUE/o8MutjBnxZPRVSXiW9TrHmuPUozIchyfNZFcU72RPmyqkQKyotDPiKkqvtIfbFPSNWc+kEsRrjvrgGToWMK+tJ1p+sb1kfs/5mPc/6n/XJCUlfjfchHlvr99sJtTI0UYflQVjt3eGwx8x1VnDvFdSHRQ2HXPkjY96QwdIsg+g1afkdrJSUR1TQCxdCWuzZh9IXhjG75UZ/qNZB7h1CZ8mR/zDiA1F5Xz4PO1iPXZEkt221n4QBtZirvUnXiFUveTUoUcUqWqgZLdLr+aX7cwbi9+qXC+GIdIYDEntCmMIq7oZ13Mc8Z0Ka6B6vxT3ymf4eHuPJYk+b9OpZuaBL9ILeT19YqRL9lJF2td8rLqu7YdE11Z6od3QXc2a9itu9dg/pxzxv7MnXk5DyXLaMrYcctxpgC9TrMs/UTnLRMszUXlZ7UE+To32ejUNZ6zRfb4euJdq8EvWEYX4a18Eo+R7vswf9/MbzFhkvP6Eqn4CnyIJfMadF5shSTuFe9moi52l/+0OcaXm8oQplpkyClF85Tc51hMF296QCn9VnZKNu4vdFeUZ/I3V8FdRpM+yiq73pnS3+emj0/lXr3wWDE9Uoy3hPzOe3gr3/lr7KW/5V38NFMII4U0fJgPfgb7pE3mZnDvBFsV9X+H6OEKvGDk4xcuuEjsS/M8mWo95VzNola4iJv0MekeWwgD6Ucs93mKNCF3CHPPkRVfO4xupGWZWoCRCJ2SP8qqm+YFctd9vDZonVqbCbPe33/GiTy2TPZa3kDbKE0469e+Qqa4nEMu+kZ5+pM+ErMAnK8HSHqXouTNfzoRx+zljz2LXT4Y7EMtXOb1rKpUwrpRRmazmd1ewU3lU6Dyp9vWaVo9KyjqvriKon+nlGmR3hXYV6PFH1kJaLIVDvRkYvBiOIjQ+QISbD+OC2eVul3mlBt7gdyTxUOaRczcM30/3ldI1KSLkq50uqEiL+rsdaj99UpdRg1eCfIQ9j2WmZKpf7sO7Hn8EKwfymcvFdDeb/IhRQ9YX4TV0N35TPQpnYThUw0ihBl7ht3u4wT7pCpVwK5Ty12RHju8Ox0BVyXJ0Ln4fOcBHPpWB71BXqIeVqHePqIS0/4371TglXSty26Bp5XtZIytU62cD1DczboKXa5MzWBqeUXW/l73FntrY6pZxKFee9TDuY0VSVXsW6ykoasJrIo5SrBjpcE2eflqV8A1fx9q/SEiqsxG0buwbW49kgkVtLwVZSI03OBvQGtyNWUiPHIeWqFf9xjdfdQqTRim5122IyrDUQE3xshifIsPIz5EknOZJypWoEj98HzcQ3e/w+1D7uflS7wnHncmgFsy26gCslxJR4dIG0aYGvpYB1GCXoErfTzFTGLKUwi7lnqdlpnrdUq/AsY1eXurad/TPX3/KKMXXEseilrLLKyRCdq2bbfBnOKTCfYTrjp9NCfIvvcAu0ssOtXuPz6d738qYy1RUW6dmwhIq+D74LjzG2mF25XewuL9K5GnS4vaM5o00QMUcbfOrP3AamnmCOOrDT3wpNqPPc/bxabv6SHXhOLe+aqfA3IZJuVtPtI0aSzSPlMnEV/J80EyI6/Ty+FhajXue/ntfo9hH/NeTynZ6L78vsUoHvVB/ftH36Q/0//bx+XW4OAAA=",
"H4sIAAAAAAAC/2WXeXSXxRWG3/slJkEhgCsoGA4gixBFDtblIC142IwKBhABsdrS9LSaIio0cljlCEJZgqgVXIhlEWhFigoupVUWU1YFAZWlEDAEwhJBDDQSvz53vp9/9XAefu/cmW+WO3fmTqakl2qasqwj5CrT2kIzXQ6NoAk0g5bQBtpDB+gEt8Ed0D3QDjpBZ+gO98D9MBQK4A9QBBNgKsyA2fAylMBSWAkfwlrYBF/AHjgIx9QFboeboYNVMpdK5lSpFpAD19hxXQWXQjZkBGpAlmGZUBcuhUbQFFpAG7iB2k7Q2S6os52FE1AOB+BL2A4b4RP4AN6DtwOdoAO0hzbQEppBE2gEl0MDqAtZkA6CC3pb5+GsVui4lsBCWKAKfr/RYh3UUu3RW9qhldqsVVqv9/WxPuLfGq1GvaO1fL1ef9OntCzli436i7bodW3TK/pML/PlC9qpYu3WdH2lqfT2rPZpov6jcSrTaB3WKJXrSUYcrkr9Xt/qYVVrALPKV43uZYZ5zPROZtwZH94SYuTi8H+y4xPCzriX3XPuDZ+9j+ZtIsY/HW/X0TgtqB2qgThOD6X9OhMfgUw7Eyct39VxWnZPxZbHWpQap0CJ/W7ItxxlpOxXqqddCnHc207FeVZJT772f+p5JcpXlB7ULs3HByWKiLWkzr0ahd7bQJSK0qKUyoeLQs0FFeichoW+gjeCtU3qjGSGebqlLVEdhfk9CYnKp7/0lJL6W3U80E7GUbAXh7Fc5dsbrDA/nI6icBqi1Jn4Iqy1RHm0yA/s0X34/D5OQFqouQ3ahi/ct58rU9lBbdIP8Sf6b/yWquNJ+j4eB6PRo3Q+fpKdeFy1caFMj7LKwXpQ/fQEffj3W1VfdYLaQt0/GGcVNSv4XcZaFmF/gyh4TrlYve0nug67qx26jBi7Sgd0jbKCfadu1Pe64/+iKNOO4gVvsYw4i8L/s1UUxriXM3C35qoHdrf9VVNSqpC4rxPKvsNrNYPon6YNlEs1Ses0Qf/SeH1IdEehVYnmMQ/f8ZyUl3yProNrbQq3hVPMmCEmuH++Y75pYZQ5rMdPX1L6HeMVcLoyg83j5gPOVwWt/YsqzlEVJzc91Pq5Tc7wcby3yupCVfyenYjfIT5XWEWcEazLYJHV0xuWrdesgeYSyVGoWQfpofySXaE51lizPc6CpZi6aZaliZau0RbpCfsxfsxqOVPe5rlU7D3FHR4FS7G1Rvn/xdaL1bh6wa7T69YylIqC/XSqrogxivSq+T64rdp66oL1YDZeOm95qrW7lBb1Yv+91ev2NPMfrQU2RottnN7kRlhqk2Ay65sKr/Kttyyx4VoCyyEK9v2QqGW2MKiFsNUjALXQFrHyRdj3h7bv04+rA3YrXAF18a7H4HANUW/uuF8QMc30Hu3cOh09i1gp5vbJCLE9Sp2Jjev1jK7VZGomc9tkhppuxNDtxFNjLefrUp2Ny3QqPhXmtE+fQaLm2352wZXPcwGU2Db2bhte26axlKPQem/4wtU224HaG2yRZQS133aG9ewii2zlt9RW06a1/dpa2R8tLaiu9qDl2RBL7DlWgN3L/W2QjYYolPLCHTA62IbaY/YUdi+9GFrUwXKW+EgLyvtoYoNTpUwbFnJdulqSoVqSrdqqN9xDvVvawyDOaFK6Bg7HdejTW9xAhKUF1VR9iN0+lLytx7vnsYxQul9xODEPcToHwh0QJfVki7SgPPN5zoiCzfN7lMolnZiZl5O8/wV5P7kHj2mIHdUr7IPvRQkeWGh9iQRf8Vx41Qbaer7+2q60veR59/puS7dS+BjWmNlH9iOR41/Mtl9ZMX6ZaY/adCtkHT+9AcrDrLx0OdQJcVWX27A2LidjxToRN7LjcUdu8nw7HT9k5+PHae+tjsVNONMjrbmNtMbsZ30bz4tiqp3kNB7Rp7ZOW2yNttsq7bTl2m2L9ZU1IR5Okfn8qxF2M4wkVpI+2lmRdYG+8Ag8zSzHU/MM7Saxk/VCabw1tImWZc+yvqm8d2bZd8TWJsZYp6/tI/pfqYO2RGWMddTKORH+1Th6H0s/Y+h9DL2PYeSMcPv46TpoNXEZq/vGjsUVVsYN4zXrrYM22M/QXdgtPyUVcWSJOohK4zVymHt3n97UdiWlpTrDHXqG9l6ax92Ypvp2RrU6DeXYvdTYTqdUA3Ob58kHmWuiupEvMkO0lAc64c1WkGMVRGeF6jEHr50bdu4J9bCxxGmi5hA/6UEN4QXxgO6yAeiL5HZv/2fdCUN5hw5LWWfrFnueN9085dp8cnskj49p+CdRM+1xosJjX+pr54iCs3E/+zYewD4OJDIG47OhzLiAcb1VA/3GGupR3isj8ZCPM1+F9iaWS0LpNRVgeZgs9AC/ffm9i7uvFzdET9tA3O9CV3JCL9bV6maN9HNuwM70eCs7cjN71pF53EgU5jKH9oyby7je8lrGbq5fWgv5zE/EhczrtylVFbt/svnNZncTZczf1dUySAsqm4xhIYvUcktmWVfsrs6pOznzbuyb1Jy82xS7q3Vk/NXcsxfhx8bQWoPIN4OYtZcjclpXMlg3Wrt6yfpQ6oN9mrWi1Aq7qxm0f5kbhjuD9a2wy/zOQK1hh9ZQcvuL3MEvBfuL+jsvzwUQ8TreSCSsw+7qXfLzUl57Eff/u7x1lmN3NZz38zCyeEQ8jmLPJ3Lzu5pFzUReDtM1k7oBVqWukKhC/iaI1ISYa6qG7KOrdoGGeDLmRRBZqRJVqy9RP/CyqlJ/xnR1UiN0KLy3NpNtviRffc4rYQPv9c3hvdqGvH49O5qo1uGdWGM9rBoS9WNQDxDHXcDVODw7AvUnG4/fRgT/jgdXu/DHLnwT6Yj2ct+6Fx7hzfVQePcO5Cz2l2e5BbYbH+5CnWcnzrM3Ef0vhnmonZZtOy1GHeavkhrw2kOMW4a6V2n8fVeLasHr9ib1Y37nOPv1iO5IOURmrm7ChhfjnnaIFf1bl3CTVsf/Azcs/yB2DgAA"
    };
    static readonly Color paper=Color.FromArgb(248,246,236), mint=Color.FromArgb(112,239,210),
      dim=Color.FromArgb(163,173,182),flash=Color.FromArgb(255,134,159);
    static Point[] Curve(BinaryReader r){
        var pts=new Point[r.ReadUInt16()];
        for(int i=0;i<pts.Length;i++)pts[i]=new Point(r.ReadInt16(),r.ReadInt16());
        return pts;
    }
    static void Text(Graphics g,string s,float x,float y,float size,Color c,bool right=false){
        using(var f=new Font("Arial",size,FontStyle.Bold,GraphicsUnit.Pixel))
        using(var b=new SolidBrush(c))
        using(var layout=new StringFormat(StringFormat.GenericTypographic)){
            if(right)layout.Alignment=StringAlignment.Far;
            g.DrawString(s,f,b,x,y,layout);
        }
    }
    static void Rect(Graphics g,Color c,int x,int y,int w,int h){
        using(var b=new SolidBrush(c))g.FillRectangle(b,x,y,w,h);
    }
    static void Dot(Graphics g,Point p,int r,Color c){
        using(var b=new SolidBrush(c))g.FillEllipse(b,p.X-r,p.Y-r,2*r,2*r);
    }
    internal static byte[] Render(int id,string title,List<int> times,bool switchable){
        bool lap=id>=4;
        using(var stream=new System.IO.MemoryStream(Convert.FromBase64String(maps[id])))
        using(var zip=new GZipStream(stream,CompressionMode.Decompress))
        using(var r=new BinaryReader(zip))
        using(var png=new System.IO.MemoryStream())
        using(var bmp=new Bitmap(1080,564,PixelFormat.Format32bppArgb))
        using(var g=Graphics.FromImage(bmp)){
            int distance=r.ReadUInt16()*(lap?2:1),streets=r.ReadUInt16();
            Point[] run=Curve(r),gates=Curve(r);
            g.SmoothingMode=SmoothingMode.AntiAlias;
            g.TextRenderingHint=TextRenderingHint.AntiAliasGridFit;
            Rect(g,Color.FromArgb(246,13,16,21),0,0,1080,564);
            using(var wash=new LinearGradientBrush(new Rectangle(0,0,1080,112),Color.FromArgb(103,46,70),Color.FromArgb(17,21,29),0f))g.FillRectangle(wash,0,0,1080,112);
            for(int k=0;k<3;k++)for(int i=0;i<5;i++)if((i+k)%2==0)Rect(g,flash,38+i*8,23+k*8,8,8);
            Text(g,"LIBERTY   /   STREET SERIES",96,23,21,flash);
            Text(g,title.ToUpperInvariant(),34,52,43,paper);
            Text(g,lap?"CIRCUIT     /     2 LAPS":"SPRINT     /     ONE WAY",1045,26,21,dim,true);
            Text(g,"WIN",884,69,19,dim,true);
            Text(g,lap?"$3,000":"$1,500",1045,56,38,mint,true);
            var state=g.Save();
            g.TranslateTransform(36,126);g.SetClip(new Rectangle(0,0,488,348));
            Rect(g,Color.FromArgb(29,35,43),0,0,488,348);
            using(var pen=new Pen(Color.FromArgb(59,68,79),3.4f){LineJoin=LineJoin.Round}){
                for(int i=0;i<streets;i++)g.DrawLines(pen,Curve(r));
                pen.Color=Color.FromArgb(13,15,19);pen.Width=15;g.DrawLines(pen,run);
                pen.Color=mint;pen.Width=7;g.DrawLines(pen,run);
            }
            for(int i=1;i<gates.Length-1;i++){Dot(g,gates[i],8,Color.Black);Dot(g,gates[i],5,paper);}
            Point start=gates[0],end=gates[gates.Length-1];
            Dot(g,start,13,Color.Black);Dot(g,start,9,flash);
            if(!lap){Dot(g,end,13,Color.Black);Dot(g,end,9,paper);}
            // One direction marker on the opening straight.
            Point a=run[0],z=run[1];
            for(int k=2;k<run.Length && Math.Abs(a.X-z.X)+Math.Abs(a.Y-z.Y)<24;k++)z=run[k];
            var marker=g.Save();
            g.TranslateTransform(z.X,z.Y);g.RotateTransform((float)(Math.Atan2(z.Y-a.Y,z.X-a.X)*180/Math.PI));
            Point[] mark={new Point(-7,-9),new Point(11,0),new Point(-7,9),new Point(-3,0)};
            g.FillPolygon(Brushes.White,mark);
            using(var pen=new Pen(Color.Black,2))g.DrawPolygon(pen,mark);
            g.Restore(marker);
            if(!lap)for(int k=0;k<3;k++)for(int i=0;i<5;i++)Rect(g,(i+k)%2==1?paper:Color.Black,end.X-10+4*i,end.Y-6+4*k,4,4);
            g.Restore(state);
            Text(g,"PERSONAL RECORDS",564,122,22,dim);
            Text(g,"TIME",1045,122,22,dim,true);
            for(int i=0;i<5;i++){
                int y=169+i*61;
                bool saved=i<times.Count;
                Color c=i==0 && saved?mint:saved?paper:dim;
                if(i==0 && saved)Rect(g,Color.FromArgb(26,50,49),558,y,487,56);
                else if(i!=0)Rect(g,Color.FromArgb(54,59,65),558,y-3,487,1);
                if(i==0 && saved)Rect(g,mint,558,y,5,56);
                Text(g,"0"+(i+1),579,y+13,25,c);
                if(i==0 && saved)Text(g,"BEST",647,y+16,20,mint);
                Text(g,saved?SprintRules.Clock(times[i]*.001):"--:--.--",1024,y+9,32,c,true);
            }
            Text(g,(distance*.001).ToString("0.00",CultureInfo.InvariantCulture)+" KM    /    "+((gates.Length-1)*(lap?2:1))+" GATES",36,497,24,paper);
            if(switchable)Text(g,"PGDN   /   LB + X     SWITCH EVENT",1045,499,21,dim,true);
            bmp.Save(png,ImageFormat.Png);
            return png.ToArray();
        }
    }
 }
}
