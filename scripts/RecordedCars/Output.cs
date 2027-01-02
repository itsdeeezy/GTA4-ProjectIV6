using System;
using System.Runtime.InteropServices;

namespace IV6.Audio {
    public interface IQueue : IDisposable {
        bool Ready(int n);
        void Play(int n,short[] pcm);
        void Reset();
    }

    // Serialized writes, with optional refill between game ticks. Invalid telemetry discards pending buffers.
    // No native callback threads, no system volume changes, no edits to GTA sound banks.
    public sealed class Output : IDisposable {
        // Hold four blocks under normal load. If a long frame drains playback,
        // temporarily add headroom without resetting the mixer or the RPM phase.
        // The oldest submitted block can be nearly empty. Under sustained
        // hitches keep room for eight full 20 ms blocks behind that partial one.
        public const int Count=9, Frames=960;
        const int Normal=4, BlockMs=1000*Frames/48000;
        int target=Normal,lastTick,lastPressure,pressureTicks; uint priorGap,variableTicks;
        readonly float[] mix=new float[Frames];
        readonly short[] pcm=new short[Frames];
        readonly IQueue queue;
        bool running,failed;
        int index, lastSubmit, lastDepth;
        // An empty queue at a buffer boundary need not mean a dropout.
        // Allow a full block of timer uncertainty beyond the last known depth.
        internal static bool Resume(int now,int submitted,int depth) {
            return depth>0 && unchecked((uint)(now-submitted))>(depth+1)*BlockMs;
        }
        internal static void Soften(short[] samples) {
            // Four milliseconds at 48 kHz. Leave the rest of the block, mixer
            // phase, queue length, and exhaust event timing unchanged.
            const int end=191;
            for(int i=0;i<end;i++) {
                float t=i/(float)end;
                samples[i]=(short)(samples[i]*t*t*(3f-2f*t));
            }
        }
        // Estimate buffered latency for the block containing a new exhaust transient.
        public int EffectDelay {get;private set;}
        public Output(IQueue instance) {queue=instance;}
        public bool Tick(bool active,RecordedFeed feed,int now) {
            if(failed)return false;
            try {
                if(!active) {
                    feed.Read(mix,now);
                    if(running)queue.Reset();
                    index=0;running=false;target=Normal;pressureTicks=0;priorGap=variableTicks=0;EffectDelay=0;
                    return true;
                }
                int pending=0;
                if(running){
                    for(int j=0;j<Count;j++)if(!queue.Ready(j))pending++;
                    uint gap=unchecked((uint)(now-lastTick));
                    // Repeated updates consuming at least half the normal queue
                    // leave almost no margin for a missed frame. Build reserve
                    // before starvation. Isolated slow ticks decay twice as fast.
                    if(gap>=2*BlockMs && gap<Normal*BlockMs)
                        pressureTicks=Math.Min(8,pressureTicks+1);
                    else if(gap<2*BlockMs)
                        pressureTicks=Math.Max(0,pressureTicks-2);
                    // Stable low frame rates do not need the extra delay.
                    if(priorGap>0 && Math.Abs((long)gap-priorGap)>=6)
                        variableTicks=60;
                    else if(variableTicks>0)variableTicks--;
                    priorGap=gap;
                    if(pressureTicks>=6 && variableTicks>0){
                        target=Count;
                        lastPressure=now;
                    }else if(pending<=1 && gap>=BlockMs){
                        int needed=2+(int)Math.Min((uint)Count,gap/BlockMs);
                        target=Math.Min(Count,Math.Max(target,needed));
                        lastPressure=now;
                    }else if(target>Normal && unchecked((uint)(now-lastPressure))>=1000){
                        target--;lastPressure=now;
                    }
                }
                lastTick=now;
                return Fill(feed,now,pending,target);
            } catch(Exception){ Dispose();return false; }
        }
        // The owner serializes this and Tick with the same guard. Only the game
        // thread can supply telemetry, switch vehicles or begin playback.
        // Keep the tail within 200 ms of the last reading, even on a long stall.
        internal bool Refill(RecordedFeed feed,int now) {
            if(failed)return false;
            uint age=unchecked((uint)(now-lastTick));
            if(!running || age<30 || age>155)return true;
            try {
                int pending=0;
                for(int j=0;j<Count;j++)if(!queue.Ready(j))pending++;
                // Preserve a short queue for normal driving. Only extend a deep queue
                // by its one partial block after an actual long frame.
                if(age>=110 && target>=8)
                    return Fill(feed,now,pending,(200-(int)age)/BlockMs);
                if(pending>2 || age>120)return true;
                return Fill(feed,now,pending,4);
            }catch(Exception){ Dispose();return false; }
        }
        bool Fill(RecordedFeed feed,int now,int pending,int goal){
                for(int n=pending;n<goal && queue.Ready(index);n++) {
                    int before=feed.Pops;
                    if(!feed.Read(mix,now)) {
                        queue.Reset();
                        running=false;index=0;target=Normal;pressureTicks=0;priorGap=variableTicks=0;EffectDelay=0;
                        break;
                    }
                    if(feed.Pops!=before){
                        int waiting=0;
                        for(int j=0;j<Count;j++)if(!queue.Ready(j))waiting++;
                        EffectDelay=waiting*BlockMs;
                    }
                    // Master gain and peak limiting already applied by RecordedFeed.
                    for(int i=0;i<Frames;i++)pcm[i]=(short)(32767*mix[i]);
                    if(n==0 && running && Resume(now,lastSubmit,lastDepth))Soften(pcm);
                    queue.Play(index,pcm);
                    lastSubmit=now;lastDepth=n+1;
                    index=(index+1)%Count;
                    running=true;
                }
                return true;
        }
        public void Dispose() {
            if(failed)return;
            failed=true;
            try{queue.Dispose();}catch(Exception){}
        }
    }

    // This driver targets the x86 ScriptHook host only. Opened on explicit opt-in and a valid frame.
    public sealed class WaveQueue : IQueue {
        [StructLayout(LayoutKind.Sequential,Pack=2)]
        struct Format {
            public ushort tag,channels;
            public uint rate,bytes;
            public ushort align,bits,extra;
        }
        [StructLayout(LayoutKind.Sequential)]
        struct Header {
            public IntPtr data;
            public uint length,used;
            public UIntPtr user;
            public uint flags,loops;
            public IntPtr next;
            public UIntPtr reserved;
        }
        [DllImport("winmm.dll")] static extern uint waveOutOpen(out IntPtr h,uint dev,ref Format fmt,IntPtr cb,IntPtr inst,uint flags);
        [DllImport("winmm.dll")] static extern uint waveOutPrepareHeader(IntPtr h,IntPtr hdr,uint size);
        [DllImport("winmm.dll")] static extern uint waveOutWrite(IntPtr h,IntPtr hdr,uint size);
        [DllImport("winmm.dll")] static extern uint waveOutReset(IntPtr h);
        [DllImport("winmm.dll")] static extern uint waveOutUnprepareHeader(IntPtr h,IntPtr hdr,uint size);
        [DllImport("winmm.dll")] static extern uint waveOutClose(IntPtr h);
        readonly IntPtr[] hdr=new IntPtr[Output.Count],pcm=new IntPtr[Output.Count];
        readonly bool[] prepared=new bool[Output.Count];
        readonly uint size=(uint)Marshal.SizeOf(typeof(Header));
        readonly int flagOffset=(int)Marshal.OffsetOf(typeof(Header),"flags");
        IntPtr device;
        static void Check(uint error){if(error!=0)throw new InvalidOperationException("WaveOut "+error);}
        public WaveQueue() {
            if(IntPtr.Size!=4 || size!=32 || flagOffset!=16)throw new PlatformNotSupportedException();
            Format f=new Format {tag=1,channels=1,rate=48000,bytes=96000,align=2,bits=16};
            IntPtr result;
            Check(waveOutOpen(out result,UInt32.MaxValue,ref f,IntPtr.Zero,IntPtr.Zero,0));
            device=result;
            try {
                for(int i=0;i<hdr.Length;i++) {
                    pcm[i]=Marshal.AllocHGlobal(Output.Frames*2);
                    hdr[i]=Marshal.AllocHGlobal((int)size);
                    var item=new Header {data=pcm[i],length=Output.Frames*2};
                    Marshal.StructureToPtr(item,hdr[i],false);
                    Check(waveOutPrepareHeader(device,hdr[i],size));prepared[i]=true;
                }
            }catch{Dispose();throw;}
        }
        public bool Ready(int i){return (Marshal.ReadInt32(hdr[i],flagOffset)&16)==0;}
        public void Play(int i,short[] b){
            if(b.Length!=Output.Frames || !Ready(i))throw new InvalidOperationException();
            Marshal.Copy(b,0,pcm[i],b.Length);
            Check(waveOutWrite(device,hdr[i],size));
        }
        public void Reset(){Check(waveOutReset(device));}
        public void Dispose(){
            if(device==IntPtr.Zero)return;
            waveOutReset(device);
            for(int i=0;i<hdr.Length;i++) {
                // Never release memory that the wave driver may still own.
                if(prepared[i] && waveOutUnprepareHeader(device,hdr[i],size)!=0)continue;
                if(hdr[i]!=IntPtr.Zero)Marshal.FreeHGlobal(hdr[i]);
                if(pcm[i]!=IntPtr.Zero)Marshal.FreeHGlobal(pcm[i]);
            }
            waveOutClose(device);
            device=IntPtr.Zero;
        }
    }
}

// A sink for synchronous metering and capture. Calls the same Output.Tick as
// WinMM, substituting a single writable block at the device boundary.
namespace IV6.Audio {
 public sealed class EngineStream : IQueue {
  readonly RecordedFeed feed;
  readonly DriveSense sense=new DriveSense();
  readonly Output output;
  RecordedFeed.Reading reading;
  byte[] destination;
  public EngineStream(string directory){
   feed=RecordedFeed.Load(directory);
   if(feed==null||feed.Routes!=46)throw new InvalidOperationException("Bank");
   output=new Output(this);
  }
  public void Observe(int id,string family,string key,double rpm,double pedal,double speed,int now,bool healthy,double[] state){
   reading=healthy?sense.Observe(feed,id,family,key,rpm,pedal,speed,now):new RecordedFeed.Reading();
   state[0]=reading.Running?1:0;state[1]=reading.Revs;state[2]=reading.Gear;
   Stats(state);
  }
  void Stats(double[] state){
   state[3]=feed.Upshifts;state[4]=feed.Downshifts;state[5]=feed.Pops;state[6]=feed.Vents;state[7]=feed.Boost;
  }
  public void Render(int at,byte[] data,double[] state){
   destination=data;
   feed.Publish(reading,at);
   if(!output.Tick(reading.Running,feed,at))throw new InvalidOperationException("Output");
   if(destination!=null){Array.Clear(data,0,data.Length);destination=null;}
   Stats(state);state[1]=feed.RenderRevs;
  }
  public void End(){
   sense.Reset();reading=new RecordedFeed.Reading();
   feed.Publish(reading,0);output.Tick(false,feed,0);destination=null;
  }
  public bool Ready(int n){return destination!=null;}
  public void Play(int n,short[] samples){Buffer.BlockCopy(samples,0,destination,0,Output.Frames*2);destination=null;}
  public void Reset(){destination=null;}
  public void Dispose(){destination=null;}
 }
}
