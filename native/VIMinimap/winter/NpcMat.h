// Better material for the people of the street, FusionFix side. The game's own pixel shader stays: its colours, blood, bullet holes, fading and (official
// 5.1.2) its depth. Into a copy of it go a few instructions of ours, at two places that skin, clothes and hair have in common, in the game's files and in 5.1.2:
//   A  behind "cmp rN.xy, ...", where the normal has been unpacked and the colour is still the plain picture: fine relief, its tone and shine, dirt in folds, wet.
//   B  before "mul oC0.xyz, rC, c66.x": the soft light on fibres seen from the side, and the light that shines through ears and nose.
// Not found = nothing is changed for that shader (splice gives nothing back) and the person keeps the game's material.
// Samplers s3 mask, s6 and s7 the two surfaces of the piece. Constants c176..c183: looked for in all 1731 pixel shaders of the game and of 5.1.2, nobody uses them.
#pragma once
#include <vector>
#include <cstring>
#include <cstdlib>
namespace NpcMat {
constexpr int FIRSTC=176;
// a: how often the surface repeats per unit of uv (x, y), depth of its relief, strength of its tone. b: the same for the second surface. Mask r: 1 = a, 0 = b.
struct Look{float a[4]={20,20,.10f,.5f},b[4]={20,20,.10f,.5f},shine[4]={0,0,0,0},through[4]={0,0,0,0},half[4]={.5f,1,2,-9},wet[4]={1.05f*255/230,-.6f,.4f,0},sun[4]={0,0,1,0},band[4]={0,0,0,0};};      // shine: how much the surface's own shine counts (x a, y b), z fibres a, w fibres b; through rgb: colour of light through thin skin, w 1 = the first surface is skin, 2 = both are; half: numbers the code needs (one instruction may read one constant only); wet: x how dark (1.164 = dry), w how shiny, yz where the light through skin starts; sun: towards the sun; band: tint where sunlight ends on skin and (w) how far skin takes light round the corner, all 0 at night
// Skin in the sun, the same numbers for the game and the lab; sun 0 (night, shadow of clouds) .. 1.
static void skin(Look& l,float sun){l.through[0]=1.9f*sun;l.through[1]=.42f*sun;l.through[2]=.18f*sun;l.through[3]=1;l.band[0]=.075f*sun;l.band[1]=.014f*sun;l.band[2]=0;l.band[3]=.06f*sun;}
// Only a real sun shines through skin. Under a grey sky the game still has a weak sun, and jaw, mouth and ears went orange round a grey face (Snow1204, Deezy: "terrible").
static float clear(float k){const float t=k<.45f?0.f:k>.95f?1.f:(k-.45f)*2;return t*t*(3-2*t);}
// ---- a very small assembler: "mad r24.xy, r25, c176.z, r1" (one instruction a line, C N S = registers of the shader at hand)
struct Regs{int C=-1,N=-1,S=-1;};
static bool take(const char*& p,const Regs& g,bool dst,DWORD& o){
 while(*p==' '||*p==',')p++;bool neg=false;if(*p=='-'){neg=true;p++;}int type=0,num=0;const char k=*p++;
 if(k=='C')num=g.C;else if(k=='N')num=g.N;else if(k=='S')num=g.S;
 else{if(k=='r')type=0;else if(k=='v')type=1;else if(k=='c')type=2;else if(k=='s')type=10;else return false;num=int(strtol(p,const_cast<char**>(&p),10));}
 if(num<0)return false;int c[4],n=0;if(*p=='.'){p++;while(n<4&&(*p=='x'||*p=='y'||*p=='z'||*p=='w'))c[n++]=*p=='w'?3:*p-'x',p++;}
 o=0x80000000u|(DWORD(type&7)<<28)|(DWORD(type&0x18)<<8)|DWORD(num);
 if(dst){DWORD m=0;for(int i=0;i<n;i++)m|=1u<<c[i];o|=(n?m:15u)<<16;return true;}
 if(!n){for(;n<4;n++)c[n]=n;}for(int i=n;i<4;i++)c[i]=c[n-1];for(int i=0;i<4;i++)o|=DWORD(c[i])<<(16+2*i);if(neg)o|=1u<<24;return true;
}
static bool put(std::vector<DWORD>& out,const char* text,const Regs& g){
 static const struct{const char* n;int op,args;}ops[]={{"mov",1,1},{"add",2,2},{"mad",4,3},{"mul",5,2},{"rcp",6,1},{"rsq",7,1},{"dp3",8,2},{"min",10,2},{"max",11,2},{"lrp",18,3},{"frc",19,1},{"nrm",36,1},{"texld",66,2},{"cmp",88,3},{"crs",33,2},{"dsx",91,1},{"dsy",92,1}};
 for(const char* p=text;*p;){while(*p=='\n'||*p==' ')p++;if(!*p)break;char w[8]={};int n=0;while(*p>='a'&&*p<='z'||*p>='0'&&*p<='9'){if(n<7)w[n++]=*p;p++;}bool sat=false;if(!strncmp(p,"_sat",4)){sat=true;p+=4;}
  int k=-1;for(int i=0;i<int(sizeof ops/sizeof*ops);i++)if(!strcmp(ops[i].n,w))k=i;if(k<0)return false;
  out.push_back(DWORD(ops[k].op)|(DWORD(ops[k].args+1)<<24));DWORD t;if(!take(p,g,true,t))return false;out.push_back(t|(sat?1u<<20:0));
  for(int i=0;i<ops[k].args;i++){if(!take(p,g,false,t))return false;out.push_back(t);}
  while(*p&&*p!='\n')p++;}
 return true;
}
static const char* atPicture=
 "texld r30, v0, s3\n"                  // r: which surface, g: how much of it, b: how thin, a: shade in folds
 "mul r25.xy, v0, c176\n" "texld r25, r25, s6\n"        // xy relief, z tone, w shine
 "mul r26.xy, v0, c177\n" "texld r26, r26, s7\n"
 "add r27, r25, -c180.x\n" "add r28, r26, -c180.x\n"
 "mul r27.xy, r27, c176.z\n" "mul r28.xy, r28, c177.z\n"
 "mul r27.z, r27, c176.w\n" "mul r28.z, r28, c177.w\n"
 "mul r27.w, r27, c178.x\n" "mul r28.w, r28, c178.y\n"
 "lrp r29, r30.x, r27, r28\n"
 "mul r29, r29, r30.y\n"
 // On skin the fine relief goes where it would only be grain: seen from the side, and where the sunlight ends (there every pore was a dark dot: "sand"). G = the surface without its picture
 "dsx r25.xyz, v5\n" "dsy r26.xyz, v5\n" "crs r27.xyz, r25, r26\n" "nrm r25.xyz, r27\n" "add r26.xyz, c15, -v5\n" "nrm r27.xyz, r26\n"
 "dp3 r26.x, r25, r27\n" "dp3 r26.y, r25, c182\n" "mul r26.z, r26.x, r26.x\n" "mul r26.y, r26.y, r26.x\n" "rsq r26.w, r26.z\n" "mul r26.y, r26.y, r26.w\n"      // y: towards the sun, z: towards us, squared
 "mad_sat r26.z, r26.z, c184.x, c184.y\n" "mad r26.y, r26.y, c184.z, c184.w\n" "mul r26.y, r26.y, r26.y\n" "add_sat r26.y, c180.y, -r26.y\n" "mad r26.y, -r26.y, c185.x, c185.y\n" "mul r26.z, r26.z, r26.y\n"
 "add r26.x, r30.x, c179.w\n" "add_sat r26.x, r26.x, -c180.y\n" "lrp r27.x, r26.x, r26.z, c180.y\n" "mul r29.xy, r29, r27.x\n"
 // lines of the forehead (on heads the shade in folds marks only them) get deeper when the brows go up or together. c186: x how much, y and z what the mark is
 "add r26.w, c186.y, -r30.w\n" "mul_sat r26.w, r26.w, c186.z\n" "mad r26.w, r26.w, c186.x, c186.w\n" "mul N.xy, N, r26.w\n"
 "add N.xy, N, r29\n"
 "mad r24.x, r29.z, c180.z, c180.y\n"         // 1 + 2 x tone
 "mul r24.x, r24.x, r30.w\n"
 "mul r24.x, r24.x, c181.x\n"                 // folds (their 230 is 1) and wet cloth, which is darker
 "mad r24.y, v4.x, c180.x, c180.x\n" "mul r24.x, r24.x, r24.y\n"      // half of the shade of the corners also on the cloth itself: sunlight does not reach the bottom of a fold either
 "mul C.xyz, C, r24.x\n"
 "mad r24.z, r29.w, c180.z, c180.x\n" "max r24.z, r24.z, c181.w\n"      // leather shines several times as much as the game has it
 "mul r24.z, r24.z, c180.z\n"
 "mul S.x, S.x, r24.z\n"
 "add S.x, S.x, c181.w\n";                    // and shines
static const char* atEnd=
 "nrm r24.xyz, N\n" "add r25.xyz, c15, -v5\n" "nrm r26.xyz, r25\n"
 "dp3_sat r25.x, r24, r26\n" "add r25.x, c180.y, -r25.x\n" "mul r25.x, r25.x, r25.x\n"
 "lrp r25.y, r30.x, c178.z, c178.w\n" "mul r25.y, r25.y, r30.y\n"
 "mad r25.x, r25.x, r25.y, c180.y\n"
 "dp3 r25.w, r24, c182\n" "add r26.w, r30.x, c179.w\n" "add_sat r26.w, r26.w, -c180.y\n" "mul r26.w, r26.w, r30.y\n"      // r26.w: this is skin
 "mad_sat r25.z, r25.w, c181.y, c181.z\n" "mul r25.z, r25.z, r30.z\n"                      // thin and against the sun
 "mul r27.w, r25.w, r25.w\n" "mad_sat r27.w, r27.w, c180.w, c180.y\n" "mul r27.w, r27.w, r26.w\n"      // where sunlight ends on skin it goes red first
 "mul r27.xyz, r25.z, c179\n" "mad r27.xyz, r27.w, c183, r27\n" "mul r27.xyz, r27, C\n"
 "mad C.xyz, C, r25.x, r27\n"
 "mul r25.z, r25.z, c180.z\n"                 // light through an ear: the game lights this pixel as if it looked at the sun, its own shadows stay
 "mad r25.z, r26.w, c183.w, r25.z\n"         // and skin takes light a little round the corner
 "mad N.xyz, c182, r25.z, r24\n"
 "dp3 N.w, N, N\n" "rsq N.w, N.w\n";
static inline int num(DWORD t){return int(t&0x7ff);}
static inline int kind(DWORD t){return int(((t>>28)&7)|((t>>8)&0x18));}
static std::vector<DWORD> splice(const std::vector<DWORD>& d){
 const std::vector<DWORD> no;if(d.size()<40||d[0]!=0xffff0300)return no;Regs g;size_t body=0,a=0,b=0;int bump=-1,n=int(d.size());bool unit=false,seen5=false;
 for(int i=1;i<n;){
  const DWORD t=d[i],op=t&0xffff;if(op==0xffff)break;if(op==0xfffe){i+=1+((t>>16)&0x7fff);continue;}const int len=(t>>24)&15;if(i+len>=n)return no;
  if(op==31){const DWORD r=d[i+2];if(kind(r)==1&&num(r)==5)seen5=true;if(kind(r)==10&&(num(r)==3||num(r)==6||num(r)==7))return no;}
  else if(op!=81){
   if(!body)body=i;
   for(int k=1;k<=len;k++)if(d[i+k]>>31){const int ty=kind(d[i+k]),q=num(d[i+k]);if(ty==0&&q>=24)return no;if(ty==2&&q>=FIRSTC&&q<FIRSTC+11)return no;}
   if(op==66&&len==3){const int s=num(d[i+3]);if(s==0&&g.C<0)g.C=num(d[i+1]);else if(s==4)bump=num(d[i+1]);}
   else if(op==5&&len==3&&g.S<0&&kind(d[i+3])==2&&(d[i+1]&0xf0000)==0x10000&&g.C>=0&&bump<0&&a==0)g.S=num(d[i+1]);        // the first "mul rS.x, ..., constant": how much it shines
   else if(op==88&&len==4&&bump>=0&&!a&&num(d[i+1])==bump&&kind(d[i+1])==0&&(d[i+1]&0xf0000)==0x30000){g.N=bump;a=i+1+len;}
   if(a&&!b&&kind(d[i+1])==0&&num(d[i+1])==g.N&&(d[i+1]&0x80000))unit=op==7;        // N.w must still be 1/length at B
   if(a&&!b&&op==5&&kind(d[i+1])==8&&num(d[i+1])==0&&(d[i+1]&0xf0000)==0x70000&&num(d[i+2])==g.C&&kind(d[i+2])==0)b=i;
  }
  i+=1+len;
 }
 if(!body||!a||!b||g.C<0||g.N<0||g.S<0||!seen5||!unit)return no;
 std::vector<DWORD> o(d.begin(),d.begin()+body);for(int s:{3,6,7}){o.push_back(31|(2u<<24));o.push_back(0x90000000u);o.push_back(0xA00F0800u|DWORD(s));}
 static const float own_[2][4]={{3.1f,-.12f,4,-1},{.70f,1,0,0}};for(int k=0;k<2;k++){o.push_back(81|(5u<<24));o.push_back(0xA00F0000u|DWORD(FIRSTC+8+k));for(float q:own_[k]){DWORD w;memcpy(&w,&q,4);o.push_back(w);}}      // c184, c185: numbers of this copy only
 o.insert(o.end(),d.begin()+body,d.begin()+a);if(!put(o,atPicture,g))return no;
 o.insert(o.end(),d.begin()+a,d.begin()+b);if(!put(o,atEnd,g))return no;
 o.insert(o.end(),d.begin()+b,d.end());return o;
}
}
