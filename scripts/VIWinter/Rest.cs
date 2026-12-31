// How this script stays small (25 Dec): what does not change from one picture to the next is not asked again. The work of a tick was native calls, waiting for the
// snow field (IV6Powder stands in line behind the helpers that press tracks) and, in test runs, one file opened per line of the log.
// ScriptRest = 0 in VIWinter.ini: everything as before, 1 = as on 25 Dec at noon, 2 (nothing said) = the second round as well (less, Was). Test runs switch single steps with IV6.ab: 3 snow depth, 4 cars, 5 plough, 6 rink, 7 pond, 8 the small things, 9 Niko asked once a tick.
using System;
using System.Collections.Generic;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using GTA;
using GTA.Native;
public partial class VIWinter {
    [DllImport("VIMinimap.asi",CallingConvention=CallingConvention.Cdecl)] static extern float IV6PowderNow(float x,float y,float z,float scale);
    [DllImport("VIMinimap.asi",CallingConvention=CallingConvention.Cdecl)] static extern int IV6PedRows([In] int[] ids,int n,[Out] float[] rows);
    bool rest=true,less=true;bool Was(int k){return !less||Old(k);}
    float wadeAsk,wadeGoal=1,wadeUnder=-9,wadeAhead=-9,habitAt;

    // The log goes out twice a second from a helper thread. A line keeps the time it was written at.
    static readonly StringBuilder logText=new StringBuilder(8192);static readonly object logFile=new object();static int logAt;
    void Log(string s){try{lock(logText)logText.Append(DateTime.Now.ToString("HH:mm:ss.fff")).Append(' ').Append(s).Append("\r\n");}catch{}}
    static void LogOut(bool now){
        int t=Environment.TickCount;if(!now&&unchecked(t-logAt)<500)return;logAt=t;
        lock(logText)if(logText.Length==0)return;
        if(now)LogWrite(null);else ThreadPool.QueueUserWorkItem(LogWrite);
    }
    static void LogWrite(object o){
        lock(logFile){string s;lock(logText){s=logText.ToString();logText.Length=0;}if(s.Length>0)try{File.AppendAllText(@"scripts\VIWinter.log",s);}catch{}}
    }

    // Niko in a car? Asked once a tick, however many steps want to know.
    int rideTick=-1;bool rideNow;bool Riding(Ped me){if(rideTick!=frameTime||Old(9)){rideNow=me.isInVehicle();rideTick=frameTime;}return rideNow;}
    // Test runs: nine order files used to be looked for on the game's thread (about .1 ms each time inside the game). A helper looks into the folder ten times a second.
    static volatile string testFiles="";static System.Threading.Timer testTimer;
    static void TestLook(object o){try{testFiles=string.Join("|",Directory.GetFiles(".","winter_*.txt")).ToLowerInvariant();}catch{}}
    static bool TestFile(string name){if(testTimer==null){TestLook(null);testTimer=new System.Threading.Timer(TestLook,null,100,100);}return testFiles.Contains(name)&&File.Exists(name);}

    // Depth of the snow without standing in line: while a helper has the field the last answer for the same foot, wheel or person counts. Nothing known yet: wait once.
    float Powder(float x,float y,float z,float last){
        if(last<-5||Old(3))return IV6Powder(x,y,z,activeDepth);
        try{float h=IV6PowderNow(x,y,z,activeDepth);return h>-5?h:last;}catch(EntryPointNotFoundException){Older();return IV6Powder(x,y,z,activeDepth);}
    }
    void Older(){if(!rest)return;rest=false;Log("The plug-in is older than this script: everything the old way");}
    // How fast Niko walks in this snow (SnowSound.cs), twenty times a second.
    float Wading(Ped p){
        if(Riding(p)||p.isRagdoll||Function.Call<bool>("GET_MISSION_FLAG"))return 1;
        wadeUnder=Powder(centre.X,centre.Y,centre.Z-1f,wadeUnder);float m=1-.26f*Clamp01((Math.Max(Ahead(p,ref wadeAhead),wadeUnder)-.15f)/.22f);
        if(icySteps&&m==1&&p.Velocity.Length()>3.4f)m=1-.07f*Clamp01((Density(centre)-260f)/120f);
        return m;
    }

    // --- cars. What lies on them changes slowly: the full reckoning runs 12 to 50 times a second, by distance, and for a car that stands or drives on. In between
    // the renderer gets the same rows with this tick's place, direction, speed and roll. A blow has a threshold per reckoning (SnowCar, jolt): so a car whose speed changes
    // more than brakes can do is reckoned in that very tick, and thanks to that the others, Niko's own among them, can wait a little longer in between.
    bool Again(Traffic v,bool parked){
        Cover c;if(!coverByCar.TryGetValue(v.id,out c)||c.model!=v.model||tickTime>=c.fullAt||c.fullAt>tickTime+.2f||c.wasStill!=v.still||c.wasParked!=parked||c.knock>0)return false;
        bool own=tyreCars[0]!=null&&tyreCars[0].id==v.id,second=!Was(4);if(own&&(!second||!c.driver||slideTest||loadTest||slabTest)||!own&&c.driver)return false;
        Vector3 go=Vector3.Zero;if(second){go=Going(v);if((go-c.vel).Length()>(own?.5f:.9f))return false;}
        if(!c.told||nc>3067)return true;
        if(!second)go=Going(v);int j=12*(nc+1);Buffer.BlockCopy(c.lines,0,packet,4*j,240);nc+=5;draws++;
        packet[j+1]=v.p.X;packet[j+2]=v.p.Y;packet[j+3]=v.p.Z;packet[j+4]=v.x.X;packet[j+5]=v.x.Y;packet[j+6]=v.x.Z;packet[j+9]=v.y.X;packet[j+10]=v.y.Y;packet[j+11]=v.y.Z;
        packet[j+22]=c.rolling+Vector3.Dot(v.p-c.pos,v.y);packet[j+25]=go.X;packet[j+26]=go.Y;packet[j+27]=go.Z;if(second)packet[j+23]=c.steer;return true;
    }
    // The five rows of a car, 8 13 22 24 40, kept until its next reckoning.
    void Keep(Cover c,int first,Traffic v,float range,bool wild,bool own,bool parked){
        if(12*(nc+1)-first!=60){c.fullAt=0;return;}
        if(c.lines==null)c.lines=new float[60];Buffer.BlockCopy(packet,4*first,c.lines,0,240);c.told=true;
        bool every=wild||c.slide>0&&c.slide<1||c.backOff>0||c.burnt>0;      // something slides off it or it burns
        if(Was(4)){c.fullAt=every||own?0:tickTime+(v.still?.07f:range<15f?.018f:.045f)+.002f*(v.id>>8&7);return;}
        // a lid standing open throws its snow off, the wipers clear their arc: seen from near, every tick
        if(own||range<15f)every|=c.wiping&&(c.wipe<1f||c.veil>0)||c.hoodOpen&&c.hood>.01f||c.bootOpen&&c.rear>.01f;
        c.fullAt=every?0:own?tickTime+.03f:tickTime+(parked&&v.still?range<12f?.08f:.15f:v.still?.08f:.045f)+.002f*(v.id>>8&7);
    }

    // --- rink: where everybody stands, in one look at the game's list instead of two questions a head
    readonly int[] folkIds=new int[Most];readonly float[] folkRows=new float[8*Most];
    void WhereSkaters(){int n=skaters.Count;for(int i=0;i<n;i++)folkIds[i]=skaters[i].id;Array.Clear(folkRows,0,folkRows.Length);if(n>0)try{IV6PedRows(folkIds,n,folkRows);}catch(EntryPointNotFoundException){Older();}}
    Vector3 Eye(){return Old(6)?Game.CurrentCamera.Position:camera;}

    // --- pond: only who stands at one (six metres, a car twenty) is followed
    sealed class PondGuest{public Ped p;public Vehicle c;}
    readonly List<PondGuest> pondGuests=new List<PondGuest>();
    bool AtPond(Vector3 p,float far){foreach(Pond q in nearPonds)if(p.X>q.x0-far&&p.X<q.x1+far&&p.Y>q.y0-far&&p.Y<q.y1+far&&Math.Abs(p.Z-q.z)<12f)return true;return false;}
    void IceFew(){
        if(tickTime>=iceAt||tickTime<iceAt-1){
            iceAt=tickTime+.35f;pondGuests.Clear();
            foreach(Ped q in World.GetPeds(camera,45f)??new Ped[0])if(q!=null&&q.Exists()&&AtPond(q.Position,6f)&&!q.isInVehicle())pondGuests.Add(new PondGuest{p=q});
            foreach(Vehicle q in World.GetVehicles(camera,60f)??new Vehicle[0])if(q!=null&&q.Exists()&&AtPond(q.Position,20f))pondGuests.Add(new PondGuest{c=q});
        }
        for(int k=0;k<pondGuests.Count;k++){
            PondGuest t=pondGuests[k];
            if(t.p!=null){
                if(t.p.Exists()&&!t.p.isInVehicle()){
                    Vector3 p=t.p.Position,v=t.p.Velocity;float speed=(float)Math.Sqrt(v.X*v.X+v.Y*v.Y);Vector3 ahead=speed>.3f?new Vector3(v.X/speed,v.Y/speed,0):t.p.Direction;
                    IceTouch(new Vector3(p.X,p.Y,p.Z-1f),1.85f,ahead,speed,.25f,.25f,0,WalkerId(t.p));}
            }else if(t.c.Exists()){
                Vector3 p=t.c.Position,v=t.c.Velocity,size=CarSize(t.c.Model.Hash);float speed=v.Length();
                IceTouch(new Vector3(p.X,p.Y,p.Z-.75f),Math.Max(1f,size.Z+.75f),t.c.Direction,speed,Math.Max(.4f,size.X),Math.Max(.8f,size.Y),1,0);}
        }
    }
}
