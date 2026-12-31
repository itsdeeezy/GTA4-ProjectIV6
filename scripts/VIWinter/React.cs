// What touches the snow besides feet and tyres: fire, explosions, falling bodies, bullets, exhaust, burst hydrants, crashes.
using System;
using System.Collections.Generic;
using System.IO;
using System.Runtime.InteropServices;
using GTA;
using GTA.Native;

public partial class VIWinter {
    [DllImport("VIMinimap.asi",CallingConvention=CallingConvention.Cdecl)]
    static extern float IV6Ground(float x,float y,float z,float reach);
    sealed class Hot{public Vector3 p;public float born,seen;}
    sealed class Boom{public Vector3 p;public float at;}
    readonly List<Hot> hot=new List<Hot>();
    readonly List<Boom> booms=new List<Boom>();
    float fireScan,heatAt,blastAt,shotAt,exhaustAt,steamAt,eventAt;int melts,craters;

    // Street height from the city survey; the game's own query only where the survey has nothing (decks, interiors of blocks).
    static bool Street(Vector3 p,float reach,out float z){
        z=IV6Ground(p.X,p.Y,p.Z,reach);if(z>-999f)return true;
        return Ground(p+new Vector3(0,0,.3f),out z)&&Math.Abs(p.Z-z)<reach+.3f;
    }
    static int Fires(float x,float y,float z,float half){
        return Function.Call<int>("GET_NUMBER_OF_FIRES_IN_AREA",x-half,y-half,z-3f,x+half,y+half,z+3f);
    }
    // The game counts fires in a box but does not say where they are: halve the box until each one is found.
    void SplitFire(float x,float y,float z,float half,ref int calls){
        if(calls<=0)return;calls--;
        if(Fires(x,y,z,half)<=0)return;
        if(half<.5f){
            var p=new Vector3(x,y,z);
            foreach(Hot h in hot)if(Math.Abs(h.p.X-x)<.6f&&Math.Abs(h.p.Y-y)<.6f){h.seen=tickTime;return;}
            float g;if(hot.Count<48&&Street(p,3f,out g)){p.Z=g;hot.Add(new Hot{p=p,born=tickTime,seen=tickTime});}
            return;
        }
        half*=.5f;
        SplitFire(x-half,y-half,z,half,ref calls);SplitFire(x+half,y-half,z,half,ref calls);
        SplitFire(x-half,y+half,z,half,ref calls);SplitFire(x+half,y+half,z,half,ref calls);
    }
    bool SplitBlast(float x,float y,float z,float half,ref int calls,ref Vector3 found){
        if(calls--<=0||!Function.Call<bool>("IS_EXPLOSION_IN_AREA",-1,x-half,y-half,z-8f,x+half,y+half,z+12f))return false;
        found=new Vector3(x,y,z);if(half<1f)return true;
        half*=.5f;
        for(int k=0;k<4;k++)if(SplitBlast(x+((k&1)==0?-half:half),y+((k&2)==0?-half:half),z,half,ref calls,ref found))return true;
        return true;
    }
    void Heat(Vector3 p,float radius,float melt){AddFx(25,p,Vector3.Zero,radius,0,melt,0,0);melts++;}
    void Crater(Vector3 p,float radius){
        craters++;
        AddFx(25,p,Vector3.Zero,radius,.075f*Clamp01(activeDepth*7),1,0,1);
        // Most of the mass lands within two radii; the fine part hangs as a cloud.
        for(int j=0;j<54;j++){
            double a=Random01()*6.2832;float far=.35f+.65f*Random01();
            var d=new Vector3((float)Math.Cos(a),(float)Math.Sin(a),0);
            var v=d*(radius*(1.6f+3.1f*far));v.Z=2.1f+3.9f*Random01();
            PowderAir(p+d*(radius*.5f*far)+new Vector3(0,0,.12f),v,j%3==0?.21f+.34f*Random01():.026f+.05f*Random01(),j%3==0?1.1f+.7f*Random01():.8f,j%3==0?.42f:.86f,j%3==0);
        }
        foreach(var item in coverByCar){
            float r=item.Value.pos.DistanceTo(p);if(r>radius*4.5f)continue;
            float k=Clamp01(1.25f-r/(radius*4.5f));Cover c=item.Value;c.roof*=1-k;c.hood*=1-k;c.rear*=1-k;c.glass*=1-k;c.back*=1-k;c.past.since*=1-k;c.release=Math.Min(7,c.release+6*k);
        }
        Log("crater at "+p+" radius "+radius);
    }
    // Flames beside a car and water over it: the snow goes from that side of the car first.
    void Melt(Cover c,Vector3 p,Vector3 x,Vector3 y,float dt){
        for(int k=0;k<hot.Count+springs.Count;k++){
            bool wet=k>=hot.Count;Vector3 q=(wet?springs[k-hot.Count].p:hot[k].p)-p;q.Z=0;float d=q.Length(),reach=wet?4.2f:3.4f;if(d>reach)continue;
            float rate=dt*(wet?.42f:.16f)*(1f-d/reach)*(1f-d/reach)*2f,along=Vector3.Dot(q,y);
            c.hood=Math.Max(0,c.hood-rate*Clamp01(.6f+along*.5f)*1.4f);c.rear=Math.Max(0,c.rear-rate*Clamp01(.6f-along*.5f)*1.4f);c.roof=Math.Max(0,c.roof-rate*Clamp01(1.3f-Math.Abs(along)*.4f));
            c.glass=Math.Max(0,c.glass-rate*1.3f);c.back=Math.Max(0,c.back-rate*1.3f);c.past.since=Math.Max(0,c.past.since-rate*.03f);if(c.ice>0)c.ice=Math.Max(0,c.ice-rate*.9f);
        }
    }
    // A shot into a car knocks loose snow off it.
    void Hit(Vector3 from,Vector3 way){
        Cover best=null;float near=45f;
        foreach(var item in coverByCar){
            Cover c=item.Value;if(tickTime-c.seen>.3f)continue;Vector3 q=c.pos-from;float along=Vector3.Dot(q,way);if(along<1f||along>near)continue;
            Vector3 side=q-way*along;if(side.Length()<1.35f){near=along;best=c;}
        }
        if(best!=null)best.knock=Math.Max(best.knock,.05f+.05f*Random01());
    }
    void Reactions(Ped me,float dt){
        bool snowReacts=deform&&activeDepth>.004f;
        if(!snowReacts&&(!propPhysics||packet[9]<=0))return;
        if(snowReacts){
        // --- fires (molotov, burning wreck, fuel trail)
        if(tickTime>=fireScan){
            fireScan=tickTime+(hot.Count>0?.35f:.5f);
            if(Fires(centre.X,centre.Y,centre.Z,24)>0){int calls=170;SplitFire(centre.X,centre.Y,centre.Z,24,ref calls);}
            hot.RemoveAll(delegate(Hot h){return tickTime-h.seen>1.4f;});
        }
        if(hot.Count>0&&tickTime>=heatAt){
            float step=Math.Min(.4f,tickTime-heatAt+.14f);heatAt=tickTime+.14f;
            foreach(Hot h in hot){
                float age=tickTime-h.born,r=.50f+1.10f*(float)(1-Math.Exp(-age/17));
                Heat(h.p,r,step*.012f/Math.Max(.03f,activeDepth));
            }
            if(tickTime>=steamAt){
                steamAt=tickTime+.16f;Hot h=hot[(int)(Random01()*hot.Count)%hot.Count];
                double a=Random01()*6.2832;float r=.6f+.8f*Random01();
                BreathPuff(h.p+new Vector3((float)Math.Cos(a)*r,(float)Math.Sin(a)*r,.08f),air*.16f+new Vector3(0,0,1.0f+.5f*Random01()),.34f+.24f*Random01(),2.8f,.15f);
            }
        }
        }
        // --- explosions
        bool askBlast=tickTime>=blastAt;if(askBlast&&!Old(8))blastAt=tickTime+.04f;
        if(askBlast&&Function.Call<bool>("IS_EXPLOSION_IN_SPHERE",-1,centre.X,centre.Y,centre.Z,55f)){
            blastAt=tickTime+.30f;int calls=60;Vector3 at=Vector3.Zero;
            if(SplitBlast(centre.X,centre.Y,centre.Z,56,ref calls,ref at)){
                if(snowReacts)IceBlast(at);
                bool known=false;foreach(Boom b in booms)if(b.p.DistanceTo2D(at)<4.5f&&tickTime-b.at<5f)known=true;
                booms.RemoveAll(delegate(Boom b){return tickTime-b.at>6f;});
                float g;if(!known){
                    bool onStreet=Street(at,9f,out g);if(onStreet)at.Z=g;booms.Add(new Boom{p=at,at=tickTime});
                    float size=1.7f;foreach(var c in coverByCar)if(c.Value.pos.DistanceTo(at)<2.6f)size=2.7f;
                    if(snowReacts&&onStreet)Crater(at,size);Shaken(2,at,Vector3.Zero,size*4.5f);
                }
            }
        }
        // --- bullets into the snow
        if(tickTime>=shotAt&&Function.Call<bool>("IS_CHAR_SHOOTING",me)){
            shotAt=tickTime+.07f;if(snowReacts)Hit(camera,aim);PropShot();
            if(snowReacts&&aim.Z<-.02f)for(float t=2f;t<45f;t+=t<12?.12f:.35f){
                Vector3 q=camera+aim*t;float z=IV6Ground(q.X,q.Y,q.Z,.45f);if(z<-999f)continue;
                float depth=IV6Powder(q.X,q.Y,z,activeDepth);if(q.Z>z+depth)continue;
                if(depth<.012f)break;q.Z=z;
                AddFx(9,q,new Vector3(aim.X,aim.Y,0)*(1f/Math.Max(.05f,(float)Math.Sqrt(aim.X*aim.X+aim.Y*aim.Y))),.05f,.09f,.95f,0,0);
                q.Z+=depth;for(int j=0;j<5;j++)PowderAir(q,new Vector3(Random01()-.5f,Random01()-.5f,1.5f+2.1f*Random01())-aim*.6f,j==0?.12f:.02f+.02f*Random01(),j==0?.5f:.42f,j==0?.4f:.85f,j==0);
                break;
            }
        }
        if(!snowReacts)return;
        Bleeding(me);
        // --- a car standing with its engine on melts a patch under the exhaust
        if(tickTime>=exhaustAt){
            exhaustAt=tickTime+.5f;
            foreach(var item in coverByCar){
                Cover c=item.Value;if(tickTime-c.seen>.3f||c.warm<.05f||c.vel.Length()>.3f||c.tail==Vector3.Zero||c.tail.DistanceTo(centre)>25)continue;
                float g;if(Street(c.tail,.9f,out g))Heat(new Vector3(c.tail.X,c.tail.Y,g),.34f,.5f*.0011f/Math.Max(.03f,activeDepth));
            }
        }
        if(qa&&tickTime>=eventAt){eventAt=tickTime+.2f;TestEvent();}
    }
    // --- blood soaks into the snow (SnowBlood): a splash where somebody is hit, a growing patch under somebody who lies badly hurt or dead
    sealed class Wound{public int health;public float at,seen,until;public Vector3 p;public bool down;}
    readonly Dictionary<int,Wound> wounds=new Dictionary<int,Wound>();float bleedAt;bool bloodRead,snowBlood;
    void Bleed(Vector3 p,float radius,float load){float g;if(!Street(p,1.6f,out g))return;p.Z=g;if(IV6Powder(p.X,p.Y,g,activeDepth)<.008f)return;AddFx(28,p,Vector3.Zero,radius,0,load,0,0);}
    void Bleeding(Ped me){
        if(tickTime<bleedAt)return;bleedAt=tickTime+.3f;if(!bloodRead){bloodRead=true;snowBlood=PeopleOption("SnowBlood");}if(!snowBlood)return;
        BleedOne(me,-1);foreach(Coated c in coated.Values)if(tickTime-c.seen<1.5f)BleedOne(c.ped,c.id);
        if(wounds.Count>90){var gone=new List<int>();foreach(var w in wounds)if(tickTime-w.Value.seen>5)gone.Add(w.Key);foreach(int k in gone)wounds.Remove(k);}
    }
    void BleedOne(Ped ped,int id){
        if(ped==null||!ped.Exists())return;int health=ped.Health;Wound w;
        if(!wounds.TryGetValue(id,out w)){wounds[id]=new Wound{health=health,seen=tickTime};return;}
        int lost=w.health-health;w.health=health;w.seen=tickTime;if(ped.isInVehicle())return;
        if(lost>=8){Vector3 p=ped.Position,v=ped.Velocity;Bleed(p+new Vector3(v.X*.12f+.5f*(Random01()-.5f),v.Y*.12f+.5f*(Random01()-.5f),0),.15f+.15f*Random01(),.80f);w.until=tickTime+16;w.at=0;w.down=false;}
        if(tickTime>w.until||!(ped.isDead||health<20)||ped.Velocity.Length()>.6f)return;
        Vector3 chest=ped.GetBonePosition(Bone.Spine);if(!w.down||(chest-w.p).Length()>.45f){w.down=true;w.p=chest;w.at=tickTime;}
        float age=tickTime-w.at;Bleed(w.p,.20f+.32f*(float)(1-Math.Exp(-age/8)),.95f);
    }
    // Test routes only: winter_event.txt holds "fire 2 5", "blast 0 9", "water 2 4 1.5", "depth 0.2".
    void TestEvent(){
        const string file="winter_event.txt";if(!TestFile(file))return;
        string text=File.ReadAllText(file);File.Delete(file);
        foreach(string line in text.Split('\n',';')){
            string[] a=line.Trim().Split(' ');if(a.Length<2)continue;
            float u,v=0,w=1.5f;var ci=System.Globalization.CultureInfo.InvariantCulture;
            if(!float.TryParse(a[1],System.Globalization.NumberStyles.Float,ci,out u))continue;
            if(a.Length>2)float.TryParse(a[2],System.Globalization.NumberStyles.Float,ci,out v);
            if(a.Length>3)float.TryParse(a[3],System.Globalization.NumberStyles.Float,ci,out w);
            Vector3 p=centre+new Vector3(u,v,0);float g;if(Street(p,2.5f,out g))p.Z=g;
            if(a[0]=="propshot")TestPropShot(p,w);
            else if(a[0]=="fire")Function.Call("START_SCRIPT_FIRE",p.X,p.Y,p.Z,1,1);
            else if(a[0]=="rink")RinkTest((int)u,(int)v);
            else if(a[0]=="blast")Function.Call("ADD_EXPLOSION",p.X,p.Y,p.Z+.2f,0,1f,true,false,.2f);
            else if(a[0]=="water")AddFx(26,p,Vector3.Zero,w,0,.9f,0,0);
            else if(a[0]=="ice"){float z;if(OverPond(p.X,p.Y,out z))AddFx(46,new Vector3(p.X,p.Y,w>1.5f?z:z-.9f),new Vector3(aim.X,aim.Y,w>.5f?3:1),w>1.5f?2.4f:w>.5f?.95f:.25f,w>1.5f?2.4f:w>.5f?2.3f:.25f,1.6f,(int)w,997);}      // "ice east north kind", 0 person 1 car 2 explosion
            else if(a[0]=="depth")activeDepth=u;
            else if(a[0]=="shake"){string[] c=line.Trim().Split(' ');float s=0;if(c.Length>4)float.TryParse(c[4],System.Globalization.NumberStyles.Float,ci,out s);Shaken((int)s,p,s==1?aim:new Vector3(3,0,0),s==3?9:s==2?8:45);}      // "shake east north 0 kind"
            else if(a[0]=="blizzard"){blizzardTest=u;blizzardRamp=v>0?1/v:1/30f;if(v==0&&a.Length>2)blizzard=Math.Max(0,u);}      // "blizzard 1 25" = up in 25 s, "blizzard 1 0" = at once, -1 = back to the setting
            else if(a[0]=="wind")windTest=u;
            else if(a[0]=="sky"){skyTest=u;flurryTest=v>0?v:u>.5f?1.15f:.8f;}      // "sky 0" weak sun, "sky 1" closed, "sky 0 .05" clear, "sky -1" back to the setting
            else if(a[0]=="spring")springs.Add(new Spring{p=p,born=tickTime});
            else if(a[0]=="drift")eroded=u;
            else if(a[0]=="sound")snowVolume=u*.02f;
            else if(a[0]=="radio")Function.Call("RETUNE_RADIO_TO_STATION_INDEX",(int)u);           // 255 = off: a recorded test has no music
            else if(a[0]=="open")dryTest=u<0?0:1+u;           // tests only: how far traffic has worn the streets down
            Log("test event "+line.Trim());
        }
    }
}
