#pragma once
// Test runs only (winter_test.flag): what the game's grading has to work with, every 1.5 s into the log: the mean brightness of its picture as its eye has got used
// to it (a picture of one dot) and the numbers of the program that grades (FusionFix's c72 to c85: least and most brightness, exposure, colour, curve).
namespace Tone {
static void look(IDirect3DDevice9* d){
 static const bool qa=GetFileAttributesA("winter_test.flag")!=INVALID_FILE_ATTRIBUTES;static DWORD last=0;if(!qa||T_mute>.5f||GetTickCount()-last<1500)return;
 IDirect3DPixelShader9* p=nullptr;if(FAILED(d->GetPixelShader(&p))||!p)return;static std::unordered_map<IDirect3DPixelShader9*,bool> known;auto it=known.find(p);
 if(it==known.end()){bool a=false,b=false,c=false;UINT n=0;if(SUCCEEDED(p->GetFunction(nullptr,&n))&&n>8&&n<(1u<<20)){std::vector<DWORD> w(n/4+1);if(SUCCEEDED(p->GetFunction(w.data(),&n)))for(DWORD q:w){float f_;memcpy(&f_,&q,4);a|=fabsf(f_-.7154f)<1e-5f;b|=fabsf(f_-.0721f)<1e-5f;c|=(q&0xf000ffff)==0x20;}}it=known.emplace(p,a&&b&&c).first;}
 p->Release();if(!it->second)return;float dot=-1;
 for(DWORD i=0;i<10&&dot<0;i++){IDirect3DBaseTexture9* b=nullptr;if(FAILED(d->GetTexture(i,&b))||!b)continue;D3DSURFACE_DESC s={};IDirect3DSurface9 *t=nullptr,*m=nullptr;
  if(b->GetType()==D3DRTYPE_TEXTURE&&SUCCEEDED(static_cast<IDirect3DTexture9*>(b)->GetLevelDesc(0,&s))&&s.Width==1&&s.Height==1&&SUCCEEDED(static_cast<IDirect3DTexture9*>(b)->GetSurfaceLevel(0,&t))&&SUCCEEDED(d->CreateOffscreenPlainSurface(1,1,s.Format,D3DPOOL_SYSTEMMEM,&m,nullptr))&&SUCCEEDED(d->GetRenderTargetData(t,m))){
   D3DLOCKED_RECT r;if(SUCCEEDED(m->LockRect(&r,nullptr,D3DLOCK_READONLY))){if(s.Format==D3DFMT_R32F)dot=*(float*)r.pBits;else if(s.Format==D3DFMT_R16F||s.Format==D3DFMT_G16R16F||s.Format==D3DFMT_A16B16G16R16F){const unsigned h=*(unsigned short*)r.pBits,e=(h>>10)&31,q=h&1023;dot=e?ldexpf(float(q+1024),int(e)-25):ldexpf(float(q),-24);}else dot=-2-float(s.Format);m->UnlockRect();}}
  if(t)t->Release();if(m)m->Release();b->Release();}
 if(dot<0&&dot>-1.5f)return;      // others use the same weights: only the one that reads the picture of one dot grades
 last=GetTickCount();float c[14][4]={};d->GetPixelShaderConstantF(72,c[0],14);std::string o;char q[80];for(int i=0;i<14;i++){sprintf_s(q," c%d %.3g %.3g %.3g %.3g",72+i,c[i][0],c[i][1],c[i][2],c[i][3]);o+=q;}
 Log("tone: hour %.2f mark %.0f white %.2f mean %.3f%s",g_rwHour.load(),T_mark,Daylight::white.load(),dot,o.c_str());
}
}
