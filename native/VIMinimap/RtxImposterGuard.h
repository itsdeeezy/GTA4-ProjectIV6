// RTX only (25 Dec, crash of Snow1661): a_gta4-rtx.asi 1.7.3 remembers the picture its far street lights were drawn with (+0x5505BC) for the next frame
// without holding it, and makes its material from it then. A picture the game gives back within that one frame is a dead object by the time it is asked for its
// type (+0x254D57), and the game is gone. Later it does no harm: with the material made, the pointer is only compared (tools/winter/lab/rtximposter.cpp runs
// the plug-in's own code through both). Snow1661 died in its first pictures of the world; its log has no Reset, so a Reset alone is not the reason.
// Here: the plug-in has one place that writes the pointer (+0x256022), reached only when the picture is another one than before. The call behind it goes
// through us and we hold the picture as long as it is remembered: it cannot die under the pointer, whatever the reason the game gives it back for.
// Before a Direct3D Reset the pointer is emptied and the picture let go (a held one in the card's own memory would make the Reset fail). With 0 there the
// plug-in draws the lights the plain way for one frame and takes the picture anew, as at the start of the game.
// 1.8.0 still borrows last_texture (distant_lights.cpp:447-452,428-429,125). The addresses above are for the earlier build.
// Nothing runs per frame. Only known builds (header stamp, size and the bytes of all four places), in memory only. VIMinimap.ini [Safety] RtxImposterGuard=0
// leaves it alone. Tune word imposter=0 / 1 (test runs): 0 = as without us, from the next picture or Reset on.
namespace RtxImposter{
static float T_on=1;
static IDirect3DBaseTexture9* volatile* remembered=nullptr;static void* drop=nullptr; // drop = destroy_sprites
static IDirect3DBaseTexture9* volatile kept=nullptr;static volatile LONG taken=0,resets=0,saved=0;static LONG since=0;
static void let(){if(auto* t=(IDirect3DBaseTexture9*)InterlockedExchangePointer((void* volatile*)&kept,nullptr))t->Release();}
static bool ownMemory(IDirect3DBaseTexture9* t){      // D3DPOOL_DEFAULT: has to be gone before a Reset
 D3DSURFACE_DESC d={};return t->GetType()!=D3DRTYPE_TEXTURE||FAILED(((IDirect3DTexture9*)t)->GetLevelDesc(0,&d))||d.Pool==D3DPOOL_DEFAULT;
}
static void __cdecl took(){      // drawing thread, right after the pointer was written; the game has just drawn with this picture
 IDirect3DBaseTexture9* t=T_on>.5f?*remembered:nullptr;
 if(t){
  if(!Reset_og&&ownMemory(t)){*remembered=nullptr;t=nullptr;}            // nobody would tell us of the Reset yet: not remembered at all
  else t->AddRef();
 }
 const LONG age=g_presents-since;since=g_presents;
 if(auto* old=(IDirect3DBaseTexture9*)InterlockedExchangePointer((void* volatile*)&kept,t))if(old->Release()==0&&age<=2){      // only we still had it, one frame after it was first used
  const LONG s=InterlockedIncrement(&saved);if(s<=20)Log("rtx imposter guard: picture %p was given back by the game %ld picture(s) after its first use - the plug-in would have asked a dead one (%ld)",(void*)old,age,s);}
 const LONG n=InterlockedIncrement(&taken);if(n==1||n==100||n==10000)Log("rtx imposter guard: picture %p %s (%ld so far)",(void*)t,t?"held":"not held",n);
}
static __declspec(naked) void behind(){      // the plug-in's compiler knows which registers its function leaves alone: all of them stay
 __asm{
  pushfd
  pushad
  mov ebp,esp
  sub esp,128
  and esp,-16
  movaps [esp],xmm0
  movaps [esp+16],xmm1
  movaps [esp+32],xmm2
  movaps [esp+48],xmm3
  movaps [esp+64],xmm4
  movaps [esp+80],xmm5
  movaps [esp+96],xmm6
  movaps [esp+112],xmm7
  cld
  call took
  movaps xmm0,[esp]
  movaps xmm1,[esp+16]
  movaps xmm2,[esp+32]
  movaps xmm3,[esp+48]
  movaps xmm4,[esp+64]
  movaps xmm5,[esp+80]
  movaps xmm6,[esp+96]
  movaps xmm7,[esp+112]
  mov esp,ebp
  popad
  popfd
  jmp dword ptr [drop]
 }
}
static void beforeReset(){
 if(!remembered)return;
 const bool on=T_on>.5f;void* was=(void*)*remembered;if(on)*remembered=nullptr;
 const bool held=kept!=nullptr;let();const LONG n=InterlockedIncrement(&resets);
 if(n<=20)Log("rtx imposter guard: Reset %ld, pointer %p %s, picture %s",n,was,on?"emptied":"left as it is (imposter=0)",held?"let go":"was not held");
}
// RVAs in a_gta4-rtx.asi. moved lists HIGHLOW offsets within the group (zero = unused).
struct Group { DWORD at; const char* hex; int moved[3]; };
struct Build {
 const char* version; DWORD stamp,size,texture,operand;
 Group read,type,write,destroy;
};
static const Build builds[]={
 {"1.7.3",0x6B2122E3,0x9DB000,0x5505BC,0x256028,
  {0x255EB1,"8B3D BC055510 A1 C8055510 8B0D C0055510 85FF 7466 85C9 7404 3BC7 745E",{2,7,13}},
  {0x254D50,"85FF 740F 8B07 57 FF5028 83F803 7504",{}},
  {0x25601A,"3B05 BC055510 740C A3 BC055510 E834EFFFFF EB09",{2,9}},
  {0x254F60,"833D D0055510 00 741A",{2}}},
 {"1.8.0",0x6AFCB219,0xAE9000,0x645E9C,0x32D66D,
  {0x32D4F1,"8B3D 9C5E6410 B301 A1 A85E6410 8B0D A05E6410 85FF 7468 85C9 7404 3BC7 7460",{2,9,15}},
  {0x32C3B0,"85FF 740F 8B07 57 FF5028 83F803 7504",{}},
  {0x32D65E,"3B0D 9C5E6410 740D 890D 9C5E6410 E86FEFFFFF EB09",{2,10}},
  {0x32C5E0,"833D B05E6410 00 741A",{2}}}
};
static bool same(const BYTE* mod,const Group& group){
 const char* hex=group.hex;
 int i=0;for(const char* p=hex;*p;i++){while(*p==' ')p++;char* e;BYTE want=(BYTE)strtoul(std::string(p,2).c_str(),&e,16);p+=2;
  for(int m:group.moved)if(m&&i>=m&&i<m+4){DWORD a;std::string h(hex);h.erase(std::remove(h.begin(),h.end(),' '),h.end());BYTE b[4];for(int k=0;k<4;k++)b[k]=(BYTE)strtoul(h.substr((m+k)*2,2).c_str(),nullptr,16);memcpy(&a,b,4);a=a-0x10000000+(DWORD)mod;want=((BYTE*)&a)[i-m];}
  if(mod[group.at+i]!=want)return false;}
 return true;
}
static void start(){
 if(!IsRemix())return;
 BYTE* m=(BYTE*)GetModuleHandleA("a_gta4-rtx.asi");if(!m){Log("rtx imposter guard: no a_gta4-rtx.asi - nothing to do");return;}
 if(g_safety.safeMode||IniF("Safety","RtxImposterGuard",1)<.5f){Log("rtx imposter guard: off (VIMinimap.ini [Safety])");return;}
 auto* nt=(IMAGE_NT_HEADERS*)(m+((IMAGE_DOS_HEADER*)m)->e_lfanew);
 const Build* fit=nullptr;
 for(const auto& b:builds)if(nt->FileHeader.TimeDateStamp==b.stamp&&nt->OptionalHeader.SizeOfImage==b.size
  &&same(m,b.read)&&same(m,b.type)&&same(m,b.write)&&same(m,b.destroy)){fit=&b;break;}
 if(!fit){Log("rtx imposter guard: unrecognized a_gta4-rtx.asi build - left alone");return;}
 BYTE* at=m+fit->operand;DWORD old=0;
 if(!VirtualProtect(at,4,PAGE_EXECUTE_READWRITE,&old)){Log("rtx imposter guard: the place cannot be written - off");return;}
 drop=m+fit->destroy.at;
 remembered=(IDirect3DBaseTexture9* volatile*)(m+fit->texture);
 // The E8 displacement in 1.8.0 is unaligned (+32D66D..70). x86 memory XCHG is implicitly
 // locked and both builds' operands fit in one cache line. InterlockedExchange requires alignment.
 const DWORD displacement=(DWORD)&behind-(DWORD)(at+4);
 __asm {
  mov ecx,at
  mov eax,displacement
  xchg dword ptr [ecx],eax
 }
 VirtualProtect(at,4,old,&old);FlushInstructionCache(GetCurrentProcess(),at,4);
 Log("rtx imposter guard: on (a_gta4-rtx.asi %s at %p, the far lights' picture is held while it is remembered)",fit->version,(void*)m);
}
}
