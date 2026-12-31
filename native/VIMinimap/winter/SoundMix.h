// The mixer of the winter sounds: real recordings only (VIWinter\winter_sounds.bin, authors in winter_sounds.txt). Knows nothing of the game, so that
// tools\winter\sound\mixlab.cpp renders whole street scenes with this very code. 44.1 kHz stereo, ten milliseconds a block.
namespace Hear {
constexpr int HZ=44100,N=441;
struct Clip{char group[12];UINT rate,n,at,bytes;BYTE ch,coded,take,zero;};
enum Group{DEEP_WALK,DEEP_RUN,PACKED_WALK,PACKED_RUN,FRESH_WALK,FRESH_RUN,WET_WALK,WET_RUN,GRIT_WALK,GRIT_RUN,LAND,THUD,RUSH,SHOVEL,GROUPS};
static const char* const NAMES[GROUPS]={"deep_walk","deep_run","packed_walk","packed_run","fresh_walk","fresh_run","wet_walk","wet_run","grit_walk","grit_run","land","thud","rush","shovel"};
// decibels on top of the common level: deep snow swallows, a crust is loud
static const float TRIM[GROUPS]={-1,1,0,2,-.5f,1.5f,-.5f,1.5f,-4,-2,3,-2,0,4};
enum Bed{SNOW,ROAD,SLUSH,SPIN,CALM,STORM,BEDS};
static const char* const LOOPS[BEDS][2]={{"snow_a","snow_b"},{"road_a","road_a"},{"slush_a","slush_a"},{"spin_a","spin_a"},{"calm_a","calm_b"},{"storm_a","storm_b"}};
static float db(float v){return powf(10.f,v*.05f);}
static float clamp(float v,float a,float b){return v<a?a:v>b?b:v;}
static float ramp(float v,float a,float b){v=clamp((v-a)/(b-a),0,1);return v*v*(3-2*v);}
// what the long sounds follow: snow under the driven tyres (m), speed and slip (m/s), share of slush, gust and blizzard 0..1, roof overhead, in a car, volume, indoors, tall walls around 0..1
struct Beds{float depth,v,slip,slush,gust,bliz,roof,car,volume,in,walls;};
// Second listening (run Snow1262, the real sound recorded): the street is at -42 at any time, steps at -45 were hardly there. Now walking about -40, running -37;
// tyres eight to ten under the engine (-22 to -26), slush was 26 under it.
// Set from the game's own mix (run Snow1090, tools\winter\sound\levels.py): its step on asphalt lifts 125 ms of sound to about -45 LUFS walking and
// -42 running, the street is at -39 to -42. At volume 50 our steps lie there too; the first try was twenty decibels louder.
// Tyres: about nine decibels under the engine (it is at -27 to -30, run Snow1093). Blizzard: about five over the street.
static const float LEVEL[BEDS]={.52f,.58f,.60f,.50f,.24f,.46f};static const float STEPS=.125f;
struct Head{                                                   // reads one coded loop, two blocks of it unpacked at a time
 const Clip* c=nullptr;const BYTE* d=nullptr;double pos=0;int tag[2]={-1,-1};short w[2][2][256];
 void unpack(int b){
  static const signed char IDX[8]={-1,-1,-1,-1,2,4,6,8};static const short STEP[89]={7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767};
  const BYTE* p=d+b*132*c->ch;for(int k=0;k<c->ch;k++,p+=132){int v=*(const short*)p,i=p[2]>88?88:p[2];short* o=w[b&1][k];
   for(int j=0;j<256;j++){const int m=p[4+(j>>1)]>>((j&1)*4)&15,q=STEP[i];int e=q>>3;if(m&4)e+=q;if(m&2)e+=q>>1;if(m&1)e+=q>>2;v+=m&8?-e:e;v=v<-32768?-32768:v>32767?32767:v;i+=IDX[m&7];i=i<0?0:i>88?88:i;o[j]=short(v);}}
  tag[b&1]=b;}
 float get(int k,int i){const int n=int(c->n);if(i<0)i+=n;else if(i>=n)i-=n;const int b=i>>8;if(tag[b&1]!=b)unpack(b);return w[b&1][k][i&255];}
 void step(double r){pos+=r;if(pos>=c->n)pos-=c->n;}
 float read(int k){const int i=int(pos);const float t=float(pos-i),a=get(k,i-1),b=get(k,i),e=get(k,i+1),f=get(k,i+2);      // four points, so nothing rings above the loop's own band
  return b+.5f*t*(e-a+t*(2*a-5*b+4*e-f+t*(3*(b-e)+f-a)));}
};
struct Voice{const short* d;UINT n;float at,rate,l,r,k,y1,y2;int wait;};
// A street between tall houses answers a step once, dully and shortly: snow takes the rest. Four delays that feed each other; in the open nothing goes in.
struct Street{
 static constexpr int LEN=4096;float line[4][LEN]={},damp[4]={},in=0;int at=0;float amount=0,tail=0;
 void run(const float* send,float* mix,float goal){
  static const int D[4]={1481,1873,2287,2791};static const float G[4]={.60f,.53f,.45f,.38f};amount+=(goal-amount)*.02f;if(amount<.01f&&tail<1){return;}float top=0;
  for(int i=0;i<N;i++){in+=.26f*(.22f*send[i]*amount-in);float v[4];for(int k=0;k<4;k++){const float x=line[k][(at-D[k])&(LEN-1)];damp[k]+=.24f*(x-damp[k]);v[k]=damp[k]*G[k];}
   const float s=.5f*(v[0]+v[1]+v[2]+v[3]);for(int k=0;k<4;k++){line[k][at]=in+(s-v[k]);top=std::max(top,fabsf(v[k]));}
   mix[2*i]+=v[0]+.5f*v[2]-.35f*v[3];mix[2*i+1]+=v[1]+.5f*v[3]-.35f*v[2];at=(at+1)&(LEN-1);}
  tail=top;}
};
struct Mixer{
 std::vector<BYTE> file;const Clip* clips=nullptr;UINT count=0;const Clip* take[GROUPS][24]={};int takes[GROUPS]={},last[GROUPS][3];
 Head head[BEDS][2];float want[BEDS]={},have[BEDS]={},pace[BEDS],rate[BEDS],cut[BEDS],cutNow[BEDS],low[BEDS][2]={};
 std::vector<Voice> voices;Street street;float walls=0,drift[BEDS]={};float master=0,gain=0,limit=1,ahead[2*N]={},peakSeen=0;UINT seed=2463534242u;int peakVoices=0;
 Mixer(){for(int b=0;b<BEDS;b++){pace[b]=rate[b]=1;cut[b]=cutNow[b]=9000;}memset(last,-1,sizeof last);voices.reserve(24);}
 float rnd(){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return float(seed&0xffffff)/16777216.f;}
 bool open(std::vector<BYTE>&& f){
  file.swap(f);if(file.size()<12||memcmp(file.data(),"IV6S",4)||*(const UINT*)&file[4]!=1)return false;count=*(const UINT*)&file[8];if(count>400||12+size_t(count)*sizeof(Clip)>file.size())return false;clips=(const Clip*)&file[12];
  for(UINT i=0;i<count;i++){const Clip& c=clips[i];if(!c.n||c.ch<1||c.ch>2||size_t(c.at)+c.bytes>file.size()||(c.coded?c.n%256||c.bytes<c.n/256*132*c.ch:c.bytes<c.n*2+4||c.ch!=1))return false;
   if(!c.coded)for(int g=0;g<GROUPS;g++)if(!strncmp(c.group,NAMES[g],12)&&takes[g]<24)take[g][takes[g]++]=&c;}
  for(int b=0;b<BEDS;b++)for(int k=0;k<2;k++)for(UINT i=0;i<count;i++)if(clips[i].coded&&!strncmp(clips[i].group,LOOPS[b][k],12)){Head& h=head[b][k];h.c=&clips[i];h.d=&file[clips[i].at];h.pos=k?clips[i].n*.47:0;}
  for(int b=0;b<BEDS;b++)if(!head[b][0].c||!head[b][1].c)return false;for(int g=0;g<GROUPS;g++)if(!takes[g])return false;return true;}
 // One sound. r = metres to the ear, pan -1 .. 1, hidden 0 .. 1 behind a wall, wait in seconds. Never one of the last three takes again.
 // own = the walker's place in the recording: the takes of a group follow each other as they were walked, left, right, left; now and then the walker jumps to another stretch.
 bool shot(int g,float level,float r,float pan,float hidden,float pitch=1,float wait=0,int* own=nullptr){
  if(g<0||g>=GROUPS||voices.size()>=20)return false;const float far_=1.77f/(1+r*r*.0625f),v=STEPS*level*far_*db(TRIM[g]+2.4f*rnd()-1.2f)*(1-.6f*hidden);if(v<.0004f)return false;
  int t=0;const bool walk=own&&takes[g]>7;for(int i=0;i<12;i++){t=int(rnd()*takes[g]);if(walk&&*own>=0&&!i&&rnd()>.16f)t=(*own+1)%takes[g];else if(walk&&*own>=0&&((t-*own)&1)==0)t=(t+1)%takes[g];if(t!=last[g][0]&&(takes[g]<4||t!=last[g][1])&&(takes[g]<6||t!=last[g][2]))break;}last[g][2]=last[g][1];last[g][1]=last[g][0];last[g][0]=t;if(own)*own=t;
  const Clip& c=*take[g][t];const float hz=clamp(17000/(1+r*r*.012f),1500,17000)*(1-hidden)+900*hidden;Voice q;q.d=(const short*)&file[c.at];q.n=c.n;q.at=0;q.rate=c.rate/float(HZ)*pitch*(walk?.985f+.03f*rnd():.965f+.07f*rnd());
  q.l=v*sqrtf(1-.62f*pan);q.r=v*sqrtf(1+.62f*pan);q.k=1-expf(-6.2831853f*hz/HZ);q.y1=q.y2=0;q.wait=int(wait*HZ);voices.push_back(q);peakVoices=std::max(peakVoices,int(voices.size()));return true;}
 void beds(const Beds& w){
  const float bed=ramp(w.depth,.0015f,.018f),wet=ramp(w.slush,.25f,.75f),fast=ramp(w.v,5,14),roof=1-.6f*w.roof,b=ramp(w.bliz,.05f,.8f),shut=w.car>.5f?.62f:1.f;master=w.in>.5f?0:w.volume;
  want[SNOW]=bed*(1-.8f*wet)*ramp(w.v,.3f,4)*(1-.65f*fast);pace[SNOW]=.82f+.30f*clamp(w.v/11,0,1);cut[SNOW]=5200;
  want[ROAD]=bed*(1-.8f*wet)*fast;pace[ROAD]=.84f+.26f*clamp((w.v-6)/18,0,1);cut[ROAD]=4600+1500*fast;
  want[SLUSH]=ramp(w.depth,.0008f,.008f)*wet*ramp(w.v,.8f,10);pace[SLUSH]=.80f+.30f*clamp(w.v/18,0,1);cut[SLUSH]=7000;
  want[SPIN]=ramp(w.depth,.004f,.05f)*ramp(w.slip,1.4f,7);pace[SPIN]=.86f+.24f*clamp(w.slip/14,0,1);cut[SPIN]=5200;
  want[CALM]=.55f*ramp(w.gust,.1f,1)*(1-b)*roof*shut;cut[CALM]=1500;
  want[STORM]=b*(.34f+.72f*w.gust*w.gust)*roof*shut;pace[STORM]=.97f+.06f*w.gust;cut[STORM]=(900+3600*w.gust*b)*(w.car>.5f?.45f:1)*(1-.5f*w.roof);
  for(int k=0;k<BEDS;k++)want[k]*=LEVEL[k];walls=w.in>.5f||w.car>.5f?0:clamp(w.walls,0,1);}
 // on = false: everything goes down within a tenth of a second
 bool render(short* pcm,bool on){
  float mix[2*N]={},send[N]={};const float goal=on?master:0,from=gain;gain+=(goal-gain)*.18f;if(goal==0&&gain<.0004f)gain=0;if(!on&&gain==0)voices.clear();bool any=false;
  for(size_t s=0;s<voices.size();){Voice& q=voices[s];const float end=float(q.n-1);int i=0;any=true;if(q.wait>0){const int w=std::min(q.wait,N);q.wait-=w;i=w;}
   for(;i<N&&q.at<end;i++,q.at+=q.rate){const int k=int(q.at);const float t=q.at-k,y=(q.d[k]+(q.d[k+1]-q.d[k])*t);q.y1+=q.k*(y-q.y1);q.y2+=q.k*(q.y1-q.y2);mix[2*i]+=q.y2*q.l;mix[2*i+1]+=q.y2*q.r;send[i]+=q.y2*(q.l+q.r);}
   if(q.at>=end){voices[s]=voices.back();voices.pop_back();}else s++;}
  street.run(send,mix,walls);any|=street.tail>1;
  for(int b=0;b<BEDS;b++){const bool wind=b>=CALM;const float a=have[b],up=wind?.012f:.045f,down=wind?.008f:.028f;have[b]+=(want[b]-have[b])*(want[b]>have[b]?up:down);rate[b]+=(pace[b]-rate[b])*.05f;cutNow[b]+=(cut[b]-cutNow[b])*.05f;
   if(want[b]<=0&&have[b]<.0006f){have[b]=0;if(a<=0){low[b][0]=low[b][1]=0;continue;}}any=true;const float k=1-expf(-6.2831853f*cutNow[b]/HZ);float bed[2*N]={};
   // the two readers of a wind come and go against each other, each in its own slow time: no place where the ear finds the loop again
   if(wind)drift[b]+=N/float(HZ);const float s1=wind?1+.42f*sinf(drift[b]*.271f)*sinf(drift[b]*.113f+1):1,s2=wind?1-.42f*sinf(drift[b]*.193f+2)*sinf(drift[b]*.087f):1;
   for(int h=0;h<2;h++){Head& q=head[b][h];const double r=q.c->rate/double(HZ)*rate[b]*(h?1.031:1.);const bool two=q.c->ch==2;
    for(int i=0;i<N;i++,q.step(r)){const float s=h?s2:s1,x=q.read(0)*s,y=two?q.read(1)*s:x;bed[2*i]+=two||!h?x:.62f*x;bed[2*i+1]+=two||h?y:.62f*y;}}      // one channel: the two readers sit left and right of the car
   for(int i=0;i<N;i++){const float g=(a+(have[b]-a)*i/N)*.7071f;for(int c=0;c<2;c++){low[b][c]+=k*(bed[2*i+c]-low[b][c]);mix[2*i+c]+=low[b][c]*g;}}}
  // the limiter looks one block ahead and only ever touches an accident
  float top=1;for(int i=0;i<N;i++){const float g=(from+(gain-from)*i/N)/32768.f;mix[2*i]*=g;mix[2*i+1]*=g;top=std::max(top,std::max(fabsf(mix[2*i]),fabsf(mix[2*i+1]))/.85f);}
  static_assert(N==441,"block");const float next=std::min(std::min(1.f,limit+.02f),1/top),was=limit;limit=next;
  for(int i=0;i<N;i++){const float g=was+(std::min(next,was)-was)*std::min(1.f,i/220.f)+std::max(0.f,next-was)*i/N;for(int c=0;c<2;c++){const float v=clamp(ahead[2*i+c]*g,-.98f,.98f);peakSeen=std::max(peakSeen,fabsf(v));pcm[2*i+c]=short(v*32767+(rnd()-rnd())*.7f);ahead[2*i+c]=mix[2*i+c];}}
  return any||gain>0;}
};
}
