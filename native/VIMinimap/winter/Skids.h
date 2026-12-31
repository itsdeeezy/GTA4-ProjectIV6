#pragma once
// The game's own skid marks: black bars that its effects lay flat over the snow, square at both ends, beside or across the rut the same wheel has just
// pressed (Snow1083: "like dark metal rails"). While snow lies they are drawn with an empty picture; without snow the game's marks are back.
// Known by what is on them, looked at when the game binds them: the archive (fxprojtex) is loaded before any hook of ours. VIWinter.ini GameSkidMarks = 1: as in the game.
namespace Skids {
struct Mark{UINT h;UINT64 hash;const char* name;BYTE alpha[128];};      // 128 wide, three levels, DXT5. alpha: the mean of 16 x 8 fields
static const Mark marks[]={
 {64,0x3815263725261768ull,"rims",{13,6,8,16,8,6,6,7,5,4,5,3,5,6,8,15,111,106,103,103,101,106,105,101,100,96,104,98,100,105,102,112,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,79,73,68,63,73,78,88,87,85,93,81,83,87,90,79,85,13,20,16,17,21,20,11,8,5,5,9,15,14,6,6,6}},
 {128,0xca6a91373a8b6d88ull,"soft 2",{177,167,166,178,174,167,167,168,168,178,181,181,182,182,181,181,237,240,238,240,245,240,238,235,238,234,228,229,228,237,237,236,233,239,234,232,231,230,235,239,227,224,239,228,222,233,235,231,170,182,178,177,183,182,174,170,163,162,166,177,175,165,164,163,107,98,104,116,126,131,134,128,120,113,102,91,82,87,99,112,225,225,227,229,230,231,231,229,228,227,225,221,219,219,221,224,229,228,228,227,225,222,222,222,222,223,224,222,222,224,228,231,131,134,132,129,121,110,100,95,92,96,104,108,110,114,122,132}},
 {64,0xae6023f35abaa55cull,"hard",{1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,158,147,105,137,127,83,146,95,87,94,103,123,121,123,167,162,193,219,167,172,181,170,163,169,163,170,190,197,169,186,189,198,199,215,203,185,200,209,199,185,198,211,215,199,202,195,208,213,199,188,183,173,181,200,174,190,185,166,192,195,184,187,178,212,178,174,179,168,159,188,169,175,197,177,185,206,197,200,195,198,87,70,73,93,56,112,101,57,68,103,102,125,91,65,86,93,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}},
 {128,0x6b89f7d223e572b1ull,"soft 1",{69,68,67,66,65,62,59,57,55,49,43,44,52,62,68,70,212,212,212,212,211,210,209,208,209,208,205,204,207,211,212,213,212,211,210,211,212,213,213,212,213,214,213,213,212,212,212,213,70,66,63,64,67,69,73,77,78,76,76,74,71,71,73,74,39,34,38,46,53,58,59,54,48,42,36,30,26,28,32,40,192,189,194,199,205,207,208,203,200,194,187,177,172,174,180,189,209,207,205,201,195,189,186,184,183,185,188,186,188,192,200,207,60,56,53,49,42,36,33,31,30,32,37,38,41,44,53,62}}};
static constexpr int many=sizeof(marks)/sizeof(marks[0]);
static IDirect3DBaseTexture9* known[many]={};static int found=0;static IDirect3DTexture9* empty=nullptr;static IDirect3DDevice9* owner=nullptr;
static IDirect3DBaseTexture9* seen[2048]={};static int seenMany=0;static UINT seenFrom=0;static bool bad=false;static long hidden=0,looked=0;
static std::vector<IDirect3DTexture9*> waiting;static std::unordered_set<void*> done;static UINT readAt=0;
static void lose(){for(auto& t:known)if(t){t->Release();t=nullptr;}found=0;if(empty){empty->Release();empty=nullptr;}memset(seen,0,sizeof seen);seenMany=0;owner=nullptr;for(auto t:waiting)t->Release();waiting.clear();done.clear();}
static bool fresh(IDirect3DBaseTexture9* t){                // not looked at yet in these two seconds
 UINT k=UINT(UINT_PTR(t)>>4)*2654435761u>>21;for(int n=0;n<2048;n++,k=(k+1)&2047){if(seen[k]==t)return false;if(!seen[k]){if(seenMany>1800)return false;seen[k]=t;seenMany++;return true;}}return false;}
static void take(int i,IDirect3DTexture9* t,const char* how){if(known[i])return;t->AddRef();known[i]=t;found++;Log("skid marks: \"%s\" found by %s, hidden while snow lies",marks[i].name,how);}
static void look(IDirect3DBaseTexture9* b){
 if(b->GetType()!=D3DRTYPE_TEXTURE||b->GetLevelCount()!=3)return;auto* t=static_cast<IDirect3DTexture9*>(b);D3DSURFACE_DESC d;if(FAILED(t->GetLevelDesc(0,&d))||d.Format!=D3DFMT_DXT5||d.Width!=128||(d.Height!=64&&d.Height!=128))return;
 if(d.Pool==D3DPOOL_DEFAULT){if(waiting.size()<64&&done.insert(t).second){t->AddRef();waiting.push_back(t);}return;}
 D3DLOCKED_RECT r;if(FAILED(t->LockRect(0,&r,nullptr,D3DLOCK_READONLY)))return;const DWORD row=d.Width/4*16;UINT64 h=0;if(r.pBits&&r.Pitch==int(row))h=Reprint::hash((const BYTE*)r.pBits,row*(d.Height/4));t->UnlockRect(0);looked++;
 for(int i=0;i<many;i++)if(marks[i].hash==h&&marks[i].h==d.Height)take(i,t,"its data");
}
// The game keeps its pictures on the graphics card only: one copied into a surface of ours, back into memory, and compared by its transparency. One in eight frames, each once.
static void read(IDirect3DDevice9* d,IDirect3DTexture9* t){
 D3DSURFACE_DESC s;if(FAILED(t->GetLevelDesc(0,&s)))return;IDirect3DDevice9* raw=Raw::of(d);IDirect3DSurface9 *from=nullptr,*rt=nullptr,*sys=nullptr;const double t0=Frost::nowMs();
 HRESULT a=t->GetSurfaceLevel(0,&from),b=E_FAIL,c=E_FAIL;if(SUCCEEDED(a))a=raw->CreateRenderTarget(s.Width,s.Height,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&rt,nullptr);if(SUCCEEDED(a))a=raw->CreateOffscreenPlainSurface(s.Width,s.Height,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&sys,nullptr);
 if(SUCCEEDED(a))b=raw->StretchRect(from,nullptr,rt,nullptr,D3DTEXF_NONE);if(SUCCEEDED(b))c=raw->GetRenderTargetData(rt,sys);D3DLOCKED_RECT r;int best=-1;float least=1e9f;
 if(SUCCEEDED(c)&&SUCCEEDED(sys->LockRect(&r,nullptr,D3DLOCK_READONLY))){float mean[128]={};const UINT tall=s.Height/8;for(UINT y=0;y<s.Height;y++)for(UINT x=0;x<128;x++)mean[x/8+16*(y/tall)]+=((const BYTE*)r.pBits)[y*r.Pitch+x*4+3]/float(8*tall);sys->UnlockRect();
  for(int i=0;i<many;i++)if(marks[i].h==s.Height){float off=0;for(int k=0;k<128;k++)off+=fabsf(mean[k]-marks[i].alpha[k])/128;if(off<least){least=off;best=i;}}
  if(best>=0&&least<3)take(best,t,"its likeness");}
 for(IUnknown* u:{(IUnknown*)from,(IUnknown*)rt,(IUnknown*)sys})if(u)u->Release();looked++;static int told=0;if(told++<12||least<3)Log("skid marks: a picture 128x%u read in %.2f ms (%08X %08X %08X), nearest \"%s\" %.1f off",s.Height,Frost::nowMs()-t0,UINT(a),UINT(b),UINT(c),best<0?"-":marks[best].name,best<0?-1.f:least);
}
// Every texture the game binds comes by here: a few compares, and every fourth frame a look at what is new.
static IDirect3DBaseTexture9* swap(IDirect3DDevice9* d,DWORD stage,IDirect3DBaseTexture9* t){
 if(bad||stage>3||Frost::T_skids>.5f||Frost::Snow::amount<.015f)return nullptr;
 if(owner!=d){if(owner)lose();owner=d;}
 if(found<many&&!(g_presents&3)){if(g_presents-seenFrom>240){seenFrom=g_presents;memset(seen,0,sizeof seen);seenMany=0;}if(fresh(t))look(t);}
 if(!waiting.empty()&&g_presents-readAt>7){readAt=g_presents;auto* q=waiting.back();waiting.pop_back();if(found<many)read(d,q);q->Release();}
 for(int i=0;i<many;i++)if(known[i]==t){
  if(!empty){empty=MptMakeCol(d,0x02000000);if(empty){D3DLOCKED_RECT r;if(SUCCEEDED(empty->LockRect(0,&r,nullptr,0))){for(int y=0;y<4;y++)memset((BYTE*)r.pBits+y*r.Pitch,0,16);empty->UnlockRect(0);}}else{bad=true;return nullptr;}}
  hidden++;return empty;}
 return nullptr;
}
static void report(){static DWORD at=0;if(GetTickCount()-at<5000)return;at=GetTickCount();if(hidden||looked)Log("skid marks: %ld draws of the game's marks hidden, %d of %d pictures known, %ld looked at",hidden,found,many,looked);hidden=looked=0;}
}
static IDirect3DBaseTexture9* SkidSwap(IDirect3DDevice9* d,DWORD stage,IDirect3DBaseTexture9* t){return Skids::swap(d,stage,t);}
static const bool skidsKnown=(SkidsGone=[]{Skids::lose();},true);
