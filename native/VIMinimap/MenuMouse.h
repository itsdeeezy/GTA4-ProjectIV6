#pragma once
#include <intrin.h>
// Included once by VIMinimap.cpp. Present owns geometry and navigation.
// The input thread can take exactly one request, after the normal key filters.
namespace MenuMouse {
static constexpr int pages[] = {3,2,4,5,7,8,49,0};
static int index(int id) {
    for (int i=0;i<8;++i) if (pages[i]==id) return i;
    return -1;
}
static bool known(int id) { return index(id)>=0 || id==13 || id==14 || id==71 || id==72; }
static int *handle, *warning;
static int *menuAction, *slotAction;
static BYTE* saving;
static BYTE **instances, *active;
static bool testing;
static void resolve() {
    // CMenu::getSelectedItem and the warning dialog in FusionFix settings.ixx.
    // These are data operands, never call the game from Present.
    const auto a=FindPattern("FF 35 ? ? ? ? E8 ? ? ? ? 83 C4 ? 85 C0 79");
    const auto handles=FindPattern("C7 05 ? ? ? ? FF FF FF 7F FF 34 BD");
    const auto b=FindPattern("8B 44 24 04 83 F8 ? 74 ? 8B 0C 85 ? ? ? ? 85 C9 74 ? 80 B8 ? ? ? ? 00 74 ? 8B 81 1C 36 00 00 C3 B8");
    const auto c=FindPattern("FF 74 24 04 C7 05 ? ? ? ? 01 00 00 00 E8 ? ? ? ? FF 74 24 0C E8");
    if ((a || handles) && b) {
        handle=a ? *(int**)(a+2) : *(int**)(handles+13);
        instances=*(BYTE***)(b+12);
        active=*(BYTE**)(b+22);
    }
    if (c) warning=*(int**)(c+6);
    // CE ProcessMenu uses menuHandles[0] for episodes and [1] for Load.
    // Cross-check the latter against the load/save branch before using either.
    const auto load=FindPattern("80 3D ? ? ? ? 00 75 40 85 F6 78 47 FF 35 ? ? ? ? E8");
    const auto dispatch=FindPattern("83 EC 0C 83 3D ? ? ? ? 00 0F 85 ? ? ? ? 8B 0D ? ? ? ? 85 C9 7E 3F");
    const auto slots=FindPattern("51 53 8B 1D ? ? ? ? 56 8B 35 ? ? ? ? 57 C6 44 24 0F 00 BF 01 00 00 00");
    if (handle && handles && warning && load && dispatch && slots &&
        *(int**)(handles+13)==handle && *(int**)(load+15)==handle+1) {
        saving=*(BYTE**)(load+2);
        menuAction=*(int**)(dispatch+5);
        slotAction=*(int**)(slots+4);
    }
    auto va=[](const void* p)->unsigned { return p ? unsigned(uintptr_t(p)-g_base+0x400000) : 0; };
    Log("menu mouse: CE VA page=%08X handle=%08X instances=%08X active=%08X warning=%08X",
        va(g_pmtPtr),va(handle),va(instances),va(active),va(warning));
    testing=GetFileAttributesA((g_dir+"menumouse.flag").c_str())!=INVALID_FILE_ATTRIBUTES;
    if (testing) Log("menu mouse: CE VA menuAction=%08X slotAction=%08X saving=%08X",
        va(menuAction),va(slotAction),va(saving));
    Log("menu mouse: page %p handle %p instances %p active %p warning %p test %d",
        g_pmtPtr,handle,instances,active,warning,testing);
}
struct State {
    int id=-1, selected=-1;
    BYTE* menu=nullptr;
    unsigned content=0;
    bool body=false, modal=false;
    int rows=0;
    unsigned choices=0;
};
static State read() {
    State s;
    __try {
        s.id=ReadMenuId(g_pmtPtr);
        s.modal=warning && *warning!=-1; // IV6Fix ProcessConfirmation clears to -1
        if (handle && s.id!=3 && s.id!=2) {
            const bool list=s.id==13 || s.id==14;
            if (list && (!g_stablePages || !g_pageLists || !menuAction || !slotAction || !saving ||
                s.modal || *menuAction || (s.id==14 && (*saving || *slotAction)))) return s;
            int h=handle[s.id==14 ? 1 : 0];
            if (h>=0 && h<(list ? 3 : 64) && instances[h]) {
                BYTE* p=instances[h];
                int row=*(int*)(p+0x361C);
                if (row>=-1 && row<50) {
                    if (list) {
                        const int n=*(int*)(p+0x34F4);
                        if (row<0 || row>=n || n>(s.id==13 ? 9 : 15) || !active[h] ||
                            !p[0x35C4] || !p[0x35C5]) return s;
                        // CE 8CF0EC/8CF13C skips nonselectable, blank and disabled
                        // rows. Require a complete first column for visual indexing.
                        for (int i=0;i<n;++i) {
                            if (!*(wchar_t*)(p+4+120*i)) return s;
                            if (p[0x3416+i] && !p[0x34AC+i]) s.choices|=1u<<i;
                        }
                        if (!(s.choices & (1u<<row))) return s;
                        s.rows=n;
                        s.content=s.choices;
                    }
                    s.menu=p; s.selected=row;
                    s.body=row>=0 && active[h] && p[0x3448+row]!=0;
                    // Custom FusionFix pages can reuse both the ID and the instance.
                    for (int i=0;i<(list ? s.rows : 3);++i) {
                        auto text=(const wchar_t*)(p+4+120*i);
                        for (int j=0;j<60 && text[j];++j) s.content=s.content*131+text[j];
                        s.content*=131;
                    }
                }
            }
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) { s.id=-1; }
    return s;
}
// Prefer an exact native label when the frontend exposes one.
// Row arrays and 60-wide-character columns per IV6Fix FixSelection / StyleRows.
template<class T> static unsigned label(const T* p,int limit) {
    unsigned key=0;
    for (int i=0;i<limit && p[i];++i) {
        unsigned c=(unsigned)p[i];
        if (c>127) return 0;
        if (c>' ') key=key*131+((c>='A' && c<='Z') ? c+32 : c);
    }
    return key;
}
static bool selectable(BYTE* p,int i) {
    __try { return p && i>=0 && i<50 && p[0x33E4+i] && p[0x3416+i] && !p[0x34AC+i]; }
    __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static int match(BYTE* p,unsigned name) {
    if (!p || !name) return -1;
    int found=-1;
    __try {
        for (int i=0;i<50;++i) {
            if (!selectable(p,i)) continue;
            if (label((const wchar_t*)(p+4+i*120),60)!=name) continue;
            if (found>=0) return -1;
            found=i;
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) { return -1; }
    return found;
}

static std::atomic<HWND> window{nullptr};
static std::atomic<DWORD> frame{0}, manual{0}, filtered{0};
static std::atomic<int> owner{-1};
static bool reallyFocused() {
    HWND h=window.load();
    return h && h==GetForegroundWindow() && !IsIconic(h);
}
// The test window never comes to the front: with menumouse.flag only the request file moves this mouse (begin).
static bool focused() { return testing || reallyFocused(); }
static bool live(int id) {
    return cfg.menuMouse && cfg.pauseMap && g_pauseUp && !g_pmLoading &&
        id>=0 && owner==id && GetTickCount()-frame.load()<180 && focused() &&
        g_pmtPtr && ReadMenuId(g_pmtPtr)==id;
}
static bool anyKey(const BYTE* k) {
    if (k) for (int i=1;i<256;i++) if (k[i]&128) return true;
    return false;
}
// FusionFix (Raw Input on) puts GTA IV's own arrow at GetCursorPos. While our pages own the mouse it gets a place outside the
// window: no second cursor and no second hover under our rows. Everybody else gets the true place.
using CursorPos=BOOL(WINAPI*)(LPPOINT);
static CursorPos cursorPos;
static BOOL WINAPI hCursorPos(LPPOINT p) {
    BOOL ok=cursorPos(p);
    if (!ok || !p || owner<0) return ok;
    static std::atomic<void*> yes{nullptr}, no{nullptr};
    void* from=_ReturnAddress();
    if (from==no.load()) return ok;
    if (from!=yes.load()) {
        HMODULE m=nullptr; char n[MAX_PATH]="";
        if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(LPCSTR)from,&m) ||
            !GetModuleFileNameA(m,n,MAX_PATH)) return ok;
        for (char* c=n;*c;++c) *c=(char)tolower((unsigned char)*c);
        if (!strstr(n,"iv6fix.asi") && !strstr(n,"fusionfix.asi")) { no=from; return ok; }
        yes=from;
    }
    if (live(owner.load())) { p->x=-30000; p->y=-30000; }
    return ok;
}
// A test game on the second screen: the player's own mouse and keys count while the pointer is over that window.
static bool handsOn() {
    if (!testing) return true;
    HWND h=window.load(); POINT p;
    if (!h || !(cursorPos ? cursorPos(&p) : GetCursorPos(&p))) return false;
    HWND q=WindowFromPoint(p);
    return q && (q==h || GetAncestor(q,GA_ROOT)==GetAncestor(h,GA_ROOT));
}
static bool truePlace(float w,float h,float& px,float& py,bool& outside) {
    static bool tried=false;
    if (!tried) {
        tried=true;
        void* f=(void*)GetProcAddress(GetModuleHandleA("user32.dll"),"GetCursorPos");
        const bool ok=f && MH_CreateHook(f,(void*)&hCursorPos,(void**)&cursorPos)==MH_OK && MH_EnableHook(f)==MH_OK;
        Log("menu mouse: GetCursorPos %s",ok ? "on" : "unavailable");
        if (!ok) cursorPos=nullptr;
    }
    HWND wnd=window.load(); POINT q; RECT rc;
    if (!wnd || !(cursorPos ? cursorPos(&q) : GetCursorPos(&q)) || !ScreenToClient(wnd,&q) ||
        !GetClientRect(wnd,&rc) || rc.right<1 || rc.bottom<1) return false;
    outside=q.x<0 || q.y<0 || q.x>=rc.right || q.y>=rc.bottom;
    if (outside) return false;
    px=(q.x+.5f)*w/rc.right; py=(q.y+.5f)*h/rc.bottom;
    return true;
}
static constexpr DWORD stallMs=400;
struct Pulse {
    State from;
    int key=0;
    DWORD at=0;
    unsigned name=0;
    int row=-1;
    DWORD progress=0;
};
static Pulse pending;
static std::mutex gate;
static bool neutral=true;
static void cancel() {
    std::lock_guard<std::mutex> lock(gate);
    pending.key=0;
}
static void filterMouse(void* self,DWORD size,void* data) {
    if (size!=sizeof(DIMOUSESTATE) && size!=sizeof(DIMOUSESTATE2)) return;
    if (testing) {      // A test runs in the background: say when the player's real mouse reaches it, and keep it out on every menu page.
        static DWORD said=0;
        const BYTE* q=(const BYTE*)data; bool any=false;
        for (DWORD i=0;i<size;++i) any|=q[i]!=0;
        if (any && GetTickCount()-said>300) { said=GetTickCount(); Log("menu mouse: REAL mouse moved, page %d, over the window %d",owner.load(),handsOn()); }
        if (owner.load()<0) return;
    } else if (!live(owner.load())) return;
    // As in IV6Fix Overlay.cpp. Never touch the independent map device.
    static std::atomic<void*> mouse{nullptr};
    if (self!=mouse.load()) {
        DIDEVCAPS caps={}; caps.dwSize=sizeof caps;
        if (!self || FAILED(((IDirectInputDevice8A*)self)->GetCapabilities(&caps)) ||
            (caps.dwDevType&255)!=DI8DEVTYPE_MOUSE) return;
        mouse=self;
        if (testing) Log("menu mouse: frontend DI mouse %p (%lu bytes)",self,size);
    }
    memset(data,0,size);
    filtered=GetTickCount();
}
// Some DirectInput implementations use separate methods for mouse and
// keyboard. Only attach if the first independent read missed both key hooks.
static bool sharedMethod, separateMethod, keyboardHook;
using GetState=HRESULT(WINAPI*)(void*,DWORD,LPVOID);
static GetState original;
static HRESULT WINAPI mouseState(void* self,DWORD size,LPVOID data) {
    HRESULT hr=original(self,size,data);
    if (SUCCEEDED(hr) && data && cfg.menuMouse && self!=g_pauseMS) filterMouse(self,size,data);
    return hr;
}
static void checkMethod(IDirectInputDevice8A* device) {
    static bool tried=false;
    if (tried || sharedMethod) return;
    tried=true;
    void* fn=(*(void***)device)[9];
    separateMethod=MH_CreateHook(fn,(void*)&mouseState,(void**)&original)==MH_OK && MH_EnableHook(fn)==MH_OK;
    Log("menu mouse: separate DI state method %s",separateMethod ? "on" : "unavailable");
}
static void keys(BYTE* k) {
    if (owner<0) return;
    const bool background=testing && !handsOn(); // WindowFromPoint can call window code. Keep it outside gate.
    std::lock_guard<std::mutex> lock(gate);
    if (background) {      // A background game also reads what the player types elsewhere: drop it, and never write keys to a log.
        const BYTE own[]={DIK_ESCAPE,DIK_RETURN,DIK_UP,DIK_DOWN,DIK_LEFT,DIK_RIGHT}; BYTE kept[sizeof own];
        static const int vk[]={VK_ESCAPE,VK_RETURN,VK_UP,VK_DOWN,VK_LEFT,VK_RIGHT};
        // the test's own keys only exist inside this game; a key that is really down on the keyboard is the player typing elsewhere
        for (int i=0;i<(int)sizeof own;++i) kept[i]=(GetAsyncKeyState(vk[i])&0x8000) ? 0 : k[own[i]];
        memset(k,0,256);
        for (int i=0;i<(int)sizeof own;++i) k[own[i]]=kept[i];
    }
    if (anyKey(k)) { manual=GetTickCount(); pending.key=0; }
    if (!pending.key) { neutral=true; return; }
    const Pulse p=pending; pending.key=0;
    if (!neutral || !live(p.from.id) || GetTickCount()-p.at>150 || GetTickCount()-p.progress>=stallMs) return;
    const State s=read();
    if (s.id!=p.from.id || s.modal!=p.from.modal || s.menu!=p.from.menu || s.content!=p.from.content ||
        s.selected!=p.from.selected || s.body!=p.from.body || s.rows!=p.from.rows || s.choices!=p.from.choices ||
        (p.name && match(s.menu,p.name)!=p.row)) return;
    k[p.key]=0x80;
    neutral=false;
}

enum Kind { None, Tab, TopArrow, ChipArrow, Card, Row, Accept, Back, Yes, No };
struct Hit {
    Kind kind=None;
    int item=0;
    float l=0,t=0,r=0,b=0;
    unsigned name=0;
};
static State state;
static Hit hot;
static float x,y,scale,dx,dy;
static bool visible,down,right,click,back,enabled,inMap,heldMap;
static long wheel;
static int lastId=-1, armed=-1;
static DWORD armedAt,changed;
// Present only. IV6Fix offers a logical page and root tab even on empty
// rows. Several different submenus share physical Display (8).
struct DisplayPage {
    int logical=-1, root=-1;
    bool options=false;
    DWORD seen=0, since=0;
};
static DisplayPage display;
static void displayHint(int id,int logical,int root,bool options) {
    const DWORD now=GetTickCount();
    if (id!=8 || (logical<0 && now-display.seen>180)) { display={}; return; }
    if (logical<0) return;
    if (logical!=display.logical || root!=display.root || options!=display.options)
        display.since=now;
    display.logical=logical; display.root=root; display.options=options; display.seen=now;
}
// During the stats fade the native selection can precede the painted pill.
// Ignore the momentary highlight on arrival from another tab (Snow1766).
static bool statsFocusKnown() {
    return enabled && visible && state.id==4 && state.menu && state.selected>=0 && state.selected<CARD_N &&
        !state.modal && GetTickCount()-changed>=100;
}
static bool inside(float l,float t,float r,float b) { return x>=l && x<r && y>=t && y<b; }
static void hit(Kind kind,int i,float l,float t,float r,float b,unsigned name=0) {
    if (enabled && visible && inside(l,t,r,b)) hot={kind,i,l,t,r,b,name};
}
static void legend(const char* s,float l,float r,float cy,float radius) {
    Kind kind=!strcmp(s,"SELECT") ? Accept : !strcmp(s,"YES") ? Yes : !strcmp(s,"NO") ? No :
        (!strcmp(s,"BACK") || !strcmp(s,"EXIT")) ? Back : None;
    if (kind!=None) hit(kind,0,l-radius,cy-radius*1.65f,r+radius,cy+radius*1.65f);
}
struct Value { float left,right,cy,mid; };
static Value values[64];
static int nValues;
static void value(float l,float r,float cy,float mid) {
    if (enabled && nValues<64) values[nValues++]={l,r,cy,mid};
}
// SetU closes up the empty slots between groups. Recover them from this
// frame's *unspread* label positions. Never apply this to independent columns.
static int layoutSlot(float sourceY,float height) {
    if (sourceY<0 || g_setRowN<2 || height<=0) return -1;
    float pitch=0;
    for (int k=1;k<g_setRowN;++k) {
        float step=g_setRowY[k]-g_setRowY[k-1];
        if (step>.85f*height && step<1.25f*height) { pitch=step; break; }
    }
    if (!pitch) return -1;
    int slot=0;
    for (int k=0;k<g_setRowN;++k) {
        if (k) {
            float gap=(g_setRowY[k]-g_setRowY[k-1])/pitch;
            int steps=(int)std::lround(gap);
            if (steps<1 || fabsf(gap-steps)>.16f) return -1;
            slot+=steps;
        }
        if (slot>=50) return -1;
        if (fabsf(sourceY-g_setRowY[k])<=2.f) return slot;
    }
    return -1;
}
// Compare the two inputs to the old match gate without dumping the native text.
static void traceRow(int i,const char* text,float l,float t,float r,float b,bool exact) {
    int shown=-1,selectable=-1,disabled=-1,equal=-1;
    __try {
        BYTE* p=state.menu;
        shown=p[0x33E4+i]; selectable=p[0x3416+i]; disabled=p[0x34AC+i];
        equal=label((const wchar_t*)(p+4+i*120),60)==label(text,159);
    } __except(EXCEPTION_EXECUTE_HANDLER) {}
    Log("menu mouse: row page %d item %d [%s] box %.1f %.1f %.1f %.1f via %s body %d shown %d selectable %d disabled %d equal %d",
        state.id,i,text,l,t,r,b,exact ? "label" : "layout",state.body,shown,selectable,disabled,equal);
}
static bool logged[73];
static unsigned long long loggedRows;
static int logCount;
static void row(const char* text,float left,float rightEdge,float cy,float half,float sourceY,float height) {
    if (!enabled || !state.menu || state.modal || state.rows) return;
    const bool trace=testing && state.id>=0 && state.id<73 && !logged[state.id] &&
        logCount<20 && GetTickCount()-changed>=100;
    if (!trace && (!visible || !inside(left,cy-half,rightEdge,cy+half))) return;
    unsigned name=label(text,159);
    int i=match(state.menu,name);
    if (i<0) {
        if (state.id==4) {
            for (int k=0;k<CARD_N;++k) if (name==label(CARD_NAME[k],40)) i=k;
            if (name==label("Misc",4)) i=7;
        } else i=layoutSlot(sourceY,height);
        if (!selectable(state.menu,i)) return; // a skipped or disabled row must not start a walk
        name=0; // The numeric route still checks instance, page, content and focus.
    }
    if (trace && !(loggedRows & (1ULL<<i))) {
        loggedRows|=1ULL<<i;
        ++logCount;
        traceRow(i,text,left,cy-half,rightEdge,cy+half,name!=0);
    }
    hit(Row,i,left,cy-half,rightEdge,cy+half,name);
}
static int side() {
    for (int j=nValues-1;j>=0;--j) {
        auto v=values[j];
        if (v.cy>=hot.t && v.cy<hot.b && x>=v.left && x<=v.right)
            return x<v.mid ? -1 : 1;
    }
    return 0;
}

struct Route {
    Kind kind=None;
    int target=0, page=-1, next=-1, key=0, previous=-1;
    unsigned name=0;
    int adjust=0, budget=0;
    DWORD issued=0, progress=0;
    int logical=-1;
    bool leavingOptions=false, mayBack=true;
};
static Route route;
static void stop() { route={}; cancel(); }
static void close() {
    enabled=false;
    if (owner>=0) { owner=-1; stop(); }
    lastId=armed=-1; display={};
    visible=heldMap=false;
}
// Test-only. Delete before acting. A stale file or an unexpected page is a no-op.
static void command(float w,float h) {
    if (!testing) return;
    static DWORD last=0;
    const DWORD now=GetTickCount();
    if (now-last<60) return;
    last=now;
    const std::string path=g_game+"menumouse.req";      // the runner writes test files into the game folder only
    WIN32_FILE_ATTRIBUTE_DATA attr;
    if (!GetFileAttributesExA(path.c_str(),GetFileExInfoStandard,&attr)) return;
    FILE* f=fopen(path.c_str(),"r");
    if (!f) return;
    int id=0,xx=0,yy=0,op=0;
    bool ok=fscanf(f,"%d%d%d%d",&id,&xx,&yy,&op)==4;
    fclose(f);
    FILETIME time; GetSystemTimeAsFileTime(&time);
    ULARGE_INTEGER a,b;
    a.LowPart=time.dwLowDateTime; a.HighPart=time.dwHighDateTime;
    b.LowPart=attr.ftLastWriteTime.dwLowDateTime; b.HighPart=attr.ftLastWriteTime.dwHighDateTime;
    if (!ok && a.QuadPart-b.QuadPart<10000000) return;      // still being written
    if (!DeleteFileA(path.c_str()) || !ok || a.QuadPart-b.QuadPart>10000000 ||
        a.QuadPart-b.QuadPart>10000ULL*(now-changed) ||
        id!=state.id || !live(id) || xx<0 || xx>=w || yy<0 || yy>=h || op<0 || op>4) return;
    x=(float)xx; y=(float)yy; visible=true;
    click=op==1; back=op==2; wheel=op==3 ? 120 : op==4 ? -120 : 0;
    Log("menu mouse: test %d %d %d %d",id,xx,yy,op);
}
static void begin(IDirect3DDevice9* dev,float w,float h,float top,bool opening,bool map) {
    enabled=false; hot={}; nValues=0; click=back=false;
    logCount=0; loggedRows=0;
    if (!cfg.menuMouse || !g_exeOk || !known(g_pageSubId) || g_pmLoading ||
        (map && StockMap())) { close(); return; }
    static bool ready=false;
    if (!ready) { resolve(); ready=true; }
    D3DDEVICE_CREATION_PARAMETERS cp={};
    if (FAILED(dev->GetCreationParameters(&cp))) { close(); return; }
    window=cp.hFocusWindow;
    const BYTE* k=PauseKeys(dev); // installs the usual keyboard hooks first
    bool l=false,r=false;
    const bool valid=PauseReadMouse(dev,dx,dy,wheel,l,&r);
    if (!focused() || (!valid && !testing)) { close(); return; }
    // Installation failure is different from a working hook with no recent game poll.
    if (!testing && ((!sharedMethod && !separateMethod) || (!map && !keyboardHook))) { close(); return; }
    const bool physicalLeft=l, physicalRight=r;
    const bool hands=handsOn();
    if (!hands) { dx=dy=0; wheel=0; l=r=false; }      // the player's mouse elsewhere is not this test's
    state=read();
    if (state.id!=g_pageSubId || !known(state.id)) { close(); return; }
    const DWORD now=GetTickCount();
    static float width,height;
    const bool reset=opening || lastId<0 || now-frame.load()>180 || w!=width || h!=height;
    if (reset) {
        stop(); visible=heldMap=false;
        width=w; height=h; x=w*.5f; y=h*.5f;
        dx=dy=0; wheel=0;
    }
    static bool modal=false, body=false;
    static int lastSelection=-1;
    static unsigned content=0;
    static BYTE* menu=nullptr;
    if (reset || state.id!=lastId || state.modal!=modal || state.content!=content || state.menu!=menu) {
        if (state.id==lastId && (state.menu!=menu || state.content!=content) &&
            !(route.kind==Tab && route.next==state.id)) stop();
        menu=state.menu; content=state.content;
        if (state.modal!=modal) stop();
        modal=state.modal;
        armed=-1; changed=now; heldMap=false;
        down=l; right=r;
        if (testing) Log("menu mouse: page %d instance %p selected %d highlight %d warning %d",
            state.id,state.menu,state.selected,state.body,state.modal);
        if (testing && state.rows) Log("menu mouse: list %d rows %d choices %04X",state.id,state.rows,state.choices);
    }
    else if (body!=state.body || (testing && lastSelection!=state.selected)) {
        if (testing) Log("menu mouse: page %d selected %d highlight %d",state.id,state.selected,state.body);
    }
    lastSelection=state.selected; body=state.body;
    lastId=state.id; frame=now; owner=state.id; enabled=true;
    scale=h/1080.f; inMap=map;
    float a=0,b=0,c=0,d=0,e=0,f=0; WORD buttons=0;
    const bool pad=PausePad(a,b,c,d,e,f,buttons) && (buttons || a || b || c || d || e || f);
    const bool other=(hands && (pad || anyKey(k))) || now-manual.load()<50;
    // The system's own cursor place when it moves (same speed as on the desktop, same place as GTA IV's arrow), else the device's steps.
    float tx=0,ty=0; static float tx0=-1,ty0=-1; static int still=0; bool abs=false;
    bool outside=false;
    if (reset) still=0;
    if (truePlace(w,h,tx,ty,outside) && hands) {      // the test installs the hook too
        const bool moved=tx!=tx0 || ty!=ty0;
        if (moved) still=0; else if (dx || dy) ++still;
        abs=still<4;
        if (abs && (tx0<0 || reset)) { x=tx; y=ty; dx=dy=0; } else if (abs) { dx=moved ? tx-x : 0; dy=moved ? ty-y : 0; }
        tx0=tx; ty0=ty;
    }
    if (outside && hands) { dx=dy=0; wheel=0; l=r=false; visible=heldMap=false; }
    if (other) {
        if (abs) { x=tx; y=ty; } // tx0 already advanced while keyboard/pad hid the cursor
        visible=false; armed=-1; stop();
    }
    else if (dx || dy || wheel || (l && !down) || (r && !right)) visible=true;
    if (visible) {
        x=std::clamp(x+dx,2.f,w-2.f);
        y=std::clamp(y+dy,2.f,h-2.f);
    }
    click=visible && l && !down && !r;
    back=visible && r && !right && !l;
    down=physicalLeft; right=physicalRight; // entering the client with a held button is not a press
    if (!visible) { dx=dy=0; wheel=0; }
    if (map && l && click) heldMap=y>=top && now-changed>=100;
    // Only matching GetDeviceState calls are filtered. Don't require a recent game poll.
    if (testing && (click || back)) Log("menu mouse: real %s click on page %d at %.0f %.0f, game mouse read %d",
        click ? "left" : "right",state.id,x,y,filtered.load() && GetTickCount()-filtered.load()<180);
    if (!other && !reset && !l && !r) {
        command(w,h);
        if (map && click && y>=top && now-changed>=100) down=heldMap=true;
    }
    if (map && visible && y>=top && !state.modal && (dx || dy || click || heldMap || wheel)) {
        g_pmCurX=x-dx; g_pmCurY=y-dy;
        g_pmCurMoved=g_pmCurInit=true;
    }
}
static void mapInput(float& mx,float& my,long& z,bool& left,float top,bool& old) {
    if (!enabled || !inMap || state.modal || !visible || y<top || !focused()) {
        mx=my=0; z=0; old=left=heldMap=false;
        return;
    }
    mx=dx; my=dy; z=wheel; left=heldMap && down;
    if (!down) heldMap=false;
}

static bool issue(int key,unsigned name=0,int row=-1) {
    std::lock_guard<std::mutex> lock(gate);
    if (!key || !neutral || pending.key || !live(state.id) || (key==DIK_RETURN && !warning)) return false;
    const DWORD now=GetTickCount();
    pending={state,key,now,name,row,route.kind==None ? now : route.progress};
    if (testing) Log("menu mouse: page %d row %d body %d key %02X target %d",state.id,state.selected,state.body,key,row);
    return true;
}
static void navigate(int target) {
    route={Tab,target,state.id};
    route.budget=10; route.progress=GetTickCount();
}
static void select(int target,unsigned name,int adjust=0) {
    route={Row,target,state.id};
    route.name=name; route.adjust=adjust; route.budget=52; route.progress=GetTickCount();
}
static void advance(bool cards) {
    if (route.kind==None) return;
    const DWORD now=GetTickCount();
    const int id=state.id;
    auto& p=route;
    // Start the clock at the click, even if issue() cannot take a key.
    // Only a confirmed transition earns another interval.
    if (now-p.progress>=stallMs) {
        if (testing) Log("menu mouse: timeout page %d target %d key %02X expected %d",id,p.target,p.key,p.next);
        stop(); return;
    }
    if (state.modal || !live(id) || !p.budget) { stop(); return; }
    if (p.key) {
        // No retries on a timer. Each step has to change exactly the expected
        // state, and the keyboard must have returned a neutral sample.
        if (id!=p.page && id!=p.next) { stop(); return; }
        if (p.next>=0) {
            if (id!=p.next || now-changed<100) return;
            if (p.page==8 && id==8 && p.key==DIK_ESCAPE) {
                // Back to the category column or from a hosted page to Display.
                // A matching physical id alone cannot acknowledge either step.
                if (display.logical<0 || now-display.seen>180 || now-display.since<100) return;
                if (p.leavingOptions) {
                    if (display.logical!=p.logical) { stop(); return; }
                    if (display.options) return;
                } else if (display.logical!=8 || display.root!=index(8)) return;
            }
        } else if (p.key==DIK_ESCAPE) {
            if (state.body) return;
        } else if (p.key==DIK_RETURN) {
            if (!state.body || cards) return;
        } else {
            if (!state.body) { stop(); return; }
            if (state.selected==p.previous) return;
            if (state.rows) {
                const int step=p.key==DIK_DOWN ? 1 : -1;
                int expected=p.previous+step;
                while (expected>=0 && expected<state.rows && !(state.choices & (1u<<expected))) expected+=step;
                if (state.selected!=expected) { stop(); return; }
            }
            if ((p.key==DIK_DOWN && (state.selected<p.previous || state.selected>p.target)) ||
                (p.key==DIK_UP && (state.selected>p.previous || state.selected<p.target))) { stop(); return; }
        }
        if (now-p.issued<55) return;
        p.mayBack=p.key==DIK_ESCAPE && p.next>=0;
        p.page=id; p.key=0; p.next=-1; p.progress=now;
    }
    if (id!=p.page) { stop(); return; }
    int key=0,next=-1;
    if (p.kind==Tab) {
        const int at=index(id), target=std::max(0,p.target);
        const bool hosted=id==8 && display.logical>=256;
        if (!hosted && at==target && !(at==2 && state.body && !cards)) {
            if (!target && cfg.charPage) {
                g_charTab=p.target<0; g_charLeaveAt=0;
                if (g_charTab) g_plCat=-1;
            }
            stop(); return;
        }
        if (id==13 || id==14 || id==71 || id==72) { key=DIK_ESCAPE; next=id>=71 ? 5 : 0; }
        else if (at<0 || (at>=3 && !state.menu)) { stop(); return; }
        else if (hosted) {
            if (!p.mayBack || display.root<3 || display.root>7) { stop(); return; }
            if (now-display.seen>180 || now-display.since<100) return;
            p.logical=display.logical; p.leavingOptions=display.options;
            key=DIK_ESCAPE; next=display.options ? 8 : pages[display.root];
        } else if (state.body && !cards) {
            // A parent can already have focus on its first frame (71 -> 5).
            // Permit one list exit at start or after a confirmed child return.
            // Never repeat it or send Escape on a horizontal tab transition.
            if (!p.mayBack || at<2) { stop(); return; }
            if (now-changed<100) return;
            key=DIK_ESCAPE;
        } else {
            const int dir=((target-at+8)%8<=4) ? 1 : -1;
            next=pages[(at+dir+8)%8];
            key=dir>0 ? DIK_RIGHT : DIK_LEFT;
        }
    } else {
        if (!state.menu || (p.name && match(state.menu,p.name)!=p.target)) { stop(); return; }
        if (!state.body || cards) {
            if (p.budget!=52 || index(id)<0 || !warning) { stop(); return; }
            key=DIK_RETURN;
        } else if (state.selected!=p.target) key=p.target>state.selected ? DIK_DOWN : DIK_UP;
        else {
            if (!p.adjust) { stop(); return; }
            if (issue(p.adjust<0 ? DIK_LEFT : DIK_RIGHT,p.name,p.target)) p={};
            return;
        }
    }
    if (issue(key,p.name,p.target)) {
        p.key=key; p.issued=now; p.previous=state.selected; p.next=next; --p.budget;
    }
}

static bool second(int token) {
    const DWORD now=GetTickCount();
    if (token==armed && now-armedAt<2000) { armed=-1; return true; }
    armed=token; armedAt=now;
    return false;
}
static void action(bool cards,bool alert) {
    if (!live(state.id) || g_cardGoAt || !visible) { if (route.kind!=None) stop(); return; }
    if (route.kind!=None && route.page!=state.id && route.next!=state.id) stop();
    const int at=index(state.id);
    if (state.modal || alert) {
        if (route.kind!=None || click || back) stop();
        if (click && hot.kind!=Yes && hot.kind!=No) armed=-1;
        if ((back && state.modal) || (click && hot.kind==No && second(101))) issue(DIK_ESCAPE);
        else if (click && hot.kind==Yes && state.modal && alert && second(100)) issue(DIK_RETURN);
        return;
    }
    if (back || click || wheel) stop();
    if (back || (click && hot.kind==Back)) {
        armed=-1;
        if (inMap && g_plCat>=0) { g_plCat=-1; g_plSel=0; }
        // Only an explicit left click on the footer can exit from a root.
        else if (!back || state.id==13 || state.id==14 || state.id==71 || state.id==72 ||
                 (!cards && state.body && at>=2)) issue(DIK_ESCAPE);
        return;
    }
    if (wheel && !inMap) {
        armed=-1;
        const int dir=wheel>0 ? -1 : 1;
        if (cards) g_cardSel=std::clamp((int)g_cardSel+dir,0,CARD_N-1);
        else if (at!=2 && (state.menu || at==1 || state.id==14)) issue(dir<0 ? DIK_UP : DIK_DOWN);
        return;
    }
    if (click) {
        if (testing) Log("menu mouse: hit %d item %d side %d page %d selected %d body %d",
            int(hot.kind),hot.item,side(),state.id,state.selected,state.body);
        if (hot.kind!=Row && hot.kind!=Accept) armed=-1;
        if (hot.kind==Tab) navigate(hot.item);
        else if (hot.kind==TopArrow) {
            const int first=cfg.charPage ? -1 : 0;
            int i=(g_charTab ? -1 : at<0 ? 3 : std::min(at,3))+hot.item;
            navigate(i<first ? 3 : i>3 ? first : i);
        } else if (hot.kind==ChipArrow) {
            int current=at>=3 ? at : state.id>=71 ? 3 : 7;
            if (state.id==8 && display.logical>=256 && display.root>=3 && display.root<=7) current=display.root;
            navigate(3+(current-3+hot.item+5)%5);
        } else if (cards && (hot.kind==Card || hot.kind==Accept)) {
            if (hot.kind==Card && hot.item!=g_cardSel) g_cardSel=hot.item;
            else {
                const int target=g_cardSel;
                // Same category indices as CardsKeys. Enter opens General,
                // then advance waits for native focus and walks to the card.
                if (state.id==4 && !state.body && target>=0 && target<CARD_N) select(target,0);
            }
        } else if (hot.kind==Row && !cards) {
            const int adjust=state.rows ? 0 : side();
            // Never walk to a row and activate it in the same gesture.
            const bool selected=state.body && hot.item==state.selected;
            const bool guarded=state.id==0 || state.id==13 || state.id==14;
            const bool accept=guarded ? second(hot.item) : true;
            if (selected && !adjust && accept) issue(DIK_RETURN,hot.name,hot.item);
            else if (!selected || adjust) select(hot.item,hot.name,adjust);
        } else if (hot.kind==Accept && !inMap && state.menu && !state.rows) {
            if (!state.body || state.id!=0 || second(200+state.selected)) issue(DIK_RETURN);
        }
    }
    advance(cards);
}
// Present has already reapplied the saved state block. Remix also needs a
// real stream change after UP draws. Keep the original offset and stride.
static void rebind(IDirect3DDevice9* dev) {
    if (!enabled || !visible) return;
    IDirect3DVertexBuffer9* vb=nullptr;
    UINT offset=0,stride=0;
    if (SUCCEEDED(dev->GetStreamSource(0,&vb,&offset,&stride)) && vb) {
        dev->SetStreamSource(0,nullptr,0,0);
        dev->SetStreamSource(0,vb,offset,stride);
        vb->Release();
    }
}
static void finish(IDirect3DDevice9* dev,bool cards,bool alert,float bar) {
    if (!enabled) return;
    if (logCount) logged[state.id]=true;
    alert=alert && !cards && index(state.id)!=0;
    if ((alert || state.modal) && hot.kind!=Yes && hot.kind!=No) hot={};
    if (GetTickCount()-changed<100) { click=back=false; wheel=0; }
    action(cards,alert);
    if (!visible || !focused()) return;
    static Batch b;
    b.v.clear();
    const float s=scale;
    if (hot.kind!=None) {
        const auto& h=hot;
        const bool confirmed=(h.kind==Yes && armed==100) || (h.kind==No && armed==101) ||
            (h.kind==Row && armed==h.item);
        RoundRect(b,h.l,h.t,h.r,h.b,4*s,15,Acc(.46f,confirmed && GetTickCount()-armedAt<2000 ? .36f : .19f));
        RoundRect(b,h.l,h.b-2*s,h.r,h.b,s,15,Acc(.45f,.94f));
    }
    // The map already draws its own ring over the terrain.
    if (!inMap || y<bar || hot.kind!=None || PlacesPanel(x,y,bar,s,g_plCat,g_plRowsN)) {
        const UIRect uv=WhiteUV();
        for (int pass=0;pass<2;++pass) {
            const DWORD color=pass ? RGBA(252,252,255,.98f) : RGBA(22,20,34,.72f);
            const float r=12*s, t=(pass?.95f:1.95f)*s;
            for (int j=0;j<4;++j) for (int i=0;i<6;++i) {
                float a=j*1.5707963f-.50f+i/6.f;
                auto point=[&](float u,float d)->V {
                    return {x+cosf(u)*d,y+sinf(u)*d,0,1,color,uv.u0,uv.v0,0,0};
                };
                V q[]={point(a,r-t),point(a,r+t),point(a+1/6.f,r+t),point(a+1/6.f,r-t)};
                b.FanN(q,4,false);
            }
            RoundRect(b,x-t,y-t,x+t,y+t,t,15,color);
        }
    }
    if (!b.v.empty()) { dev->SetTexture(0,g_uiTex); UiSampler(dev); Flush(dev,b); }
}
} // MenuMouse
