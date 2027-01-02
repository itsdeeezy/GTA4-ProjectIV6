using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Reflection;
using GTA;
using GTA.Native;

public partial class VIWinter : GTA.Script
{
    // SI units throughout. Pure functions are shared with the offline harness.
    internal static class TyrePhysics
    {
        public struct Eject
        {
            public float along, across, lift, radius, life, opacity, rate, grip, compact, track;
        }
        static float Unit(float x) { return Math.Max(0f, Math.Min(1f,x)); }
        // Derived from axle velocity over ground. Steering changes sign when backing.
        public static float Steer(float speed,float yawRight,float wheelbase)
        {
            float s=speed*speed;
            return Math.Max(-.59f, Math.Min(.59f,(float)Math.Atan(yawRight*wheelbase*speed/(s+1.2f))));
        }
        public static Eject Wheel(string tread,float width,float depth,float rho,float forward,
                                  float slide,float spin,float outside,float noise)
        {
            Eject e=new Eject(); e.grip=1f;
            if (!(depth>.001f && rho>0f)) return e;
            float powder=Unit((390f-rho)/300f);
            float cover=Unit(depth/.035f), deep=Unit((depth-.07f)/.21f);
            float mu=.585f, groove=1f;
            switch(tread){
                case "winter": mu=.72f; groove=1.14f; break;
                case "race": mu=.37f; groove=.61f; break;
                case "drift": mu=.415f; groove=.72f; break;
                case "off": mu=.54f+.135f*powder; groove=1.28f; break;
            }
            // Relative to the game's own tyre force curve. RAGE resolves combined
            // braking, acceleration and cornering, preserving drivetrain and ABS.
            float scrub=Unit(Math.Abs(slide)/(Math.Abs(forward)+2f));
            float scale=mu*(.86f+.14f*powder-.115f*deep-.045f*scrub);
            e.grip=1f-cover*(1f-scale);
            float rolling=Math.Abs(forward);
            float speed=(float)Math.Sqrt(forward*forward+slide*slide);
            float churn=Math.Abs(spin);
            // On film a car at 5 km/h throws nothing: snow leaves the tread from about 7 km/h and is a plume by 25.
            float go=Unit((speed+.85f*churn-1.7f)/4.6f); go=go*go*(3f-2f*go);
            if (speed<.18f && churn<.3f) return e;
            // Swept volume per second with a short contact patch for broadside
            // motion. Trapped snow in grooves is lifted with the rolling wheel.
            float flux=Math.Min(depth,.28f)*(width*rolling+.155f*Math.Abs(slide)+.45f*width*churn);
            float loose=(.12f+.88f*powder)*groove;
            float flow=Unit((float)Math.Sqrt(flux*loose*1.65f));
            float plume=Unit((speed+.85f*churn)/18f)*(.28f+.72f*flow);
            float kick=Unit((rolling+churn)/22f);
            // Backscatter trails travel. Extra spin throws material opposite drive.
            // Side slip shoves loose snow toward the leading edge of a slide.
            float trail=forward*(.055f+.105f*noise)+spin*(.25f+.14f*noise);
            e.along=Math.Min(7f,Math.Max(-7f,-trail));
            e.across=Math.Min(7f,Math.Max(-7f,outside*(.3f+kick*3.1f)*(.58f+.74f*noise)
                        +slide*(.36f+.20f*noise)));
            e.lift=(.44f+plume*5.15f)*(.6f+.4f*powder)*(.75f+.44f*noise);
            e.life=Math.Min(1.18f,.1f+.2f*e.lift);
            e.radius=(.028f+.31f*plume)*(.73f+.56f*noise);
            e.opacity=(.08f+.59f*flow)*go;
            e.rate=(2f+13f*flow)*go;
            e.compact=cover*(.14f+.25f*powder+.12f*scrub);
            e.track=cover*(.24f+.43f*powder+.09f*scrub);
            return e;
        }
    }

    sealed class TyreRig
    {
        public float frontX,rearX,frontY,rearY,width,drive;
    }
    sealed class TyreState
    {
        public Traffic v;
        public int id,model;
        public TyreRig rig;
        public Vector3 origin,forward;
        public readonly Vector3[] last=new Vector3[4];
        public readonly float[] phase=new float[4];
        public readonly bool[] trail=new bool[4];
        public float elapsed,poll,grip=1f,idle;
        public bool planted,allow;public readonly float[] deep={-9,-9,-9,-9};
        public string kind;
        public void Lift() { planted=false; Array.Clear(trail,0,4); }
    }
    readonly Dictionary<int,TyreRig> tyreRigs=new Dictionary<int,TyreRig>();
    readonly Dictionary<int,float> tyreDrives=new Dictionary<int,float>();
    readonly TyreState[] tyreCars=new TyreState[7];
    readonly float[] tyreRanks=new float[6];
    readonly Traffic[] tyrePick=new Traffic[6];
    readonly Random tyreRnd=new Random(498);
    float tyreScan,pileReport,lastRescan;
    Vector3 lastCoverCamera;
    bool tyreLoaded,tyreEnabled,tyreError,tyreMission;
    int tyreCount;
    string tyreOverride;
    static int TyreHandle(Vehicle v){return ((GTA.@base.iHandleObject)v).Handle;}
    static int TyreHash(string s)
    {
        uint h=0;
        unchecked {
            foreach(char c in s.ToLowerInvariant()){ h+=c; h+=h<<10; h^=h>>6; }
            h+=h<<3; h^=h>>11; h+=h<<15;
        }
        return (int)h;
    }
    static float TyreF(string s){return float.Parse(s,CultureInfo.InvariantCulture);}
    void LoadTyres()
    {
        tyreLoaded=true;
        string home=AppDomain.CurrentDomain.BaseDirectory;
        // Local reads only. Never supply a replacement handling file.
        foreach(string rel in new[]{@"common\data\handling.dat",@"update\common\data\handling.dat"})try {
            string path=Path.Combine(home,rel);
            if(!File.Exists(path))continue;
            foreach(string row in File.ReadAllLines(path)){
                if(row.Length<12 || !char.IsLetterOrDigit(row[0]))continue;
                string[] c=row.Split((char[])null,StringSplitOptions.RemoveEmptyEntries);
                float drive;
                if(c.Length>16 && float.TryParse(c[7],NumberStyles.Float,CultureInfo.InvariantCulture,out drive)
                           && drive>=0f && drive<=1f)tyreDrives[TyreHash(c[0])]=drive;
            }
        } catch(Exception ex){Log("Snow drive data "+ex.Message);}
        foreach(string rel in new[]{@"common\data\vehicles.ide",@"update\common\data\vehicles.ide",
                                    @"common\data\iv6garage.ide",@"update\common\data\iv6garage.ide"})try{
            string path=Path.Combine(home,rel);
            if(!File.Exists(path))continue;
            foreach(string row in File.ReadAllLines(path)){
                if(row.Length<8 || row[0]=='#')continue;
                string[] c=row.Split(',');
                float bias;
                if(c.Length>3 && c[2].Trim()=="car" && tyreDrives.TryGetValue(TyreHash(c[3].Trim()),out bias))
                    tyreDrives[TyreHash(c[0].Trim())]=bias;
            }
        }catch(Exception ex){Log("Snow model data "+ex.Message);}
        try {
            string file=Path.Combine(home,@"scripts\VIModShop.wheels");
            if(File.Exists(file))foreach(string row in File.ReadAllLines(file)){
                if(row.Length<8 || row[0]=='#')continue;
                string[] c=row.Split('\t'); if(c.Length<13)continue;
                TyreRig r=new TyreRig{frontX=Math.Abs(TyreF(c[7])),frontY=TyreF(c[8]),
                    rearX=Math.Abs(TyreF(c[10])),rearY=TyreF(c[11]),width=TyreF(c[3])};
                if(r.frontX>.3f && r.rearX>.3f && r.frontY-r.rearY>1 && r.width>.1f)
                    tyreRigs[TyreHash(c[0])]=r;
            }
        } catch(Exception ex){Log("Snow wheel data "+ex.Message);}
        Log("Snow tyres measured "+tyreRigs.Count+" drive bias "+tyreDrives.Count);
    }
    TyreRig TyreGeometry(int model)
    {
        TyreRig r;
        if(!tyreRigs.TryGetValue(model,out r)){
            var film=AppDomain.CurrentDomain.GetData("VI.ModShop.FilmLightFit") as Func<int,float[]>;
            float[] w=null;
            if(film!=null)try{w=film(model);}catch{}
            if(w!=null && w.Length>=8 && w[0]>.3f && w[3]>.3f && w[1]-w[4]>1f){
                r=new TyreRig{frontX=w[0],frontY=w[1],rearX=w[3],rearY=w[4],width=w[7]};
            } else {
                Vector3 a=new Vector3(),b=new Vector3(); new Model(model).GetDimensions(ref a,ref b);
                float x=(b.X-a.X)*.39f, len=b.Y-a.Y;
                if(!(x>.3f && x<2.4f && len>1.2f && len<18f))return null;
                r=new TyreRig{frontX=x,rearX=x,frontY=b.Y-.21f*len,rearY=a.Y+.20f*len,
                              width=Math.Max(.17f,Math.Min(.35f,x*.308f))};
            }
            if(tyreRigs.Count<768)tyreRigs[model]=r;
        }
        float bias;
        r.drive=tyreDrives.TryGetValue(model,out bias)?bias:.5f;
        return r;
    }
    // Published API first, then a read-only lookup for unmodified 1.3. Only
    // purchased tread on this handle counts. Do not apply another car's save.
    static string TyreShop(int id)
    {
        var domain=AppDomain.CurrentDomain;
        var lookup=domain.GetData("VI.ModShop.SnowTyre") as Func<int,string>;
        if(lookup!=null)return lookup(id)??"street";
        var shop=domain.GetData("VI.ModShop.FilmPreview") as Delegate;
        if(shop==null || shop.Target==null)return "street";
        var f=shop.Target.GetType().GetField("fits",BindingFlags.NonPublic|BindingFlags.Instance);
        if(f==null)return "street";
        var list=f.GetValue(shop.Target) as System.Collections.IList;
        if(list!=null)for(int i=0;i<list.Count;i++){
            object item=list[i]; Type type=item.GetType();
            FieldInfo handle=type.GetField("h"),bought=type.GetField("bought");
            if(handle==null || bought==null || (int)handle.GetValue(item)!=id)continue;
            var d=bought.GetValue(item) as IDictionary<string,string>;
            string tread;
            if(d!=null && d.ContainsKey("rims") && d.TryGetValue("tyres",out tread))return tread;
        }
        return "street";
    }
    void TyreGrip(TyreState s,float multiplier)
    {
        if(s.grip==multiplier || (multiplier<1f && Math.Abs(s.grip-multiplier)<.012f))return;
        if(s.v!=null && CarAlive(s.v) && s.v.model==s.model)Function.Call("SET_CAR_TRACTION",s.id,multiplier);
        s.grip=multiplier;
    }
    void TyreForget(int i)
    {
        TyreState s=tyreCars[i]; if(s==null)return;
        try{TyreGrip(s,1f);tyreCars[i]=null;}
        catch(Exception ex){if(!tyreError){Log("Snow traction reset "+ex.Message);tyreError=true;}}
    }
    void TyreAdd(int i,Traffic v)
    {
        if(tyreCars[i]!=null || v==null || !v.car)return;
        TyreRig rig=TyreGeometry(v.model); if(rig==null)return;
        tyreCars[i]=new TyreState{v=v,id=v.id,model=v.model,rig=rig,elapsed=i*.02f};
    }
    void TyreRescan(Vector3 at,Traffic own)
    {
        int n;
        tyreCount=int.TryParse(Setting("SnowTraffic","4"),out n)?Math.Max(0,Math.Min(6,n)):4;
        tyreEnabled=Setting("SnowHandling","1")!="0";
        tyreOverride=Setting("SnowTyre","auto").Trim().ToLowerInvariant();
        tyreMission=Function.Call<bool>("GET_MISSION_FLAG");
        Array.Clear(tyrePick,0,tyrePick.Length);parkedCount=0;
        if(tyreCount>0||Setting("CarSnow","1")!="0")foreach(Traffic v in street){
            if(v==own || !v.car)continue;
            Vector3 d=v.p-at;
            float rank=Vector3.Dot(d,d);
            QueueCover(v);
            if(rank>29f*29f)continue;
            int j=0;
            while(j<tyreCount && tyrePick[j]!=null && rank>=tyreRanks[j])j++;
            if(j==tyreCount)continue;
            for(int k=tyreCount-1;k>j;k--){tyrePick[k]=tyrePick[k-1];tyreRanks[k]=tyreRanks[k-1];}
            tyrePick[j]=v; tyreRanks[j]=rank;
        }
        // Preserve wheel history when nearest cars swap places.
        for(int i=1;i<tyreCars.Length;i++)if(tyreCars[i]!=null){
            int j=Array.IndexOf(tyrePick,tyreCars[i].v);
            if(j<0)TyreForget(i);else tyrePick[j]=null;
        }
        for(int j=0;j<tyreCount;j++)if(tyrePick[j]!=null){
            for(int i=1;i<tyreCars.Length;i++)if(tyreCars[i]==null){TyreAdd(i,tyrePick[j]);break;}
        }
        if(own!=null)TyreAdd(0,own);
    }
    float nextJetReport;
    void TyreStep(TyreState s,float dt,bool own)
    {
        Traffic v=s.v;
        if(s.model!=v.model){s.Lift();return;}
        SnowCar(v,!own&&IsParked(v));
        s.elapsed+=dt;
        if(s.elapsed<(own?.045f:.128f))return;
        float span=s.elapsed; s.elapsed=0f;
        s.poll-=span;
        if(s.poll<=0f){
            s.allow=!v.mission;
            string type="street";
            if(own && tyreOverride!="auto")type=tyreOverride;
            else try{type=TyreShop(s.id);}catch{}
            if(own && type!=s.kind)Log("Snow tyre "+type+" vehicle "+s.id);
            s.kind=type; s.poll=own?.65f:2.5f;
        }
        // A repair or cutscene can move a grounded car between ticks.
        // Give control back with stock grip and a fresh suspension sample.
        if(own && (!Player.CanControlCharacter || Game.Paused || !drivingOwn)){
            s.Lift();TyreGrip(s,1f);return;
        }
        bool affect=tyreEnabled && !tyreMission && (own || s.allow);
        if(!affect)TyreGrip(s,1f);
        if(!Function.Call<bool>("IS_VEHICLE_ON_ALL_WHEELS",v.id)){s.Lift();TyreGrip(s,1f);return;}
        if(!own && s.planted && s.idle>0f && v.still){
            s.idle-=span;
            return;
        }
        s.idle=0f;
        Vector3 o=v.p,f=v.y,r=v.x;
        if(!(Math.Abs(f.Z)<.68f && Math.Abs(r.Z)<.68f)){s.Lift();TyreGrip(s,1f);return;}
        Vector3 move=o-s.origin;
        float dist=move.Length();
        bool reset=!s.planted || span>.3f || dist>Math.Min(7.5f,span*85f+.25f) || Vector3.Dot(f,s.forward)<.68f;
        if(reset){
            s.Lift();
            if(own){TyreGrip(s,1f);affect=false;}
        }
        else if(!own && dist<span*.08f)s.idle=.58f;
        float yaw=reset?0:Vector3.Dot(f-s.forward,r)/span;
        Vector3 vel=reset?new Vector3():move*(1f/span);
        float longitudinal=Vector3.Dot(vel,f);
        float steer=TyrePhysics.Steer(longitudinal,yaw,s.rig.frontY-s.rig.rearY);
        s.planted=true; s.origin=o; s.forward=f;
        float spin=0;
        if(own && !reset && dist/span<8f && ownCar!=null && drivingOwn){
            bool gas=Game.isGameKeyPressed(GameKey.MoveForward);
            bool reverse=Game.isGameKeyPressed(GameKey.MoveBackward);
            if(gas!=reverse){
                float rpm=(float)ownCar.CurrentRPM; if(rpm>500f)rpm/=7000f;
                if(rpm>.45f && rpm<1.9f && longitudinal*(gas?1:-1)>-.45f)
                    spin=(gas?1:-1)*Math.Max(0f,Math.Min(13f,(rpm-.45f)*24f-dist/span));
            }
        }
        float grip=0;
        Cover deposit;coverByCar.TryGetValue(s.id,out deposit);
        if(deposit!=null)deposit.steer=steer;
        float jetDepth=0;
        float ca=(float)Math.Cos(steer),sa=(float)Math.Sin(steer);
        TyreRig rig=s.rig;
        for(int j=0;j<4;j++){
            bool front=j<2;
            float sign=(j&1)==0?-1f:1f;
            float x=sign*(front?rig.frontX:rig.rearX),y=front?rig.frontY:rig.rearY;
            Vector3 p=o+r*x+f*y;
            float z=IV6Ground(p.X,p.Y,p.Z-.45f,.55f);
            if(z<-999f){GTA.Native.Pointer gz=typeof(float);Function.Call("GET_GROUND_Z_FOR_3D_COORD",p.X,p.Y,p.Z+.18f,gz);z=(float)gz;}
            if(!(p.Z-z>.08f && p.Z-z<1.6f)){grip+=1f;s.trail[j]=false;continue;}
            p.Z=z;
            float dep=deform?s.deep[j]=Powder(p.X,p.Y,p.Z,s.deep[j]):Depth(p);
            if(!(dep>.001f)){grip+=1f;s.trail[j]=false;continue;}
            Vector3 wf=front?f*ca+r*sa:f,wr=front?r*ca-f*sa:r;
            Vector3 travel=vel+(r*y-f*x)*yaw;
            float drive=front?rig.drive:1f-rig.drive;
            float treadSpin=spin*Math.Min(1f,drive*2f);
            float roll=Vector3.Dot(travel,wf),slide=Vector3.Dot(travel,wr);
            var e=TyrePhysics.Wheel(s.kind,rig.width,dep,Density(p),roll,slide,treadSpin,sign,(float)tyreRnd.NextDouble());
            grip+=e.grip;
            jetDepth=Math.Max(jetDepth,dep);if(own){tyreAt=tickTime;tyreDepth=jetDepth;tyreSpeed=Math.Abs(longitudinal);tyreSpin=Math.Abs(spin)+.7f*Math.Abs(slide);}
            if(deform&&dep>.156f&&own&&!reset&&Math.Abs(roll)>1.3f){
                if(qa&&tickTime>pileReport){Log("Deep tyre z="+z+" depth="+dep+" x="+p.X+" y="+p.Y+" speed="+roll);pileReport=tickTime+.21f;}
                float hit=Math.Min(1f,(dep-.15f)*4.8f);
                e.rate*=1+hit*1.8f;e.radius*=1+.54f*hit;e.lift+=hit*1.94f;
            }
            Vector3 path=p-s.last[j];
            float len=path.Length();
            if(!s.trail[j] || len>7.5f || Math.Abs(path.Z)>.42f+len*.36f){
                s.last[j]=p;s.trail[j]=true;
            }
            else if(e.track>.01f && len>(own?.13f:.36f)){
                if(deform&&own&&(front==(roll>=0))&&len<4f){
                    // Both leading wheels sweep inward to the chassis centreline.
                    Vector3 axis=path;axis.Z=0;axis.Normalize();
                    float half=Math.Abs(x);
                    AddFx(11,p-path*.5f-r*(x*.51f),axis,half,len,.88f,sign*.38f*(roll<0?-1:1),0);
                }
                int slices=Math.Max(1,Math.Min(6,(int)Math.Ceiling(len/.43f)));
                float press=e.compact*Math.Min(1f,len/(slices*.32f));
                for(int k=1;k<=slices;k++)Compact(s.last[j]+path*((float)k/slices),press);
                if(own || front==(roll>=0) || Math.Abs(slide)>1.1f || Math.Abs(steer)>.14f){
                    tracksTotal++;                              // cut by the renderer for every car (Rolling.h)
                }
                s.last[j]=p;
            }
            else if(Math.Abs(treadSpin)>1f)Compact(p,e.compact*span);
            // What the wheels throw is worked out per frame by the renderer (native winter/Throw.h), for every car alike.
        }
        if(deposit!=null){
            float wash=Clamp01(jetDepth*9);
            float targetLoad=.45f+.55f*wash;
            deposit.slush+=Clamp01(span*Math.Abs(longitudinal)*.21f)*(targetLoad-deposit.slush);
        }
        if(own&&qa&&tickTime>nextJetReport){
            Log("Tyre forward="+longitudinal+" steer="+steer+" depth="+jetDepth);
            nextJetReport=tickTime+.34f;
        }
        if(affect){
            float target=grip*.25f;
            if(!own)target=.3f+.7f*target;
            if(target>=.998f)TyreGrip(s,1f);
            else if(target>0f)TyreGrip(s,s.grip+(target-s.grip)*Math.Min(1f,span*7.5f));
        }
    }
    void Drive(Ped player,float dt,bool active)
    {
        if(!active || player==null || !player.Exists()){
            // Cleanup can run before ReadStreet, while the last snapshot still looks current.
            if(Setting("CheckTyreCleanup","1")!="0")streetTick++;
            for(int i=0;i<tyreCars.Length;i++)TyreForget(i);
            tyreScan=0f; return;
        }
        if(!(dt>0f))return;
        if(!tyreLoaded)LoadTyres();
        ownCar=Riding(player)?player.CurrentVehicle:null;
        Sub(-1);ReadStreet();Sub(5);
        Traffic own=null;if(ownCar!=null)traffic.TryGetValue(TyreHandle(ownCar),out own);
        drivingOwn=own!=null&&!own.empty;
        if((tyreCars[0]!=null && tyreCars[0].v!=own) || (tyreCars[0]==null && own!=null && own.car)){
            TyreForget(0);tyreScan=0f;
        }
        // Re-rank on a camera cut. Avoid polling the full traffic pool
        // every tick when translating normally or cycling views rapidly.
        Vector3 jump=camera-lastCoverCamera;lastCoverCamera=camera;
        tyreScan-=dt;
        bool cut=Vector3.Dot(jump,jump)>16f;
        if(cut&&tickTime-lastRescan>.075f)tyreScan=0f;
        if(tyreScan<=0f){
            // A teleported camera can be one streaming tick ahead of traffic.
            // Repeat once, then keep the cheaper cruise interval in a car.
            tyreScan=cut?.078f:own==null?.156f:.41f;
            lastRescan=tickTime;
            TyreRescan(centre,own);
        }
        Sub(6);ParkedCover(own);Sub(7);
        for(int i=0;i<tyreCars.Length;i++){
            TyreState s=tyreCars[i]; if(s==null)continue;
            try{
                if(s.v.seen!=streetTick){TyreForget(i);continue;}
                TyreStep(s,dt,i==0);
            }catch(Exception ex){
                if(!tyreError){Log("Snow tyre "+ex.Message);tyreError=true;}
                TyreForget(i);
            }
        }
        Sub(8);
    }
}