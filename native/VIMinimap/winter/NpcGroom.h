// One head or one separate piece of hair from beginning to end, the same for the game (NpcLive.h) and the lab (groomlab.cpp): the person's own picture says where the hair is, which
// way it lies and its colour; strands are painted into the large pictures, soft locks come out as a small mesh of cards with the bones of the ground under them.
// Recipe: length, curl and so on, a line of words "length=.05 flow=2"; hair.txt has one line a picture where the usual recipe does not fit.
#pragma once
#include "NpcMantle.h"
namespace NpcHair {
struct Recipe{Groom g;Cards c;Whiskers w;Style st;Mantle m;float soft=-1,browInk=.40f,strands=1,cover=1,clean=1,stub=.20f,burn=1;uint32_t seed=5;bool none=false;
 void set(const char* k,float v){
#define G_(n) if(!strcmp(k,#n)){g.n=v;return;}
  G_(length)G_(vary)G_(perCm2)G_(width)G_(lock)G_(pull)G_(frizz)G_(wave)G_(turns)G_(curl)G_(contrast)G_(grey)G_(root)G_(under)G_(over)G_(relief)G_(thin)G_(fuzz)G_(fuzzLong)G_(lockTone)
#undef G_
  struct{const char* n;float* p;}f[]={{"cwidth",&c.width},{"layers",&c.layers},{"stand",&c.stand},{"alpha",&c.alpha},{"fly",&c.fly},{"fins",&c.fins},{"rim",&c.rim},{"finHigh",&c.finHigh},{"part",&st.part},{"paint",&st.paint},{"temple",&st.temple},{"pure",&st.pure},{"brow",&w.brow},{"beard",&w.beard},{"beardLen",&w.beardLen},{"browInk",&browInk},{"soft",&soft},{"strands",&strands},{"cover",&cover},{"clean",&clean},{"stub",&stub},{"burn",&burn},{"locks",&m.locks},{"mwide",&m.width},{"mhigh",&m.high},{"mout",&m.out},{"solid",&m.solid},{"min",&m.in},{"mback",&m.back},{"mtone",&m.tone},{"mfly",&m.fly},{"round",&m.round}};for(auto& q:f)if(!strcmp(k,q.n)){*q.p=v;return;}
  if(!strcmp(k,"flow"))st.flow=int(v);else if(!strcmp(k,"kind"))c.kind=int(v);else if(!strcmp(k,"segs"))c.segs=int(v);else if(!strcmp(k,"seed"))seed=uint32_t(v);else if(!strcmp(k,"none"))none=v>0;else if(!strcmp(k,"swept"))st.swept=v>0;}
 void words(const char* s){while(*s){while(*s==' ')s++;char k[24];int n=0;while(*s&&*s!='='&&*s!=' '&&n<23)k[n++]=*s++;k[n]=0;if(*s!='='){while(*s&&*s!=' ')s++;continue;}char* e=nullptr;const float v=strtof(s+1,&e);if(e<=s+1)break;s=e;set(k,v);}}
};
static Recipe usual(bool head,bool man){Recipe r;r.st.paint=.9f;r.g.contrast=.20f;r.g.lockTone=.13f;r.g.root=.54f;r.w.man=man;if(!man){r.w.brow=.75f;r.w.browWidth=.00011f;r.w.browLen=.0068f;}
 if(!head){r.st.flow=Hang;r.st.swept=true;auto& g=r.g;g.length=.11f;g.lock=.0065f;g.perCm2=42;g.width=.00018f;g.pull=.6f;g.frizz=.05f;g.contrast=.13f;g.over=.004f;g.vary=.3f;g.relief=.0004f;auto& c=r.c;c.kind=Straight;c.width=.0095f;c.layers=1.3f;c.stand=.0026f;c.alpha=.45f;c.fly=.02f;c.segs=8;c.rim=2.2f;r.seed=7;}return r;}
// size: of the finished pictures. colour comes in as the large picture without strands (skin made or only enlarged), normal likewise (x in alpha, y in green), gloss may be of any size.
// Only the hairs themselves, for Remix: many and thin near by, few and broader further off
static void level(Slow& s,const Paint& p,float lo,float hi){const float m=p.mean[0]*.3f+p.mean[1]*.59f+p.mean[2]*.11f+1e-3f;for(size_t i=0;i<s.c.size();i+=3){const float l=(s.c[i]*.3f+s.c[i+1]*.59f+s.c[i+2]*.11f)/m,k=clamp(l,lo,hi)/std::max(.02f,l);for(int e=0;e<3;e++)s.c[i+e]=(s.c[i+e]*.4f+p.mean[e]*l*.6f)*k;}}      // painted shade and light of a piece: less of it, ours comes from the locks
static bool banded(const Picture& p){size_t n=0,a=0;for(size_t i=3;i<size_t(p.w)*p.h*4;i+=52){n++;a+=p.p[i]<128;}return a*200<n;}      // the picture of a piece has no holes: what is not hair in it is a band
static bool strands(const uint8_t* v,uint32_t nv,const uint16_t* ix,uint32_t ni,const NpcShape::Layout& L,const Picture& pic,const Wig* wig,bool head,const Recipe& r,int most,float width,Mesh& out){
 if(r.none)return false;Paint p,wp;p.pure=head?r.st.pure:0;p.read(pic,head);const bool under=head&&wig&&wig->v&&r.cover>0;if(under){covered(*wig,L,v,nv,ix,ni,p);wp.read(wig->pic,false);}Survey s;if(!survey(v,nv,L,ix,ni,p,head,r.st,s))return false;Field F;field(v,L,ix,ni,s,512,F,head?(r.soft>=0?r.soft:under?.0045f:r.g.length<.012f?.0035f:.0075f):0);if(under)parting(F,s.mid);
 Slow col;slow(pic,p,head?.012f:.02f,col);if(under)tint(col,p,wp);if(!head)level(col,p,.66f,1.25f);Paper a;a.R=2048;Ribs b;b.want=most;if(!head&&r.m.locks>0){const bool band=banded(pic);hairs(F,r.g,r.m,col,v,L,s,band,most,width,r.seed,out,nv);if(out.strips<=50)return false;
  // the shell goes with them, as the dark inside: its colour is a place in the palette, a band in it has the last row
  const uint32_t a0=out.nv;shell(F,r.m,v,nv,ix,ni,L,s,band,out);if(out.nv==a0)return false;for(uint32_t i=0;i<nv;i++){const int k=s.to[i];const float h=k<0?1.f:s.G.hair[k],U=band&&h<.35f?.5f:.28f,V=band?.97f-.94f*ease(.2f,.5f,h):.03f;uint8_t* d=&out.v[size_t(a0+i)*60];memcpy(d+L.uv,&U,4);memcpy(d+L.uv+4,&V,4);for(int e=0;e<3;e++)d[L.c+e]=band&&h<.35f?uint8_t(78-5*e):by(out.mean[e]*.64f*255);}return true;}comb(F,r.g,r.seed,a,&b);Single w;w.width=width;w.rise=std::min(.0030f,r.g.length*.30f);if(r.g.curl>0)w.rise=.0045f;singles(b,col,F,r.g,w,v,L,s,r.seed,out);return out.strips>50;
}
// to a square of the given size, smoothly
static void grow(NpcPic::Pic& p,int n){if(p.w==n&&p.h==n)return;NpcPic::Pic o;o.size(n,n);o.clear=p.clear;for(int y=0;y<n;y++)for(int x=0;x<n;x++){const float u=(x+.5f)/n*p.w-.5f,v=(y+.5f)/n*p.h-.5f;const int i=int(floorf(u)),j=int(floorf(v));const float s=u-i,t=v-j;const uint8_t *a=p.at(i,j),*b=p.at(i+1,j),*c=p.at(i,j+1),*d=p.at(i+1,j+1);uint8_t* q=o.at(x,y);for(int k=0;k<4;k++)q[k]=by((a[k]*(1-s)+b[k]*s)*(1-t)+(c[k]*(1-s)+d[k]*s)*t);}std::swap(o,p);}
struct Told{int hairs=0,texels=0;float cm2=0,brow=0,beard=0,lash=0,ms=0;};
static bool dress(const uint8_t* v,uint32_t nv,const uint16_t* ix,uint32_t ni,const NpcShape::Layout& L,const Picture& pic,const NpcPic::Pic* cut,const Wig* wig,bool head,const NpcPic::Marks& mk,const Recipe& r,NpcPic::Pic& colour,NpcPic::Pic& normal,NpcPic::Pic& gloss,Mesh& cardsOut,Told* told=nullptr){
 if(r.none)return false;Told t;Paint p,wp;p.pure=head?r.st.pure:0;p.read(pic,head);const bool under=head&&wig&&wig->v&&r.cover>0;const std::vector<float> paint=p.hair;if(under){t.texels=covered(*wig,L,v,nv,ix,ni,p);wp.read(wig->pic,false);}
 Survey s;if(!survey(v,nv,L,ix,ni,p,head,r.st,s))return false;Field F;field(v,L,ix,ni,s,512,F,head?(r.soft>=0?r.soft:under?.0045f:r.g.length<.012f?.0035f:.0075f):0);if(under)parting(F,s.mid);Slow col;slow(pic,p,head?.012f:.02f,col);if(under)tint(col,p,wp);if(!head)level(col,p,.66f,1.25f);
 if(head&&r.clean>0)clean(paint,p.w,p.h,F,colour,&gloss,r.clean,under?0.f:r.stub,under,r.burn);const int R=colour.w;{Paper a;a.size(R);const auto n=comb(F,r.g,r.seed,a);t.hairs=n.hairs;t.cm2=n.area*1e4f;if(r.strands>0)ink(a,F,col,r.g,colour,&normal,&gloss,head?nullptr:cut);}
 if(head&&(r.w.brow>0||r.w.beard>0)){Paper a,b;a.size(R);b.size(R);const auto o=whiskers(F,pic,mk,r.w,9,a,b);const float me=F.per*F.n/R;if(o.brow>0)inkFace(a,o.browCol,r.browInk,colour,&normal,me);if(o.beard>0)inkFace(b,o.beardCol,.9f,colour,&normal,me);t.brow=o.brow;t.beard=o.beard;t.hairs+=o.hairs;}
 if(!head&&r.m.locks>0){const bool band=banded(pic);mantle(F,r.g,r.c,r.m,col,v,L,s,band,r.seed-2,cardsOut);shell(F,r.m,v,nv,ix,ni,L,s,band,cardsOut);
  Mantle f=r.m;f.most=330;f.width*=2.5f;f.segs=4;f.fly=0;f.high*=.8f;Mesh w;Cards c=r.c;mantle(F,r.g,c,f,col,v,L,s,band,r.seed+3,w);if(w.nv&&cardsOut.nv+w.nv<65000){const uint32_t a=cardsOut.nv,b=uint32_t(cardsOut.ix.size());cardsOut.v.insert(cardsOut.v.end(),w.v.begin(),w.v.end());cardsOut.nv+=w.nv;for(auto i:w.ix)cardsOut.ix.push_back(uint16_t(a+i));cardsOut.far_={b,uint32_t(w.ix.size())};}}else{Groom g=r.g;if(!head)g.over=.012f;cards(F,g,r.c,col,v,L,s,r.seed-2,cardsOut,nv,ix,ni);}if(told)*told=t;return true;
}
}
