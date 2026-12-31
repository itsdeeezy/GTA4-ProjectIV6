// Packed near and traffic meshes. Single copy for each panel sample, paired
// with its own erosion response. GPU submission shares the indexed snow draw.
struct Coating{
 struct Sample{P p,mask,normal;};
 std::vector<Sample> samples;
 std::vector<float> crust;
 std::vector<unsigned char> rim;
 std::vector<unsigned short> faces;
};
static std::unordered_map<UINT,Coating> coats[2];
// Compute a narrow distance band once per immutable LOD. Internal triangle
// edges have the same other endpoint twice. At a boundary the two remaining
// endpoints differ. No per-frame adjacency work or extra texture needed.
static void panelBorder(Coating& m){
 const size_t n=m.samples.size();
 // Include a nonlinear term for vertices shared by multiple open
 // fans. A linear XOR alone cancels at some four-neighbour joins.
 std::vector<unsigned> ends(n,0);
 auto tag=[](unsigned i){return (i*0x9e3779b1u)^(i*i*0x85ebca6bu);};
 auto& idx=m.faces;
 for(size_t i=0;i<idx.size();i+=3){
  int a=idx[i],b=idx[i+1],c=idx[i+2];
  unsigned u=tag(a),v=tag(b),w=tag(c);
  ends[a]^=v^w;ends[b]^=w^u;ends[c]^=u^v;
 }
 constexpr float band=.21f;
 std::vector<float> depth(n,band);
 for(size_t j=0;j<n;j++)if(ends[j])depth[j]=0;
 auto relax=[&](unsigned a,unsigned b){
  if(depth[a]==depth[b])return;
  if(depth[a]>depth[b])std::swap(a,b);
  P edge=m.samples[b].p-m.samples[a].p;
  float d=edge.x*edge.x+edge.y*edge.y;
  float gap=depth[b]-depth[a];
  if(d<gap*gap)depth[b]=depth[a]+sqrtf(d);
 };
 for(int pass=0;pass<4;pass++){
  for(size_t i=0;i<idx.size();i+=3){
   size_t t=(pass&1)?idx.size()-3-i:i;
   int a=idx[t],b=idx[t+1],c=idx[t+2];
   relax(a,b);relax(b,c);relax(c,a);
  }
 }
 // Relax only retained snow, never the steel height or the edge of the scan.
 // Small isolated holes in the retention field previously exposed a sharp
 // tooth of paint at each stamped rib. Keep true seams and steep edges.
 std::vector<P> sum(n);
 for(int pass=0;pass<3;pass++){
  std::fill(sum.begin(),sum.end(),P{0,0,0});
  for(size_t i=0;i<idx.size();i+=3)for(int e=0;e<3;e++){
   auto a=idx[i+e],b=idx[i+(e+1)%3];
   auto& l=m.samples[a];auto& r=m.samples[b];
   if(l.mask.z!=r.mask.z||l.mask.z==2||l.normal.dot(r.normal)<.92f)continue;
   if(fabsf((l.p.z-l.mask.x)-(r.p.z-r.mask.x))>.044f)continue;
   sum[a].x+=r.mask.x;sum[a].y+=r.mask.y;sum[a].z++;
   sum[b].x+=l.mask.x;sum[b].y+=l.mask.y;sum[b].z++;
  }
  for(size_t j=0;j<n;j++)if(sum[j].z && depth[j]>0){
   auto& s=m.samples[j];auto v=sum[j];
   float mix=s.mask.z==1?.63f:.39f;
   float add=(v.x/v.z-s.mask.x)*mix;
   s.p.z+=add;s.mask.x+=add;
   s.mask.y+=(v.y/v.z-s.mask.y)*mix;
  }
 }
 m.rim.resize(n);
 for(size_t j=0;j<n;j++)m.rim[j]=(unsigned char)(255.f*sat(depth[j]/band)+.5f);
}
static bool readCoats(){
 FILE* fp=open("coat.bin");if(!fp)return false;
 UINT magic=0,head[4];bool ok=fread(&magic,4,1,fp)==1&&magic==0x31435649;
 while(ok&&fread(head,4,4,fp)==4){
  UINT level=head[1],nv=head[2],nf=head[3];
  if(level>1||nv>10000||!nv||!nf||nf>=20000||nf%3||coats[level].size()>=160){ok=false;break;}
  auto& m=coats[level][head[0]];m.samples.resize(nv);m.faces.resize(nf);
  ok=fread(m.samples.data(),sizeof(Coating::Sample),nv,fp)==nv&&fread(m.faces.data(),2,nf,fp)==nf&&*std::max_element(m.faces.begin(),m.faces.end())<nv;
  if(ok){
   panelBorder(m);
   m.crust.reserve(nv);
   for(const auto& s:m.samples){
    P v=s.p;
    float t=sinf(8.37f*v.x+3.45f*v.y+.72f*sinf(14.f*v.y));
    float u=cosf(12.64f*v.y-5.52f*v.x+1.65f*t);
    float r=sinf(26.7f*v.x+15.98f*v.y+u);
    m.crust.push_back(.90f+.10f*t+.083f*u+.042f*r);
   }
  }
 }
 fclose(fp);
 ok=ok&&coats[0].size()==113&&coats[1].size()==113;
 Log("panel snow near %u traffic %u ready %d",UINT(coats[0].size()),UINT(coats[1].size()),ok);
 if(!ok){coats[0].clear();coats[1].clear();}
 return ok;
}
static bool coatVehicle(UINT model,P origin,P a,P b,P z,const Record& loss,bool rx,bool own,float driverSpeed,P velocity){
 P v=origin-f.cam;
 float dd=v.dot(v),front=v.dot(f.dir);
 if(front<-4.8f||fabsf(v.dot(right))>4.6f+1.45f*std::max(front,0.f)||fabsf(v.dot(up))>4.5f+std::max(front,0.f))return true;
 underbody(model,origin,a,b,z,loss,rx,dd,own,driverSpeed,velocity);
 if(loss.a.x+loss.a.y+loss.a.z<.01f)return true;
 int level=loss.h>.5f?0:1;
 if(model==1390084576u&&loss.alpha>.5f)model^=0x80000000u;
 auto it=coats[level].find(model);if(it==coats[level].end())return false;
 auto& m=it->second;
 const P sun={-.34f,.46f,.82f},local={sun.dot(a),sun.dot(b),sun.dot(z)};
 const unsigned start=unsigned(Snow::verts.size());
 const float ambient=1-.49f*f.night;
 const float scale=sat(loss.w);
 // The same panel retains some dirty granular frost after deeper clumps leave.
 size_t index=0;
 for(auto& s:m.samples){
  float band=rx?m.rim[index]*(1.f/255.f):1.f;
  float drift=m.crust[index++];
  P p=s.p;float left=s.mask.z==0?loss.a.x:s.mask.z==1?loss.a.y:loss.a.z;
  float bias=loss.b.x*p.x+.57f*loss.b.y*p.y;
  float wear=sat((1-left)*(1-.16f*bias)/std::max(.115f,s.mask.y));
  float filmDepth=s.mask.x*(1-wear*(.53f+.47f*wear))*scale;
  // A broad dusting follows the pressed steel right up to the edge.
  // Keep the contour buried, and let moving air remove the fine film first.
  float hold=Snow::smooth((left-.17f)*2.15f);
  float interior=Snow::smooth((s.mask.x-.0046f)*102.f);
  // A melt margin only on Remix. Keep the FusionFix painted fade.
  float core=Snow::smooth(band*1.32f);
  filmDepth+=.010f*interior*hold*(1.f-wear)*(.25f+.75f*core);
  // A partially covered hood should keep a coherent thin deposit near
  // shelter, not a lone high vertex. Blend to the scanned envelope at
  // full cover. The sampled ice never grows as the retained mass falls.
  if(s.mask.z==1){
   float shelter=Snow::smooth((s.mask.y-.32f)*2.18f+.72f*(drift-.90f)+.18f*bias);
   float cold=Snow::smooth((left-.30f)*3.81f);
   float film=std::min(s.mask.x*.80f,.012f+.010f*shelter)*scale;
   filmDepth=std::max(filmDepth,film*cold*interior*(.50f+.50f*shelter));
   // A cold scan retains a thin continuous layer on gently sloped
   // metal. Let it recede with heat instead of cutting two matching
   // openings either side of a raised central crease.
   float cling=Snow::smooth((left-.405f)*4.6f);
   float support=Snow::smooth((s.normal.z-.66f)*3.7f);
   // A cold hood retains an unbroken dusting over small stamped ridges.
   // Taper this floor at the true scanned edge and let warm metal clear it.
   float residue=std::min(s.mask.x,.018f+.004f*shelter);
   if(rx){
    float bonded=Snow::smooth(band*4.4f)*Snow::smooth((s.mask.x-.001f)*180.f);
    filmDepth=std::max(filmDepth,.018f*support*bonded*cling*scale);
   }
   filmDepth=std::max(filmDepth,residue*interior*support*scale*cling);
   filmDepth*=Snow::smooth((left-.32f)*6.25f);
  }
  float margin=1.f-sat(filmDepth*14.f);
  float thickness=filmDepth*(1.f+(drift-.94f)*(.38f+.52f*margin));
  // Blend the deep layer over the outer 21 cm of roof or bonnet.
  // Preserve the thin dusting and any already exposed steel. Both
  // paths use the same geometry, with independent opacity responses.
  if(s.mask.z!=2 && thickness>.012f){
   float edge=Snow::smooth(m.rim[index-1]*(1.f/255.f));
   // Slope down continuously at an exposed edge, even on a full cold bonnet.
   thickness=.012f+(thickness-.012f)*edge;
  }
  // Restrict lift to the interior of the thinner engine panel.
  if(s.mask.z==1)thickness+=.004f*sat((filmDepth-.010f)*62.f);
  // Blend into the scanned panel at the melt line. The source includes
  // an 8 mm undercut, so a fully worn sample is beneath the bodywork.
  float film=sat((thickness-.005f)*(rx?41.f:31.f));
  float opacity=film*film*(3-2*film);
  if(!rx && s.mask.z!=2)opacity*=Snow::smooth(m.rim[index-1]*(2.15f/255.f));
  float grain=sat(thickness*20);
  // Taper the physically raised part before it reaches the paint.
  // A near-vertical side casts a hard dark perimeter in Remix.
  float slope=Snow::smooth((thickness-.007f)*27.f);
  float settle=(s.mask.z==1?.65f:.82f)*(.58f+.42f*slope);
  // A translucent millimetre film meets the metal before the thicker deposit.
  // The scan is inset 8 mm. Use height above that steel surface as an
  // interpolant, including the negative end. Otherwise the film becomes
  // nearly opaque while it is still occluded by the hood.
  float rise=thickness*settle+.004f*sat((thickness-.004f)*106.f);
  if(rx && s.mask.z!=2){
   const float inset=Snow::smooth((band-.035f)*2.45f);
   const float nearEdge=Snow::smooth((rise-.004f)*80.f);
   float packed=.008f+.57f*(rise-.008f);
   float rolled=.005f+nearEdge*.004f;
   rise=std::min(rise,rolled+inset*std::max(0.f,packed-rolled));
  }
  float clearance=rise-.008f;
  p.z+=rise-s.mask.x;
  float tone=.776f+.031f*opacity+.056f*grain+.033f*s.mask.y+.181f*(drift-.90f);
  if(rx){
   const float depthBlend=Snow::smooth((clearance+.003f)*36.f);
   const float shoulder=Snow::smooth(.11f+.93f*band+.32f*(drift-.90f));
   // Coverage already reveals the underlying paint. A second dark
   // albedo ramp drew a grey contour even on white vehicles.
   tone*=(.99f+.01f*depthBlend)*(.987f+.013f*shoulder);
  }
  if(!rx)tone*=ambient*(.62f+.23f*s.normal.z+.16f*s.normal.dot(local));
  P q=origin+a*p.x+b*p.y+z*p.z;
  float u=1500.5f+.365f*p.x,v=.5f+.171f*p.y;
  if(rx){
   // Keep V fixed on the same metal as the car moves. U follows the
   // smaller of signed clearance and distance to the scanned boundary.
   // At the cutout threshold the coating should already meet the paint.
   // A blended pass in Remix darkens even transparent fragments.
   float film=sat(.224f+clearance*54.f);
   float edge=sat((band+.08f*(drift-.90f))*2.3f);
   float coverage=std::min(film,edge);
   u=.055f+.89f*coverage;
   v=.5f+.203f*p.x+.047f*p.y;
   opacity=coverage;
  }
  Snow::verts.push_back({q,col(tone*.969f,tone*.986f,tone,rx?1.f:opacity),u,v});
 }
 auto& dst=Snow::faces;
 const Vtx* src=Snow::verts.data()+start;
 for(size_t j=0;j<m.faces.size();j+=3){
  unsigned i=m.faces[j],k=m.faces[j+1],l=m.faces[j+2];
  if(((src[i].c|src[k].c|src[l].c)>>24)<9)continue;
  // Fully transparent triangles below the paint can still cast secondary rays.
  if(rx&&src[i].u<.063f&&src[k].u<.063f&&src[l].u<.063f)continue;
  dst.push_back(start+i);dst.push_back(start+k);dst.push_back(start+l);
 }
 return true;
}
