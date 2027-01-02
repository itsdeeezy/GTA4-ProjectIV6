// IV6, metre-scale Z-up weather. Input directions point toward their light sources.
// Returns premultiplied linear air/cloud radiance and remaining transmittance.
#ifndef IV6_CLOUD_HLSLI
#define IV6_CLOUD_HLSLI
#include "SkyCommon.hlsli"

// R and G encode successive slices of an effectively 3-D periodic lattice.
// B is a broad moisture field. A breaks up its edges and changes column height.
uint cloudHash(uint2 p) {
    uint h=(p.x*0x9e3779b9u)^(p.y*0x7f4a7c15u)^0x83adb69du;
    h^=h>>16;h*=0x837b4dadu;h^=h>>13;h*=0x91b42ac3u;
    return h^(h>>15);
}
float cloudRandom(uint2 p){return float(cloudHash(p)>>8)*(1./16777216.);}
float cloudPlane(float2 uv,uint n,uint seed) {
    float2 cell=uv*n;
    uint2 ij=uint2(floor(cell));
    float2 s=frac(cell);s=s*s*(3-2*s);
    uint2 salt=uint2(seed,seed*233u);
    float a=cloudRandom((ij%n)+salt),b=cloudRandom(((ij+uint2(1,0))%n)+salt);
    float c=cloudRandom(((ij+uint2(0,1))%n)+salt),d=cloudRandom(((ij+1)%n)+salt);
    return lerp(lerp(a,b,s.x),lerp(c,d,s.x),s.y);
}
[numthreads(8,8,1)]
void Noise(uint3 threadID:SV_DispatchThreadID) {
    uint2 p=threadID.xy;if(any(p>=512u))return;
    float2 uv=(float2(p)+.5)/512.;
    float broad=.57*cloudPlane(uv,6,57)+.25*cloudPlane(uv,13,81)+
                .13*cloudPlane(uv,29,211)+.05*cloudPlane(uv,61,97);
    float band=.54*cloudPlane(uv,17,213)+.28*cloudPlane(uv,35,46)+
               .13*cloudPlane(uv,71,68)+.05*cloudPlane(uv,141,104);
    noiseOut[p]=float4(cloudRandom(p),cloudRandom((p+uint2(173,113))&511u),
                       saturate(.5+1.29*(broad-.5)),saturate(.5+1.42*(band-.5)));
}
float cloudVolume(float3 q) {
    float3 k=floor(q),s=q-k;s=s*s*(3-2*s);
    float2 uv=(k.xy+s.xy+.5+k.z*float2(173,113))/512.;
    float2 z=noiseTex.SampleLevel(linearWrap,uv,0).rg;
    return lerp(z.x,z.y,s.z);
}
float cloudWet(){return saturate(max(rain,.85*snow));}
float cloudCover(){return saturate(max(cover,.81*cloudWet()+.10*fog));}
float cloudDepth(){return max(cloudHeight,96.);}
float cloudExtinction(){
    // As weather clears, dissolve the last wisps continuously down to zero.
    return (.0053+.0028*cloudWet()+.0010*snow)*smoothstep(.002,.145,cloudCover());
}

// Height-dependent shear is fixed in cloud space, so weather gusts move the
// whole formation continuously. Use integrated windOffset, never time*wind.
float cloudField(float3 p,bool detail) {
    float h=(p.z-cloudBase)/cloudDepth();
    if(h<=0||h>=1)return 0;
    float2 pos=p.xy-windOffset;
    float2 region=noiseTex.SampleLevel(linearWrap,pos/14600.+float2(.29,.61),0).ba;
    float storm=cloudWet();
    float tower=saturate(.72*cloudType+.48*storm+.36*(region.y-.5));
    float top=clamp(.32+.48*tower+.48*(region.x-.43)+.18*storm,.18,.995);
    float bottom=.024+.075*(1-region.y);
    if(h<=bottom||h>=top)return 0;
    float shape=smoothstep(bottom,bottom+.074,h)*(1-smoothstep(top*(.54+.21*tower),top,h));
    float moisture=.83*(cloudCover()-.535)+1.23*(region.x-.5)+.29*(region.y-.5);
    float profile=moisture-.56*(1-shape);
    if(profile<-.55)return 0;
    float2 tilted=pos+float2(174,-77)*h*h+float2(104,-145)*(region.y-.5);
    float3 q=float3(tilted*(.00115+.00029*tower),h*(1.75+1.65*tower));
    float banks=cloudVolume(q+float3(11.3,31.6,6.7));
    float3 fine=float3(q.y*1.87+q.x*1.31,q.y*1.31-q.x*1.87,q.z*2.23)+float3(9.7,17.3,1.23);
    float folds=cloudVolume(fine);
    float d=profile+.79*(banks-.5)+.32*(folds-.5);
    if(detail&&d>-.105&&d<.40){
        float erosion=cloudVolume(fine*2.67+float3(1.4,-9.1,2.2));
        d+=.176*(erosion-.5);
        if(cheap==0&&d>-.04&&d<.21)
            d+=.077*(cloudVolume(fine*5.63+float3(22,1.6,-3.1))-.5);
    }
    return shape*smoothstep(-.084,.245,d);
}

// Compute shell crossings with a gentle earth tangent approximation for
// long horizon rays. Sky is rendered independently behind all silhouettes.
float cloudRise(float dz,float delta) {
    float disc=dz*dz+delta*3.14e-7;
    return 2*delta/max(dz+sqrt(max(disc,0)),.00001);
}
bool cloudSegment(float3 v,out float start,out float stop) {
    start=stop=0;
    float bottom=cloudBase-eye.z,top=bottom+cloudDepth();
    if(v.z>=0){
        if(top<=0)return false;
        start=cloudRise(v.z,max(0,bottom));
        stop=cloudRise(v.z,top);
    }else{
        if(bottom>=0)return false;
        start=max(top/v.z,0);
        stop=bottom/v.z;
    }
    stop=min(stop,42000.);
    return stop>start+1.;
}
float cloudPhase(float x) {
    // Moderately forward diffuse lobe plus a narrow luminous fringe.
    float a=max(1.25-x,.25);
    float b=max(1.64-1.6*x,.04);
    return .39+.20*rsqrt(a)/a+.011*rsqrt(b)/b;
}
float cloudBeam(float3 p,float3 src,float density) {
    float scale=clamp(cloudDepth()*.00052,.32,1.45);
    float tau=25*density;
    if(cheap!=0){
        tau+=165*cloudField(p+src*(107*scale),false);
        tau+=505*cloudField(p+src*(442*scale),false);
    }else{
        tau+=80*cloudField(p+src*(59*scale),false);
        tau+=180*cloudField(p+src*(184*scale),false);
        tau+=340*cloudField(p+src*(426*scale),false);
        tau+=590*cloudField(p+src*(902*scale),false);
    }
    tau*=cloudExtinction()*scale;
    return .84*exp(-tau)+.16*exp(-.25*tau);
}
float cloudCity(float2 p) {
    // Broad stationary pools of uplight, independent of wind.
    float2 delta=(p-float2(120,20))*float2(.00072,.00045);
    float2 docks=(p-float2(1700,-500))*.0011;
    return .17+.67/(1+dot(delta,delta))+.24/(1+dot(docks,docks));
}
float4 cloudMarch(uint2 pixel,float3 dir,out float range) {
    float start,stop;
    range=12000.;
    if(cloudCover()<=.002||!cloudSegment(dir,start,stop))return float4(0,0,0,1);
    float daylight=(1-night)*smoothstep(-.097,.103,sunDir.z);
    float lunar=night*smoothstep(-.035,.19,moonDir.z);
    float3 lightDir=daylight>lunar*.06?sunDir:moonDir;
    float3 sunset=lerp(float3(1,.38,.15),float3(1,1,1),smoothstep(.005,.4,sunDir.z));
    float3 sunLight=sunRGB*daylight*sunset*cloudPhase(dot(dir,sunDir));
    float3 moonLight=float3(.037,.049,.090)*lunar*cloudPhase(dot(dir,moonDir));
    float3 air=max(0,skyLight(dir));
    float3 zenith=max(0,skyLight(float3(0,0,1)));
    float3 diffuse=.37*zenith+.35*max(ambient,0)+float3(.065,.076,.09)*daylight;
    float3 source=sunLight+moonLight;
    float storm=cloudWet();
    float3 city=float3(.095,.043,.021)*night;
    float3 radiance=0;
    float tr=1,anchor=0;
    uint steps=cheap!=0?18u:24u;
    float stepLength=(stop-start)/steps;
    float jitter=frac(cloudRandom(pixel)+float(tick%128)*.61803399);
    float t=start+stepLength*lerp(.5,jitter,cheap!=0?.39:.8);
    float fade=smoothstep(-.015,.04,dir.z);
    float ext=cloudExtinction();
    [loop]for(uint i=0;i<steps;++i,t+=stepLength){
        float3 p=eye+dir*t;
        p.z+=t*t*7.85e-8*(1-dir.z*dir.z);
        float density=cloudField(p,true);
        if(density<=.001)continue;
        float opacity=1-exp(-density*stepLength*ext);
        float contrib=tr*opacity;
        float h=saturate((p.z-cloudBase)/cloudDepth());
        float visibility=cloudBeam(p,lightDir,density);
        float3 local=diffuse*(.52+.76*h+.33*visibility)*(1-.39*storm);
        local+=source*(.83*visibility+.045)*(1-.28*storm);
        local+=city*(1-h)*(1-h)*cloudCity(p.xy);
        if(lightning>.0001){
            float energy=cloudVolume(float3(p.xy*.0006,2.9+h));
            local+=float3(.56,.69,1.)*lightning*(.24+1.42*energy*energy)*(1-.55*h);
        }
        float aerialT=exp(-t*(.000039+.00021*fog+.00008*storm));
        local=lerp(air*.93,local,aerialT);
        radiance+=contrib*local;anchor+=contrib*t;
        tr*=1-opacity;
        if(tr<.012)break;
    }
    range=(1-tr)>.006?anchor/max(1-tr,.0001):.5*(start+stop);
    float horizon=eye.z<cloudBase?fade:1;
    return float4(radiance*horizon,lerp(1,tr,horizon));
}
[numthreads(8,8,1)]
void Clouds(uint3 threadID:SV_DispatchThreadID) {
    // All lanes participate in the local bounds, even on a partial edge tile.
    uint2 pixel=min(threadID.xy,(lowSize*2)-1);
    float2 uv=(float2(pixel)+.5)/float2((lowSize*2));
    float3 dir=normalize(viewRay(uv));
    float range;
    float4 cur=cloudMarch(pixel,dir,range);
    float4 nx=QuadReadAcrossX(cur),ny=QuadReadAcrossY(cur),nd=QuadReadAcrossDiagonal(cur);
    if(any(threadID.xy>=(lowSize*2)))return;
    if(reuse!=0&&dtSec>0&&dtSec<.12&&lightning<.015&&cloudCover()>.002){
        float3 anchor=eye+dir*range-float3(wind*dtSec,0);
        float4 clip=mul(float4(anchor,1),prevVP);
        float2 oldUV=clip.xy*float2(.5,-.5)/max(clip.w,.001)+.5;
        float2 margin=.5/float2((lowSize*2));
        if(clip.w>0&&all(oldUV>margin)&&all(oldUV<1-margin)){
            float4 history=oldCloud.SampleLevel(linearClamp,oldUV,0);
            float4 lo=min(min(cur,nx),min(ny,nd)),hi=max(max(cur,nx),max(ny,nd));
            float4 pad=float4(.009,.009,.009,.036)+.21*(hi-lo);
            float disagreement=abs(cur.a-history.a);
            float parallax=length(eye-prevEye)/max(1.,range);
            float weight=(cheap!=0?.89:.74)*(1-smoothstep(.17,.50,disagreement))*
                         (1-smoothstep(.007,.056,parallax));
            // Newly clear rays and bright flashes must not leave a trail.
            if(cur.a>.998&&lo.a>.97)weight=0;
            if(all(isfinite(history)))cur=lerp(cur,clamp(history,lo-pad,hi+pad),weight);
        }
    }
    cloudOut[pixel]=all(isfinite(cur))?float4(max(cur.rgb,0),saturate(cur.a)):float4(0,0,0,1);
}

[numthreads(8,8,1)]
void Shadow(uint3 threadID:SV_DispatchThreadID) {
    uint dim=cheap!=0?128u:256u;
    uint2 pixel=threadID.xy;
    if(any(pixel>=dim))return;
    float3 src=night>.5?moonDir:sunDir;
    float transmission=1;
    if(src.z>.025&&cloudCover()>.002){
        float2 ground=eye.xy+((float2(pixel)+.5)/dim-.5)*shadowSpan;
        uint n=cheap!=0?7u:13u;
        float stepLength=cloudDepth()/(src.z*n);
        float3 pos=float3(ground,0)+src*(cloudBase/src.z+.5*stepLength);
        float mass=0;
        float attenuation=stepLength*cloudExtinction();
        // Deterministic midpoints keep receiver shading stable between frames.
        [loop]for(uint i=0;i<n;++i,pos+=src*stepLength){
            mass+=cloudField(pos,false);
            if(mass*attenuation>5.6)break;
        }
        transmission=lerp(1,exp(-mass*attenuation),smoothstep(.025,.13,src.z));
    }
    shadowOut[pixel]=transmission;
}
#endif
