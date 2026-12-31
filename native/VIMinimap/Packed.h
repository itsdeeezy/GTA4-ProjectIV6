// The mod shop's large tables lie behind the program part of VIMinimap.asi (tools/packdata.py puts them there) and are
// opened when they are first used. As ordinary resources they took 75 MB of the game's 4 GB all the time.
namespace Packed {
struct Row{DWORD id,at,size;};
struct View{const BYTE* p=nullptr;DWORD n=0;};
static std::mutex gate;static std::map<DWORD,View> open;static std::vector<Row> rows;static HANDLE map=nullptr;static bool tried=false;
static void list(){
    tried=true;HMODULE m=nullptr;wchar_t path[MAX_PATH];
    if(!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(LPCSTR)&tried,&m)||!GetModuleFileNameW(m,path,MAX_PATH))return;
    HANDLE f=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,0,nullptr);
    if(f==INVALID_HANDLE_VALUE){Log("packed data: cannot open the file (%lu)",GetLastError());return;}
    DWORD tail[2]={},got=0;const DWORD size=GetFileSize(f,nullptr);
    if(size>8&&SetFilePointer(f,size-8,nullptr,FILE_BEGIN)==size-8&&ReadFile(f,tail,8,&got,nullptr)&&got==8&&tail[1]==0x44365649&&tail[0]<200){
        const DWORD bytes=tail[0]*sizeof(Row);rows.resize(tail[0]);SetFilePointer(f,size-8-bytes,nullptr,FILE_BEGIN);
        if(!ReadFile(f,rows.data(),bytes,&got,nullptr)||got!=bytes)rows.clear();
        for(auto& r:rows)if((r.at&0xffff)||r.at>size||r.size>size-r.at){rows.clear();break;}
        if(!rows.empty())map=CreateFileMappingW(f,nullptr,PAGE_READONLY,0,0,nullptr);
    }
    CloseHandle(f);if(!map)Log("packed data: none in this build");
}
static const BYTE* get(DWORD id,DWORD& n){                    // stays open: several users keep pointers into it
    std::lock_guard<std::mutex> lock(gate);n=0;if(!tried)list();
    auto it=open.find(id);if(it!=open.end()){n=it->second.n;return it->second.p;}
    if(map)for(auto& r:rows)if(r.id==id){
        auto p=(const BYTE*)MapViewOfFile(map,FILE_MAP_READ,0,r.at,r.size);
        if(!p){Log("packed data %lu: %lu",id,GetLastError());return nullptr;}
        open[id]={p,r.size};n=r.size;return p;
    }
    return nullptr;
}
static void drop(DWORD id){std::lock_guard<std::mutex> lock(gate);auto it=open.find(id);if(it!=open.end()){UnmapViewOfFile(it->second.p);open.erase(it);}}
}
