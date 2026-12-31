// Handing big things to Remix. The bridge to the 64-bit side is a ring of 128 MB: a message it has no room for ends the game (Snow933), and every
// surface sends its whole list of corners, wherever the pointer is shared. So: each surface gets only the corners it uses, nothing larger than 4 MB
// goes over at once, and one such piece a frame at most. Not smaller either: under Remix every surface is an object that costs time in each frame.
namespace Pieces {
constexpr UINT most=4u<<20,corner=36;                     // bytes on the way, per corner on the way (in our memory it is 64)
struct Range{UINT first,count;int mat;};
struct Piece{std::vector<Range> r;P mid={};float half=0;UINT bytes=0;int group=0,tries=0;remixapi_MeshHandle h=nullptr;};
static LONG at=-9;static UINT used=0;
static bool room(){if(at!=g_presents){at=g_presents;used=0;}return !used;}      // one a frame, whoever asks first
static void took(UINT bytes){room();used+=std::max(1u,bytes);}
// Cuts lists of triangles into pieces; may run on a thread. pos(i) = where corner i is.
template<class Pos> static void plan(std::vector<Piece>& out,int group,const std::vector<Range>& runs,const UINT* f,UINT nv,Pos pos){
 std::vector<UINT> seen(nv,0);UINT mark=0;P lo={1e9f,1e9f,1e9f},hi={-1e9f,-1e9f,-1e9f};Piece now;now.group=group;
 auto close=[&]{if(now.r.empty())return;now.mid=(lo+hi)*.5f;now.half=(hi-lo).len()*.5f;out.push_back(std::move(now));now=Piece{};now.group=group;lo={1e9f,1e9f,1e9f};hi={-1e9f,-1e9f,-1e9f};};
 for(auto& run:runs){++mark;Range r{run.first,0,run.mat};
  for(UINT i=run.first;i+2<run.first+run.count;i+=3){UINT add=12;for(int k=0;k<3;k++)if(seen[f[i+k]]!=mark)add+=corner;
   if(now.bytes+add>most){if(r.count)now.r.push_back(r);close();++mark;r={i,0,run.mat};add=12+3*corner;}
   for(int k=0;k<3;k++){const UINT c=f[i+k];if(seen[c]!=mark){seen[c]=mark;const P p=pos(c);lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};}}
   now.bytes+=add;r.count+=3;}
  if(r.count)now.r.push_back(r);}
 close();
}
// vert(i) = the corner for Remix, mat(k) = the material or null (then nothing is made and it can be asked for again).
template<class Vert,class Mat> static bool give(Piece& p,const UINT* f,UINT nv,uint64_t hash,Vert vert,Mat mat){
 if(p.h)return true;if(!room())return false;static std::vector<UINT> back;if(back.size()<nv)back.assign(nv,~0u);
 std::vector<remixapi_HardcodedVertex> v;std::vector<UINT> t;std::vector<remixapi_MeshInfoSurfaceTriangles> s;struct Cut{size_t v,t;UINT nv,nt;};std::vector<Cut> cut;v.reserve(p.bytes/60);size_t all=0;for(auto& r:p.r)all+=r.count;t.reserve(all);
 for(auto& r:p.r){remixapi_MeshInfoSurfaceTriangles q={};q.material=mat(r.mat);if(!q.material)return false;const size_t from=v.size(),t0=t.size();
  for(UINT i=0;i<r.count;i++){UINT& b=back[f[r.first+i]];if(b==~0u){b=UINT(v.size()-from);v.push_back(vert(f[r.first+i]));}t.push_back(b);}
  for(UINT i=0;i<r.count;i++)back[f[r.first+i]]=~0u;cut.push_back({from,t0,UINT(v.size()-from),r.count});s.push_back(q);}
 for(size_t i=0;i<s.size();i++){s[i].vertices_values=v.data()+cut[i].v;s[i].vertices_count=cut[i].nv;s[i].indices_values=t.data()+cut[i].t;s[i].indices_count=cut[i].nt;}
 remixapi_MeshInfo m={};m.sType=REMIXAPI_STRUCT_TYPE_MESH_INFO;m.hash=hash;m.surfaces_count=UINT(s.size());m.surfaces_values=s.data();took(p.bytes);
 if(s.empty()||g_rx->CreateMesh(&m,&p.h)!=REMIXAPI_ERROR_CODE_SUCCESS)p.h=nullptr;return p.h!=nullptr;
}
}
