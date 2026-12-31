// No entities and no extra queries per placement. Share Drive and PeopleSnow samples with DecorPhysics.h.
using System;
using System.Runtime.InteropServices;
using GTA;
using GTA.Native;
public partial class VIWinter {
    [StructLayout(LayoutKind.Sequential)]
    struct Contact {
        public int id,kind;
        public float x,y,z,dx,dy,dz,width,length,at;
    }
    [StructLayout(LayoutKind.Sequential)]
    struct PropReply {
        public int car;
        public float loss,x,y,z;
        public int hit,close;
        public float time;
    }
    [DllImport("VIMinimap.asi", CallingConvention=CallingConvention.Cdecl)]
    static extern unsafe void IV6Knock(float x,float y,float z,float time,Contact* rows,int n,out PropReply reply);
    readonly Contact[] contacts=new Contact[224];
    bool canPunch;
    float fistAt;
    int contactCount;
    void ContactAt(int id,int kind,Vector3 p,Vector3 v,float w,float h,float time){
        if(contactCount>=contacts.Length)return;
        contacts[contactCount++]=new Contact{id=id,kind=kind,x=p.X,y=p.Y,z=p.Z,dx=v.X,dy=v.Y,dz=v.Z,width=w,length=h,at=time};
    }
    // For a scripted QA shot the root camera may be looking across the player's line of fire.
    // Wait for IS_CHAR_SHOOTING in React, then use the actual task target for this burst only.
    Vector3 testPropAim;
    float testPropUntil;
    void TestPropShot(Vector3 p,float up){
        if(!qa||!propPhysics)return;
        testPropAim=p+new Vector3(0,0,up);testPropUntil=tickTime+1.6f;
        Function.Call("TASK_SHOOT_AT_COORD",Game.LocalPlayer.Character,testPropAim.X,testPropAim.Y,testPropAim.Z,900,0);
    }
    void PropShot(){
        if(qa&&tickTime<testPropUntil){
            Vector3 from=centre+new Vector3(0,0,.45f),d=testPropAim-from;
            Shaken(1,from,d*(1f/Math.Max(.01f,d.Length())),45);
        }else Shaken(1,camera,aim,45);
    }
    unsafe void Knocks(Ped me){
        if(!propPhysics)return;
        try{
            if(packet[9]<=0)return;
            int own=ownCar==null?0:TyreHandle(ownCar);
            if(own==0){
                ContactAt(0,0,centre,Vector3.Zero,.29f,.29f,tickTime);
                if(canPunch&&tickTime>=fistAt&&Game.isGameKeyPressed(GameKey.Attack)){
                    fistAt=tickTime+.32f;
                    GTA.Native.Pointer weapon=typeof(int);Function.Call("GET_CURRENT_CHAR_WEAPON",me,weapon);
                    if((int)weapon<=3||me.isInMeleeCombat)
                        ContactAt(0,2,centre+new Vector3(0,0,.08f),me.Direction,0,0,tickTime);
                }
            }
            foreach(Traffic t in street){
                if(!t.car||t.still)continue;
                float x=t.p.X-centre.X,y=t.p.Y-centre.Y;if(x*x+y*y>45*45)continue;
                TyreRig r;float width=.94f,length=2.22f;
                if(tyreRigs.TryGetValue(t.model,out r)&&r!=null){
                    width=Math.Max(.65f,Math.Max(r.frontX,r.rearX)+.17f);
                    length=Math.Max(1.35f,(r.frontY-r.rearY)*.81f);
                }
                ContactAt(t.id,1,t.p,t.y,width,length,tickTime);
            }
            foreach(var row in coated){
                Coated c=row.Value;if(tickTime-c.seen<.36f)ContactAt(c.id,0,c.p,c.down?new Vector3(0,0,-1):Vector3.Zero,.27f,.27f,c.seen);
            }
            PropReply reply;
            fixed(Contact* a=contacts)IV6Knock(centre.X,centre.Y,centre.Z,tickTime,a,contactCount,out reply);
            canPunch=reply.close!=0;
            if(reply.car!=0&&reply.loss>.03f&&Math.Abs(tickTime-reply.time)<.17f){
                Traffic t;
                if(traffic.TryGetValue(reply.car,out t)&&t.seen==streetTick&&t.car&&(!t.mission||qa&&reply.car==own)
                   &&!Function.Call<bool>("GET_MISSION_FLAG")&&CarAlive(t)){
                    Vector3 v=Going(t);float speed=v.Length(),along=Vector3.Dot(v,t.y);
                    // Keep the sign of reverse. Do not straighten a car in a drift or in the air.
                    // The native sets the whole speed along the car: beyond ten degrees of slip it would snap the car straight.
                    if(speed>.6f&&Math.Abs(along)>.985f*speed&&Math.Abs(v.Z)<2.5f){
                        float loss=Math.Min(reply.loss,speed*.32f);
                        Function.Call("SET_CAR_FORWARD_SPEED",t.id,Math.Sign(along)*(speed-loss));
                        if(qa)Log("props car "+t.id+" at "+speed.ToString("F2")+" m/s lost "+loss.ToString("F2"));
                    }
                }
            }
            if(reply.hit!=0){
                Vector3 p=new Vector3(reply.x,reply.y,reply.z);
                Sound(reply.hit==4?2:3,p,reply.hit==5?1.5f:.93f,reply.hit==5?.62f:.9f);
                // One short dry click from the game for the broken clip. Snow has only the soft thump.
                if(reply.hit!=4)Function.Call("PLAY_SOUND_FROM_POSITION",-1,"MOUSE_SINGLE_CLICK",p.X,p.Y,p.Z);
                if(qa)Log("props hit "+reply.hit+" at "+p);
            }
        }catch(EntryPointNotFoundException){propPhysics=false;Log("props disabled: update VIMinimap.asi");}
        catch(Exception e){if(qa)Log("prop contact "+e.Message);}
        finally{contactCount=0;}
    }
}
