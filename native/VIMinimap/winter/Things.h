#pragma once
// Our own models in the hands of people and in front of trucks (iv6life.img): the game lights them with the cyan light of its sky, and snow on them stood
// out blue beside the snow on the ground. Their draws are remembered, known by the number of corners and triangles, and what is snow on them is drawn once more
// in the light of the ground's snow (People.h, shader THING). The plough's paint too: the tail lamps of a car before it burned it out to pure red.
// FusionFix only; under ray tracing one light falls on everything anyway. After a new build of the models: tools/winter/life/parts.py writes the table.
namespace Things{
struct Part{UINT nv,pc;float snow,paint;};
static const Part parts[]={
#include "ThingParts.inc"
};
struct Seen{IDirect3DVertexBuffer9* vb;IDirect3DIndexBuffer9* ib;IDirect3DVertexDeclaration9* de;IDirect3DBaseTexture9* tx;UINT off,st,mi,nv,si,pc;INT base;float at[4][4],snow,paint;};
static std::vector<Seen> seen;static LONG frame=-1;static int known=0;
static bool any(){return !seen.empty()&&frame==g_presents;}
static void clear(){for(auto& q:seen){q.vb->Release();q.ib->Release();q.de->Release();if(q.tx)q.tx->Release();}seen.clear();}
static void note(IDirect3DDevice9* d,INT b,UINT mi,UINT nv,UINT si,UINT pc){            // every draw of the game comes by here: two comparisons for nearly all of them
 static unsigned long long sieve[4]={};static bool ready=false;if(!ready){ready=true;for(auto& p:parts)sieve[p.pc>>6&3]|=1ull<<(p.pc&63);}
 if(!(sieve[pc>>6&3]>>(pc&63)&1)||pc<700)return;const Part* p=nullptr;for(auto& q:parts)if(q.nv==nv&&q.pc==pc)p=&q;if(!p||T_off>.5f||T_people<.5f)return;
 IDirect3DSurface9* second=nullptr;if(FAILED(d->GetRenderTarget(1,&second))||!second)return;second->Release();                 // only the pass that draws the picture, not the shadows
 if(frame!=g_presents){clear();frame=g_presents;}if(seen.size()>=12)return;for(auto& q:seen)if(q.nv==nv&&fabsf(q.at[3][0]-g_vsc[3][0])+fabsf(q.at[3][1]-g_vsc[3][1])<.001f)return;
 Seen o={};d->GetStreamSource(0,&o.vb,&o.off,&o.st);d->GetIndices(&o.ib);d->GetVertexDeclaration(&o.de);d->GetTexture(0,&o.tx);if(!o.vb||!o.ib||!o.de){if(o.vb)o.vb->Release();if(o.ib)o.ib->Release();if(o.de)o.de->Release();if(o.tx)o.tx->Release();return;}
 o.base=b;o.mi=mi;o.nv=nv;o.si=si;o.pc=pc;memcpy(o.at,g_vsc[0],64);o.snow=p->snow;o.paint=p->paint;seen.push_back(o);if(!known++)Log("own models: the first one is lit like the snow, %u corners, %u bytes each, picture %p",nv,o.st,o.tx);
}
template<class Set> static void raster(IDirect3DDevice9* d,IDirect3DVertexShader9* vs,IDirect3DPixelShader9* ps,Set set){
 if(!any()){clear();return;}
 if(vs&&ps){d->SetVertexShader(vs);d->SetPixelShader(ps);for(auto k:{D3DSAMP_ADDRESSU,D3DSAMP_ADDRESSV})d->SetSamplerState(5,k,D3DTADDRESS_WRAP);for(auto k:{D3DSAMP_MINFILTER,D3DSAMP_MAGFILTER,D3DSAMP_MIPFILTER})d->SetSamplerState(5,k,D3DTEXF_LINEAR);d->SetSamplerState(5,D3DSAMP_SRGBTEXTURE,0);
  float eye[4]={};d->GetPixelShaderConstantF(0,eye,1);
  for(auto& q:seen){const float how[4]={0,eye[0],eye[1],eye[2]},part[4]={q.snow,q.paint,0,0};set(4,q.at[0],4);set(8,how,1);d->SetPixelShaderConstantF(8,part,1);d->SetTexture(5,q.tx);d->SetVertexDeclaration(q.de);d->SetStreamSource(0,q.vb,q.off,q.st);d->SetIndices(q.ib);
   if(DIP_og)DIP_og(d,D3DPT_TRIANGLELIST,q.base,q.mi,q.nv,q.si,q.pc);else d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,q.base,q.mi,q.nv,q.si,q.pc);}
  d->SetTexture(5,nullptr);}
 clear();
}
}
