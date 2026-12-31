// What shakes snow out of trees and bushes. The native side (Shed.h) knows every tree and decides what falls; from here come only the
// events, record 28 of the packet: a = place, b = velocity or direction, w = 0 body, 1 shot, 2 blast, 3 car, 4 rotor, h = reach (m) or
// jolt (m/s), last = number of the event. Each event is sent three ticks running, the number keeps it from counting twice.
using System;
using System.Collections.Generic;
using GTA;
using GTA.Native;

public partial class VIWinter {
    sealed class Shake{public int kind,id,left;public Vector3 p,v;public float h;}
    sealed class Pace{public Vector3 vel;public float at,hit;}
    readonly List<Shake> shakes=new List<Shake>(32);readonly Dictionary<int,Pace> pace=new Dictionary<int,Pace>(64);readonly Dictionary<int,bool> rotors=new Dictionary<int,bool>();
    bool treeShed=true;int shakeId,shedWalker,shedGun;float shedAt,rotorAt;Vector3 shedFrom;

    void Shaken(int kind,Vector3 p,Vector3 v,float h){
        if(propPhysics&&(kind==1||kind==2))ContactAt(0,kind+2,p,v,h,0,tickTime);
        if(!treeShed||shakes.Count>=24)return;
        shakes.Add(new Shake{kind=kind,p=p,v=v,h=h,id=1+shakeId++%900000,left=3});
    }
    void Shaking(){
        if(!treeShed)return;
        // Shots by other people: two of the street's walkers per tick, so everybody is asked several times a second. A burst is caught, a
        // single shot mostly. The game tells no script where they aim: whoever shoots near Niko aims at Niko or where they look.
        for(int j=0;j<2&&j<numNear;j++){
            Walker w=nearWalkers[shedGun++%numNear];
            try{
                if(w==null||w.ped==null||!w.ped.Exists()||!Function.Call<bool>("IS_CHAR_SHOOTING",w.ped))continue;
                Vector3 from=w.ped.Position+new Vector3(0,0,.55f),way=w.ped.Direction,to=centre+new Vector3(0,0,.2f)-from;float far=to.Length();
                if(far>1f&&Vector3.Dot(way,to)>far*.8f)way=to*(1f/far);
                Shaken(1,from,way+new Vector3(.04f*(Random01()-.5f),.04f*(Random01()-.5f),.05f*(Random01()-.3f)),45);
            }catch{}
        }
        if(tickTime>=shedAt||tickTime<shedAt-1){
            float step=tickTime-shedAt+.1f;shedAt=tickTime+.1f;
            // Niko on foot, then one walker of the street per round
            Vector3 v=(centre-shedFrom)*(1f/Math.Max(.05f,Math.Min(1f,step)));shedFrom=centre;
            if(v.Length()>.5f&&v.Length()<12f&&!drivingOwn)Shaken(0,centre-new Vector3(0,0,1),v,0);
            if(numNear>0){
                Walker w=nearWalkers[shedWalker++%numNear];
                try{if(w!=null&&w.ped!=null&&w.ped.Exists())Shaken(0,w.ped.Position-new Vector3(0,0,1),new Vector3(.9f,0,0),0);}catch{}
            }
            // cars: every bush they plough through, and the jolt when they meet a trunk
            for(int k=0;k<street.Count;k++){
                Traffic t=street[k];Vector3 d=t.p-centre;if(d.X*d.X+d.Y*d.Y>45f*45f)continue;
                Pace q;if(!pace.TryGetValue(t.id,out q)){if(pace.Count>200)pace.Clear();pace[t.id]=new Pace{vel=t.vel,at=tickTime};continue;}
                float jolt=tickTime-q.at<.4f?(t.vel-q.vel).Length():0,speed=Math.Max(t.vel.Length(),q.vel.Length());
                if(t.car&&speed>2f&&tickTime>=q.hit&&(jolt>2.5f||NearKerb(t))){q.hit=tickTime+(jolt>2.5f?.5f:.2f);Shaken(3,t.p,q.vel,jolt);}
                q.vel=t.vel;q.at=tickTime;
            }
        }
        if(tickTime>=rotorAt||tickTime<rotorAt-1){
            rotorAt=tickTime+.35f;
            for(int k=0;k<street.Count;k++){
                Traffic t=street[k];if(t.car)continue;
                bool heli;if(!rotors.TryGetValue(t.model,out heli))rotors[t.model]=heli=Function.Call<bool>("IS_THIS_MODEL_A_HELI",t.model);
                if(heli&&t.p.Z>centre.Z-3&&t.p.DistanceTo(centre)<70f&&(t.vel.Length()>1f||t.p.Z>centre.Z+4))Shaken(4,t.p,t.vel,0);
            }
        }
        for(int k=shakes.Count-1;k>=0;k--){Shake s=shakes[k];AddFx(28,s.p,s.v,s.kind,s.h,0,0,s.id);if(--s.left<=0)shakes.RemoveAt(k);}
    }
    // Bushes stand beside the road: a car on the carriageway needs no check.
    static bool NearKerb(Traffic t){return t.vel.X*t.vel.X+t.vel.Y*t.vel.Y>4f;}
}
