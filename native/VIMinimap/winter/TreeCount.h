// Test runs only (winter_tune.txt count=1): are the trees that should stand here drawn at all? Every four seconds the trees of shed.bin in front of the camera
// are held against the draws of the game (Remix keeps still objects, there the game draws each one only now and then: hence four seconds).
#pragma once
namespace TreeCount {
struct Seen{float x,y,z;int n;};
static std::unordered_map<UINT64,Seen> seen;static float next=0;
static UINT64 key(float x,float y,float z){return UINT64(UINT(int(floorf(x*2+.5f))&0xfffff))<<40|UINT64(UINT(int(floorf(y*2+.5f))&0xfffff))<<20|UINT(int(floorf(z*2+.5f))&0xfffff);}
static void note(IDirect3DDevice9* d,UINT nv,UINT pc){
 bool ours=false;for(auto& m:Shed::models)if(m.nv==nv&&m.pc==pc){ours=true;break;}if(!ours)return;
 float at[4];if(SetVSCF_og)memcpy(at,g_vsc[3],16);else if(FAILED(d->GetVertexShaderConstantF(3,at,1)))return;
 auto& s=seen[key(at[0],at[1],at[2])];s.x=at[0];s.y=at[1];s.z=at[2];s.n++;
}
static void tick(){
 g_treeCount=T_count>.5f&&Shed::load();if(!g_treeCount){seen.clear();next=0;return;}
 if(!next||f.time<next-5){next=f.time+4;seen.clear();return;}if(f.time<next)return;next=f.time+4;
 int should=0,drawn=0,said=0;char gone[900]="";
 Shed::around(f.cam+P{f.dir.x,f.dir.y,0}*45.f,60,[&](UINT i){const auto& t=Shed::trees[i];const auto& m=Shed::models[t.model];const P v=P{t.x,t.y,t.z+m.height*.4f}-f.cam;const float l=v.len();if(l>90||l<2||v.dot(f.dir)<l*.88f)return;should++;
  bool got=false;for(auto& s:seen)if(fabsf(s.second.x-t.x)<.6f&&fabsf(s.second.y-t.y)<.6f&&fabsf(s.second.z-t.z)<2){got=true;break;}if(got){drawn++;return;}
  if(said++<10){char b[88];sprintf_s(b," | %s %.1f %.1f %.1f",m.name,t.x,t.y,t.z);strcat_s(gone,b);}});
 Log("tree count: camera %.0f %.0f, %d should stand in front within 90 m, %d drawn by the game, %d not%s",f.cam.x,f.cam.y,should,drawn,should-drawn,gone);seen.clear();
}
}
