// IV6 weather page extension. The original path stays available, including
// the exact procedural noise generation pass and pre-page temporal behavior.
#ifndef IV6_CLOUD_WEATHER
#define IV6_CLOUD_WEATHER
#include "SkyCommonWeather.hlsli"
#define Clouds IV6ProceduralClouds
#define Shadow IV6ProceduralShadow
#include "Cloud.hlsli"
#undef Shadow
#undef Clouds

// Return local extinction per metre. The weather grid is already advected
// by the city simulation. Only the unresolved shape/detail fields use wind.
// x and y are metres, page texel (0,0) is centered on (-7937.5,-7937.5).
float pageExtinction(float3 p,bool fine,out float localStorm,out float mist) {
    localStorm=cloudWet();mist=fog;
    float h=(p.z-cloudBase)/cloudDepth();
    if(h<=0||h>=1)return 0;
    float rim=max(abs(p.x),abs(p.y));
    float influence=1-smoothstep(6400.,7900.,rim);
    float distant=0;
    [branch]if(influence<1)distant=cloudField(p,fine)*cloudExtinction();
    if(influence<=0)return distant;
    float4 weather=weatherTex.SampleLevel(linearClamp,p.xy/16000.+.5,0);
    // WeatherPage::sky B stores mm/h * 5 in a single byte.
    float mmPerHour=weather.b*51.;
    float precip=1-exp(-.087*mmPerHour);
    float humidity=max(weather.r,.83*precip);
    localStorm=lerp(localStorm,precip,influence);
    mist=lerp(fog,weather.a,influence);
    distant*=1-influence;
    if(humidity<.002)return distant;

    // Layered stratocumulus gives way to taller, denser convective columns.
    // A smooth lower condensation band and broken tops share one parent cell.
    float lift=saturate(1-exp(-4.8*weather.g));
    float tower=saturate(.18*cloudType+.72*lift+.49*precip);
    float floorH=.035+.052*(1-humidity)*(1-.56*weather.a);
    float upperH=min(.995,.29+.48*tower+.28*humidity);
    if(h<=floorH||h>=upperH)return distant;
    float shape=smoothstep(floorH,floorH+.069,h)*
                (1-smoothstep(upperH*(.50+.25*tower),upperH,h));
    float2 moving=p.xy-windOffset;
    float2 drift=float2(127.,-84.)*h*h;
    float volume=cloudVolume(float3((moving+drift)/682.,2.59*h+4.1));
    // Moving upper tufts and lower fragments use independent wind layers.
    // Avoid interpolation between absolute offsets, which would eventually
    // shear a column by kilometres over a long session.
    if(h>.28&&cheap==0){
        float crest=cloudVolume(float3((p.xy-upperWindOffset)/420.,3.21*h+3.23));
        volume=lerp(volume,crest,.76*smoothstep(.28,.9,h));
    }
    float2 low=p.xy-lowWindOffset;
    float2 rot=float2(.8*low.x-.6*low.y,.6*low.x+.8*low.y);
    float trim=cloudVolume(float3(rot/276.,5.31*h+8.9));
    float d=.88*sqrt(humidity)-.425+.79*(volume-.5)+.32*(trim-.5)-.53*(1-shape);
    if(fine&&d>-.17&&d<.42){
        float2 crown=p.xy-upperWindOffset;
        d+=.164*(cloudVolume(float3(crown/111.,h*10.5+13.1))-.5);
        if(cheap==0&&abs(d)<.17)
            d+=.064*(cloudVolume(float3((moving+drift)/55.,h*22.8+7.3))-.5);
    }
    float fill=shape*smoothstep(-.075,.26,d)*smoothstep(.002,.14,humidity);
    float k=.0053+.0028*precip+.001*snow*precip;
    return distant+influence*fill*k;
}

float pageOptical(float3 p) {
    float a,b;
    return pageExtinction(p,false,a,b);
}

float pageLight(float3 p,float3 toLight,float k) {
    float scale=clamp(cloudDepth()/1820.,.31,1.45);
    float3 ray=toLight*scale;
    float tau=k*32.;
    if(cheap!=0){
        tau+=167.*pageOptical(p+ray*108.)+504.*pageOptical(p+ray*444.);
    }else{
        tau+=82.*pageOptical(p+ray*65.)+196.*pageOptical(p+ray*176.);
        tau+=375.*pageOptical(p+ray*460.)+612.*pageOptical(p+ray*946.);
    }
    tau*=scale;
    return .81*exp(-tau)+.19*exp(-.265*tau);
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
    float3 direct=sunRGB*solar*hue*cloudPhase(dot(v,sunDir))+
                  float3(.037,.049,.090)*lunar*cloudPhase(dot(v,moonDir));
    float3 haze=max(0,skyLight(v));
    float3 zenith=max(0,skyLight(float3(0,0,1)));
    float3 fill=.33*zenith+.36*max(ambient,0)+float3(.105,.111,.118)*solar;
    uint n=cheap!=0?18u:24u;
    float ds=(stop-start)/n;
    float t=start+ds*(lerp(.5,frac(cloudRandom(px)+float(tick%128)*.61803399),cheap!=0?.39:.8));
    float3 L=0;
    float T=1,weightZ=0;
    [loop]for(uint j=0;j<n;++j,t+=ds){
        float3 p=eye+v*t;
        p.z+=7.85e-8*t*t*(1-v.z*v.z);
        float rainCell,mist;
        float k=pageExtinction(p,true,rainCell,mist);
        if(k<.000005)continue;
        float absorbed=1-exp(-ds*k);
        float w=T*absorbed;
        float h=saturate((p.z-cloudBase)/cloudDepth());
        float beam=pageLight(p,beamDir,k);
        float3 local=fill*(.55+.76*h+.31*beam)*(1-.40*rainCell);
        local+=direct*(.82*beam+.042)*(1-.28*rainCell);
        local+=float3(.095,.043,.021)*night*cloudCity(p.xy)*(1-h)*(1-h);
        if(flashStrength>.0001)local+=pageFlash(p,h);
        float reach=exp(-t*(.00004+.00022*mist+.000085*rainCell));
        L+=w*lerp(haze*.94,local,reach);
        weightZ+=w*t;
        T*=1-absorbed;
        if(T<.012)break;
    }
    range=T<.994?weightZ/max(1-T,.0001):.5*(start+stop);
    float horizon=eye.z<cloudBase?smoothstep(-.015,.04,v.z):1;
    return float4(L*horizon,lerp(1,T,horizon));
}

[numthreads(8,8,1)]
void Clouds(uint3 id:SV_DispatchThreadID) {
    [branch]if(pageValid==0){IV6ProceduralClouds(id);return;}
    uint2 px=min(id.xy,lowSize-1);
    float3 dir=normalize(viewRay((float2(px)+.5)/float2(lowSize)));
    float range;
    float4 current=pageMarch(px,dir,range);
    float4 x=QuadReadAcrossX(current),y=QuadReadAcrossY(current),d=QuadReadAcrossDiagonal(current);
    if(any(id.xy>=lowSize))return;
    if(reuse!=0&&dtSec>0&&dtSec<.12&&flashStrength<.01){
        float3 ref=eye+dir*range-float3(wind*dtSec,0);
        float4 cp=mul(float4(ref,1),prevVP);
        float2 uv=.5+float2(.5,-.5)*cp.xy/max(cp.w,.001);
        if(cp.w>0&&all(abs(uv-.5)<.5-.5/float2(lowSize))){
            float4 history=oldCloud.SampleLevel(linearClamp,uv,0);
            float4 lower=min(min(current,x),min(y,d)),upper=max(max(current,x),max(y,d));
            float4 ext=.21*(upper-lower)+float4(.009,.009,.009,.036);
            float weight=(cheap!=0?.89:.74)*(1-smoothstep(.17,.48,abs(current.a-history.a)))*
                         (1-smoothstep(.007,.056,length(eye-prevEye)/max(1.,range)));
            if(current.a>.998&&lower.a>.97)weight=0;
            if(all(isfinite(history)))current=lerp(current,clamp(history,lower-ext,upper+ext),weight);
        }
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
        uint count=cheap!=0?7u:13u;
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
