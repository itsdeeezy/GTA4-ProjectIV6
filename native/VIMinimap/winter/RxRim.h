// Builder only. The RTX mesh never morphs in a vertex shader. Its otherwise
// unused Out::to stores [-2,-1] for the wet rim (ordinary offsets are +/-0.4).
// Keep the tag on hem copies and paint every material, including rolled snow.
namespace RxRim {
static std::vector<BYTE> crust;
static void shape(const Samples& s,float x0,float y0,int w,int m,float step,
                  std::vector<float>& top,std::vector<float>& open){
 crust.assign(w*w,255);
 bool changed=false;
 for(int j=m-1;j<=w-m;j++)for(int i=m-1;i<=w-m;i++){
  const int k=i+j*w;
  // Slush can still cover a positive sample below the geometry cut (.02).
  if(s.kerb[k]<=0||s.f[k]<=0||(!s.raised.empty()&&s.raised[k]))continue;
  const int support=s.runout.empty()?255:s.runout[k];
  if(support==255&&s.f[k]>=.45f)continue;
  const float x=x0+(i-m)*step,y=y0+(j-m)*step;
  const auto* tile=Land::load(Land::cell(down((x+2319.75f)/8),down((y+1199.75f)/8)));
  if(!tile||!tile->below||s.z[k]>=tile->edge-2)continue;
  const float ice=std::min(support*(1.f/255),s.f[k]/.45f);
  if(ice>=1)continue;
  const float broad=noise(x*1.6f-5,y*1.6f+1),fine=noise(x*5+7,y*5-11);
  const float t=sat(ice+ice*(1-ice)*(.64f*(broad-.5f)+.26f*(fine-.5f)));
  // Isolated flecks on the shoulder of the crust, anchored in world space.
  const float crumbs=smooth((fine-.58f)*6)*smooth((t-.37f)*6)*smooth((.91f-t)*5);
  const float gain=sat(smooth((t-.12f)*1.25f)+.15f*crumbs);
  const float z=support<255?s.baseZ[k]:s.z[k];
  // Even protected lanes must end. Only cut into the existing blanket.
  top[k]=mix(std::min(z-.004f,top[k]),top[k],gain);
  open[k]=mix(std::min(z,open[k]),open[k],gain);
  changed=true;
  crust[k]=BYTE(255*sat(smooth((t-.52f)*2.1f)+.41f*crumbs)+.5f);
 }
 // From ring 3 the material covers a whole triangle. A bare corner
 // still contributes its colour even when it has no snow of its own.
 if(changed)for(int j=m;j<w-m;j++)for(int i=m;i<w-m;i++){
  const int k=i+j*w;
  if(s.f[k]>0)continue;
  for(int d:{1,-1,w,-w,w+1,w-1,1-w,-1-w})
   if(crust[k+d]<255&&s.f[k+d]>0){crust[k]=0;break;}
 }
}
static DWORD tint(DWORD p,float t){
 const float wet=.12f+.88f*t;
 return (p&0xff000000u)|(DWORD(((p>>16)&255)*wet)<<16)|
        (DWORD(((p>>8)&255)*wet)<<8)|DWORD((p&255)*(.15f+.85f*t));
}
}
