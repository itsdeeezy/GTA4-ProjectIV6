// Atmospheric optics only. The host adds its own night sky.
float3 skyOptics(float3 d,float transmission){
    if(d.z<0)return 0;
    float cosine=clamp(dot(d,sunDir),-1,1);
    float3 light=0;
    float tw=(1-smoothstep(.01,.145,abs(sunDir.z+.05)))*exp(-7*d.z);
    light+=tw*(float3(.028,.011,.032)+float3(.29,.075,.019)*pow(saturate(cosine),4));
    // Forward solar halo and parhelia in a cold, humid high veil.
    float day=smoothstep(.0,.09,sunDir.z)*(1-night);
    float ice=smoothstep(.50,.85,weatherAir.y)*(1-smoothstep(-3.,15.,weatherAir.x))*
              smoothstep(.05,.25,cover)*(1-smoothstep(.42,.85,cover))*(1-saturate(rain*5));
    [branch]if(day*ice>.001 && cosine>.84 && cosine<.97){
        float deg=57.29578*acos(cosine);
        float3 off=(deg-float3(21.85,22.27,22.63))/.67;
        float dogs=exp2(-2700*(d.z-sunDir.z)*(d.z-sunDir.z))*(1-smoothstep(.13,.56,sunDir.z));
        light+=day*ice*exp2(-off*off)*(.061+.47*dogs);
    }
    // Primary bow, red on the outside. Rain near the camera is needed even
    // after the sun returns. Sky alone cannot establish a real droplet field.
    float spray=saturate(5*rain+calendar.w*.38)*(1-smoothstep(.37,.86,rain))*(1-snow);
    [branch]if(day*spray>.001 && cosine<-.66 && cosine>-.82){
        float deg=57.29578*acos(-cosine);
        float3 off=(deg-float3(42.1,41.25,40.37))/.68;
        light+=day*spray*exp2(-off*off)*float3(.14,.112,.105);
    }
    return light*sqrt(saturate(transmission))*smoothstep(.0,.04,d.z);
}