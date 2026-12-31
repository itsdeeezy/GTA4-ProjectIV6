// What the game says about its windows (windows.bin: glass and windows of every wall picture and lit picture) and the lit panes (lit.bin). At night the game hangs lit pictures in front of
// its walls, any picture over any window: half a window lit, two rooms in one window. For the models near by their draw is replaced: every window they light gets one pane of its own size
// that carries the glass and the window map of the WALL, so the same room, lamp and floor as the wall behind. What hangs in front of no window of ours is drawn by the game as before.
#pragma once
#include <array>
namespace RealWindows{
struct Rec{DWORD crc;WORD w,h;BYTE kind,lit;WORD n;DWORD at;WORD mw,mh;DWORD pad;};static_assert(sizeof(Rec)==24,"");
static std::vector<Rec> rec;
static DWORD crc(const BYTE* b,DWORD n){static DWORD T[256];if(!T[1])for(DWORD i=0;i<256;i++){DWORD c=i;for(int k=0;k<8;k++)c=c&1?0xEDB88320u^(c>>1):c>>1;T[i]=c;}DWORD c=~0u;while(n--)c=T[(c^*b++)&255]^(c>>8);return ~c;}
static int which(DWORD c,int w,int h){size_t a=0,b=rec.size();while(a<b){size_t m=(a+b)/2;if(rec[m].crc<c)a=m+1;else b=m;}for(;a<rec.size()&&rec[a].crc==c;a++)if(rec[a].w==w&&rec[a].h==h)return int(a);return -1;}
// The pictures themselves (19 MB) stay on the disk: the 32-bit game has no room to spare, and each is read once, when a wall with it comes near.
static std::string bodyFile;static DWORD bodyAt=0,bodySize=0,recordsId=0;static std::vector<DWORD> span;static std::vector<WORD> ownRow;      // span: bytes of a record's windows and glass; ownRow: rows of its own frames
static bool fetch(DWORD at,DWORD n,std::vector<BYTE>& to){if(size_t(at)+n>bodySize)return false;static FILE* f=nullptr;if(!f)f=fopen(bodyFile.c_str(),"rb");to.resize(n);return f&&!fseek(f,long(bodyAt+at),SEEK_SET)&&fread(to.data(),1,n,f)==n;}
static bool readRecords(const std::string& path){FILE* f=fopen(path.c_str(),"rb");if(!f)return false;DWORD h[4]={};std::vector<BYTE> all;rec.clear();
 if(fread(h,4,4,f)==4&&h[0]==0x32574E52&&h[1]&&h[1]<20000&&h[2]<64000000){all.resize(16+size_t(h[1])*24+h[2]);memcpy(all.data(),h,16);if(fread(&all[16],1,all.size()-16,f)==all.size()-16){rec.resize(h[1]);memcpy(rec.data(),&all[16],size_t(h[1])*24);}}fclose(f);if(rec.empty())return false;
 bodyFile=path;bodyAt=16+h[1]*24;bodySize=h[2];recordsId=crc(all.data(),DWORD(all.size()));const BYTE* b=&all[bodyAt];std::vector<DWORD> cut={h[2]};for(auto& r:rec){if(r.at+r.n*12>=h[2]){rec.clear();return false;}cut.push_back(r.at);if(r.pad)cut.push_back(r.pad);}std::sort(cut.begin(),cut.end());
 span.clear();ownRow.clear();for(auto& r:rec){span.push_back(*std::upper_bound(cut.begin(),cut.end(),r.at)-r.at);DWORD n=0;if(r.pad&&size_t(r.pad)+4<=h[2])memcpy(&n,b+r.pad,4);ownRow.push_back(WORD(n<=512&&size_t(r.pad)+4+n*8192<=h[2]?n:0));}return true;}
// Optional companion to RNW2. Bind measured pane edges to the exact
// bake, so a partially updated installation cannot index unrelated art.
struct PaneBox{WORD owner,l,t,r,b;};
struct Style{BYTE use=0;std::vector<PaneBox> panes;};
static std::vector<Style> styles;
static bool readPanes(const std::string& dir){
 styles.assign(rec.size(),Style{});
 FILE* f=fopen((dir+"panes.bin").c_str(),"rb");
 if(!f)return false;
 DWORD header[3]={};
 bool ok=fread(header,4,3,f)==3&&header[0]==0x314e4150&&header[1]==rec.size()&&header[2]==recordsId;
 for(size_t i=0;ok&&i<rec.size();i++){
  auto& s=styles[i];auto& r=rec[i];BYTE n=0;
  ok=fread(&s.use,1,1,f)==1&&fread(&n,1,1,f)==1&&s.use<6&&n+r.n<=255;
  s.panes.resize(n);
  if(n&&fread(s.panes.data(),sizeof(PaneBox),n,f)!=n)ok=false;
  for(auto& p:s.panes)if(!p.owner||p.owner>r.n||p.l>=p.r||p.t>=p.b||p.r>r.mw||p.b>r.mh)ok=false;
 }
 fclose(f);if(!ok)styles.assign(rec.size(),Style{});return ok;
}
static const Style& styleOf(const Rec& r){static const Style empty;return styles.empty()?empty:styles[&r-rec.data()];}
// Glass is an integer label, never a filtered intensity. Label 0 belongs
// to the host. Each surviving texel names exactly one aperture, including
// across a texture repeat. The same table is used on the lit pass.
static IDirect3DTexture9* maskOf(IDirect3DDevice9* d,const Rec& r){
 const int w=r.mw,h=r.mh;
 if(!w||!h||w>512||h>512||!r.n||r.n>255)return nullptr;
 std::vector<BYTE> m(w*h,0);
 std::vector<BYTE> body;const size_t me=&r-rec.data();if(me>=span.size()||span[me]<=r.n*12u||!fetch(r.at,span[me],body))return nullptr;
 const short* s=(const short*)body.data();
 auto edge=[](int u,int n){return int(ceilf(u*(n/8192.f)-.5f));};
 for(int i=0;i<r.n;i++,s+=6){
  int x0=edge(s[0],w),y0=edge(s[1],h),x1=edge(s[2],w),y1=edge(s[3],h);
  if(x0<0||y0<0||x0>w||y0>h||x1<=x0||y1<=y0)continue;
  x1=std::min(x1,x0+w);y1=std::min(y1,y0+h);
  for(int y=y0;y<y1;y++){
   BYTE* line=m.data()+y%h*w;
   memset(line+x0,i+1,std::min(w,x1)-x0);
   if(x1>w)memset(line,i+1,x1-w);
  }
 }
 int label=r.n;
 for(auto& b:styleOf(r).panes){
  ++label;
  for(int y=b.t;y<b.b;y++)memset(&m[y*w+b.l],label,b.r-b.l);
 }
 size_t p=r.n*12;
 for(int y=0;y<h;){
  if(p+2>body.size())return nullptr;
  const int rows=body[p++],k=body[p++];
  if(!rows||rows>h-y||p+2*k>body.size())return nullptr;
  int x=0;
  for(int i=0;i<k;i++){
   WORD dx;memcpy(&dx,&body[p],2);p+=2;
   if(x+dx>w)return nullptr;
   if(!(i&1)&&dx)for(int j=y;j<y+rows;j++)memset(&m[j*w+x],0,dx);
   x+=dx;
  }
  if(x!=w)return nullptr;
  y+=rows;
 }
 IDirect3DTexture9* t=nullptr;
 if(FAILED(RM_RAW(d)->CreateTexture(w,h,1,0,D3DFMT_L8,D3DPOOL_MANAGED,&t,nullptr)))return nullptr;
 D3DLOCKED_RECT q;
 if(FAILED(t->LockRect(0,&q,nullptr,0))){t->Release();return nullptr;}
 for(int y=0;y<h;y++)memcpy((BYTE*)q.pBits+y*q.Pitch,&m[y*w],w);
 t->UnlockRect(0);return t;
}
// pad is zero for ordinary pictures. Otherwise it points to the optional
// paired rows of world-space overrides written by check_frames.py.
static unsigned ownerRows(const Rec& r){
 const size_t me=&r-rec.data();return me<ownRow.size()?ownRow[me]:0;
}
static std::vector<std::array<float,2>> aspect;                             // width of a picture against its height as it hangs on its walls (places.bin): what is squeezed against that is a side face
static float mapHeight(const Rec& r){
 return float(2+2*ownerRows(r));
}
static IDirect3DTexture9* mapOf(IDirect3DDevice9* d,const Rec& r){
 IDirect3DTexture9* t=nullptr;
 const unsigned rows=ownerRows(r);std::vector<BYTE> body,own;if(!fetch(r.at,r.n*12,body)||(rows&&!fetch(r.pad+4,rows*8192,own)))return nullptr;
 if(r.n>255||FAILED(RM_RAW(d)->CreateTexture(256,2+2*rows,1,0,D3DFMT_A32B32G32R32F,D3DPOOL_MANAGED,&t,nullptr)))return nullptr;
 D3DLOCKED_RECT q;
 if(FAILED(t->LockRect(0,&q,nullptr,0))){t->Release();return nullptr;}
 float* out=(float*)q.pBits;const short* s=(const short*)body.data();
 memset(out,0,256*16);{const size_t me=&r-rec.data();if(me<aspect.size()){out[0]=aspect[me][0];out[1]=aspect[me][1];}}
 for(int i=0;i<r.n;i++)for(int j=0;j<4;j++)out[(i+1)*4+j]=s[i*6+j]/8192.f;
 float* pane=(float*)((BYTE*)q.pBits+q.Pitch);
 memcpy(pane,out,4096);
 int index=r.n;
 for(auto& b:styleOf(r).panes){
  ++index;memcpy(out+4*index,out+4*b.owner,16);
  float* uv=pane+4*index;
  uv[0]=float(b.l)/r.mw;uv[1]=float(b.t)/r.mh;
  uv[2]=float(b.r)/r.mw;uv[3]=float(b.b)/r.mh;
 }
 for(unsigned i=0;i<2*rows;i++)memcpy((BYTE*)q.pBits+(i+2)*q.Pitch,own.data()+i*4096,4096);
 t->UnlockRect(0);return t;
}
namespace Lit{
struct Model{float x,y,z;DWORD pic,tris,g0,gn,l0,ln;};struct Group{WORD pic,block;BYTE kind,pad[3];DWORD q0,qn;};struct Left{DWORD t0,tn;};static_assert(sizeof(Model)==36&&sizeof(Group)==16&&sizeof(Left)==8,"");
static std::vector<BYTE> file_;static const Model* model=nullptr;static const Group* group=nullptr;static const Left* left_=nullptr;static DWORD nm=0,ng=0,nl=0,nq=0;static IDirect3DVertexBuffer9* vb=nullptr;static IDirect3DIndexBuffer9* ib=nullptr;static IDirect3DVertexDeclaration9* de=nullptr;static bool bad=false;enum{MOST=2048};
static std::string paneFile;static long paneAt=0;      // the panes themselves (13 MB) live on the card only and are read again after a reset of the device
static bool load(const std::string& path){FILE* f=fopen(path.c_str(),"rb");if(!f)return false;fseek(f,0,SEEK_END);const long n=ftell(f);fseek(f,0,SEEK_SET);DWORD h[8]={};bool ok=n>32&&fread(h,4,8,f)==8&&h[0]==0x314C5649&&h[1]<100000&&h[2]<1000000&&h[3]<4000000&&h[4]<4000000&&size_t(n)==32+size_t(h[1])*36+size_t(h[2])*16+size_t(h[3])*8+size_t(h[4])*80;
 if(ok){file_.resize(size_t(h[1])*36+size_t(h[2])*16+size_t(h[3])*8);ok=fread(file_.data(),1,file_.size(),f)==file_.size();}fclose(f);if(!ok){file_.clear();return false;}nm=h[1];ng=h[2];nl=h[3];nq=h[4];model=(const Model*)file_.data();group=(const Group*)(model+nm);left_=(const Left*)(group+ng);paneFile=path;paneAt=32+long(file_.size());return true;}
static const Model* find(const float* at,int pic,UINT tris){                  // sorted by x: the game sets the very numbers of the map
 DWORD a=0,b=nm;while(a<b){const DWORD m=(a+b)/2;if(model[m].x<at[0]-.02f)a=m+1;else b=m;}for(;a<nm&&model[a].x<at[0]+.02f;a++){const Model& m=model[a];if(int(m.pic)==pic&&m.tris==tris&&fabsf(m.y-at[1])<.02f&&fabsf(m.z-at[2])<.02f)return &m;}return nullptr;}
static void drop(){if(vb)vb->Release();vb=nullptr;if(ib)ib->Release();ib=nullptr;}
static bool ready(IDirect3DDevice9* d){
 if(vb&&ib)return true;if(bad||!nq)return false;IDirect3DDevice9* raw=RM_RAW(d);bad=true;void* o=nullptr;static const D3DVERTEXELEMENT9 el[]={{0,0,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_POSITION,0},{0,0,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_NORMAL,0},{0,0,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_TANGENT,0},{0,12,D3DDECLTYPE_FLOAT2,0,D3DDECLUSAGE_TEXCOORD,0},{0,12,D3DDECLTYPE_FLOAT2,0,D3DDECLUSAGE_TEXCOORD,1},{0,20,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_COLOR,0},{0,20,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_COLOR,1},D3DDECL_END()};
 if(!de&&FAILED(d->CreateVertexDeclaration(el,&de)))return false;
 if(FAILED(raw->CreateVertexBuffer(nq*96,D3DUSAGE_WRITEONLY,0,D3DPOOL_DEFAULT,&vb,nullptr))||FAILED(vb->Lock(0,0,&o,0))){drop();return false;}{float* q=(float*)o;FILE* f=fopen(paneFile.c_str(),"rb");bool got=f&&!fseek(f,paneAt,SEEK_SET);std::vector<float> p(20*4096);for(DWORD i=0;i<nq;i+=4096){const DWORD k=std::min<DWORD>(4096,nq-i);got=got&&fread(p.data(),80,k,f)==k;if(!got)std::fill(p.begin(),p.end(),0.f);for(DWORD v=0;v<k*4;v++,q+=6){memcpy(q,&p[v*5],20);*(DWORD*)(q+5)=0xffffffff;}}if(f)fclose(f);vb->Unlock();if(!got){drop();return false;}}
 if(FAILED(raw->CreateIndexBuffer(MOST*12,D3DUSAGE_WRITEONLY,D3DFMT_INDEX16,D3DPOOL_DEFAULT,&ib,nullptr))||FAILED(ib->Lock(0,0,&o,0))){drop();return false;}{WORD* w=(WORD*)o;for(int i=0;i<MOST;i++)for(int k:{0,1,2,0,2,3})*w++=WORD(i*4+k);ib->Unlock();}bad=false;return true;}
// the panes of one model: bind(group) sets pictures and numbers (false: not ready), all or none
struct Kept{IDirect3DVertexBuffer9* b=nullptr;IDirect3DIndexBuffer9* i=nullptr;IDirect3DVertexDeclaration9* e=nullptr;UINT off=0,stride=0;
 void take(IDirect3DDevice9* d){d->GetStreamSource(0,&b,&off,&stride);d->GetIndices(&i);d->GetVertexDeclaration(&e);d->SetVertexDeclaration(de);d->SetStreamSource(0,vb,0,24);d->SetIndices(ib);}
 void back(IDirect3DDevice9* d){d->SetVertexDeclaration(e);d->SetStreamSource(0,b,off,stride);d->SetIndices(i);for(IUnknown* u:{(IUnknown*)b,(IUnknown*)i,(IUnknown*)e})if(u)u->Release();}};
}
}
