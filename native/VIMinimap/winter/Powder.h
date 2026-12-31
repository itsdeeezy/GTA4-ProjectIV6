// BC3 particle tiles. The source has white colour even in transparent texels, and filtering
// coarse levels can mix adjacent tiles. Guard each level during the original upload.
namespace Storm{namespace Later{static bool on=false;static std::vector<Vtx> ready[4];}}      // Beyond.h: what the helper laid out for this picture: powder, grains, glints, loose snow of the cars
namespace Powder {
static void guard(BYTE* row,int blocks,int by,int side,bool remix){
 const int mask=side-1,margin=side/64+1;
 for(int bx=0;bx<blocks;bx++,row+=16){
  const int x=4*bx&mask,y=4*by&mask;
  const bool edge=std::min(std::min(x,y),mask-3-std::max(x,y))<2*margin;
  if(!edge&&!remix)continue;
  int a[8]={row[0],row[1],0,0,0,0,0,255};
  const int n=a[0]>a[1]?7:5;
  for(int j=1;j<n;j++)a[j+1]=((n-j)*a[0]+j*a[1])/n;
  uint64_t bits=0;memcpy(&bits,row+2,6);
  unsigned char v[16];int peak=0,low=255;
  for(int j=0;j<16;j++){
   int u=x+(j&3),t=y+(j>>2);
   // Tile UVs are inset by up to .016. Cover both taps of the bilinear
   // footprint there, then feather inward instead of cutting a new line.
   const int inset=std::min(std::min(u,t),mask-std::max(u,t));
   int h=a[(bits>>(3*j))&7];
   if(inset<margin)h=0;
   else if(inset<2*margin-1)h=h*(inset-margin+1)/margin;
   v[j]=BYTE(h);peak=std::max(peak,h);low=std::min(low,h);
  }
  if(edge){ // BC3 endpoint 1 = exact zero. Retain all eight steps in the remaining footprint.
   bits=0;
   if(peak)for(int j=0;j<16;j++){
    int q=(7*v[j]+peak/2)/peak;
    bits|=uint64_t(q==7?0:q==0?1:8-q)<<(3*j);
    // Use the decoded value for emission too. Quantisation can take the
    // faintest sample to zero even one block in from the transparent rim.
    v[j]=BYTE(q*peak/7);low=std::min(low,int(v[j]));
   }
   row[0]=BYTE(peak);row[1]=0;memcpy(row+2,&bits,6);
  }
  if(remix){
   // Remix can add emission independently of opacity. Bake coverage into the colour
   // of the same BC3 block, including the exact black at every transparent edge.
   auto grey=[](int a){int g=int(sqrtf(float(a)*255)+.5f);return WORD(((g>>3)<<11)|((g>>2)<<5)|(g>>3));};
   WORD c[2]={grey(peak),grey(low)};DWORD index=0;
   if(peak>low)for(int j=0;j<16;j++){
    int q=(3*(v[j]-low)+(peak-low)/2)/(peak-low);
    index|=DWORD(q==3?0:q==0?1:4-q)<<(2*j);
   }
   memcpy(row+8,c,4);memcpy(row+12,&index,4);
  }
 }
}
}
