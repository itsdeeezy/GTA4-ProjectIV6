#pragma once
// Is the camera that draws the picture in a room? Story scenes film rooms while the player's own figure stands far away in the street, and the other way round, so
// neither GET_INTERIOR_FROM_CHAR nor the script's camera can tell (Snow1711: flakes in Michelle's flat). The floor plans of all 748 rooms of the game answer it for the
// very picture being drawn, also right after a cut. In play, where camera and player are together, the script's word about the player stays the first condition: a plan
// that reaches out into the street must not stop the snow there. winter_tune camroom=0: as before.
namespace Snow{namespace Land{static int roofOnly(float,float,float);}}
namespace CamRoom {
static bool loading(){return T_roomready>.5f&&!g_dataOk.load(std::memory_order_acquire);}
// Three placements contain floor collision only. Match the baked definition and its
// local bounds before extending the height to the non-limbo room in the 1.2.0.59 IDE.
static bool aboveSlab(UINT id,const IDef& q,float x,float y,float h){
 if(q.nl!=1||q.z1-q.z0>.52f)return false;
 auto matches=[&](float a,float b){return fabsf(q.x0-a)<.001f&&fabsf(q.x1-b)<.001f;};
 auto box=[&](float x0,float y0,float x1,float y1,float z1){return x>=x0&&y>=y0&&x<=x1&&y<=y1&&h<=z1;};
 switch(id){
 case 57: // generic/public_2.ide:717, church
  return matches(-17.48393f,14.85661f)&&box(-17.8487f,-9.51798f,15.9909f,9.52868f,25.0134f);
 case 64: // generic/public_3.ide:376,379, library and hall
  return matches(-1.279848f,14.32759f)&&(box(.0665598f,-2.45574f,8.43902f,4.71105f,4.39515f)||
         box(-.85245f,-16.912f,18.9977f,2.51792f,8.18729f));
 case 84: // mission/level_2.ide:310, RM3a
  return matches(1.01323f,16.85688f)&&box(.921827f,-2.75915f,16.8569f,6.53787f,5.61809f);
 default:return false;
 }
}
static int find(P c,float slack){
 if(loading())return -1; // WorkerBody publishes all plan vectors together.
 for(size_t i=0;i<IPL.size();i++){
  const IPl& p=IPL[i];if(c.x<p.wx0-slack||c.x>p.wx1+slack||c.y<p.wy0-slack||c.y>p.wy1+slack||c.z<p.wz0-.2f)continue;
  const IDef& q=IDEF[p.def];const float lx=p.c*(c.x-p.x)+p.s*(c.y-p.y),ly=-p.s*(c.x-p.x)+p.c*(c.y-p.y),h=c.z-p.z;
  if(c.z>p.wz1+.35f&&(T_roomheight<=.5f||!aboveSlab(p.def,q,lx,ly,h)))continue;
  for(UINT j=0;j<q.nl;j++){const ILev& l=ILEV[q.l0+j];if(l.z>h+.1f)continue;
   if(OnOldSlab(l,lx,ly))return int(i);
   if(slack>0)for(int k=0;k<8;k++)if(OnOldSlab(l,lx+slack*cosf(k*.7853982f),ly+slack*sinf(k*.7853982f)))return int(i);}
 }
 return -1;
}
// The plans end at stages, bars and bays (First Date: the camera in the strip club stood 0.7 m beside the floor and it snowed on the dancers). A camera of a scene that
// has floor of one level on two opposite sides within 4 m, and on at least five of eight, is in that room; before a shop front there is floor on three sides at most.
// Snow1747: the plan of that club has no floor at all on the stage side. The map knows it: a roof over the camera and no street below, inside the box of a plan.
static bool again=false;      // the map of the place was not read yet, ask once more
static int bay(P c){
 again=false;if(T_roombay<=.5f||loading())return -1;int box=-1;
 for(size_t i=0;i<IPL.size();i++){
  const IPl& p=IPL[i];if(c.x<p.wx0||c.x>p.wx1||c.y<p.wy0||c.y>p.wy1||c.z<p.wz0-.2f||c.z>p.wz1+.35f)continue;
  const IDef& q=IDEF[p.def];const float lx=p.c*(c.x-p.x)+p.s*(c.y-p.y),ly=-p.s*(c.x-p.x)+p.c*(c.y-p.y),h=c.z-p.z;
  for(UINT j=0;j<q.nl;j++){const ILev& l=ILEV[q.l0+j];if(l.z>h+.1f||l.z<h-6)continue;
   UINT hit=0;int n=0;
   for(int k=0;k<8;k++)for(float r=.5f;r<4.1f;r+=.5f)if(OnOldSlab(l,lx+r*cosf(k*.7853982f),ly+r*sinf(k*.7853982f))){hit|=1u<<k;n++;break;}
   if(n>=5&&(hit&hit>>4&15))return int(i);}
  if(box<0&&lx>=q.x0&&lx<=q.x1&&ly>=q.y0&&ly<=q.y1)box=int(i);
 }
 if(box>=0&&T_roomroof>.5f){const int r=Snow::Land::roofOnly(c.x,c.y,c.z);again=r<0;if(r>0)return box;}
 return -1;
}
// Such a camera glides: round the pole it left the last floor behind and it snowed again (Snow1715). Without a cut it stays in its room while floor of that room is within 3 m.
static bool glides(P c,int room){if(T_roombay<=.5f||room<0)return false;for(float s:{.6f,1.2f,2.f,3.f})if(find(c,s)==room)return true;return false;}
// any thread
static bool has(P c){return T_camroom>.5f&&(loading()||find(c,.6f)>=0);}
static bool in=false,scene=false;static DWORD at=0;static int cuts=0;      // of the picture being drawn; scene: the camera is far from the player
static void look(P c){
 static P last={};static int room=-1;const P d=c-last;const float m=d.dot(d);
 if(T_roomfallback>.5f&&T_camroom<=.5f){
  std::lock_guard<std::mutex> l(Daylight::roomLock);
  at=Daylight::camAt=0;in=scene=Daylight::cam=Daylight::leap=false;room=-1;
  return;
 }
 if(loading()){at=0;in=scene=false;return;} // retry even if the camera stays still
 if(m>.0004f||!at){last=c;room=find(c,m<1&&room>=0?.6f:0.f);}
 at=GetTickCount();float px=0,py=0,pz=0;bool fresh=false,inside=false;{std::lock_guard<std::mutex> l(g_m);px=g_frame.x;py=g_frame.y;pz=g_frame.z;fresh=g_frameTick&&at-g_frameTick<2000;inside=(g_frame.flags&(256|512))!=0;}
 // A camera several floors above the player is also a separate view.
 scene=!fresh||(c.x-px)*(c.x-px)+(c.y-py)*(c.y-py)+(T_roomrange>.5f?(c.z-pz)*(c.z-pz):0.f)>64;
 static bool before=false;static int beside=-1;if(!scene)beside=-1;else if(room>=0)beside=room;else if((m>.0004f||!before||again)&&!(before&&m<1&&glides(c,beside)))beside=bay(c);before=scene;if(beside>=0)room=beside;
 const bool now=T_camroom>.5f&&room>=0&&(scene||inside||(Daylight::indoors&&at-Daylight::indoors<700));
 std::unique_lock<std::mutex> signal(Daylight::roomLock,std::defer_lock);
 if(Daylight::syncRoom())signal.lock();
 if(now!=in){in=now;Daylight::cam=now;Daylight::leap=m>9;if(++cuts<40)Log("winter camera %s a room (plan %d) at %.1f %.1f %.1f, %s the player",now?"in":"out of",room,c.x,c.y,c.z,scene?"far from":"near");}
 Daylight::camAt=scene||now?at:0;
}
}
