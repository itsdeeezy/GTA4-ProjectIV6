#pragma once
// Far things that come and go are drawn with holes, in a square of two by two pixels that stands still on the screen: one pixel always
// gets the near model, its neighbour always the far one. Smoothing over time never mixes them and the edge of every far roof has teeth.
// Here the square goes round, a pixel a picture, as long as the scene is moved by parts of a pixel. The four numbers of the square stand
// in the shader itself: three sisters of it with the numbers in another order are all it takes.
#include <d3d9.h>
#include <cstring>
#include <unordered_map>
#include <array>
#include <vector>
namespace IV6Amd {
struct Fade {
 std::unordered_map<IDirect3DPixelShader9*,std::array<IDirect3DPixelShader9*,7>> sisters;
 unsigned turn=0,count=0;
 void tick(bool moving){count++;turn=moving?(count+count/8)&7:0;}
 void made(IDirect3DDevice9* d,IDirect3DPixelShader9* s,const DWORD* code,size_t bytes){
  static const float four[4]={.2f,.4f,.6f,.8f};const size_t n=bytes/4;if(!d||!s||!code||n<8||n>65536)return;
  for(size_t i=1;i+6<=n;i++){
   if(code[i]!=0x05000051||memcmp(code+i+2,four,16))continue;
   // Leaves and twigs are cut out of a picture, at one fixed transparency: .3125. A twig thinner than a pixel is there or not, in crumbs.
   // Cut a little earlier or later every time, eight pictures together give it its real, soft edge.
   static const float cut[4]={.0117647061f,.3125f,0,0},when[8]={.3125f,.10f,.42f,.17f,.38f,.13f,.35f,.23f};size_t leaf=0;
   for(size_t j=i+6;j+6<=n&&j<i+80;j++)if(code[j]==0x05000051&&!memcmp(code+j+3,cut+1,12)){leaf=j+3;break;}
   // The places of the square: x and w, z and y are neighbours from left to right, x and z, w and y from top to bottom.
   static const int order[4][4]={{0,1,2,3},{3,2,1,0},{2,3,0,1},{1,0,3,2}};std::array<IDirect3DPixelShader9*,7> a{};std::vector<DWORD> c(code,code+n);
   for(int k=0;k<7;k++){const int t=k+1;for(int j=0;j<4;j++)memcpy(&c[i+2+j],&four[order[t&3][j]],4);if(leaf)memcpy(&c[leaf],&when[t],4);if(FAILED(d->CreatePixelShader(c.data(),&a[k]))){for(auto* q:a)if(q)q->Release();return;}}
   drop(s);sisters[s]=a;return;}
 }
 void drop(IDirect3DPixelShader9* s){auto k=sisters.find(s);if(k==sisters.end())return;for(auto* q:k->second)if(q)q->Release();sisters.erase(k);}
 IDirect3DPixelShader9* use(IDirect3DPixelShader9* s)const{if(!turn||!s)return s;const auto k=sisters.find(s);return k==sisters.end()?s:k->second[turn-1];}
};
inline Fade fade;
}
