// Wind, blizzards and snow haze. Sets `blizzard` and `air`, which the ground, props and cars read through Fall.cs.
// Record 14 of the packet: a = wind (m/s), b = travel, w = camera fov, h = blizzard 0..1, alpha = gust 0..1,
// meta = snowfall rate (1 = normal, 3.6 in a full blizzard), last = snow haze 0..1 + 2 * whole number: 0..200 how closed the sky is, more = the game's own weather.
using System;
using System.IO;
using GTA;
public partial class VIWinter {
    float gust,fogAmount=1,blizzardGoal,blizzardRamp=1/30f,nextBlizzard=-1,blizzardEnd;
    float blizzardTest=-1,windTest=-1;
    int blizzardMode=1;
    // The day between blizzards: light snow under a weak sun, thick snow from a closed sky, now and then a clear cold evening. Changes take minutes.
    // Overcast in the ini is how much of the time the sky is closed: 1 = always (one grey sky), 0 = the game keeps its own weather.
    float overcast=.35f,cloud,cloudGoal,flurry=.8f,flurryGoal=.8f,nextSky=-1,skyTest=-1,flurryTest=.8f;
    float SnowRate(){return flurry+(3.6f-flurry)*blizzard;}
    void Sky(float dt){
        bool first=nextSky<0;
        if(skyTest>=0){cloud=cloudGoal=Clamp01(skyTest);flurry=flurryGoal=flurryTest;nextSky=tickTime+60;return;}
        if(overcast<=0||overcast>=1){cloudGoal=1;flurryGoal=1;nextSky=tickTime+60;}
        else if(qa){cloudGoal=0;flurryGoal=.8f;nextSky=tickTime+60;}                  // test runs always meet the same sky
        else if(tickTime>=nextSky){
            bool evening=lastHour>=18||lastHour<5;
            if(Random01()<overcast){cloudGoal=.85f+.15f*Random01();flurryGoal=1f+.3f*Random01();nextSky=tickTime+200+160*Random01();}
            else if(evening&&Random01()<.45f){cloudGoal=0;flurryGoal=.05f;nextSky=tickTime+240+180*Random01();}
            else{cloudGoal=.3f*Random01();flurryGoal=.6f+.3f*Random01();nextSky=tickTime+260+240*Random01();}
        }
        if(first){cloud=cloudGoal;flurry=flurryGoal;return;}
        cloud+=Math.Max(-dt/110f,Math.Min(dt/110f,cloudGoal-cloud));flurry+=Math.Max(-dt/100f,Math.Min(dt/100f,flurryGoal-flurry));
    }
    void Weather(float dt){
        Sky(dt);
        // Off, now and then (about every quarter of an hour, for a few minutes), or always.
        if(blizzardTest>=0)blizzardGoal=blizzardTest;
        else if(blizzardMode==0||storm<=0){blizzardGoal=0;nextBlizzard=-1;}
        else if(blizzardMode==2)blizzardGoal=.86f+.14f*(float)Math.Sin(tickTime*.045f);
        else{
            if(nextBlizzard<0)nextBlizzard=tickTime+360+480*Random01();
            if(tickTime>=nextBlizzard){blizzardEnd=tickTime+140+110*Random01();blizzardGoal=.75f+.25f*Random01();blizzardRamp=1/(22+16*Random01());nextBlizzard=blizzardEnd+660+720*Random01();}
            else if(blizzardGoal>0&&tickTime>=blizzardEnd)blizzardGoal=0;
        }
        blizzard+=Math.Max(-dt*blizzardRamp,Math.Min(dt*blizzardRamp,blizzardGoal-blizzard));
        float t=tickTime,b=blizzard*blizzard*(3-2*blizzard);
        float pulse=(float)(.5+.5*Math.Sin(.49*t+1.4*Math.Sin(.23*t)));
        float calm=packet[10]*(2.85f+12.2f*pulse*pulse*pulse+.95f*(float)Math.Sin(t*2.7));
        // In a blizzard it never drops off; gusts of a few seconds ride on it.
        float wave=Clamp01((float)(.5+.33*Math.Sin(.83*t+1.7*Math.Sin(.31*t))+.24*Math.Sin(1.9*t+Math.Sin(.7*t))));
        float speed=calm+((packet[10]<0?-1:1)*(10.5f+7.5f*wave)-calm)*b;
        if(windTest>=0)speed=windTest;
        float heading=(float)(.27+(.34-.16*b)*Math.Sin(t*.27)+(.1-.03*b)*Math.Sin(t*1.72));
        air=new Vector3(speed*(float)Math.Cos(heading),speed*(float)Math.Sin(heading),0);
        travel+=air*dt;
        gust=Clamp01((Math.Abs(speed)-5.5f)/(4f+8f*b));
        AddFx(14,air,travel,verticalFov,dryTest>0?dryTest:Math.Min(blizzard,.999f),gust,SnowRate(),fogAmount+2*(overcast<=0||weatherLeft?250:(int)(cloud*200)));
    }
    // Half width, half length and height of the roof above the car's origin: no flake falls inside.
    readonly System.Collections.Generic.Dictionary<int,Vector3> carSizes=new System.Collections.Generic.Dictionary<int,Vector3>();
    Vector3 CarSize(int model){
        Vector3 size;if(carSizes.TryGetValue(model,out size))return size;
        Vector3 lo=new Vector3(),hi=new Vector3();
        try{new Model(model).GetDimensions(ref lo,ref hi);}catch(Exception){}
        size=new Vector3(.5f*(hi.X-lo.X),.5f*(hi.Y-lo.Y),hi.Z);carSizes[model]=size;return size;
    }
    // One burst of thrown snow. The renderer works out its cloud and grains from the launch alone.
    // type: 4 powder, 5 clods, 6 a foot (1 to 3 were wheels: the renderer throws their snow itself, Throw.h)
    void Burst(int j,Effect e,float t){
        int type=e.kind==17?6:e.kind==16||e.kind==0?5:4;
        int seed=((int)(e.time*997)*7+j*131)&0xffff;
        AddFx(31,e.p,e.v,e.w,e.life,e.alpha,type+8*seed,t);
    }
    // Wind over the street. Record 15 marks each spot where powder is lifted: a = place, b = direction, h = how far it is
    // carried at first, alpha = strength. The ground loses snow there and the renderer starts a streamer.
    void Blowing(float dt){
        if(!deform||activeDepth<=0||tickTime<spindriftAt&&(driftBudget<1||Was(8)))return;
        float speed=air.Length(),force=Clamp01((speed-(4.25f+.014f*baseRho))*.29f);
        if(tickTime>=spindriftAt){
            spindriftAt=tickTime+.084f;lastGust=force;
            if(force<.01f)return;
            driftBudget+=force*(9f+5f*blizzard)*packet[11];
        }
        if(force<.01f)return;
        // As many a second as ever, but a few in each tick: eighteen at once were single ticks of .9 ms in a storm (Snow1642).
        int count=Math.Min(Was(8)?18:Math.Min(18,1+(int)(dt*215f)),(int)driftBudget);driftBudget-=count;
        Vector3 dir=air*(1f/Math.Max(1f,speed));
        for(int k=0;k<count;k++){
            // Even over the street around the player, more of it ahead of the camera and upwind, where it will come past.
            float r=2+30*(float)Math.Sqrt(Random01()),a=Random01()*6.2832f;
            float x=centre.X+r*(float)Math.Cos(a)+aim.X*9-dir.X*5,y=centre.Y+r*(float)Math.Sin(a)+aim.Y*9-dir.Y*5;
            float gz=IV6Ground(x,y,centre.Z-1f,2.4f);if(gz<-999f)continue;
            float h=Powder(x,y,gz,-1);if(h==-1){driftBudget+=count-k;if(Was(8))spindriftAt=tickTime;break;}      // the field is busy: the rest in the next tick
            if(h<.03f)continue;
            float len=.45f+Random01()*.78f;
            Vector3 p=new Vector3(x,y,gz);
            if(IV6Ground(x+dir.X*len,y+dir.Y*len,gz,.22f)<-999f)continue;
            AddFx(15,p,dir,.22f,len,force,0,0);lofted++;
        }
    }
}
