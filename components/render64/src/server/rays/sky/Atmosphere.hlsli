#ifndef IV6_ATMOSPHERE_INCLUDED
#define IV6_ATMOSPHERE_INCLUDED
#include "SkyCommon.hlsli"

// All angular vectors are normalized and point away from the observer. Local
// world coordinates use metres, +Z up. Integration uses kilometres internally.
static const float atmPi=3.141592653589793;
static const float atmRadius=6371.0;
static const float atmTop=86.0;
static const float3 atmRayleigh=float3(.00580,.01355,.03310);
static const float3 atmOzone=float3(.00065,.00188,.000085);

float atmEyeKm(){return clamp(eye.z*.001,.002,atmTop-1.0);}
float atmAlbedo(){return lerp(.135,.60,saturate(snow*.82))*(1-.25*saturate(wetness));}
float3 atmSun(){
    float n=saturate(night);
    return max(0.0,sunRGB)*(13.2*(1.0-n*n)*(1-.33*saturate(cover)*saturate(cover)));
}
float3 atmMoon(){
    // Exposure-adapted moonlight. A light opposite the sun is a full moon.
    float phase=saturate(.5-.5*dot(moonSun,moonDir));
    return float3(.21,.285,.46)*saturate(night)*(.08+.92*phase);
}
struct AtmAir {
    float3 molecular;
    float mist;
    float3 extinction;
};
AtmAir atmAir(float h){
    float3 density=exp(-float3(1.0/8.0,1.0/1.32,1.0/.255)*max(h,0.0));
    float aerosol=(.0046+.004*saturate(cover))*density.y;
    float humid=(.083*saturate(rain)+.135*saturate(snow)+1.40*saturate(fog)*saturate(fog))*density.z;
    float ozone=max(0.0,1.0-abs(h-25.0)/15.0);
    AtmAir m;
    m.molecular=atmRayleigh*density.x;
    m.mist=.91*aerosol+.975*humid;
    m.extinction=m.molecular+(aerosol+humid)+atmOzone*ozone;
    return m;
}
float atmRayPhase(float cosine){return (.75/(4*atmPi))*(1+cosine*cosine);}
float atmMiePhase(float cosine){
    // Henyey-Greenstein phase normalized per steradian.
    const float g=.758;
    float q=max(.0001,1+g*g-2*g*clamp(cosine,-1.,1.));
    return ((1-g*g)/(4*atmPi))*rsqrt(q)/q;
}
// Plane normal at the observer points up. The stable root forms retain
// metre precision near the ground even with a planetary radius.
float atmPath(float h,float mu,out bool ground){
    float radial=atmRadius+h,proj=radial*mu;
    float groundDelta=h*(2*atmRadius+h);
    float disc=proj*proj-groundDelta;
    ground=mu<0 && disc>=0;
    if(ground)return groundDelta/max(1e-5,-proj+sqrt(max(0.,disc)));
    float topDelta=(atmTop-h)*(2*atmRadius+h+atmTop);
    float topRoot=sqrt(max(0.,proj*proj+topDelta));
    return mu<0?topRoot-proj:topDelta/max(.00001,topRoot+proj);
}
float atmAltitude(float h,float mu,float t){
    float radial=atmRadius+h;
    float change=t*(t+2*radial*mu);
    return max(0.,h+change/(radial+sqrt(max(1.,radial*radial+change))));
}
float2 atmUv(float h,float mu){
    return float2(.5+.5*sign(mu)*sqrt(saturate(abs(mu))),sqrt(saturate(h/atmTop)));
}
float2 atmDecode(float2 uv){
    float t=2*uv.x-1;
    return float2(uv.y*uv.y*atmTop,t*abs(t));
}
float3 atmBeam(float h,float mu){
    return singleTex.SampleLevel(linearClamp,atmUv(h,mu),0).rgb;
}
float3 atmDiffuse(float h,float mu){
    return multiTex.SampleLevel(linearClamp,atmUv(h,mu),0).rgb;
}
// For a homogeneous short segment, the integral of exp(-extinction*x)
// is (1-T)/extinction. Keep it accurate for thin transparent layers.
float3 atmLength(float3 tau,float3 transmission,float km){
    return km*lerp(1-.5*tau,(1-transmission)/max(tau,1e-7),step(.001,tau));
}

// RGB is the direct beam transmittance. Alpha is the probability of a
// first scattering event, excluding absorption, along this direction.
[numthreads(8,8,1)]
void Single(uint3 p:SV_DispatchThreadID){
    if(any(p.xy>=uint2(128,32)))return;
    float2 hm=atmDecode((p.xy+.5)/float2(128,32));
    float h=hm.x,mu=hm.y;
    bool ground;
    float path=atmPath(h,mu,ground);
    float3 tau=0;
    float scatter=0;
    uint count=cheap!=0?10u:18u;
    [loop] for(uint i=0;i<count;++i){
        float u0=float(i)/count,u1=float(i+1)/count;
        // Near-ground rays spend most of the optical depth close to the eye.
        float a=path*u0*u0,b=path*u1*u1;
        AtmAir m=atmAir(atmAltitude(h,mu,.5*(a+b)));
        tau+=m.extinction*(b-a);
        scatter+=(m.molecular.g+m.mist)*(b-a);
    }
    float3 transmission=exp(-tau);
    float first=(1-transmission.g)*saturate(scatter/max(tau.g,.000001));
    singleOut[p.xy]=float4(ground?float3(0,0,0):transmission,first);
}

// Integrate low-order radiance over polar bands with antipodal azimuth
// pairs. An isotropic recurrence accounts for further scattering orders.
// The same table applies to both light sources by spherical symmetry.
[numthreads(8,8,1)]
void Multi(uint3 p:SV_DispatchThreadID){
    if(any(p.xy>=uint2(32,32)))return;
    float2 hm=atmDecode((p.xy+.5)/32.0);
    float h=hm.x,lightZ=hm.y;
    float3 gathered=0,recycled=0;
    const uint bands=4;
    uint count=cheap!=0?3u:6u;
    [unroll] for(uint j=0;j<bands;++j){
        float mu=(j+.5)*(2./bands)-1;
        float mid=mu*lightZ;
        float az=sqrt(max(0.,.5*(1-mu*mu)*(1-lightZ*lightZ)));
        float pr=.5*(atmRayPhase(mid+az)+atmRayPhase(mid-az));
        float pm=.5*(atmMiePhase(mid+az)+atmMiePhase(mid-az));
        bool ground;
        float path=atmPath(h,mu,ground);
        float3 tr=1;
        [loop] for(uint i=0;i<count;++i){
            float u0=float(i)/count,u1=float(i+1)/count;
            float a=path*u0*u0,b=path*u1*u1;
            float t=(a+b)*.5;
            float height=atmAltitude(h,mu,t);
            AtmAir m=atmAir(height);
            float3 tau=m.extinction*(b-a),stepT=exp(-tau);
            float3 weight=tr*atmLength(tau,stepT,b-a);
            float localZ=((atmRadius+h)*lightZ+t*mid)/(atmRadius+height);
            gathered+=weight*(m.molecular*pr+m.mist*pm)*atmBeam(height,localZ);
            recycled+=weight*(m.molecular+m.mist);
            tr*=stepT;
        }
        if(ground){
            float3 bounced=tr*atmAlbedo();
            gathered+=bounced*atmBeam(0,lightZ)*max(0.,lightZ)/atmPi;
            recycled+=bounced;
        }
    }
    float3 fraction=clamp(recycled/bands,0.,.78);
    float3 isotropic=gathered/(bands*(1.-fraction));
    multiOut[p.xy]=float4(isotropic,fraction.g);
}

// Lat-long sky map. Longitude increases from -X through -Y, +X, +Y to -X.
// The view direction for the texel centre has longitude (u-.5)*2pi,
// zenith angle v*pi. Clamp latitude independently of wrapping longitude.
float3 atmDirection(float2 uv){
    float s,c,sv,cv;
    sincos((uv.x-.5)*(2*atmPi),s,c);
    sincos(uv.y*atmPi,sv,cv);
    return float3(c*sv,s*sv,cv);
}
float3 skyLight(float3 d){
    float az=(abs(d.x)+abs(d.y)<1e-6)?0.:atan2(d.y,d.x);
    float v=acos(clamp(d.z,-1.,1.))/atmPi;
    float2 uv=float2(.5+az/(2*atmPi),clamp(v,.5/96.,1.-.5/96.));
    return skyTex.SampleLevel(linearWrap,uv,0).rgb;
}

float3 atmSource(AtmAir m,float h,float mu,float pr,float pm,float3 energy){
    float3 direct=atmBeam(h,mu)*(m.molecular*pr+m.mist*pm);
    float3 diffuse=atmDiffuse(h,mu)*(m.molecular+m.mist);
    return energy*(direct+diffuse);
}
[numthreads(8,8,1)]
void SkyLight(uint3 p:SV_DispatchThreadID){
    if(any(p.xy>=uint2(192,96)))return;
    float3 dir=atmDirection((p.xy+.5)/float2(192,96));
    float h=atmEyeKm(),mu=dir.z;
    float cs=dot(dir,sunDir),cm=dot(dir,moonDir);
    float ps=atmRayPhase(cs),ms=atmMiePhase(cs);
    float pm=atmRayPhase(cm),mm=atmMiePhase(cm);
    float3 solar=atmSun(),lunar=atmMoon();
    bool ground;
    float path=atmPath(h,mu,ground);
    float3 L=0,tr=1;
    uint n=ground?2u:(cheap!=0?7u:13u);
    [loop] for(uint i=0;i<n;++i){
        float u0=float(i)/n,u1=float(i+1)/n;
        float a=path*u0*u0,b=path*u1*u1;
        float t=.5*(a+b),height=atmAltitude(h,mu,t);
        AtmAir m=atmAir(height);
        float3 tau=m.extinction*(b-a),stepT=exp(-tau);
        float zSolar=((atmRadius+h)*sunDir.z+t*cs)/(atmRadius+height);
        float zLunar=((atmRadius+h)*moonDir.z+t*cm)/(atmRadius+height);
        float3 source=atmSource(m,height,zSolar,ps,ms,solar);
        [branch] if(night>.0001)source+=atmSource(m,height,zLunar,pm,mm,lunar);
        L+=tr*source*atmLength(tau,stepT,b-a);
        tr*=stepT;
    }
    if(ground){
        float3 diffuse=atmDiffuse(0,sunDir.z)*solar+atmDiffuse(0,moonDir.z)*lunar;
        float3 beam=solar*atmBeam(0,sunDir.z)*saturate(sunDir.z)+lunar*atmBeam(0,moonDir.z)*saturate(moonDir.z);
        L+=tr*atmAlbedo()*(diffuse+beam/atmPi+.15*max(ambient,0.));
    }else{
        L+=tr*night*float3(.0011,.0017,.0034);
    }
    skyOut[p.xy]=float4(max(L,0.),saturate(tr.g));
}

// Subtexel disks are evaluated at display resolution only. Broad forward
// scattering is already in skyTex, so no extra bloom is baked in here.
#include "Discs.hlsli"
// The input distance is physical path length in metres, not axial view Z.
// A midpoint slab is accurate over urban paths. No equirectangular trig here.
float3 aerial(float3 sceneLinear,float3 d,float metres){
    float km=clamp(metres*.001,0.,85.);
    float h=max(0.,atmEyeKm()+.5*km*d.z);
    AtmAir m=atmAir(h);
    float cs=dot(d,sunDir),cm=dot(d,moonDir);
    float3 source=atmSource(m,h,sunDir.z,atmRayPhase(cs),atmMiePhase(cs),atmSun());
    [branch] if(night>.0001)
        source+=atmSource(m,h,moonDir.z,atmRayPhase(cm),atmMiePhase(cm),atmMoon());
    source+=(m.molecular+m.mist)*max(ambient,0.)*(.06+.18*night);
    float3 tau=km*m.extinction,tr=exp(-tau);
    return sceneLinear*tr+source*atmLength(tau,tr,km);
}
#endif
