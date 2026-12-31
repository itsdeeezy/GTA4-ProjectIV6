#pragma once
// The lamps round the plaza that light what the game draws itself: people, walls, poles, flags, shop fronts. One list for both renderers:
// on FusionFix the script puts them up as lights of the game (Plaza.cs), Remix gets them as small glowing balls (Norway.h). What we draw
// ourselves has the ones near it baked in (tools/winter/rink/lights.json).
namespace Torches {
struct Lamp{float x,y,z,r,g,b,power,range;int kind;float bare;};          // kind 0 floods and tree (Remix has its own), 1 the rest; bare: the power Remix gets
// Snow under a lamp takes four times what a coat takes. What stands a metre or two over snow has to be weak, or the snow goes flat and yellow:
// about 2 at the snow is a bright patch, 3 is white.
static std::vector<Lamp> all;
static const std::vector<Lamp>& list(){
 if(!all.empty())return all;auto put=[](float x,float y,float z,float r,float g,float b,float p,float w,int k=1,float bare=0){all.push_back({x,y,z,r,g,b,p,w,k,bare>0?bare:p});};
 put(-125.5f,466.f,14.2f,255,206,136,14,11.6f,0);put(-115.5f,466.5f,14.2f,142,186,255,14,11.6f,0);put(-125.5f,476.5f,14.2f,255,210,146,13,11.6f,0);put(-115.5f,476.5f,14.2f,156,176,255,14,11.6f,0);      // amber at the statue, blue towards the stairs, as over the real ice
 for(auto& q:{P{-120.8f,470.9f,11.2f},P{-131.2f,470.9f,11.f},P{-110.4f,470.9f,11.f},P{-120.8f,460.2f,11.f},P{-120.8f,481.6f,11.f}})put(q.x,q.y,q.z,q.x<-128?255.f:q.x>-113?190.f:226.f,q.x<-128?226.f:q.x>-113?212.f:226.f,q.x<-128?184.f:250.f,q.x>-130&&q.x<-112&&q.y>462&&q.y<480?6.5f:3.4f,q.x>-130&&q.x<-112&&q.y>462&&q.y<480?11.5f:8.5f,0);           // what the bright ice throws back at people
 put(-140.2f,472.f,19.5f,255,226,196,3.6f,22,0);                                                                      // the tree
 for(float x:{-137.6f,-130.6f,-123.6f,-116.6f,-109.6f})put(x,460.5f,12.7f,255,198,132,3.2f,7.f,0);                  // down the south wall of the court
 for(float x:{-138.6f,-133.4f,-109.4f})put(x,486.5f,12.7f,255,198,132,3.2f,7.f,0);                                  // the north wall left and right of the café
 for(float x:{-126.4f,-121.1f,-115.8f})put(x,486.2f,10.9f,255,204,142,4.4f,6.4f,1,12.f);                                 // out of the café's windows and under its awnings
 put(-105.9f,462.2f,12.6f,255,200,136,2.8f,7.f,1,9.f);put(-105.9f,485.2f,12.4f,255,200,136,2.8f,7.f,1,9.f);
 for(int i=0;i<5;i++)for(float y:{460.4f,486.5f})put(-140.4f+i*8.2f,y,18.8f,255,230,200,3.0f,10.f,1,14.f);                 // the poles and their flags
 // shop windows and the pavement before them: low, so that the light grazes the snow and shows its shape
 for(auto& q:{P{-135.3f,452.6f,12},P{-128.4f,452.6f,12},P{-156.4f,452.6f,12},P{-155.f,474.6f,14},P{-155.f,483.4f,14},P{-157.4f,461.2f,12},P{-87.6f,462.2f,12}})put(q.x,q.y,15.0f,255,204,146,2.7f,q.z>13?7.6f:6.8f,1,q.z);
 return all;
}
}
