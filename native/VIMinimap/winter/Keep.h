// RTX: snow and decorations that do not move are registered once and replayed by the runtime, instead of being sent again every frame.
// Remix handles every sent object on one thread, and that thread is what limits the frame rate.
// A placement is a mesh, its state and its place; whatever is not asked for in a frame leaves the scene in the same frame.
namespace Keep {
struct Entry{remixapi_InstanceInfo info;remixapi_InstanceInfoBlendEXT blend;remixapi_InstanceInfoD3DOverridesEXT over;UINT seen=0;bool sent=false;};
static std::unordered_map<uint64_t,Entry> all;static std::vector<uint64_t> gone,fresh;static UINT turn=1;      // now: this placement stands still
static UINT others=0,created=0,destroyed=0,calls=0;
static PFN_remixapi_DrawRetainedInstances og=nullptr;
static remixapi_ErrorCode REMIXAPI_CALL watch(const float* o){others=UINT(g_presents);return og(o);}
static bool able(){
 static int s=0;if(s)return s>0&&T_keep>.5f;if(!g_rx)return false;s=-1;
 if(!g_rx->CreateRetainedInstances||!g_rx->DestroyRetainedInstances||!g_rx->DrawRetainedInstances){Log("winter keep: this runtime has no retained instances, everything is sent every frame");return false;}
 // gta4-rtx may replay its own retained world with the same call: one per frame is enough.
 void* p=(void*)g_rx->DrawRetainedInstances;if(MH_CreateHook(p,(void*)&watch,(void**)&og)!=MH_OK||MH_EnableHook(p)!=MH_OK){og=g_rx->DrawRetainedInstances;}
 s=1;Log("winter keep: ready");return T_keep>.5f;
}
static uint64_t mix(uint64_t h,const void* p,size_t n){const BYTE* b=(const BYTE*)p;for(size_t i=0;i<n;i++)h=(h^b[i])*0x100000001b3ull;return h;}
static bool put(const remixapi_InstanceInfo& in,const remixapi_InstanceInfoBlendEXT& bl,const remixapi_InstanceInfoD3DOverridesEXT* ov){
 if(!now||!able())return false;
 uint64_t h=0xcbf29ce484222325ull;h=mix(h,&in.mesh,sizeof in.mesh);h=mix(h,&in.transform,sizeof in.transform);h=mix(h,&in.categoryFlags,4);
 const unsigned s[]={unsigned(bl.alphaTestEnabled),unsigned(bl.alphaTestReferenceValue),unsigned(bl.alphaBlendEnabled),unsigned(bl.srcColorBlendFactor),unsigned(bl.dstColorBlendFactor)};h=mix(h,s,sizeof s);
 if(bl.isTextureFactorBlend)h=mix(h,&bl.tFactor,4);
 if(ov){h=mix(h,&ov->emissiveScale,4);if(ov->modifierFlags&~1u){h=mix(h,&ov->modifierFlags,4);h=mix(h,&ov->packedWetness,4);h=mix(h,ov->multiUse,sizeof ov->multiUse);}}h=(h&0x00ffffffffffffffull)|0x5600000000000000ull;
 Entry& e=all[h];if(e.seen==turn)return true;                    // the same thing twice in one frame
 if(!e.sent){e.info=in;e.blend=bl;if(ov)e.over=*ov;e.over.sType=ov?ov->sType:(remixapi_StructType)0;fresh.push_back(h);}
 e.seen=turn;return true;
}
static void flush(){
 if(!g_rx||(all.empty()&&!created))return;
 gone.clear();for(auto i=all.begin();i!=all.end();)if(i->second.seen!=turn){if(i->second.sent)gone.push_back(i->first);i=all.erase(i);}else ++i;
 if(!gone.empty()){g_rx->DestroyRetainedInstances(gone.data(),(UINT)gone.size());destroyed+=(UINT)gone.size();}
 if(!fresh.empty()){
  static std::vector<remixapi_InstanceInfo> in;static std::vector<uint64_t> id;in.clear();id.clear();
  for(auto h:fresh){auto i=all.find(h);if(i==all.end()||i->second.sent)continue;Entry& e=i->second;e.blend.pNext=e.over.sType?&e.over:nullptr;e.info.pNext=&e.blend;in.push_back(e.info);id.push_back(h);e.sent=true;}
  if(!in.empty()){g_rx->CreateRetainedInstances(in.data(),id.data(),(UINT)in.size());created+=(UINT)in.size();}
  fresh.clear();
 }
 turn++;
 if(!all.empty()&&UINT(g_presents)-others>2){og(nullptr);calls++;}
 static DWORD said=0;if(GetTickCount()-said>5000){said=GetTickCount();Log("winter keep: %u standing, %u new, %u gone, replayed by %s",(UINT)all.size(),created,destroyed,calls?"us":"gta4-rtx");created=destroyed=calls=0;if(all.empty())created=0;bool first=true;for(auto& e:all){RxCount::still(e.second.info.mesh,first);first=false;}}
}
static void clear(){                                            // winter off, menu, loading: nothing may stay behind
 if(all.empty())return;gone.clear();for(auto& i:all)if(i.second.sent)gone.push_back(i.first);if(g_rx&&!gone.empty())g_rx->DestroyRetainedInstances(gone.data(),(UINT)gone.size());all.clear();fresh.clear();
}
}
