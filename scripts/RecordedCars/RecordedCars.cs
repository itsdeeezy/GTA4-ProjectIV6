using System;
using System.IO;
using System.Diagnostics;
using System.Globalization;
using System.Runtime.InteropServices;
using GTA;
using IV6.Audio;
using Reading=IV6.Audio.RecordedFeed.Reading;

public sealed class VIRecordedCars : Script {
    readonly RecordedFeed audio;
    readonly DriveSense sense=new DriveSense();
    readonly uint process;
    readonly object guard=new object();
    IV6.Audio.Output output;
    bool stopped,retrying;
    bool visuals,installed;
    Vehicle fxVehicle;
    int prevHandle,upBase;
    string prevProfile;
    int delayOne,delayTwo,strength;
    // Only tuned profiles can schedule a pulse. Clear it on pause, loss of focus
    // or vehicle changes. The renderer also yields to VI Drive nitrous.
    void EndVisual(){
        try{if(installed)ExhaustFX86.Stop();}catch(Exception){}
        installed=false;prevHandle=0;prevProfile=null;
        strength=0;fxVehicle=null;
    }
    void DrawVisual(Reading snapshot,int now,int pops,int up,int down){
        if(!visuals)return;
        if(!snapshot.Running || !snapshot.Tuned || fxVehicle==null){if(installed)EndVisual();return;}
        try{
            if(prevHandle!=snapshot.Handle || prevProfile!=snapshot.BankId){
                var car=fxVehicle;
                EndVisual();
                fxVehicle=car;
                prevHandle=snapshot.Handle;prevProfile=snapshot.BankId;upBase=up;
                ExhaustFX86.Install();installed=true;
            }
            if(audio.Pops!=pops){
                bool dn=audio.Downshifts!=down,shift=audio.Upshifts!=up,soft=((audio.Upshifts-upBase)&1)==0;
                int onset=dn?78:shift?(soft?46:21):69;
                delayOne=unchecked(now+output.EffectDelay+onset);
                delayTwo=0;
                strength=dn||shift&&soft?1:2;
            }
            if(strength>0 && unchecked(now-delayOne)>=0){
                if(unchecked(now-delayOne)<135){
                    var cb=AppDomain.CurrentDomain.GetData("VI.Audio.BackfireFx") as Action<Vehicle,int>;
                    if(cb!=null)cb(fxVehicle,strength);
                }
                strength=delayTwo>0?1:0;delayOne=unchecked(delayOne+delayTwo);delayTwo=0;
            }
            ExhaustFX86.Update();
        }catch(Exception e){EndVisual();visuals=false;Log("Exhaust effects unavailable "+e.GetType().Name);}
    }
    int retryAt,lastLog,lines;
    string diagnostics,lastState="",state="";
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr hwnd,out uint pid);
    [StructLayout(LayoutKind.Sequential)] struct Pad {
        public uint packet;public ushort buttons;public byte lt,rt;public short lx,ly,rx,ry;
    }
    [DllImport("xinput9_1_0.dll",EntryPoint="XInputGetState")]
    static extern uint PollPad(uint index,out Pad state);
    int slot=-1,scanAt;
    bool noPad;
    public VIRecordedCars(){
        try{
            var app=AppDomain.CurrentDomain;
            var dir=Path.Combine(app.BaseDirectory,@"scripts\IV6Audio\Recorded");
            try{
                string flag=Path.Combine(dir,"diagnostics.txt");
                if(File.Exists(flag) && File.ReadAllText(flag).Trim()=="1")
                    diagnostics=Path.Combine(dir,"runtime.log");
            }catch(Exception){}
            if(app.GetData("VI.Audio.R34.Pull")!=null || app.GetData("VI.Audio.Recorded")!=null){
                Log("Another engine overlay is registered");return;
            }
            audio=RecordedFeed.Load(dir);
            if(audio==null){Log("Disabled by enable.txt or no playable bank");return;}
            try{
                var toggle=Path.Combine(dir,"effects.txt");
                visuals=!File.Exists(toggle) || File.ReadAllText(toggle).Trim()!="0";
            }catch(Exception){visuals=false;}
            using(Process p=Process.GetCurrentProcess())process=(uint)p.Id;
            app.DomainUnload+=delegate{lock(guard){Stop();}};
            app.SetData("VI.Audio.Recorded",true);
            Interval=0;
            Tick+=Pump;
            if(diagnostics!=null)Log("Loaded "+audio.Routes+" routes, gain "+audio.Master.ToString(CultureInfo.InvariantCulture)+" "+audio.Error);
        }catch(Exception ex){Log(ex.GetType().Name);Stop();}
    }
    void Log(string msg){
        if(diagnostics==null || lines>=600)return;
        try{
            if(lines++==0 && File.Exists(diagnostics) && new FileInfo(diagnostics).Length>256000){diagnostics=null;return;}
            File.AppendAllText(diagnostics,DateTime.UtcNow.ToString("o")+" "+msg+Environment.NewLine);
        }catch(Exception){diagnostics=null;}
    }
    System.Threading.Timer refill;
    bool armed,refillDisabled;
    void Arm(bool active){
        if(armed==active || refillDisabled)return;
        try{
            if(refill==null)refill=new System.Threading.Timer(Refill,null,-1,-1);
            refill.Change(active?30:-1,active?15:-1);
            armed=active;
        }catch(Exception){armed=false;refillDisabled=true;}
    }
    void Refill(object state){
        // Never touch game objects or take the lock away from a running frame.
        if(!System.Threading.Monitor.TryEnter(guard))return;
        try{
            uint focus;
            if(!armed || stopped || output==null)return;
            if(GetWindowThreadProcessId(GetForegroundWindow(),out focus)==0 || focus!=process ||
               !output.Refill(audio,Environment.TickCount))Arm(false);
        }catch(Exception){Arm(false);}
        finally{System.Threading.Monitor.Exit(guard);}
    }
    void Stop(){EndVisual();stopped=true;Arm(false);if(refill!=null)refill.Dispose();if(output!=null)output.Dispose();output=null;}
    [DllImport("user32.dll")] static extern short GetAsyncKeyState(int key);
    double Pedal(){
        double pad=0;
        if(!noPad)try{
            Pad p;
            if(slot>=0 && PollPad((uint)slot,out p)==0){
                if(p.rt>12)pad=p.rt/255.0;
            }else{
                slot=-1;
                int now=Environment.TickCount;
                if(scanAt==0 || unchecked((uint)(now-scanAt))>2000){
                    scanAt=now;
                    for(uint i=0;i<4;i++)if(PollPad(i,out p)==0){slot=(int)i;if(p.rt>12)pad=p.rt/255.0;break;}
                }
            }
        }catch(Exception){noPad=true;}
        // VIDrive checks the same two keys. Snapshot has already verified foreground,
        // driver and player control before polling these keys or the analogue trigger.
        if((GetAsyncKeyState(0x57)&0x8000)!=0 || (GetAsyncKeyState(0x26)&0x8000)!=0)return 1;
        if(pad>0)return pad;
        try{return Game.isGameKeyPressed(GameKey.MoveForward)?1:0;}catch(Exception){return 0;}
    }
    RecordedFeed.RoadTravel travel;
    Reading Empty(string reason){travel=new RecordedFeed.RoadTravel();sense.Reset();state=reason;return new Reading();}
    Reading Snapshot(){
        uint focus;
        if(Game.Paused || !Player.CanControlCharacter)return Empty("paused or controls blocked");
        if(GetWindowThreadProcessId(GetForegroundWindow(),out focus)==0 || focus!=process)return Empty("background");
        Ped me=Player.Character;
        if(me==null || !me.Exists() || !me.isInVehicle())return Empty("on foot");
        Vehicle v=me.CurrentVehicle;
        if(v==null || !v.Exists() || v.GetPedOnSeat(VehicleSeat.Driver)!=me)return Empty("no driver");
        var app=AppDomain.CurrentDomain;
        var family=app.GetData("VI.ModShop.StockId") as Func<Vehicle,string>;
        var key=app.GetData("VI.ModShop.MovieKey") as Func<Vehicle,string>;
        if(family==null || key==null)return Empty("missing shop resolver");
        string car=family(v);
        if(String.IsNullOrEmpty(car))return Empty("not an import");
        if(v.EngineHealth<=0)return Empty("dead engine");
        // EngineRunning in this ScriptHook build is CurrentRPM > 0. Read it just once.
        double rpm=v.CurrentRPM;

        double speed=0;
        try{speed=v.Speed;}catch(Exception){}
        var sampled=sense.Observe(audio,((GTA.@base.iHandleObject)v).Handle,car,key(v),rpm,Pedal(),speed,Environment.TickCount);
        if(sampled.Running){
            try {
                object vfx=app.GetData("VI.Drive.Nitro");
                sampled.Nitrous=vfx is float && (float)vfx>=10f;
                Vector3 dir=v.Direction,p=v.Position;
                sampled.Slip=travel.Read(((GTA.@base.iHandleObject)v).Handle,Environment.TickCount,
                    p.X,p.Y,p.Z,dir.X,dir.Y,speed,speed>6 &&
                    GTA.Native.Function.Call<bool>("IS_VEHICLE_ON_ALL_WHEELS",v));
            }catch(Exception){travel=new RecordedFeed.RoadTravel();sampled.Slip=0;}
        }else travel=new RecordedFeed.RoadTravel();
        fxVehicle=v;
        state=sampled.Running?sampled.BankId:"unknown route or invalid RPM";
        return sampled;
    }
    void DeviceFault(int now,string why){
        if(output!=null)output.Dispose();
        Arm(false);EndVisual();output=null;retrying=true;retryAt=now;
        audio.Publish(new Reading(),now);
        audio.Read(empty,now);
        Log("Output suspended, retry after 4 s. "+why);
    }
    readonly float[] empty=new float[1];
    void Pump(object sender,EventArgs e){
        lock(guard){
            if(stopped)return;
            int now=Environment.TickCount;
            Reading snapshot;
            try{snapshot=Snapshot();}catch(Exception ex){snapshot=Empty(ex.GetType().Name);}
            try{
                audio.Publish(snapshot,now);
                if(output==null && snapshot.Running){
                    if(retrying && unchecked((uint)(now-retryAt))<4000)return;
                    output=new IV6.Audio.Output(new WaveQueue());
                    retrying=false;Log("Wave output ready");
                }
                int pops=audio.Pops,up=audio.Upshifts,down=audio.Downshifts;
                if(output!=null && !output.Tick(snapshot.Running,audio,now)){
                    DeviceFault(now,"buffer submission");return;
                }
                Arm(snapshot.Running && output!=null);
                DrawVisual(snapshot,now,pops,up,down);
                if(diagnostics!=null && (lastState!=state || (snapshot.Running && unchecked((uint)(now-lastLog))>=1000))){
                    lastState=state;lastLog=now;
                    if(snapshot.Running)Log(String.Format(CultureInfo.InvariantCulture,"{0} rpm={1:F3} pedal={2:F2} mps={3:F1} boost={4:F2} up={5} down={6} pop={7} release={8} estimated_gear={9}",state,snapshot.Revs,snapshot.Throttle,snapshot.Speed,audio.Boost,audio.Upshifts,audio.Downshifts,audio.Pops,audio.Vents,snapshot.Gear));
                    else Log(state);
                }
            }catch(Exception ex){DeviceFault(now,ex.Message);}
        }
    }
}
