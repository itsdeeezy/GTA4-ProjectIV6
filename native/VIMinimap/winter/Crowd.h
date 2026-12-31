// Which of the game's passes over people is running, and what the draw at hand is made of.
namespace Crowd {
static INT b=0;static UINT mi=0,nv=0,si=0,pc=0;
// 0 the pass that writes the G-buffer, 1 the picture itself (hair of some people), -1 shadows, mirrors and whatever else
static UINT wide=0,high=0;
static int passOf(IDirect3DDevice9* d){
#ifdef RINK_LAB
 return 0;
#endif
 if(bound&4){IDirect3DSurface9* s=nullptr;const bool m=SUCCEEDED(d->GetRenderTarget(1,&s))&&s;if(s)s->Release();if(m){s=nullptr;d->GetRenderTarget(0,&s);D3DSURFACE_DESC k={};if(s){s->GetDesc(&k);s->Release();}if(k.Width<UINT(g_bbW)/2)return -1;wide=k.Width;high=k.Height;}return m||IsRemix()?0:-1;}
 IDirect3DSurface9* s=nullptr;d->GetRenderTarget(0,&s);D3DSURFACE_DESC k={};if(s){s->GetDesc(&k);s->Release();}D3DVIEWPORT9 v;if(!wide||k.Width!=wide||k.Height!=high||FAILED(d->GetViewport(&v))||v.Width!=wide)return -1;DWORD w=0;d->GetRenderState(D3DRS_COLORWRITEENABLE,&w);if(!(w&7))return -1;IDirect3DPixelShader9* p=nullptr;d->GetPixelShader(&p);if(p)p->Release();return p?1:-1;
}
// once a frame: is anybody on skates here
static void tick(){int n=0;{std::lock_guard<std::mutex> l(lock);for(int i=0;i<bodies;i++)n+=!body[i].own&&body[i].knee<-.5f;}Party::live=n>0&&GetTickCount()-told<2500&&T_people>.5f&&T_off<.5f;}
}
