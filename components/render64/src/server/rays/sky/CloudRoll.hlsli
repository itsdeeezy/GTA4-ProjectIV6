// IV6 cloud structures. WeatherPage present: cell-scale layered clouds.
// No weather page: original procedural fallback. RGB premultiplied, A transmission.
#ifndef IV6_CLOUD_WEATHER
#define IV6_CLOUD_WEATHER
#include "SkyCommonWeather.hlsli"
#ifdef IV6_SHAPE_STANDALONE
#include "Atmosphere.hlsli"
#endif
#define Clouds IV6ProceduralClouds
#define Shadow IV6ProceduralShadow
#include "Cloud.hlsli"
#undef Shadow
#undef Clouds


// Moisture is an Eulerian grid over the city. Wind moves the unresolved
// turbulent elements only. Beyond the outer cells continue with broad banks
// driven by the same surface climate, rather than stretching the last texels.
float4 shapeAir() {
#ifdef IV6_WEATHER_AIR
    return weatherAir;
#else
    return float4(14,.58,wind);
#endif
}
float2 shapeDirection(float2 w) {
    float ww=dot(w,w);
    return ww>.04?w*rsqrt(max(ww,.04)):float2(.8,.6);
}
float4 shapeWeather(float2 xy) {
    float rim=max(abs(xy.x),abs(xy.y));
    float outside=smoothstep(5950.,7970.,rim);
    float4 city=weatherTex.SampleLevel(linearClamp,xy/16000.+.5,0);
    [branch]if(outside>0){
        float2 region=noiseTex.SampleLevel(linearWrap,(xy-windOffset)/24000.+.38,0).ba;
        float bg=cloudCover();
        float water=saturate(bg+(region.x-.51)*1.14+(region.y-.5)*.39);
        water*=smoothstep(0,.15,bg);
        float4 farBank=float4(water,water*(.09+.34*region.y+.43*cloudWet()),cloudWet()*.28,fog);
        city=lerp(city,farBank,outside);
    }
    return city;
}

// Lateral cross sections of overlapping rising bubbles. The squared distance
// field gives convex caps with sharp seams where neighbouring thermals join.
// Limit each radius plus jitter to one lattice unit so four centres suffice.
float shapeBubbles(float2 xy) {
    float2 g=floor(xy), f=xy-g;
    float d=-1.;
    [unroll]for(uint i=0;i<4;i++){
        float2 corner=float2(i&1,i>>1);
        float3 r=noiseTex.SampleLevel(linearWrap,(g+corner+.5)/512.,0).rgb;
        float2 v=f-corner-.58*(r.xy-.5);
        float radius=.39+.27*frac(5.19*r.x+2.83*r.y);
        d=max(d,radius*radius-dot(v,v));
    }
    return max(-.21,d);
}

// The same bubbles as real bodies: thermals are round from every side, not only from above. Cut flat in height they stood like pillars.
float3 shapeSeed(int3 q){uint a=uint(q.x)*1597334677u^uint(q.y)*3812015801u^uint(q.z)*2798796415u;a=(a^(a>>15))*2246822519u;a^=a>>13;uint b=a*747796405u+2891336453u;b^=b>>16;return float3(a&1023,(a>>10)&1023,b&1023)/1023.;}
float shapeBodies(float3 x){
    float3 g=floor(x),f=x-g;float d=-1.;
    [unroll]for(uint i=0;i<8;i++){
        float3 corner=float3(i&1,(i>>1)&1,i>>2),q=shapeSeed(int3(g+corner)),v=f-corner-.5*(q-.5);
        float radius=.46+.24*frac(5.19*q.x+2.83*q.y+1.7*q.z);
        d=max(d,radius*radius-dot(v,v));
    }
    return max(-.21,d);
}

float pageExtinction(float3 p,bool fine,out float localStorm,out float mist){
    localStorm=0;mist=0;
    float h=(p.z-cloudBase)/cloudDepth();
    if(h<=0||h>=1)return 0;
    float4 air=shapeAir();
    float2 flow=shapeDirection(wind);
    float2 upper=shapeDirection(air.zw);
    float2 xy=p.xy-windOffset;
    float2 locus=p.xy;
    float tall=smoothstep(1900.,4900.,cloudDepth());
    [branch]if(tall>0){
        float3 field=float3(xy*.00132,p.z*.00126);
        float2 billow=float2(cloudVolume(field),cloudVolume(field.yzx+7.17))-.5;
        locus+=tall*float2(1630.,1260.)*billow;
        xy+=tall*(billow*741.+h*float2(173.,-361.));
    }
    float4 wx=shapeWeather(locus);
    float precip=1-exp(-4.437*wx.b);
    localStorm=precip;
    mist=wx.a;
    float moisture=max(wx.r,.87*precip);
    float lift=smoothstep(.025,.33,wx.g);
    float deep=smoothstep(.21,.54,wx.g+.095*precip);
    float stable=saturate(.64*air.y+.46*wx.a+.19*(1-smoothstep(-7.,14.,air.x)));
    float sheet=saturate((1-lift)*smoothstep(.43,.81,moisture+.23*stable)+.92*precip*(1-deep));
    float rolls=stable*(1-sheet)*(1-lift)*smoothstep(.06,.36,moisture);

    // Upper ice spreads downwind away from a mature cumulonimbus core.
    float anvil=0;
    [branch]if(h>.66){
        float2 high=p.xy-upperWindOffset;
        float curl=cloudVolume(float3(high/317.,h*4.7));
        float spread=clamp(length(air.zw)*77.,520.,1860.);
        float4 feeder=shapeWeather(locus-upper*spread*(.28+.62*smoothstep(.71,.96,h)));
        float source=max(deep,.92*smoothstep(.23,.52,feeder.g+.095*feeder.b));
        anvil=saturate(source*(.38+1.37*curl))*smoothstep(.68,.85,h+.09*(curl-.5))*
                     (1-smoothstep(.922,.994,h+.042*(curl-.5)));
        if(anvil<.001&&deep<.001&&h>.74)return 0;
    }
    if(moisture<.003&&anvil<.001)return 0;
    float2 core=xy-upper*(h*h*(190.+360.*deep));
    float2 warp=noiseTex.SampleLevel(linearWrap,core/7300.+.41,0).ba-.5;
    core+=warp*298.;
    float q=cloudVolume(float3(core/532.,h*2.8+8.21))-.5;
    float trim=cloudVolume(float3((core.yx+float2(59.,-172.))/168.,h*7.1+14.))-.5;
    float2 lane=float2(dot(core,flow),dot(core,float2(flow.y,-flow.x)));
    float roll=cloudVolume(float3(lane/float2(1560.,304.),h*2.74+3.5))-.5;

    // Nearly common condensation plane. Sun-warmed humilis can rise into
    // congestus, while a stable inversion flattens tops into broken rolls.
    float bottom=.015+.018*sheet*(1+q);
    float baseMask=smoothstep(bottom,bottom+.032,h);
    float ceiling=.205+.103*moisture+.255*lift+.31*deep+.079*cloudType;
    float cap=h/max(.15,ceiling);
    float puff=shapeBodies(float3(core/633.+float2(4.3,5.7)+trim*.07,(p.z-cloudBase)/560.+.35));
    puff=lerp(puff,.56*(cloudVolume(float3(core/317.,p.z/347.))-.38),tall);
    float bank=.74*sqrt(moisture)-.401+.52*q+.66*puff+.24*trim;
    bank+=rolls*(.89*roll-.08);
    bank-=.35*pow(saturate((cap-.22)*.94),2.)+.95*max(cap-1.10,0.);
    float flatTop=.18+.34*precip+.09*stable+.138*q+.09*trim;
    float deck=.54*moisture-.165+.34*q+.25*trim-2.7*max(h-flatTop,0.);
    float density=lerp(bank,deck,sheet);
    [branch]if(fine&&abs(density)<.26){
        float tufts=shapeBodies(float3(float2(.6*core.x+.8*core.y,.8*core.x-.6*core.y)/186.,p.z/171.));
        density+=(1-.81*sheet)*.32*(tufts-.08);
        density+=.114*(cloudVolume(float3(core/75.,p.z/83.+2.35))-.5);
        if(cheap==0)density+=.063*(cloudVolume(float3(core.yx/36.,p.z/41.))-.5);
    }
    float body=baseMask*smoothstep(-.059,.143,density)*smoothstep(.075,.245,moisture);
    return (.0069+.0026*precip)*max(body,.69*anvil);
}

// Wind-sheared rain curtains and shredded scud underneath saturated bases.
// Integrate only the lower column, never through the cloud twice.
void shapeRain(float3 v,float start,float jitter,float3 source,inout float3 L,inout float T,inout float weightZ) {
    float stop=min(start,10000.);
    if(stop<20.||v.z<-.013)return;
    uint count=cheap!=0?4u:8u;
    float stepM=stop/count;
    [loop]for(uint i=0;i<count;++i){
        float t=(i+.34+.32*jitter)*stepM;
        float3 p=eye+v*t;
        float fall=max(cloudBase-p.z,0.);
        float2 offset=p.xy-clamp(wind,-18.,18.)*fall*lerp(.085,.24,snow);
        float wet=1-exp(-5.*shapeWeather(offset).b);
        if(wet<.005)continue;
        float n=cloudVolume(float3((offset-lowWindOffset)/189.,p.z/1064.));
        float fringe=smoothstep(.67,.98,p.z/max(10.,cloudBase));
        float scud=fringe*smoothstep(.48,.78,n+.16*wet);
        float k=wet*(.00024*(.28+n*n)+.002*scud);
        float w=T*(1-exp(-k*stepM));
        L+=w*source*(.91-.27*scud);
        T-=w;weightZ+=w*t;
    }
}

// Distant optically thin layers at their own parallax distances. Turbulent
// mid-level patches and ice filaments track the upper wind independently.
float shapeHigh(float3 v,out float range){
    range=24000.;
    if(v.z<=.048)return 0;
    float4 air=shapeAir();
    float2 axis=shapeDirection(air.zw);
    float2 side=float2(axis.y,-axis.x);
    float z=max(3870.,cloudBase+cloudDepth()+520.);
    float t0=cloudRise(v.z,z-eye.z),t1=cloudRise(v.z,z+3020.-eye.z);
    if(t0<=0)return 0;
    float2 mid=eye.xy+t0*v.xy-upperWindOffset;
    float2 ice=eye.xy+t1*v.xy-upperWindOffset*1.37;
    float2 patch=noiseTex.SampleLevel(linearWrap,mid/24600.,0).ba;
    float field=smoothstep(.37,.68,patch.x+.36*(cloudCover()-.33));
    float2 midWarp=mid+float2(1290.,1040.)*(float2(cloudVolume(float3(mid/1760.,2.4)),cloudVolume(float3(mid/1370.,6.8)))-.5);
    float cells=.51*(cloudVolume(float3(midWarp/540.,4.4))-.5)+.28*(cloudVolume(float3(midWarp/236.,2.7))-.5);
    float alto=.29*field*smoothstep(-.09,.24,cells+patch.y*.17-.082);
    float2 fib=float2(dot(ice,axis),dot(ice,side));
    fib.y+=700.*(cloudVolume(float3(fib/5000.,13.1))-.5);
    fib.y+=620.*(cloudVolume(float3(fib/1900.,8.3))-.5)+210.*(cloudVolume(float3(fib/610.,3.9))-.5);
    float veil=cloudVolume(float3(fib/float2(3270.,760.),6.5));
    float fine=cloudVolume(float3(fib/float2(1220.,265.),5.7));
    float cirrus=.17*smoothstep(.51,.84,.73*veil+.27*fine+.18*(air.y-.57));
    range=lerp(t0,t1,cirrus/max(.0001,alto+cirrus));
    return saturate(alto+cirrus)*smoothstep(.048,.22,v.z)*(.35+.65*smoothstep(.12,.76,air.y));
}
float pageOptical(float3 p) {
    float a,b;
    return pageExtinction(p,false,a,b);
}

float pageLight(float3 p,float3 toLight,float k) {
    float scale=clamp(cloudDepth()/1820.,.31,1.45);
    float3 ray=toLight*scale;
    float tau=k*15.;
    if(cheap!=0){
        tau+=167.*pageOptical(p+ray*108.)+504.*pageOptical(p+ray*444.);
    }else{
        tau+=45.*pageOptical(p+ray*37.)+92.*pageOptical(p+ray*93.);
        tau+=151.*pageOptical(p+ray*211.);
        tau+=375.*pageOptical(p+ray*460.)+612.*pageOptical(p+ray*946.);
    }
    tau*=scale;
    return .74*exp(-tau)+.26*exp(-.22*tau);
}

float3 pageFlash(float3 p,float h) {
    // Host has already applied bolt.z strength and bolt.w age to flashStrength.
    float2 xy=(p.xy-bolt.xy)/980.;
    float d2=dot(xy,xy);
    float energy=saturate(flashStrength)*(1-smoothstep(4.,24.,d2))/(1+d2);
    float column=.51+.49*smoothstep(.04,.54,h);
    return float3(1.13,1.35,1.82)*energy*column;
}

float4 pageMarch(uint2 px,float3 v,out float range) {
    float start,stop;
    range=12000.;
    // Camera-local cover may be zero while a squall crosses the next borough.
    if(!cloudSegment(v,start,stop))return float4(0,0,0,1);
    float solar=(1-night)*smoothstep(-.097,.103,sunDir.z);
    float lunar=night*smoothstep(-.035,.19,moonDir.z);
    float3 beamDir=solar>lunar*.06?sunDir:moonDir;
    float3 hue=lerp(float3(1,.405,.16),float3(1,1,1),smoothstep(0,.42,sunDir.z));
    // Keep a white scattering source at cloud altitude even when the
    // game's ground-level direct colour is attenuated beneath an overcast.
    float3 direct=max(sunRGB,float3(.92,.90,.87))*solar*hue*min(2.64,cloudPhase(dot(v,sunDir)))+
                  float3(.046,.060,.098)*lunar*cloudPhase(dot(v,moonDir));
    float3 haze=max(0,skyLight(v));
    float3 zenith=max(0,skyLight(float3(0,0,1)));
    float3 ambientAir=.28*zenith+.29*max(ambient,0);
    float3 fill=lerp(ambientAir,dot(ambientAir,float3(.21,.72,.07)).xxx,.53)+
                float3(.171,.181,.195)*solar;
    float mu=saturate(dot(v,beamDir));
    uint n=cheap!=0?18u:uint(clamp(18.+(stop-start)/190.,32.,72.));
    float ds=(stop-start)/n;
    float t=start+ds*(lerp(.5,frac(cloudRandom(px)+float(tick%128)*.61803399),cheap!=0?.39:.8));
    float3 L=0;
    float T=1,weightZ=0;
    shapeRain(v,start,frac(cloudRandom(px)+float(tick%128)*.61803399),
              lerp(fill,haze,.35),L,T,weightZ);
    [loop]for(uint j=0;j<n;++j,t+=ds){
        float3 p=eye+v*t;
        p.z+=7.85e-8*t*t*(1-v.z*v.z);
        float rainCell,mist;
        float k=pageExtinction(p,true,rainCell,mist);
        if(k<.000005)continue;
        // Fade unresolved wisps when a step covers more than one cell.
        float resolve=1-smoothstep(170.,890.,ds);
        float absorbed=1-exp(-ds*k*lerp(smoothstep(.00035,.003,k),1.,resolve));
        float w=T*absorbed;
        float h=saturate((p.z-cloudBase)/cloudDepth());
        float beam=pageLight(p,beamDir,k);
        // Dark undersides, porous bright shoulders and volume scattering.
        // Use a fixed physical distance for the powder term, independent of
        // ray step length, so grazing angles do not brighten artificially.
        float powder=1-exp(-k*245.);
        float edge=(1-smoothstep(.00046,.0067,k))*(.49+.67*mu*mu);
        float3 local=fill*(.56+.68*smoothstep(.01,.54,h)+.36*beam)*(1-.42*rainCell);
        float forward=beam*(.95+.41*powder+.71*edge)+.053;
        local+=direct*forward*(1-.32*rainCell);
        local+=float3(.031,.0235,.0215)*night*cloudCity(p.xy)*(1-h)*(1-h);
        if(flashStrength>.0001)local+=pageFlash(p,h);
        float reach=exp(-t*(.000029+.00019*mist+.000085*rainCell));
        L+=w*lerp(haze*.94,local,reach);
        weightZ+=w*t;
        T*=1-absorbed;
        if(T<.012)break;
    }
    if(T>.012){
        float highDist;
        float ice=shapeHigh(v,highDist);
        float w=T*ice;
        float3 upperLight=.86*fill+direct*.94;
        L+=w*lerp(haze,upperLight,exp(-highDist*.000021));
        weightZ+=w*highDist; T-=w;
    }
    range=T<.994?weightZ/max(1-T,.0001):.5*(start+stop);
    float horizon=eye.z<cloudBase?smoothstep(-.015,.04,v.z):1;
    horizon*=1-smoothstep(11000.,27000.,start);      // the farthest banks sink into the haze instead of ending at a line
    return float4(L*horizon,lerp(1,T,horizon));
}

[numthreads(8,8,1)]
void Clouds(uint3 id:SV_DispatchThreadID) {
    [branch]if(pageValid==0){IV6ProceduralClouds(id);return;}
    // Half the size of the picture. A quarter of it is marched anew in every picture, the rest moves on with the wind and the camera.
    const uint2 full=lowSize*2,px=id.xy;
    if(any(px>=full))return;
    const float3 dir=normalize(viewRay((float2(px)+.5)/float2(full)));
    static const uint order[4]={0,3,1,2};
    const bool mine=(px.x&1)+(px.y&1)*2==order[tick&3];
    float4 history=0;bool known=false;
    [branch]if(reuse!=0&&dtSec>0&&dtSec<.12&&flashStrength<.01){
        float from,to,far=12000;if(cloudSegment(dir,from,to))far=min(from+.25*(to-from),20000);
        const float2 velocity=eye.z+dir.z*far>cloudBase+cloudDepth()?shapeAir().zw:wind;
        const float4 cp=mul(float4(eye+dir*far-float3(velocity*dtSec,0),1),prevVP);
        const float2 uv=.5+float2(.5,-.5)*cp.xy/max(cp.w,.001);
        [branch]if(cp.w>0&&all(abs(uv-.5)<.5-1/float2(full))){
            // Taken with a sharp filter: a soft one would wash the edges out a little in every picture.
            const float2 at=uv*float2(full),c=floor(at-.5)+.5,f=at-c;
            const float2 w0=f*(-.5+f*(1-.5*f)),w1=1+f*f*(-2.5+1.5*f),w2=f*(.5+f*(2-1.5*f)),w3=f*f*(-.5+.5*f),w12=w1+w2;
            const float2 t0=(c-1)/full,t3=(c+2)/full,t12=(c+w2/w12)/full;
            history=oldCloud.SampleLevel(linearClamp,float2(t12.x,t0.y),0)*w12.x*w0.y+oldCloud.SampleLevel(linearClamp,float2(t0.x,t12.y),0)*w0.x*w12.y+
                oldCloud.SampleLevel(linearClamp,t12,0)*w12.x*w12.y+oldCloud.SampleLevel(linearClamp,float2(t3.x,t12.y),0)*w3.x*w12.y+oldCloud.SampleLevel(linearClamp,float2(t12.x,t3.y),0)*w12.x*w3.y;
            history/=w12.x*w0.y+w0.x*w12.y+w12.x*w12.y+w3.x*w12.y+w12.x*w3.y;
            known=all(isfinite(history))&&length(eye-prevEye)<60;history=float4(max(history.rgb,0),saturate(history.a));
        }
    }
    float4 current=history;
    [branch]if(mine||!known){
        float range;current=pageMarch(px,dir,range);
        if(known)current=lerp(current,history,.70*(1-smoothstep(.17,.48,abs(current.a-history.a))));
    }
    cloudOut[px]=all(isfinite(current))?float4(max(0,current.rgb),saturate(current.a)):float4(0,0,0,1);
}

[numthreads(8,8,1)]
void Shadow(uint3 id:SV_DispatchThreadID) {
    [branch]if(pageValid==0){IV6ProceduralShadow(id);return;}
    uint n=cheap!=0?128u:256u;
    if(any(id.xy>=n))return;
    float3 src=night>.5?moonDir:sunDir;
    float value=1;
    if(src.z>.025){
        float2 ground=eye.xy+((float2(id.xy)+.5)/n-.5)*shadowSpan;
        uint count=cheap!=0?8u:16u;
        float ds=cloudDepth()/(src.z*count);
        float3 pos=float3(ground,0)+src*(cloudBase/src.z+.5*ds);
        float tau=0;
        [loop]for(uint j=0;j<count;++j,pos+=src*ds){
            tau+=pageOptical(pos)*ds;
            if(tau>5.6)break;
        }
        value=lerp(1,exp(-tau),smoothstep(.025,.13,src.z));
    }
    shadowOut[id.xy]=value;
}
#endif
