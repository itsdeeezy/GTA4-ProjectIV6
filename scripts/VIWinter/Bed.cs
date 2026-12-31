// The snow bed as one body: what falls, what settles, what the wind takes and where it goes. Everything that needs a build-up
// rate, a wind or a depth of fresh snow asks here (Fall.cs gives the rate, UpdateAir the wind).
using System;
using System.Collections.Generic;
using GTA;
using GTA.Native;

public partial class VIWinter {
    float looseSnow=-1,eroded,laid,dryTest;            // metres: fresh layer on top, taken off open ground by the wind so far, sum of all snowfall
    const float DriftWind=7.7f;                // powder starts to move
    void SnowBed(float dt){
        if(looseSnow<0){looseSnow=Math.Min(.07f,activeDepth*.55f);laid=.001f;}
        float rate=FallRate(),wind=air.Length(),pace=Math.Max(1f,gather);
        laid+=rate*dt;
        if(startDepth>0&&gather>0){
            // Fresh snow goes on top; under its own weight it turns into the denser bed below and loses height.
            float room=Clamp01((maxDepth-activeDepth)/Math.Max(.02f,maxDepth-startDepth*.6f)),fresh=rate*dt*room;
            float settle=looseSnow*Math.Min(.2f,dt*pace/1500f);
            looseSnow=Math.Max(0,Math.Min(.18f,looseSnow+fresh-settle));
            activeDepth+=fresh-settle*.42f*(storm>.05f?room:1)-(storm<.05f?dt*gather*.00002f:0);
            activeDepth=Math.Max(startDepth*.45f,Math.Min(Math.Max(maxDepth,startDepth),activeDepth));
        }
        // Drift: the open ground gives, the lee of walls, kerbs and cars takes. Calm snowfall evens it out again.
        float push=Math.Max(0,wind-DriftWind)/8f+1.6f*blizzard,most=Math.Min(.055f,looseSnow*.75f);
        if(push>0)eroded=Math.Min(Math.Max(eroded,most),eroded+dt*pace*.00011f*push*(1+rate*2500f));
        else eroded=Math.Max(0,eroded-rate*dt*.35f);
    }
    // --- things that stand in the snow: no snow comes down below them, the wind piles it up behind them
    readonly Dictionary<long,float> standing=new Dictionary<long,float>();
    float standAt;
    void Stand(long id,Vector3 p,Vector3 forward,float half,float len){
        float last;if(standing.TryGetValue(id,out last)&&tickTime-last<1.1f)return;
        if(standing.Count>120)standing.Clear();standing[id]=tickTime;
        float g;if(Street(p,1.4f,out g))AddFx(27,new Vector3(p.X,p.Y,g),forward,half,len,1,0,(float)(id%1000003));
    }
    float laneLogAt;
    void Standing(){
        if(qa&&tickTime>=laneLogAt){          // where the game's traffic really drives: used to check lanes.bin
            laneLogAt=tickTime+.8f;var t=new System.Text.StringBuilder("drives");
            foreach(var v in traffic.Values)if(v.car&&v.vel.Length()>4)t.Append(' ').Append(v.p.X.ToString("0.0")).Append(',').Append(v.p.Y.ToString("0.0")).Append(',').Append(v.vel.X.ToString("0.0")).Append(',').Append(v.vel.Y.ToString("0.0"));
            Log(t.ToString());
        }
        if(!Old(8)){if(tickTime<standAt&&tickTime>standAt-1)return;standAt=tickTime+.1f;}
        foreach(var item in coverByCar){
            Cover c=item.Value;if(tickTime-c.seen>.5f||c.vel.Length()>.25f||c.pos.DistanceTo(centre)>45)continue;
            Vector3 d=c.pos-c.tail;d.Z=0;float l=d.Length();if(l<1||l>3)continue;d*=1/l;      // the exhaust sits 12 degrees off the axis
            Stand(item.Key,c.pos,new Vector3(d.X*.977f+d.Y*.211f,d.Y*.977f-d.X*.211f,0),.82f,2.05f);
        }
    }
    // --- a burst hydrant floods the snow round it: slush, then wet asphalt, slowly growing
    sealed class Spring{public Vector3 p;public float born,at;}
    readonly List<Spring> springs=new List<Spring>();
    // Nothing looks for burst hydrants: GTA IV has no GET_CLOSEST_OBJECT_OF_TYPE, the search never found one and wrote an error line 7 times a second. Only the test word "spring" makes one.
    void Hydrants(){
        for(int i=springs.Count-1;i>=0;i--){
            Spring s=springs[i];float age=tickTime-s.born;if(age>75){springs.RemoveAt(i);continue;}
            if(tickTime<s.at)continue;s.at=tickTime+.25f;
            AddFx(26,s.p,Vector3.Zero,.7f+2.9f*(float)(1-Math.Exp(-age/22)),0,.10f,0,0);
        }
    }
    // --- snow caps on street furniture: they grow while the thing stands still and come off when it is hit
    float CapNow(SnowProp a){
        if(a.capAt<0){a.cap=Math.Min(.11f,activeDepth*.45f);a.capAt=laid;}
        float fell=laid-a.capAt;a.capAt=laid;
        a.cap=Math.Min(.17f,a.cap+fell*Settles(air.Length())*.85f);
        float gust=Math.Max(0,air.Length()-11f);if(gust>0)a.cap=Math.Max(.012f,a.cap-gust*.000004f*Math.Max(1,gather));
        return a.cap;
    }
}
