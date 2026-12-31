// Make one continuous cushion for a pair of triangles forming a shelf.
// Every sample uses the actual four corners, including the fall of a tread.
// Ordering follows the CCW support. The rear edge can be a wall.
static bool cushion(Mesh& b,const Strip& s,P origin,const P* rim,int kind,bool fine){
 if(s.faces!=2||s.to-s.from+s.last-s.wall!=8)return false;
 P a[4],z[4];bool wall[4];int count=0;
 for(int it=0;it<2;it++){
  for(int i=it?s.wall:s.from;i<(it?s.last:s.to);i+=2){
   wall[count]=it!=0;a[count]=rim[i];z[count++]=rim[i+1];
  }
 }
 int longest=0;
 for(int j=1;j<4;j++)if((z[j]-a[j]).len()>(z[longest]-a[longest]).len())longest=j;
 int edge[4]={longest};
 for(int j=1;j<4;j++){
  int k=0;while(k<4&&pointKey(a[k])!=pointKey(z[edge[j-1]]))k++;
  if(k==4)return false;edge[j]=k;
 }
 if(pointKey(z[edge[3]])!=pointKey(a[longest]))return false;
 if(wall[edge[0]]&&!wall[edge[2]]){std::swap(edge[0],edge[2]);std::swap(edge[1],edge[3]);}
 const P p=a[edge[0]],u=a[edge[1]]-p,v=a[edge[3]]-p,error=a[edge[2]]-p-u-v;
 const float L=u.len(),W=v.len();
 if(W<.014f||W>1.35f||L<.06f||error.len()>.06f*W||fabsf(error.z)>.009f||
    fabsf(u.dot(v))>.14f*L*W||u.cross(v).z<.80f*L*W)return false;
 const bool rail=kind==2||W<.085f,stair=kind==1||(!rail&&W<.42f&&L<3.6f);
 const bool rear=wall[edge[2]],front=wall[edge[0]];
 const P o=p+origin;
 // Weather and building location set the drift. A different seed at each
 // floor prevents a stack of identical window sills.
 const float seed=Snow::noise(.75f*o.x+o.z*1.73f,.64f*o.y-o.z*.47f);
 const bool top=!rail&&!stair&&!rear;                     // a parapet or a wall: both sides free, longer than any sill
 const float limit=rail?.014f:stair?.057f:top?.150f:.116f;
 const float high=std::min(limit,std::min(W*(rail?.28f:top?.62f:.33f),(top?.085f:.045f)+.054f*seed)*deep);
 const int steps=fine?std::max(4,std::min(12,3+int(L/.42f))):3;
 const int cross=fine&&!rail?5:2;
 // One round front, then level or a little up to the wall. A lobe with a bank behind it had a dip between them: bands of light and shade like stacked plates.
 const bool back=rear&&!front,fore=front&&!rear;
 static const float bed[6]={0,.06f,.20f,.45f,.75f,1},both[6]={0,.12f,.34f,.66f,.88f,1};
 const float tail=std::min(.21f,std::max(.026f,.53f*W)/L);
 const int gap=rail&&steps>=6?2+int(seed*(steps-4)):-3;
 Vtx prev[6];
 for(int i=0;i<=steps;i++){
  const float t=i==0?0:i==steps?1:tail+(1-2*tail)*(i-1)/(steps-2);
  const P q=o+u*t;
  const float patch=Snow::noise(q.x*3.4f+o.z,q.y*3.4f-o.z);
  const float roll=.58f+.27f*seed+.30f*patch;
  const float bank=1+.28f*Snow::noise(q.x*1.6f,q.y*1.6f+o.z);
  Vtx now[6];
  for(int j=0;j<=cross;j++){
   const float y=rail?float(j)/cross:cross==2?(j==1?back?.30f:fore?.70f:.5f:float(j)/2):back?bed[j]:fore?1-bed[cross-j]:both[j];
   const float chip=Snow::noise(q.x*21+o.z+3*y,q.y*18-o.z+7*y);
   const float end=(i==0||i==steps)?.13f+.65f*chip:.06f*chip;
   float x=t+(1-2*t)*tail*end;
   const float nick=rail?.12f:.034f;
   float f=y+(1-2*y)*nick*chip;
   if((rear&&j==cross)||(front&&j==0))f=y;
   else if(!rail&&(j==0||j==cross))f=y;      // flush with the edge of the stone: set back by millimetres it left a dashed line of bare stone in front
   P at=p+u*x+v*f+error*(x*f);
   const float lobe=sqrtf(std::max(0.f,4*y*(1-y)));
   float h=high*roll*(.07f+.93f*lobe);
   if(!rail&&(back||fore)){const float in=back?y:1-y,q9=1-std::min(1.f,in/.42f);h=high*(.62f+.27f*seed+.20f*patch)*(.07f+.93f*sqrtf(std::max(0.f,1-q9*q9)))*(1+.16f*in*in*bank);}
   else{if(rear)h=std::max(h,high*roll*y*y*bank);if(front)h=std::max(h,high*roll*(1-y)*(1-y)*bank);}
   if(i==0||i==steps||i==gap||i==gap+1)h=.001f+.002f*chip;
   // Slump at a free rim stays within the supporting edge's 2 cm envelope.
   if(!rail&&j==0&&!front){at=at-v*(std::min(.008f,.13f*high)*chip/W);h*=.55f;}
   // Store two independent boundary flags in the temporary mesh alpha.
   const unsigned cuts=((i==0||i==steps||i==gap||i==gap+1)?1u:0u)|
                       (((!front&&j==0)||(!rear&&j==cross))?2u:0u);
   at.z+=h;now[j]={at,0xffffffffu^(cuts<<24),0,0};
   if(i&&j&&i!=gap+1)b.insert(b.end(),{prev[j-1],now[j-1],prev[j],prev[j],now[j-1],now[j]});
  }
  for(int j=0;j<=cross;j++)prev[j]=now[j];
 }
 return true;
}
