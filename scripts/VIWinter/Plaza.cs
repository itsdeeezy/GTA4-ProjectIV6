// The plaza around the big tree: collision for what the engine side draws (rail, piers, statue, stand, skate house, machine) and the people there.
// Everybody is a person of the game. Who is on the ice wears skates and goes where Folk.h says; the renderer bends the body (Skate.h) as long as the game has
// nothing of its own for him: who falls, is hurt, runs or fights moves the game's way and keeps the skates on. Who has no skates stands outside the rail and does
// something. Nobody is made or taken away where the camera can see it.
using System;using System.Collections.Generic;using GTA;using GTA.Native;
public partial class VIWinter {
    [System.Runtime.InteropServices.DllImport("VIMinimap.asi",CallingConvention=System.Runtime.InteropServices.CallingConvention.Cdecl)] static extern float IV6Floods();
    [System.Runtime.InteropServices.DllImport("VIMinimap.asi",CallingConvention=System.Runtime.InteropServices.CallingConvention.Cdecl)] static extern int IV6RinkLamps(float[] o,int most);
    [System.Runtime.InteropServices.DllImport("VIMinimap.asi",CallingConvention=System.Runtime.InteropServices.CallingConvention.Cdecl)] static extern int IV6Court();
    [System.Runtime.InteropServices.DllImport("VIMinimap.asi",CallingConvention=System.Runtime.InteropServices.CallingConvention.Cdecl)] static extern void IV6RinkFolk(float[] people,int n,float[] ways,float dt,float[] eyes);
    [System.Runtime.InteropServices.DllImport("VIMinimap.asi",CallingConvention=System.Runtime.InteropServices.CallingConvention.Cdecl)] static extern void IV6RinkSpot(int i,float[] o);
    [System.Runtime.InteropServices.DllImport("VIMinimap.asi",CallingConvention=System.Runtime.InteropServices.CallingConvention.Cdecl)] static extern int IV6Loose(int handle,int car);
    sealed class Skater {public Ped p;public int id,slot;public bool woman,own,fled,left,dead,hand,awake,sore;public float seen,v,spray,ownTill,scaredAt,markAt,looseAt,handTill,stuckAt;public int fixedN;public Vector3 at,mark,stuck;public float lookAt,paceAt,turnAt,turned=-999,fall,lastZ;}      // own: the game moves the body
    sealed class Watcher {public Ped p;public int post,act=-1,turn;public float next,since,going,looseAt;public bool told,calls;}
    readonly List<GTA.Object> guards=new List<GTA.Object>();readonly List<Skater> skaters=new List<Skater>();readonly List<Watcher> watchers=new List<Watcher>();
    float plazaAt,watchAt,skateLog,strayAt,dangerAt,scareTill,arrived=-99,countAt;bool guarded,plazaSaid,own,near_;int skateTry,madeSeen,madeUnseen,goneSeen;Vector3 lastMe;
    // Who skates: people of the game in a coat, a puffer or a parka (looked at one by one, tools/winter/rink/ward.py), no two alike. Nine models, fetched one
    // at a time. After the name: the face, the jacket and its colour, the trousers' colour. Hair is part of the head with all but two.
    static readonly string[] cast={"f_y_porient_01","m_m_pharbron_01","f_m_pmanhat_01","m_m_porient_01","f_y_platin_01","m_m_pbusiness_01","f_y_pcool_01","m_y_pvillbo_02","f_y_porient_01","m_y_pqueens_01","f_y_platin_01","m_m_pharbron_01","f_y_porient_01","f_y_platin_01"};
    static readonly int[] wears={0,0,1,0, 0,0,0,0, 0,0,2,0, 0,0,2,0, 0,1,2,1, 0,0,0,0, 0,0,0,0, 0,1,2,0, 1,1,1,1, 0,1,2,0, 1,0,1,3, 1,0,2,1, 2,0,0,2, 2,1,0,5};
    const int Most=24;int Real=16,Posts=16;readonly float[] lampAt=new float[64*8],folkIn=new float[Most*6],folkOut=new float[Most*4],folkEyes=new float[6],spot=new float[4];int lampCount=-1;readonly List<GTA.Object> hull=new List<GTA.Object>();      // lamps of the place (Torches.h)
    readonly Dictionary<int,float> strays=new Dictionary<int,float>();readonly bool[] slotUsed=new bool[Most];
    bool Skates(int id){for(int i=0;i<skaters.Count;i++)if(skaters[i].id==id)return true;return false;}
    // For the renderer: these people stand on skates and are drawn in its own skating pose (Skate.h). -1 a man, -2 a woman.
    void SkateRows(ref int n){
        for(int i=0;i<skaters.Count&&n<46;i++){var s=skaters[i];int j=10*n++;coatRows[j]=s.at.X;coatRows[j+1]=s.at.Y;coatRows[j+2]=s.at.Z;Coated c;bool k=peopleSnow&&coated.TryGetValue(s.id,out c);
            coatRows[j+3]=k?coated[s.id].a:0;coatRows[j+4]=0;coatRows[j+5]=0;coatRows[j+6]=s.id;coatRows[j+7]=0;coatRows[j+8]=s.woman?-2:-1;coatRows[j+9]=0;}
    }
    // x, y, z, heading, tall. Fences lie along their own x axis.
    static readonly float[] guardAt={
        -131.70f,465.05f,8.56f,90,0, -131.70f,467.75f,8.56f,90,0, -131.70f,470.45f,8.56f,90,0, -131.70f,473.15f,8.56f,90,0, -131.70f,475.85f,8.56f,90,0, -131.70f,478.20f,8.56f,90,0,
        -128.90f,482.25f,8.56f,0,0, -126.20f,482.25f,8.56f,0,0, -123.90f,482.25f,8.56f,0,0, -118.95f,482.25f,8.56f,0,0, -116.25f,482.25f,8.56f,0,0, -113.55f,482.25f,8.56f,0,0, -112.00f,482.25f,8.56f,0,0,
        -109.90f,464.55f,8.56f,90,0, -109.90f,465.60f,8.56f,90,0, -109.90f,478.40f,8.56f,90,0, -109.90f,480.20f,8.56f,90,0,
        -136.67f,464.60f,8.56f,90,1, -136.67f,465.15f,8.56f,90,1, -138.02f,463.20f,8.56f,0,1, -136.67f,478.85f,8.56f,90,1, -136.67f,479.40f,8.56f,90,1, -138.02f,480.80f,8.56f,0,1,
        -134.35f,472.00f,8.80f,90,1, -135.70f,470.40f,8.80f,0,1, -135.70f,473.60f,8.80f,0,1,
        -136.20f,463.05f,8.56f,0,1, -133.30f,463.05f,8.56f,0,1,
        -130.45f,482.25f,8.56f,0,0, -132.90f,467.30f,8.56f,90,0, -132.90f,470.00f,8.56f,90,0, -132.90f,472.00f,8.56f,90,0, -132.90f,474.00f,8.56f,90,0, -132.90f,476.75f,8.56f,90,0, -134.25f,465.95f,8.56f,0,0, -136.90f,465.95f,8.56f,0,0, -134.25f,478.05f,8.56f,0,0, -136.90f,478.05f,8.56f,0,0,
        -136.35f,461.55f,8.56f,0,0, -133.85f,461.55f,8.56f,0,0, -136.00f,460.00f,8.56f,0,1, -133.80f,460.00f,8.56f,0,1,
        -146.25f,470.70f,13.60f,90,0, -146.25f,473.30f,13.60f,90,0, -150.95f,470.70f,13.60f,90,0, -150.95f,473.30f,13.60f,90,0,
        -149.90f,469.65f,13.60f,0,0, -147.30f,469.65f,13.60f,0,0, -149.90f,474.35f,13.60f,0,0, -147.30f,474.35f,13.60f,0,0};
    // Who has no skates. x, y, height to look for the ground from, heading, partner (post) or -1, what is done there (acts below).
    static readonly float[] posts={
        -132.27f,464.80f,10f,-90,-1,1,   -132.27f,470.30f,10f,-90,-1,1,   -132.27f,474.60f,10f,-96,5,2,   -115.90f,482.72f,10f,180,-1,1,   -126.70f,482.72f,10f,184,-1,3,   -132.27f,475.65f,10f,-160,2,2,
        -134.10f,461.92f,10f,0,-1,4,      -135.75f,461.92f,10f,0,-1,4,
        -147.62f,462.60f,15f,-92,-1,1,    -147.75f,481.20f,15f,-70,10,2,   -147.75f,482.35f,15f,-150,9,2,  -121.40f,457.28f,15f,2,-1,3,       -130.70f,457.30f,15f,-4,-1,1,       -125.80f,489.62f,15f,182,-1,1,
        -114.60f,489.75f,15f,150,15,2,    -113.50f,489.75f,15f,215,14,2};
    // 1 leans on the rail, 2 talks with the one beside, 3 takes photographs, 4 sits on the bench of the skate house, 5 smokes, 6 telephones. The game's own scenarios: with their props, and an idle of their own every few seconds.
    static readonly string[] scenes={"Scenario_Standing","Scenario_LeaningForwards","HangOut_Street","Scenario_TouristPhoto","Seat_Bench","Scenario_SmokingOutsideOffice"};
    // Down to the ice one looks over the parapet: from the street nobody is seen down there until one stands at the edge.
    bool SeenAt(float x,float y,float z,float r){
        var eye=Eye();float dx=x-eye.X,dy=y-eye.Y,d2=dx*dx+dy*dy;if(d2>190*190)return false;
        if(z<11&&eye.Z>12.5f&&!(eye.X>-147&&eye.X<-101&&eye.Y>458&&eye.Y<489)){      // where the look crosses the edge of the hole, and how high it is there
            float k=1;if(dx!=0){float a=((dx>0?-147f:-101f)-eye.X)/dx;if(a>0&&a<1)k=Math.Min(k,1-a);}if(dy!=0){float a=((dy>0?458.4f:488.6f)-eye.Y)/dy;if(a>0&&a<1)k=Math.Min(k,1-a);}
            if(k<1&&z+.9f+(eye.Z-z-.9f)*k<14.35f)return false;}
        return Function.Call<bool>("CAM_IS_SPHERE_VISIBLE",ViewCam(),x,y,z,r);
    }
    bool MayAppear(float x,float y,float z){if(tickTime<arrived+5)return true;var eye=Eye();float dx=x-eye.X,dy=y-eye.Y;return !SeenAt(x,y,z,1.6f)&&(z<11||dx*dx+dy*dy>40*40);}
    static bool OnIce(Vector3 q){return q.X>-131.7f&&q.X<-109.9f&&q.Y>459.5f&&q.Y<482.25f&&q.Z<11&&q.Z>8;}
    // The machine stands in its corner; four panels of the game's fence, unseen, make it solid.
    void Hull(float d2){
        if(!own||d2>60*60){if(hull.Count>0){foreach(var o in hull)try{if(o!=null&&o.Exists())o.Delete();}catch{}hull.Clear();}return;}
        if(hull.Count>0){if(!hull[0].Exists())hull.Clear();else return;}
        const float x=-107.55f,y=461.02f;for(int i=0;i<4;i++){float ox=i<2?(i==0?.84f:-.84f):0,oy=i<2?-.15f:(i==2?1.55f:-1.95f);var q=new Vector3(x-oy,y+ox,8.56f);var o=World.CreateObject(new Model("cj_fence_3_2"),q);if(o==null||!o.Exists())continue;o.Position=q;o.Heading=i<2?180:90;o.FreezePosition=true;o.Collision=true;o.Visible=false;hull.Add(o);}
    }
    void Release(Ped p,bool gone){try{if(p!=null&&p.Exists()){if(gone)p.Delete();else{p.BlockPermanentEvents=false;p.NoLongerNeeded();}}}catch{}}
    // now: at once (switched off, the place is far away). Otherwise only who is out of sight.
    void PlazaClear(bool peds,bool walls,bool now){
        if(peds){
            for(int i=watchers.Count-1;i>=0;i--){var w=watchers[i];bool ok=now;if(!ok)try{ok=!w.p.Exists()||!SeenAt(w.p.Position.X,w.p.Position.Y,w.p.Position.Z,1);}catch{ok=true;}if(ok){Release(w.p,true);watchers.RemoveAt(i);}}
            for(int i=skaters.Count-1;i>=0;i--){var s=skaters[i];if(now||!SeenAt(s.at.X,s.at.Y,s.at.Z,1)){Release(s.p,!s.dead);slotUsed[s.slot]=false;skaters.RemoveAt(i);}}
            if(skaters.Count==0){IV6RinkFolk(folkIn,0,folkOut,0,null);foreach(string m in cast)if(modelsKept)Function.Call("MARK_MODEL_AS_NO_LONGER_NEEDED",TyreHash(m));modelsKept=false;}
        }
        if(walls&&guarded){foreach(var o in guards)try{if(o!=null&&o.Exists())o.Delete();}catch{}guards.Clear();guarded=false;}
        if(walls){foreach(var o in hull)try{if(o!=null&&o.Exists())o.Delete();}catch{}hull.Clear();}
    }
    bool modelsKept;
    void Plaza(Vector3 at,float dt){
        float dx=at.X+124,dy=at.Y-472,d2=dx*dx+dy*dy;if((at-lastMe).Length()>45)arrived=tickTime;lastMe=at;      // set down here by a load, a mission or a taxi: nobody has seen the place yet
        bool on=packet[9]>0&&d2<130*130;
        if(!on){if(skaters.Count+watchers.Count+guards.Count>0)PlazaClear(true,true,packet[9]<=0||d2>200*200);near_=false;return;}
        if(!near_){near_=true;if(d2<70*70)arrived=tickTime;}
        if(tickTime>plazaAt){
            plazaAt=tickTime+.5f;if(guards.Count>0&&!guards[0].Exists()){guards.Clear();guarded=false;}      // a new load took them
            own=IV6Court()!=0;                          // a game without our court's archive keeps the old fountain: only the tree stands there
            if(!guarded&&d2<75*75){
                guarded=true;int made=0;
                for(int i=own?0:guardAt.Length-40;i<guardAt.Length;i+=5){
                    var o=World.CreateObject(new Model(guardAt[i+4]>0?"cj_fence_3_2":"ec_prom_fence"),new Vector3(guardAt[i],guardAt[i+1],guardAt[i+2]));if(o==null||!o.Exists())continue;
                    o.Position=new Vector3(guardAt[i],guardAt[i+1],guardAt[i+2]);o.Heading=guardAt[i+3];o.FreezePosition=true;o.Collision=true;o.Visible=false;guards.Add(o);made++;
                }
                if(!plazaSaid){plazaSaid=true;Log("Plaza "+made+" of "+guardAt.Length/5+" barriers");}
            }
            if(!own||Setting("Skaters","1")!="1"){if(skaters.Count+watchers.Count>0)PlazaClear(true,false,true);}
            else if(Function.Call<bool>("GET_MISSION_FLAG"))PlazaClear(true,false,false);      // a mission has the place and the game's people for itself
            else{
                if(qa&&TestFile("winter_skaters.txt")){      // measuring: "SKATERS WATCHERS"
                    string[] a=System.IO.File.ReadAllText("winter_skaters.txt").Trim().Split(' ');int k,m;if(a.Length>1&&int.TryParse(a[0],out k)&&int.TryParse(a[1],out m)){Real=Math.Max(0,Math.Min(Most,k));Posts=Math.Max(0,Math.Min(posts.Length/6,m));System.IO.File.Delete("winter_skaters.txt");arrived=tickTime;Log("Rink: measured with "+Real+" skaters and "+Posts+" watchers");
                        for(int i=skaters.Count-1;i>=0;i--)if(skaters[i].slot>=Real){Release(skaters[i].p,true);slotUsed[skaters[i].slot]=false;skaters.RemoveAt(i);}for(int i=watchers.Count-1;i>=0;i--)if(watchers[i].post>=Posts){Release(watchers[i].p,true);watchers.RemoveAt(i);}}}
                if(Player.WantedLevel==0)Fill(d2);
                Clear_();Watch();
            }
        }
        // The lamps of the place for what the game itself draws: people, walls, poles, flags, shop fronts. Ours have the light baked in.
        if(own&&d2<85*85){float dark=IV6Floods();if(dark>.05f){if(lampCount<0)lampCount=IV6RinkLamps(lampAt,64);var eye=Eye();for(int i=0;i<lampCount*8;i+=8){float lx=lampAt[i]-eye.X,ly=lampAt[i+1]-eye.Y;float lz=lampAt[i+2]-eye.Z;if(lx*lx+ly*ly<72*72&&lx*aim.X+ly*aim.Y+lz*aim.Z>-lampAt[i+7])Function.Call("DRAW_LIGHT_WITH_RANGE",lampAt[i],lampAt[i+1],lampAt[i+2],(int)lampAt[i+3],(int)lampAt[i+4],(int)lampAt[i+5],lampAt[i+6]*dark,lampAt[i+7]);}}}
        Hull(d2);Skate(at,dt,d2);
    }
    // One person at a time, out of sight.
    // Nobody is put on a floor that is not there yet; the time in which people may be made in the open counts from there.
    float floorFor=-99;
    // Who is made by a script stands fixed until ALL collision over the spot is in memory, which on this court it never seems to be: no speed, no gravity, no falling, no running
    // away (Snow1162, 1482, 1550: all sixteen). The ground is there (Floor), so the body is set free (IV6Loose) and does not wait for more. What the answer means: VIMinimap.cpp.
    int looseSaid=0;
    int Loose(Ped p){
        int b=IV6Loose(WalkerId(p),0);if(b==16||b<0)return b;Function.Call("SET_LOAD_COLLISION_FOR_CHAR_FLAG",p,true);b=IV6Loose(WalkerId(p),0)|b;
        if(qa&&looseSaid++<24)Log("Rink: a fixed body, map loaded "+((b&2)!=0?"yes":"no")+" "+((b&4)!=0?"yes":"no")+" "+((b&8)!=0?"yes":"no")+", free now "+((b&16)!=0?"yes":"no"));return b;
    }
    bool Floor(){
        if(floorFor==arrived)return true;GTA.Native.Pointer z=typeof(float);Function.Call("GET_GROUND_Z_FOR_3D_COORD",-121f,471f,10.6f,z);float h=(float)z;bool there=h>8f&&h<9.3f;
        if(!there&&tickTime<arrived+20){if(tickTime<arrived+1)Function.Call("REQUEST_COLLISION_AT_POSN",-121f,471f,9f);return false;}
        if(qa)Log("Rink: floor "+h.ToString("0.00")+" after "+(tickTime-arrived).ToString("0.0")+" s");if(tickTime>arrived+.6f)arrived=tickTime;floorFor=arrived;return true;
    }
    void Fill(float d2){
        if(!Floor())return;
        for(int turns=tickTime<arrived+5?3:1;turns>0;turns--){
            int k=-1;for(int i=0;i<Real;i++)if(!slotUsed[i]){k=i;break;}
            if(k<0)break;IV6RinkSpot(k,spot);if(!MayAppear(spot[0],spot[1],9.5f))break;
            int who=k%cast.Length,model=TyreHash(cast[who]);modelsKept=true;Function.Call("REQUEST_MODEL",model);if(!Function.Call<bool>("HAS_MODEL_LOADED",model)){if(++skateTry>40){skateTry=0;slotUsed[k]=true;if(qa)Log("Rink: no model "+cast[who]);}break;}
            skateTry=0;var p=World.CreatePed(new Model(model),new Vector3(spot[0],spot[1],8.6f));if(p==null||!p.Exists())break;
            p.BlockPermanentEvents=true;p.Heading=spot[3];Loose(p);
            int f=0,a=wears[4*who+2],b=wears[4*who+3];if(k>=cast.Length){int n1=Function.Call<int>("GET_NUMBER_OF_CHAR_TEXTURE_VARIATIONS",p,0,0),n2=Function.Call<int>("GET_NUMBER_OF_CHAR_TEXTURE_VARIATIONS",p,1,wears[4*who+1]),n3=Function.Call<int>("GET_NUMBER_OF_CHAR_TEXTURE_VARIATIONS",p,2,0);f=n1>1?(wears[4*who]+1)%n1:0;a=n2>1?(a+1)%n2:a;b=n3>1?(b+1)%n3:b;}else f=wears[4*who];
            Function.Call("SET_CHAR_COMPONENT_VARIATION",p,0,0,f);Function.Call("SET_CHAR_COMPONENT_VARIATION",p,1,wears[4*who+1],a);Function.Call("SET_CHAR_COMPONENT_VARIATION",p,2,0,b);
            Function.Call("CLEAR_ALL_CHAR_PROPS",p);                                      // hats and glasses do not follow the drawn head; everybody gets a knitted hat (hats.py)
            slotUsed[k]=true;skaters.Add(new Skater{p=p,id=WalkerId(p),slot=k,woman=p.Gender==Gender.Female,at=new Vector3(spot[0],spot[1],9.56f)});Made(spot[0],spot[1],9.5f);
        }
        if(tickTime<watchAt||watchers.Count>=Posts)return;watchAt=tickTime+(tickTime<arrived+5?.05f:.4f);
        for(int k=0;k<Posts;k++){
            bool taken=false;foreach(var w in watchers)if(w.post==k)taken=true;if(taken)continue;float x=posts[6*k],y=posts[6*k+1],z=posts[6*k+2]-1;if(!MayAppear(x,y,z))continue;
            var p=World.CreatePed(new Vector3(x,y,z-.4f));if(p==null||!p.Exists())return;p.Heading=posts[6*k+3];Loose(p);watchers.Add(new Watcher{p=p,post=k,since=tickTime,turn=k*7%5,next=0});Made(x,y,z);if(tickTime>arrived+5)return;
        }
    }
    void Made(float x,float y,float z){if(!qa)return;bool seen=SeenAt(x,y,z,.8f);if(seen&&tickTime>arrived+5)madeSeen++;else madeUnseen++;}
    static bool Upset(Ped p){return p.isRagdoll||p.isInCombat||p.isOnFire||!p.isAlive||Function.Call<bool>("IS_PED_FLEEING",p);}
    // Who watches: a scenario of the game each, changed for another one after a while; who runs or is hurt belongs to the game again.
    void Watch(){
        for(int i=watchers.Count-1;i>=0;i--){
            var w=watchers[i];if(!w.p.Exists()){watchers.RemoveAt(i);continue;}
            if(tickTime>w.looseAt){w.looseAt=tickTime+.5f;Loose(w.p);}
            if(Upset(w.p)){Release(w.p,false);watchers.RemoveAt(i);continue;}
            if(tickTime<w.next)continue;int k=6*w.post,act=(int)posts[k+5];float x=posts[k],y=posts[k+1];var q=w.p.Position;
            bool low=q.Z<12;
            if(w.going>0){if(!low||(q-new Vector3(-134.6f,484.8f,q.Z)).Length()<2.5f||tickTime>w.going){Function.Call("TASK_WANDER_STANDARD",w.p);Release(w.p,false);watchers.RemoveAt(i);}continue;}
            if(tickTime-w.since>110+w.post*37%90&&act!=4){      // seen enough: walks on as anybody else, from the ice first out to the stairs
                if(w.calls)Function.Call("TASK_USE_MOBILE_PHONE",w.p,false);if(!low){Function.Call("TASK_WANDER_STANDARD",w.p);Release(w.p,false);watchers.RemoveAt(i);continue;}
                w.going=tickTime+30;w.next=0;Function.Call("CLEAR_CHAR_TASKS",w.p);Function.Call("TASK_FOLLOW_NAV_MESH_TO_COORD",w.p,-134.6f,484.8f,7.8f,2,-1,1f);continue;}
            // in turn: what the place is for, the phone, photographs, the rail; two who talk go on talking and look at each other
            if(w.turn++>0&&act!=2&&act!=4){int c=(w.turn+w.post)%4;act=c==1?6:c==2?3:c==3?(w.p.Gender==Gender.Female?1:5):(int)posts[k+5];}
            w.next=tickTime+(act==2?9:18)+w.post*3.7f%11+Random01()*9;Watcher mate=null;if(posts[k+4]>=0)foreach(var o in watchers)if(o.post==(int)posts[k+4]&&o.p.Exists())mate=o;
            if(act==2&&mate!=null)Function.Call("TASK_LOOK_AT_CHAR",w.p,mate.p,9000,0);
            if(act==w.act)continue;w.act=act;if(w.calls){w.calls=false;Function.Call("TASK_USE_MOBILE_PHONE",w.p,false);}
            if(act==6){w.calls=true;Function.Call("CLEAR_CHAR_TASKS",w.p);Function.Call("TASK_USE_MOBILE_PHONE",w.p,true);}
            else Function.Call("TASK_START_SCENARIO_AT_POSITION",w.p,scenes[act],x,y,q.Z-1,posts[k+3],0);
            if(qa&&!w.told){w.told=true;Log("Rink watcher "+w.post+" "+(act==6?"phone":scenes[act])+" at "+q.X.ToString("0.0")+" "+q.Y.ToString("0.0")+" "+q.Z.ToString("0.00"));}
        }
    }
    // Nobody without skates on the ice: the game's own map lets people talk there, on what was the floor of a sunken court.
    void Clear_(){
        if(tickTime<strayAt)return;strayAt=tickTime+1;Ped[] all=World.GetPeds(new Vector3(-120.8f,470.9f,9.5f),17);if(all==null)return;int me=WalkerId(Player.Character),ours=0,other=0;
        foreach(Ped p in all){if(p==null||!p.Exists())continue;int id=WalkerId(p);if(id==me)continue;if(Skates(id)){ours++;continue;}Vector3 q=p.Position;if(!OnIce(q)||p.isInVehicle()||!p.isAlive)continue;bool mine=false;foreach(var w in watchers)if(WalkerId(w.p)==id)mine=true;if(mine)continue;other++;
            float t;bool known=strays.TryGetValue(id,out t);if(!known){strays[id]=t=tickTime;if(qa)Log("Rink: somebody without skates, model "+p.Model.Hash.ToString("X8")+" at "+q.X.ToString("0.0")+" "+q.Y.ToString("0.0")+(p.isRequiredForMission?" (mission)":""));}
            if(p.isRequiredForMission||p.isInCombat||p.isRagdoll||(int)p.Weapons.Current.Type!=0||p.PedType==PedType.Cop)continue;
            if(MayAppear(q.X,q.Y,q.Z)){p.Delete();continue;}
            if(!known||tickTime-t>12){strays[id]=tickTime;Function.Call("TASK_FOLLOW_NAV_MESH_TO_COORD",p,-134.6f,484.8f,7.8f,2,-1,1f);}}      // out by the gate
        if(strays.Count>60)strays.Clear();
        if(qa&&tickTime>countAt){countAt=tickTime+1;int o=0,d=0;foreach(var s in skaters){if(s.own)o++;if(s.dead)d++;}Log("Rink count: skaters "+skaters.Count+" (game "+o+" dead "+d+") watchers "+watchers.Count+" without skates "+other+" made unseen "+madeUnseen+" seen "+madeSeen+" gone seen "+goneSeen);}
    }
    // Test routes only: "rink 1 SLOT" pushes somebody over, "rink 2 SLOT" shoots at them, "rink 3 0" an explosion on the ice, "rink 4 0" a car on the ice.
    int steps=0,byHand=0,testWhat=0,testSlot=-1,testFell=0,testHurt=0,testDead=0,testFled=0;float testTill=0,carTill=0,testLow=0,testFar=0;Vector3 testFrom;Vehicle testRide;readonly int[] testHealth=new int[24],testMark=new int[24];readonly Vector3[] testAt=new Vector3[24];
    // What a test really did, for everybody on the ice: down = the game has them in ragdoll; written when it happens and summed up after nine seconds.
    void Told(Skater s,bool down,bool dead){
        if(tickTime<testTill){int k=s.slot,m=testMark[k],h=s.p.Health;string t="";
            if(down&&(m&1)==0){m|=1;testFell++;t+=" falls";}if(dead&&(m&2)==0){m|=2;testDead++;t+=" is dead";}if(h<testHealth[k]&&(m&4)==0){m|=4;testHurt++;t+=" is hurt ("+testHealth[k]+" to "+h+")";}
            if((m&1)!=0&&!down&&!dead&&(m&8)==0){m|=8;t+=" is out of the fall";}if(s.fled&&(m&16)==0&&(s.at-testAt[k]).Length()>2){m|=16;testFled++;t+=" runs";}
            if(k==testSlot){testLow=Math.Min(testLow,s.p.GetBonePosition(Bone.Head).Z);testFar=Math.Max(testFar,(s.at-testFrom).Length());}testMark[k]=m;
            if(t!="")Log("Rink test "+testWhat+": skater "+k+t+" at "+s.at.X.ToString("0.0")+" "+s.at.Y.ToString("0.0"));}
        else if(testWhat>0){Log("Rink test "+testWhat+" result: slot "+testSlot+" head down to "+testLow.ToString("0.00")+", went "+testFar.ToString("0.0")+" m; of all fell "+testFell+" hurt "+testHurt+" dead "+testDead+" ran "+testFled+(testRide!=null&&testRide.Exists()?"; car at "+testRide.Position.X.ToString("0.0")+" "+testRide.Position.Y.ToString("0.0"):""));testWhat=0;}
        if(tickTime<carTill&&testRide!=null&&testRide.Exists()){IV6Loose(((GTA.@base.iHandleObject)testRide).Handle,1);if(testRide.Speed<7)testRide.Speed=9;}
    }
    void RinkTest(int what,int slot){
        Skater s=null;foreach(var q in skaters)if(q.slot==slot)s=q;if(s==null&&skaters.Count>0)s=skaters[0];if(s==null)return;var me=Player.Character;
        testWhat=what;testSlot=s.slot;testFrom=s.at;testLow=99;testFar=0;testFell=testHurt=testDead=testFled=0;testTill=tickTime+9;testRide=null;foreach(var q in skaters){testMark[q.slot]=0;testHealth[q.slot]=q.p.Health;testAt[q.slot]=q.at;}
        if(what==1){Function.Call("SWITCH_PED_TO_RAGDOLL",s.p,900,2500,0,1,1,0);s.p.Velocity=new Vector3(2.5f,-1.5f,1f);}
        else if(what==2){me.Weapons.Glock.Ammo=60;me.Weapons.Select(Weapon.Handgun_Glock);Function.Call("TASK_SHOOT_AT_COORD",me,s.at.X,s.at.Y,s.at.Z+.25f,2600,3);}
        else if(what==3)Function.Call("ADD_EXPLOSION",s.at.X+1.5f,s.at.Y,8.7f,0,1f,true,false,.3f);
        else if(what==4){var v=World.CreateVehicle(new Model("sultan"),new Vector3(-128,462.5f,9.3f));if(v!=null&&v.Exists()){Vector3 to=s.at-v.Position;v.Heading=(float)(Math.Atan2(-to.X,to.Y)*180/Math.PI);testRide=v;carTill=tickTime+1.6f;Function.Call("WARP_CHAR_INTO_CAR",me,v);v.Speed=9;}}
        Log("Rink test "+what+" slot "+s.slot+" at "+s.at.X.ToString("0.0")+" "+s.at.Y.ToString("0.0"));
    }
    void Scare(Skater s){
        if(s.own||s.dead)return;s.own=s.fled=true;s.scaredAt=tickTime;s.p.BlockPermanentEvents=false;Function.Call("CLEAR_CHAR_TASKS",s.p);Function.Call("TASK_SMART_FLEE_CHAR",s.p,Player.Character,60f,14000);
    }
    void Skate(Vector3 me,float dt,float d2){
        int n=0;bool old=Old(6);if(!old)WhereSkaters();for(int i=skaters.Count-1;i>=0;i--){var s=skaters[i];bool row=!old&&folkRows[8*i]>.5f;
            if(!row&&!s.p.Exists()){if(qa&&SeenAt(s.at.X,s.at.Y,s.at.Z,.8f)){goneSeen++;Log("Rink: skater "+s.slot+" gone in view");}slotUsed[s.slot]=false;skaters.RemoveAt(i);continue;}
            s.at=row?new Vector3(folkRows[8*i+1],folkRows[8*i+2],folkRows[8*i+3]):s.p.Position;n=Math.Max(n,s.slot+1);
            if(!old&&(s.left||s.dead)){if(!s.left||OnIce(s.at)||tickTime<s.lookAt)continue;s.lookAt=tickTime+.25f;}
            if(s.left||s.dead){if(!SeenAt(s.at.X,s.at.Y,s.at.Z,1)&&(s.left&&!OnIce(s.at))){Release(s.p,false);slotUsed[s.slot]=false;skaters.RemoveAt(i);}continue;}      // on the way home, or lying there: the skates stay on as long as anybody looks
            // Whether he falls is asked in every tick: his speed is not ours any more from that moment. The rest (dead, fights, burns, hurt) in every third, one after another; below 50 frames a second in every tick.
            bool down=s.p.isRagdoll;if(!old&&dt<.02f&&!down&&!s.own&&(streetTick+s.slot)%3!=0&&testWhat==0)continue;bool hurt=!s.p.isAlive;
            if(tickTime>s.looseAt&&!hurt&&floorFor==arrived){s.looseAt=tickTime+.25f;int b=Loose(s.p);if(b>=0&&b!=16)s.fixedN++;}
            if(qa)Told(s,down,hurt);
            if(hurt){s.dead=s.own=true;Release(s.p,false);dangerAt=tickTime;scareTill=tickTime+2;continue;}
            if(down){s.own=true;s.ownTill=tickTime+2.3f;}else if(s.p.isInCombat||s.p.isOnFire||s.p.isInjured&&!s.sore){      // hurt once is scared once: "injured" stays true for good, and whoever the blast had grazed was scared anew at every step and stood on the ice for ever
                s.sore|=s.p.isInjured;s.own=s.fled=true;s.scaredAt=tickTime;s.p.BlockPermanentEvents=false;}
            if(s.own&&!down&&tickTime>s.ownTill){
                if(s.fled){bool runs=Function.Call<bool>("IS_PED_FLEEING",s.p)||s.p.isInCombat;if(runs)s.scaredAt=Math.Max(s.scaredAt,tickTime-14);
                    // Nobody stands scared on one spot (Snow1550 s249 to s256: a couple for 50 s): who has not got away from it in 4 s skates on.
                    if((s.at-s.stuck).Length()>.5f||s.stuckAt<=0){s.stuck=s.at;s.stuckAt=tickTime;}bool stands=tickTime-s.stuckAt>4;if(stands){s.stuckAt=0;if(qa)Log("Rink: skater "+s.slot+" was scared and got nowhere");}
                    if(stands||tickTime-s.scaredAt>17){if(OnIce(s.at)){s.fled=s.own=false;}else{s.left=true;Function.Call("TASK_WANDER_STANDARD",s.p);}}}
                else s.own=false;
                if(!s.own){s.p.BlockPermanentEvents=true;Function.Call("CLEAR_CHAR_TASKS",s.p);s.seen=0;s.hand=false;s.markAt=0;s.stuckAt=0;}
            }
        }
        if(n==0)return;
        if(tickTime>dangerAt){                       // shots, an explosion, a car on the ice
            dangerAt=tickTime+.2f;var you=Player.Character;bool car=you.isInVehicle()&&OnIce(new Vector3(me.X,me.Y,Math.Min(me.Z,10.5f)));
            if(d2<55*55&&Function.Call<bool>("IS_CHAR_SHOOTING",you)||Function.Call<bool>("IS_EXPLOSION_IN_AREA",-1,-146f,455f,5f,-100f,491f,22f))scareTill=tickTime+.6f;
            foreach(var s in skaters)if(!s.own&&!s.dead&&(tickTime<scareTill&&Random01()<.45f||car&&(s.at-me).Length()<9))Scare(s);
        }
        for(int i=0;i<n;i++)folkIn[6*i]=0;foreach(var s in skaters){int k=6*s.slot;folkIn[k]=s.id;folkIn[k+1]=s.at.X;folkIn[k+2]=s.at.Y;folkIn[k+3]=s.at.Z;folkIn[k+4]=s.own?1:0;folkIn[k+5]=s.woman?1:0;}
        var lens=Eye();folkEyes[0]=me.X;folkEyes[1]=me.Y;folkEyes[2]=me.Z;folkEyes[3]=lens.X;folkEyes[4]=lens.Y;folkEyes[5]=lens.Z;IV6RinkFolk(folkIn,n,folkOut,dt,folkEyes);
        foreach(var s in skaters){
            if(s.own||s.dead||s.left)continue;int k=4*s.slot;float vx=folkOut[k],vy=folkOut[k+1],v=(float)Math.Sqrt(vx*vx+vy*vy);Vector3 p=s.at;
            if(folkOut[k+3]>.5f&&!s.hand){s.own=true;s.ownTill=tickTime+2.3f;Function.Call("SWITCH_PED_TO_RAGDOLL",s.p,900,1900,0,1,1,0);continue;}      // a beginner sits down
            // The game's own walk stands still: legs, arms and lean are the renderer's.
            if(tickTime>s.seen){s.seen=tickTime+2.5f;Function.Call("TASK_PLAY_ANIM_NON_INTERRUPTABLE",s.p,"walk","move_m@casual",4f,1,0,0,0,-1);}
            if(old||tickTime<s.seen-2.1f||tickTime>=s.paceAt){s.paceAt=tickTime+.3f;Function.Call("SET_CHAR_ANIM_SPEED",s.p,"move_m@casual","walk",.02f);}
            // Both skates across the way: the ice comes off as a low white fan, thrown the way they were going.
            if(v>.7f&&dt>.001f&&(s.v-v)/dt>3.4f&&d2<60*60){s.spray+=dt*16;Vector3 way=new Vector3(vx/v,vy/v,0);while(s.spray>=1){s.spray--;Vector3 e=p+way*.22f+new Vector3(-way.Y,way.X,0)*((Random01()-.5f)*.62f);e.Z=8.62f;Vector3 u=way*(v*(.75f+.5f*Random01()))+new Vector3((Random01()-.5f)*.7f,(Random01()-.5f)*.7f,.55f+.75f*Random01());clouds[nextCloud++%clouds.Length]=new Effect{kind=17,p=e,v=u,time=tickTime,life=.55f+.25f*Random01(),w=.045f+.05f*Random01(),alpha=.30f+.35f*Math.Min(1,v*.4f)};}}
            s.v=v;float to=folkOut[k+2];if(old||tickTime>=s.turnAt||Math.Abs(((to-s.turned+540)%360+360)%360-180)>.4f){s.turned=to;s.turnAt=tickTime+.2f;s.p.Heading=to;}
            // Only if a body cannot be set free (Loose) it is moved by hand, three seconds at a time: every such move fixes it again.
            // Who has once moved is awake: somebody in the way stops them, and that is right.
            if(s.hand&&tickTime>s.handTill){s.hand=false;s.markAt=0;s.looseAt=0;}
            if(!s.hand&&!s.awake&&tickTime>s.markAt&&s.markAt>0&&v>.8f&&(p-s.mark).Length()<.17f){s.hand=true;s.handTill=tickTime+3;if(qa)Log("Rink: skater "+s.slot+" stands still although "+v.ToString("0.0")+" is wanted, moved by hand");}
            if(tickTime>s.markAt){if(!s.hand&&s.markAt>0&&(p-s.mark).Length()>.4f)s.awake=true;s.mark=p;s.markAt=tickTime+(v>.8f?1f:.4f);}
            if(qa){steps++;if(s.hand)byHand++;}if(s.hand){if(v>.02f)Function.Call("SET_CHAR_COORDINATES_NO_OFFSET",s.p,p.X+vx*dt,p.Y+vy*dt,9.56f);}
            else{if(old||(streetTick+s.slot)%4==0||Math.Abs(p.Z-s.lastZ)>.004f)s.fall=Math.Min(s.p.Velocity.Z,0);s.lastZ=p.Z;s.p.Velocity=new Vector3(vx,vy,s.fall);}
        }
        if(qa&&tickTime>skateLog&&skaters.Count>0){skateLog=tickTime+5;var s=skaters[0];Log("Rink skaters "+skaters.Count+" first at "+s.at.X.ToString("0.0")+" "+s.at.Y.ToString("0.0")+" "+s.at.Z.ToString("0.00")+" wants "+s.v.ToString("0.0")+" people in the world "+World.GetAllPeds().Length+", moved by hand "+(steps>0?100f*byHand/steps:0).ToString("0")+" %");steps=byHand=0;}
    }
}
