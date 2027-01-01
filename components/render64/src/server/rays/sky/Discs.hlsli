// Angular radii in radians. Four-by-four area integration is limited to
// the few pixels intersecting a disc. The cloud pass attenuates both discs.
static const float solarRadius=.00462512*2.1;
static const float moonRadius=.0165;
float3 moonSurface(float3 d,float3 right,float3 up) {
    float2 p=float2(dot(d,right),dot(d,up))/moonRadius;
    float q=dot(p,p);
    if(q>=1)return 0;
    float edge=sqrt(1-q);
    float3 n=normalize(right*p.x+up*p.y-moonDir*edge);
    float3 paint=float3(.71,.685,.65);
    if(lunarValid!=0){
        float2 uv=float2(.5+atan2(p.x,edge)/(2*atmPi),.5-asin(clamp(p.y,-1,1))/atmPi);
        uv.y=clamp(uv.y,1./1024.,1.-1./1024.);
        float4 a=moonTex.SampleLevel(linearClamp,uv,0);
        paint=max(.015,a.rgb);
        // Spherical slopes via symmetric altitude samples. Fade relief at
        // the limb and poles where the texel footprint becomes elongated.
        float east=moonTex.SampleLevel(linearClamp,uv+float2(1./1024,0),0).a-
                   moonTex.SampleLevel(linearClamp,uv-float2(1./1024,0),0).a;
        float south=moonTex.SampleLevel(linearClamp,uv+float2(0,1./512),0).a-
                    moonTex.SampleLevel(linearClamp,uv-float2(0,1./512),0).a;
        float3 tangent=normalize(right*edge+moonDir*p.x);
        float3 north=normalize(cross(n,tangent));
        if(dot(north,up)<0)north=-north;
        float gain=.9*smoothstep(0,.15,edge)*smoothstep(.0,.24,1-abs(p.y));
        n=normalize(n+gain*(north*south-tangent*east));
    }
    float cosine=saturate(dot(n,moonSun));
    float illum=.5-.5*dot(moonDir,moonSun);
    float direct=cosine*(.42+.58*2/max(.05,edge+cosine));
    float earth=.017*(1-illum)*(1-illum);
    return paint*(direct+earth*float3(.67,.83,1));
}
float3 skyDisks(float3 d) {
    float sunDist=length(d-sunDir),moonDist=length(d-moonDir);
    if(sunDist>.22&&moonDist>.34)return 0;
    float h=atmEyeKm();
    float3 disks=0;
    float px=2*length(rayY)/float(size.y);
    if(sunDist<.22&&sunDir.z>-.025){
        float3 source=atmSun()*atmBeam(h,sunDir.z);
        float3 chroma=source/max(.035,max(source.x,max(source.y,source.z)));
        float glare=.052*exp(-sunDist*62)+.013*exp(-sunDist*17);
        disks+=source*glare*(1-smoothstep(.10,.22,sunDist));
        if(sunDist<solarRadius+px*2){
            float3 limb=0;
            [loop]for(int i=0;i<16;i++){
                float2 v=(float2(i%4,i/4)+.5)/4-.5;
                float3 r=normalize(d+dot(front,d)*(2*v.x/size.x*rayX+2*v.y/size.y*rayY));
                float rr=length(r-sunDir)/solarRadius;
                if(rr<1){
                    float mu=sqrt(saturate(1-rr*rr));
                    limb+=1-float3(.54,.61,.72)*(1-mu);
                }
            }
            disks+=lerp(chroma,1,.28)*limb*(1.9/16.)*smoothstep(-.019,-.002,sunDir.z);
        }
    }
    // The glow of moonlight in the damp air round it, as strong as its lit part is large.
    if(night>.01&&moonDir.z>-.015&&moonDist<.34){
        float lit=.5-.5*dot(moonDir,moonSun);
        disks+=atmBeam(h,moonDir.z)*float3(.80,.90,1.)*night*lit*lit*(.085*exp(-moonDist*70)+.022*exp(-moonDist*15))*(1-smoothstep(.2,.34,moonDist));
    }
    if(moonDist<moonRadius+px*2&&moonDir.z>-.015){
        float3 upRef=abs(moonDir.z)<.996?float3(0,0,1):float3(0,1,0);
        float3 right=normalize(cross(moonDir,upRef)),up=normalize(cross(right,moonDir));
        float3 surface=0;
        [loop]for(int k=0;k<16;k++){
            float2 v=(float2(k%4,k/4)+.5)/4-.5;
            float3 r=normalize(d+dot(front,d)*(2*v.x/size.x*rayX+2*v.y/size.y*rayY));
            surface+=moonSurface(r,right,up);
        }
        disks+=surface*atmBeam(h,moonDir.z)*lerp(.18,2.1,night)/16.;
    }
    return disks;
}
