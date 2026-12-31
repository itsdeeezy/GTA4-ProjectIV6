// Who touches the frozen ponds. The ice itself (sheet, plates, holes, freezing again) is winter\\Frozen.h and Floes.h; here only who is where.
// Record 46: a = lowest point, b = forward x y and speed, w = half width, h = half length, alpha = height, meta = 0 person or thing, 1 car, 2 explosion.
// The ponds come from the game's own table (water.dat, read only). Away from them this is one look at a short list a second.
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using GTA;
using GTA.Native;
using System.Runtime.InteropServices;
public partial class VIWinter{
    struct Pond{public float x0,y0,x1,y1,z;}
    readonly List<Pond> ponds=new List<Pond>(),nearPonds=new List<Pond>();
    int iceState;float pondAt,iceAt;Ped[] icePeds=new Ped[0];Vehicle[] iceCars=new Vehicle[0];
    [DllImport("VIMinimap.asi",CallingConvention=CallingConvention.Cdecl)] static extern int IV6Swell(float[] at);
    [DllImport("VIMinimap.asi",CallingConvention=CallingConvention.Cdecl)] static extern void IV6SwellSet(int k,float z);
    readonly float[] swellAt=new float[8];int swellState;
    // How high the sea stands at the points the shore ice asks for: at most four a frame, none away from the shore.
    void Swell(){
        if(swellState<0)return;int n;
        try{n=IV6Swell(swellAt);}catch(Exception e){swellState=-1;Log("ice: no swell, "+e.Message);return;}
        for(int k=0;k<n;k++){Pointer h=new Pointer(typeof(float));bool ok=Function.Call<bool>("GET_WATER_HEIGHT",swellAt[k*2],swellAt[k*2+1],3f,h);float z=(float)h.Value;if(swellState==0){swellState=1;Log("ice: sea at "+swellAt[0]+" "+swellAt[1]+" stands at "+z+(ok?"":", not water"));}IV6SwellSet(k,ok?z:0);}
    }
    void IceStart(){
        iceState=1;if(Setting("FrozenWater","1")=="0"||Setting("IceBreaks","1")=="0")return;
        string file=File.Exists(@"update\common\data\water.dat")?@"update\common\data\water.dat":@"common\data\water.dat";if(!File.Exists(file))return;
        foreach(string line in File.ReadAllLines(file)){
            string[] a=line.Split(new char[]{' ','\t'},StringSplitOptions.RemoveEmptyEntries);if(a.Length<28)continue;
            Pond q;q.x0=q.y0=1e9f;q.x1=q.y1=-1e9f;q.z=0;bool ok=true;float v;
            for(int k=0;k<4&&ok;k++){
                ok=float.TryParse(a[k*7],NumberStyles.Float,CultureInfo.InvariantCulture,out v);if(!ok)break;q.x0=Math.Min(q.x0,v);q.x1=Math.Max(q.x1,v);
                ok=float.TryParse(a[k*7+1],NumberStyles.Float,CultureInfo.InvariantCulture,out v);if(!ok)break;q.y0=Math.Min(q.y0,v);q.y1=Math.Max(q.y1,v);
                if(k==0)ok=float.TryParse(a[2],NumberStyles.Float,CultureInfo.InvariantCulture,out q.z);
            }
            if(ok&&q.z>.5f)ponds.Add(q);
        }
        iceState=ponds.Count>0?2:1;Log("ice: "+ponds.Count+" sheets of water inland");
    }
    bool OverPond(float x,float y,out float z){
        z=0;foreach(Pond q in nearPonds)if(x>q.x0&&x<q.x1&&y>q.y0&&y<q.y1){z=q.z;return true;}
        return false;
    }
    void IceTouch(Vector3 low,float height,Vector3 ahead,float speed,float w,float h,int kind,int id){
        float z;if(!OverPond(low.X,low.Y,out z)||low.Z>z+.05f||low.Z+height<z-.25f)return;
        AddFx(46,low,new Vector3(ahead.X,ahead.Y,speed),w,h,height,kind,id&1023);
    }
    void Ice(Ped player){
        if(iceState==0)IceStart();Swell();if(iceState<2)return;
        if(tickTime>=pondAt){
            pondAt=tickTime+1;nearPonds.Clear();
            foreach(Pond q in ponds)if(camera.X>q.x0-60&&camera.X<q.x1+60&&camera.Y>q.y0-60&&camera.Y<q.y1+60&&Math.Abs(camera.Z-q.z)<40)nearPonds.Add(q);
        }
        if(nearPonds.Count==0)return;
        if(!Old(7)){IceFew();return;}
        if(tickTime>=iceAt){iceAt=tickTime+.35f;icePeds=World.GetPeds(camera,45f)??new Ped[0];iceCars=World.GetVehicles(camera,60f)??new Vehicle[0];}
        foreach(Ped q in icePeds){
            if(q==null||!q.Exists()||q.isInVehicle())continue;
            Vector3 p=q.Position,v=q.Velocity;float speed=(float)Math.Sqrt(v.X*v.X+v.Y*v.Y);Vector3 ahead=speed>.3f?new Vector3(v.X/speed,v.Y/speed,0):q.Direction;
            IceTouch(new Vector3(p.X,p.Y,p.Z-1f),1.85f,ahead,speed,.25f,.25f,0,WalkerId(q));
        }
        foreach(Vehicle c in iceCars){
            if(c==null||!c.Exists())continue;
            Vector3 p=c.Position,v=c.Velocity,size=CarSize(c.Model.Hash);float speed=v.Length();
            IceTouch(new Vector3(p.X,p.Y,p.Z-.75f),Math.Max(1f,size.Z+.75f),c.Direction,speed,Math.Max(.4f,size.X),Math.Max(.8f,size.Y),1,0);
        }
    }
    void IceBlast(Vector3 at){float z;if(iceState==2&&OverPond(at.X,at.Y,out z)&&Math.Abs(at.Z-z)<8f)AddFx(46,new Vector3(at.X,at.Y,z),new Vector3(0,1,6),2.6f,2.6f,1,2,0);}
}
