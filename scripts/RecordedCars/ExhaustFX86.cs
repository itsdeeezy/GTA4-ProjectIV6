using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;
using System.Globalization;
using GTA;
using GTA.Native;
using Pt = GTA.Native.Pointer;

// Render-only transients. No PTFX entities, fire, changes to physics, or vehicle writes.
// Main script tick calls Update after invoking the callback at audible onset.
internal static class ExhaustFX86 {
    [DllImport("VIMinimap.asi",CallingConvention=CallingConvention.Cdecl)] static extern int MM_Flame(float[] s,int n,float power,float len,float glow,float x,float y,float z);
    [DllImport("VIMinimap.asi",CallingConvention=CallingConvention.Cdecl)] static extern void MM_FlameCar(float px,float py,float pz,float fx,float fy,float fz,float rx,float ry,float rz,float warm);
    [DllImport("VIMinimap.asi",CallingConvention=CallingConvention.Cdecl,CharSet=CharSet.Ansi)] static extern void MM_UI(int slot,string cmds);
    public static int Requests,Rendered,LightCount,JetCount,RemixFrames;
    public static string Fault="";
    static readonly Dictionary<int,float[]> map=new Dictionary<int,float[]>();
    static readonly Action<Vehicle,int> handler=OnPop;
    const string hook="VI.Audio.BackfireFx";
    static int start; static bool hot,remix,ui,api=true;
    static Vehicle car;static float[] tips;
    static Vector3 oldCamera;
    static int lastCamera;
    static bool recent;
    static bool Nitro(){
        object level=AppDomain.CurrentDomain.GetData("VI.Drive.Nitro");
        return level is float&&(float)level>5f;
    }
    static int Hash(string name) {
        unchecked {uint h=0;foreach(char c in name){h+=(byte)c;h+=h<<10;h^=h>>6;}
        h+=h<<3;h^=h>>11;h+=h<<15;return (int)h;}
    }
    static void Pipe(int mmX,int mmY,int mmZ,bool twin,string models) {
        float x=mmX*.001f,y=mmY*.001f,z=mmZ*.001f;
        float[] a=twin?new float[]{x,y,z,0,-1,0,-x,y,z,0,-1,0}:new float[]{x,y,z,0,-1,0};
        foreach(string id in models.Split(' '))map.Add(Hash(id),a);
    }
    static ExhaustFX86(){
        Pipe(-416,-2293,-278,false,"iv6r34cw iv6r34cm iv6r34cs iv6r34ct iv6r34cp iv6r34cx");
        Pipe(-416,-2237,-314,false,"iv6r34bl iv6r34bm iv6r34bs iv6r34bt iv6r34bp iv6r34bx");
        Pipe(409,-2142,-407,true,"iv6z33m iv6f17m iv6f17s iv6f17t iv6f17p iv6f17x");
        Pipe(410,-2183,-323,false,"iv6ej1m iv6f18m iv6f18s iv6f18t iv6f18p iv6f18x");
        Pipe(552,-2314,-290,false,"iv6evo7m iv6f19m iv6f19s iv6f19t iv6f19p iv6f19x");
        Pipe(588,-2371,-344,false,"iv6rx7v iv6f20m iv6f20s iv6f20t iv6f20p iv6f20x");
        Pipe(557,-2304,-318,false,"iv6rx7h iv6f21m iv6f21s iv6f21t iv6f21p iv6f21x");
        Pipe(579,-2319,-344,false,"iv6rx7j iv6f22m iv6f22s iv6f22t iv6f22p iv6f22x");
        Pipe(-556,-2368,-326,false,"iv6supb iv6f23m iv6f23s iv6f23t iv6f23p iv6f23x");
        Pipe(-506,-2337,-369,false,"iv6supv iv6f24m iv6f24s iv6f24t iv6f24p iv6f24x");
        Pipe(450,-2236,-384,true,"iv6s2km iv6f25m iv6f25s iv6f25t iv6f25p iv6f25x");
        Pipe(-442,-2349,-336,false,"iv6s15m iv6f26m iv6f26s iv6f26t iv6f26p iv6f26x");
        Pipe(-498,-2201,-360,false,"iv6eclm iv6f27m iv6f27s iv6f27t iv6f27p iv6f27x");
        Pipe(535,-2261,-295,false,"iv6evo9m iv6f28m iv6f28s iv6f28t iv6f28p iv6f28x");
        Pipe(-442,-2342,-245,false,"iv6s14m iv6f29m iv6f29s iv6f29t iv6f29p iv6f29x");
        Pipe(-399,-2253,-325,false,"iv6r33m iv6f30m iv6f30s iv6f30t iv6f30p iv6f30x");
        Pipe(49,-2242,-10,true,"iv6r35m iv6f31m iv6f31s iv6f31t iv6f31p iv6f31x");
        Pipe(467,-2132,-401,true,"iv6brzm iv6f32m iv6f32s iv6f32t iv6f32p iv6f32x");
        Pipe(636,-2073,-294,true,"iv6rx8m iv6f33m iv6f33s iv6f33t iv6f33p iv6f33x");
        Pipe(482,-2207,-322,true,"iv6chalm iv6f34m iv6f34s iv6f34t iv6f34p iv6f34x");
        Pipe(475,-2399,-241,true,"iv6chgm iv6f35m iv6f35s iv6f35t iv6f35p iv6f35x");
        Pipe(64,-2120,-179,true,"iv6lpm iv6f40m iv6f40s iv6f40t iv6f40p iv6f40x");
        Pipe(441,-2258,-321,true,"iv6foxm iv6f41m iv6f41s iv6f41t iv6f41p iv6f41x");
        Pipe(-454,-2284,-370,false,"iv6spym iv6f43m iv6f43s iv6f43t iv6f43p iv6f43x");
        Pipe(448,-2329,-319,true,"iv6z33t iv6f44m iv6f44s iv6f44t iv6f44p iv6f44x");
        Pipe(253,-2395,-258,true,"iv6chgh iv6f45m iv6f45s iv6f45t iv6f45p iv6f45x");
    }
    public static void Install(){AppDomain.CurrentDomain.SetData(hook,handler);}
    public static void Stop(){
        Clear();
        if(object.ReferenceEquals(AppDomain.CurrentDomain.GetData(hook),handler))AppDomain.CurrentDomain.SetData(hook,null);
    }
    static void Clear(){
        car=null;tips=null;recent=false;
        try{if(remix&&!Nitro())MM_Flame(null,0,0,1,0,0,-6,1);if(ui)MM_UI(19,"");}catch(Exception){}
        remix=ui=false;
    }
    static void OnPop(Vehicle v,int strength){
        Requests++;
        try{
            float[] found;
            if(strength<=0||Nitro()||v==null||!v.Exists()||!map.TryGetValue(v.Model.Hash,out found))return;
            car=v;tips=found;hot=strength>=2;start=Environment.TickCount;
        }catch(Exception ex){Fault=ex.GetType().Name;Clear();}
    }
    static void Light(Vector3 p,int r,int g,int b,float k,float range){
        Function.Call("DRAW_LIGHT_WITH_RANGE",p.X,p.Y,p.Z,r,g,b,k,range);
    }
    static void Glow(StringBuilder cmds,float x,float y,float w,float h,float ang,string rgb,float amount){
        cmds.AppendFormat(CultureInfo.InvariantCulture,"F {0:F1} {1:F1} {2:F1} {3:F1} {4:F1} {5} {6:F3}|glow\n",x,y,w,h,ang,rgb,amount);
    }
    public static void Update(){
        if(object.ReferenceEquals(car,null))return;
        try {
            uint age=unchecked((uint)(Environment.TickCount-start)); int ms=hot?145:99;
            if(age>=ms||Nitro()||Game.Paused||!car.Exists()||car.EngineHealth<=0){Clear();return;}
            float t=age/(float)ms,k=(1-t)*(hot?1f:.76f);
            float length=(hot?.54f:.31f)*(1-.42f*t)*(.98f+.08f*(float)Math.Cos(t*15.36));
            Vector3 o=car.GetOffsetPosition(Vector3.Zero),y=car.GetOffsetPosition(new Vector3(0,1,0))-o;
            Vector3 x=car.GetOffsetPosition(new Vector3(.5f,0,0))-o; x.Normalize();y.Normalize();
            Vector3 z=Vector3.Cross(x,y);
            int n=tips.Length/6;
            for(int i=0;i<n;i++){
                var p=o+x*tips[i*6]+y*(tips[i*6+1]-.16f)+z*tips[i*6+2];
                Light(p,255,114,40,(hot?3.8f:2.7f)*k/n,hot?2.1f:1.45f);LightCount++;
            }
            Rendered++;
            if(!api)return;
            Pt c=typeof(int),a=typeof(float),b=typeof(float),d=typeof(float),q=typeof(float);
            Function.Call("GET_ROOT_CAM",c);int cam=(int)c;
            if(cam==0){Function.Call("GET_GAME_CAM",c);cam=(int)c;if(cam==0)return;}
            Function.Call("GET_CAM_POS",cam,a,b,d); Vector3 cp=new Vector3((float)a,(float)b,(float)d),dif=cp-o;
            int mode=0;
            try {MM_FlameCar(o.X,o.Y,o.Z,y.X,y.Y,y.Z,x.X,x.Y,x.Z,1);mode=MM_Flame(tips,n,k,length,hot?4f:3f,Vector3.Dot(dif,x),Vector3.Dot(dif,y),Vector3.Dot(dif,z));}
            catch(Exception ex){api=false;Fault=ex.GetType().Name;return;}
            if(mode==3){if(ui){MM_UI(19,"");ui=false;}remix=true;JetCount+=n;return;}
            if(mode>0){
                if(ui){MM_UI(19,"");ui=false;}
                remix=true;
                float dt=Math.Min(.050f,Math.Max(0f,Game.LastFrameTime));
                var marker=o+car.Velocity*dt;
                Light(marker,8,16,24,.3f,1);Light(marker+y,16,32,48,.3f,1);Light(marker+x*.5f,24,48,72,.3f,1);
                if(mode==2){RemixFrames++;JetCount+=n;}
                return;
            }
            // Stock renderer. Only show a jet to a rear-facing view with no car body between.
            // VI Drive camera is typically behind the vehicle by one driver tick.
            // Measured translation only. Ignore cuts, stationary cams and invalid deltas.
            int now=Environment.TickCount;
            Vector3 prior=oldCamera;oldCamera=cp;
            uint lapse=unchecked((uint)(now-lastCamera));lastCamera=now;
            if(recent&&lapse>3&&lapse<90&&(cp-prior).Length()<2.7f)
                cp+=(cp-prior)*Math.Max(.15f,Math.Min(1.30f,850f*Game.LastFrameTime/lapse));
            else if(!recent){
                // The first active frame has no previous camera. Account for the
                // follow camera lag with just this frame of vehicle translation.
                // Bound it on low frame rates and skip invalid states or teleports.
                float dt=Game.LastFrameTime;
                if(dt>.001f&&dt<.085f){
                    Vector3 motion=car.Velocity*Math.Min(.035f,dt);
                    float distance=motion.Length();
                    if(distance>.006f&&distance<2.5f)cp+=motion*Math.Min(.88f,.56f/distance);
                }
            }
            recent=true;
            Function.Call("GET_CAM_ROT",cam,a,b,d);Function.Call("GET_CAM_FOV",cam,q);
            double pitch=(float)a*Math.PI/180,yaw=(float)d*Math.PI/180;
            Vector3 f=new Vector3((float)(-Math.Sin(yaw)*Math.Cos(pitch)),(float)(Math.Cos(yaw)*Math.Cos(pitch)),(float)Math.Sin(pitch));
            Vector3 right=new Vector3((float)Math.Cos(yaw),(float)Math.Sin(yaw),0),up=Vector3.Cross(right,f);
            float tan=(float)Math.Tan((float)q*Math.PI/360);
            if(!(tan>.03f&&tan<4f))return;
            var size=Game.Resolution;float scale=size.Width>0?(640f/360)*size.Height/size.Width:1f;
            StringBuilder buf=new StringBuilder();
            for(int i=0;i<n;i++){
                Vector3 p=o+x*tips[6*i]+y*tips[6*i+1]+z*tips[6*i+2]-cp;
                float depth=Vector3.Dot(p,f);
                if(depth<1.2f||depth>42||Vector3.Dot(p,y)<.20f*depth)continue;
                Vector3 end=p-y*length;
                float fa=360f/(depth*tan),fb=360f/(Vector3.Dot(end,f)*tan);
                float sx=640+Vector3.Dot(p,right)*fa*scale,sy=360-Vector3.Dot(p,up)*fa;
                float dx=640+Vector3.Dot(end,right)*fb*scale-sx,dy=360-Vector3.Dot(end,up)*fb-sy;
                float angle=(float)(Math.Atan2(dy,dx)*180/Math.PI),L=(float)Math.Sqrt(dx*dx+dy*dy),w=fa*(hot?.135f:.095f);
                if(sx<0||sx>1280||sy<0||sy>720)continue;
                Glow(buf,sx+dx*.38f,sy+dy*.38f,L*1.9f+w*3,w*3.5f,angle,"255 83 25",k*.37f);
                for(int j=0;j<5;j++){float u=.04f+j*.18f;Glow(buf,sx+dx*u,sy+dy*u,L*.52f+w,w*(1.9f-1.4f*u),angle,"255 149 48",k*(.63f-.42f*u));}
                Glow(buf,sx+dx*.12f,sy+dy*.12f,L*.53f+w,w*1.42f,angle,"145 193 255",k*.93f);
                Glow(buf,sx,sy,w,w,angle,"255 248 235",k);
                JetCount++;
            }
            if(buf.Length>0||ui){MM_UI(19,buf.ToString());ui=buf.Length>0;}
        }catch(Exception ex){Fault=ex.GetType().Name;Clear();}
    }
}

