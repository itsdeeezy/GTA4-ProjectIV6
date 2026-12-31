// IV6 Script Hook helper: lets Aru's ScriptHook.dll 0.5.1 (2010, shipped unaltered) work in GTA IV: The Complete Edition.
//
// ScriptHook asks one object about the game: 15 questions, one class for each game version it knows (1.0.1.0 to EFLC 1.1.2.0).
// Complete Edition is not among them, so it gives up. We answer for it: when Windows has mapped ScriptHook.dll and before its
// first line of code runs, the 15 answers of its last class are replaced by ours.
//
// Where the facts come from: the 15 questions from ScriptHook.dll itself, the addresses from GTAIV.exe 1.2.0.59. They are found by
// code patterns, never by fixed numbers; when one is missing or not certain, nothing is changed and the log says which.
// Nothing here comes from the older helper aCompleteEditionHook.asi: only its name is looked for, so the two never meet.
// ScriptHook's own refusal to run scripts in multiplayer is not touched.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <intrin.h>
#include <d3d9.h>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>

static HMODULE g_self;
static wchar_t g_log[MAX_PATH];

static void Log(const char* format, ...)
{
    char line[600];
    va_list a; va_start(a, format); int n = _vsnprintf_s(line, sizeof line - 3, _TRUNCATE, format, a); va_end(a);
    if (n < 0) n = (int)strlen(line);
    line[n++] = '\r'; line[n++] = '\n';
    HANDLE f = CreateFileW(g_log, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD w; WriteFile(f, line, (DWORD)n, &w, nullptr); CloseHandle(f);
}

// ---- the game ------------------------------------------------------------------------------------------------------------------
struct Game {
    BYTE* threads;         // rage::atArray<scrThread*>: pointer, count
    LONG* threadNumber;    // number of the last script thread started
    void** running;        // script thread that runs now
    BYTE** globals;        // script variables
    BYTE* natives;         // hash table of the natives: entries, size
    void* tick;            // GtaThread::Tick
    void* kill;            // GtaThread::Kill
    LONG* playerIndex;     // -1 = no player yet
    void** players;
    HWND* window;
    IDirect3DDevice9** device;   // the game's own wrapper round Direct3D's device, see Device
};
static Game g;

// The game is this process. Only the lab test (IV6_LAB) hands over a copy of GTAIV.exe that is mapped, not running.
static HMODULE GameModule()
{
#ifdef IV6_LAB
    char v[32]; if (GetEnvironmentVariableA("IV6_LAB_GAME", v, sizeof v)) return (HMODULE)(uintptr_t)strtoul(v, nullptr, 16);
#endif
    return GetModuleHandleW(nullptr);
}

struct Image { BYTE* base; BYTE* code; size_t codeSize; size_t size; };
static bool Open(HMODULE m, Image& i)
{
    i.base = (BYTE*)m;
    auto* nt = (IMAGE_NT_HEADERS*)(i.base + ((IMAGE_DOS_HEADER*)i.base)->e_lfanew);
    i.size = nt->OptionalHeader.SizeOfImage; i.code = nullptr;
    auto* s = IMAGE_FIRST_SECTION(nt);
    for (int k = 0; k < nt->FileHeader.NumberOfSections; k++)
        if (!memcmp(s[k].Name, ".text", 6)) { i.code = i.base + s[k].VirtualAddress; i.codeSize = s[k].Misc.VirtualSize; }
    return i.code != nullptr;
}

// The only place in the game's code that looks like the pattern; null when there is none or more than one.
// same > 0: several places will do when all of them hold the same address there. Part of the game's code is encoded in the file and
// readable only in the running game, so a pattern that is alone in the file can have a twin at run time (the graphics device has).
static BYTE* Find(const Image& im, const char* pattern, int same = 0)
{
    BYTE v[96]; bool any[96]; int n = 0;
    for (const char* p = pattern; *p && n < 96;) {
        if (*p == ' ') { p++; continue; }
        if (*p == '?') { any[n] = true; v[n++] = 0; p++; continue; }
        auto hex = [](char c) { return c <= '9' ? c - '0' : c - 'A' + 10; };
        any[n] = false; v[n++] = (BYTE)(hex(p[0]) * 16 + hex(p[1])); p += 2;
    }
    BYTE* hit = nullptr; BYTE* end = im.code + im.codeSize - n;
    for (BYTE* p = im.code; p < end; p++) {
        p = (BYTE*)memchr(p, v[0], end - p);
        if (!p) break;
        int k = 1; while (k < n && (any[k] || p[k] == v[k])) k++;
        if (k < n) continue;
        if (hit && (!same || *(DWORD*)(hit + same) != *(DWORD*)(p + same))) return nullptr;
        if (!hit) hit = p;
    }
    return hit;
}

static const char* FindGame(const Image& im)
{
    auto data = [&](BYTE* at) { BYTE* p = *(BYTE**)at; return p >= im.code + im.codeSize && p < im.base + im.size ? p : nullptr; };
    BYTE* p;
    // a new script thread gets the next number and a place in the list
    if (!(p = Find(im, "8B 0D ? ? ? ? A1 ? ? ? ? FF 05 ? ? ? ? 41 89 0D ? ? ? ? 8B 04 06 5E 5D 89 48 04"))) return "script threads";
    g.threadNumber = (LONG*)data(p + 2); g.threads = data(p + 7);
    // scrThread::Kill compares with the thread that runs
    if (!(p = Find(im, "56 8B F1 39 35 ? ? ? ? 75 10 C7 46 6C ? ? ? ? C7 46 0C 02 00 00 00 5E C3 FF 76 08"))) return "running script";
    g.running = (void**)data(p + 5);
    // scrThread::Run loads the script variables
    if (!(p = Find(im, "8B 40 08 89 44 24 20 A1 ? ? ? ? 89 44 24 4C A1 ? ? ? ? 89 44 24 44 8B 47 58"))) return "script variables";
    g.globals = (BYTE**)data(p + 8);
    // registering a native: calls the function that keeps the table, which starts by reading its size (second member)
    if (!(p = Find(im, "FF 74 24 08 FF 74 24 08 E8 ? ? ? ? 84 C0 75 13 6A 00 FF 74 24 08 68 ? ? ? ? E8"))) return "natives";
    p = p + 13 + *(int*)(p + 9);
    if (p < im.code || p > im.code + im.codeSize - 16 || p[0] != 0x56 || p[1] != 0x8B || p[2] != 0x35) return "table of natives";
    g.natives = data(p + 3); if (g.natives) g.natives -= 4;
    if (!(p = Find(im, "56 6A 18 8B F1 E8 ? ? ? ? 50 8D 46 70 50 E8 ? ? ? ? 83 C4 0C 80 BE 9C 00 00 00 00 C6 86 87 00 00 00 00 74 07 8B 46 0C 5E C2 04 00"))) return "script tick";
    g.tick = p;
    if (!(p = Find(im, "57 8B F9 8B 0D ? ? ? ? 57 8B 01 FF 50 04 0F BE 87 9E 00 00 00 83 E8 00 74 63 48"))) return "script end";
    g.kill = p;
    if (!(p = Find(im, "A1 ? ? ? ? 83 F8 FF 75 0A 33 C0 0F BE 80 E6 04 00 00 C3 8B 04 85 ? ? ? ? 0F BE 80 E6 04 00 00 C3"))) return "player";
    g.playerIndex = (LONG*)data(p + 1); g.players = (void**)data(p + 23);
    if (!(p = Find(im, "68 00 00 08 80 6A F0 FF 35 ? ? ? ? C7 05 ? ? ? ? ? ? ? ? FF 15 ? ? ? ? 6A 20"))) p = nullptr;
    g.window = p ? (HWND*)data(p + 9) : nullptr;                                 // missing: the device knows it too
    if (!(p = Find(im, "A1 ? ? ? ? 68 01 00 FF 70 8B 08 68 9A 00 00 00 50 FF 91 E4 00 00 00", 1))) return "graphics device";
    g.device = (IDirect3DDevice9**)data(p + 1);
    if (!g.threadNumber || !g.threads || !g.running || !g.globals || !g.natives || !g.playerIndex || !g.players || !g.device)
        return "an address outside the game's data";
    return nullptr;
}

// ---- the 15 answers ------------------------------------------------------------------------------------------------------------
// ScriptHook calls them as members: the object in ecx, the rest on the stack, cleaned by the callee. __fastcall with an unused
// second argument is the same thing.
struct Version { void** table; DWORD base; };
static BYTE* g_sh;                                                              // ScriptHook.dll in memory
static const DWORD kTable = 0x3EECC, kTranslated = 0x1865974, kNumberCall = 0x16B8A;   // its last class; that class's table of natives; see RunningThread

static const char* __fastcall Name(Version*, void*)                             // for scripthook.log
{
    static char name[64] = "Complete Edition";
    if (HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(1), MAKEINTRESOURCEW(16)))
        if (HGLOBAL h = LoadResource(nullptr, r)) {
            auto* b = (const BYTE*)LockResource(h);
            for (DWORD i = 0, n = SizeofResource(nullptr, r); b && i + 16 < n; i += 4)
                if (*(DWORD*)(b + i) == 0xFEEF04BD) {
                    const DWORD hi = *(DWORD*)(b + i + 8), lo = *(DWORD*)(b + i + 12);
                    sprintf_s(name, "Complete Edition %lu.%lu.%lu.%lu (Project IV6 helper)", hi >> 16, hi & 0xFFFF, lo >> 16, lo & 0xFFFF); break;
                }
        }
    return name;
}

// "Is it this version?" The object's base is only used by the one answer we keep (natives by their old names: ScriptHook translates
// its 2,940 names itself). It adds a fixed distance to the base, so the base is chosen to land on the Complete Edition table.
static bool __fastcall Detect(Version* v, void*) { v->base = (DWORD)(uintptr_t)g.natives - kTranslated; return true; }

// How many of ScriptHook's registered threads sit in the game's list (+0xB0 is the game thread whose place one has taken).
static int Running()
{
    int n = 0;
    __try { for (DWORD** i = *(DWORD***)(g_sh + 0x4FE38), ** end = *(DWORD***)(g_sh + 0x4FE3C); i && i < end; i++) if (*i && (*i)[0xB0 / 4]) n++; }
    __except (EXCEPTION_EXECUTE_HANDLER) {}                                      // the list is just growing: ask again in a second
    return n;
}

// True once for each new game: ScriptHook ends its threads, waits 2 s and starts them. Its own thread asks once a second.
// A load ends the game's threads, ours among them, and makes a new record of the player, but mostly at the address of the old one (10 of
// 11 loads in one run). So the address alone will not do: it is a new game, too, when the player was away and no script runs any more, and,
// as the time without a player can fall between two questions, when a player has been there for 3 s without any script. That last one
// never before the scripts have run once, and not again within 5 s of the last start.
static bool __fastcall NewPlayer(Version*, void*)
{
    static LONG index = -1; static void* player; static bool away, ran, told; static DWORD alone, started;
    const LONG i = *g.playerIndex; void* p = i < 0 || i > 31 ? nullptr : g.players[i];
    if (!p) { away = true; alone = 0; return false; }
    const DWORD now = GetTickCount(); const int on = Running(); const char* why = nullptr;
    if (on) { ran = true; told = false; alone = 0; }
    if (i != index || p != player) why = "a new record";
    else if (on || !ran) { away = false; return false; }
    else if (away) why = "the player was away, the same record";
    else {
        if (!alone) alone = now ? now : 1;
        if (now - alone < 3000 || now - started < 5000) return false;
        why = "a player but no script, the same record";
    }
    if (!told) Log("scripts are started: %s (%p)", why, p);
    index = i; player = p; away = false; told = true; alone = 0; started = now; return true;
}

// Script variables: ScriptHook expects a pointer to the pointer at +8 and counts its own threads at +0x14. Complete Edition keeps one
// pointer less and uses that counter to free the variables, so it gets a counter of its own.
static DWORD g_variables[8];
static void* __fastcall Variables(Version*, void*) { g_variables[2] = (DWORD)(uintptr_t)g.globals; return g_variables; }

// The running thread at +8 and the last thread number at +4 were neighbours in the old versions. Here they are apart, and the word
// before "running" is the size of the script variables. Only one place in ScriptHook wants the number: it is known by its address.
static void* __fastcall RunningThread(Version*, void*)
{
    return (BYTE*)_ReturnAddress() == g_sh + kNumberCall ? (BYTE*)g.threadNumber - 4 : (BYTE*)g.running - 8;
}
static void* __fastcall Threads(Version*, void*) { return g.threads; }
static void* __fastcall Natives(Version*, void*) { return g.natives; }
static int __fastcall Tick(Version*, void*, void* thread, DWORD ops) { return ((int(__thiscall*)(void*, DWORD))g.tick)(thread, ops); }
static void __fastcall Kill(Version*, void*, void* thread) { ((void(__thiscall*)(void*))g.kill)(thread); }

static DWORD __fastcall Hash(Version*, void*, const char* s)                    // the game's name hash: lower case, one at a time
{
    DWORD h = 0;
    for (; s && *s; s++) { BYTE c = (BYTE)*s; if (c >= 'A' && c <= 'Z') c += 32; else if (c == '\\') c = '/'; h += c; h += h << 10; h ^= h >> 6; }
    h += h << 3; h ^= h >> 11; return h + (h << 15);
}
// Where ScriptHook may put its own device in front of the real one. The game never talks to Direct3D's device through its global: that is a
// wrapper of its own, and dozens of places read the real device out of the wrapper to make textures and buffers. Pointing at the global puts
// ScriptHook's device in the wrapper's place, and the game reads the real one out of ScriptHook's memory: a crash at 429399 as soon as
// something is loaded. So: the place inside the wrapper. How far in, the game's code says; it is read at the first question, when all of the
// code is readable for certain.
static IDirect3DDevice9** __fastcall Device(Version*, void*)
{
    static IDirect3DDevice9* none; static DWORD inner; static bool asked;
    BYTE* wrapper = *(BYTE**)g.device; if (!wrapper) return &none;
    if (!asked) {
        asked = true; Image im;
        if (BYTE* p = Open(GameModule(), im) ? Find(im, "A1 ? ? ? ? 6A 00 8B 88 ? ? ? ? 8D 7D 40 8B 01", 9) : nullptr)
            if (*(void**)(p + 1) == g.device && *(DWORD*)(p + 9) < 0x4000 && !(*(DWORD*)(p + 9) & 3)) inner = *(DWORD*)(p + 9);
        if (inner) Log("Direct3D's device is at +%lX in the game's own", inner); else Log("the place of Direct3D's device is not known: scripts will not run");
    }
    return inner ? (IDirect3DDevice9**)(wrapper + inner) : &none;
}
static HWND __fastcall Window(Version*, void*)
{
    if (g.window) return *g.window;
    D3DPRESENT_PARAMETERS pp = {}; IDirect3DSwapChain9* chain = nullptr;
    IDirect3DDevice9* d = *Device(nullptr, nullptr);
    if (d && SUCCEEDED(d->GetSwapChain(0, &chain))) { chain->GetPresentParameters(&pp); chain->Release(); }
    return pp.hDeviceWindow;
}

// The game fills these in a part of its code we do not look into. ScriptHook only hands them on, so the window's size will do.
static void* __fastcall Present(Version*, void*)
{
    static D3DPRESENT_PARAMETERS pp; RECT r = {}; const HWND w = Window(nullptr, nullptr);
    if (w) GetClientRect(w, &r);
    pp.BackBufferWidth = r.right; pp.BackBufferHeight = r.bottom; pp.BackBufferFormat = D3DFMT_X8R8G8B8; pp.BackBufferCount = 1;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD; pp.hDeviceWindow = w; pp.Windowed = TRUE;
    return &pp;
}

// ---- ScriptHook's loop over its scripts ------------------------------------------------------------------------------------------
// It walks a list that grows while ScriptHookDotNet still loads: the old loop then ends the game (scripthook.dll+0x20861). Same loop
// over a copy of the list. Our VIMinimap.asi carries the same cure and leaves it alone when it is already in place.
typedef void(__fastcall* Run_t)(void*, void*, void*);
static HRESULT __stdcall Loop(void* arg)
{
    __try {
        BYTE* list = ((BYTE*(__cdecl*)())(g_sh + 0x33A0))();
        void* copy[512]; int n = 0;
        for (void** i = *(void***)(list + 0x10); i && i < *(void***)(list + 0x14) && n < 512; i++) copy[n++] = *i;
        for (int k = 0; k < n; k++) {
            bool still = false;
            for (void** i = *(void***)(list + 0x10); i && i < *(void***)(list + 0x14); i++) if (*i == copy[k]) { still = true; break; }
            if (still && copy[k]) ((Run_t)(*(void***)copy[k])[4])(copy[k], nullptr, arg);
        }
    } __except (GetExceptionCode() == 0xE06D7363 ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {}   // C++ errors only, as before
    void* device = *(void**)((BYTE*)arg + 4);                                    // the frame is closed in any case, the game gets the answer
    return ((HRESULT(__stdcall*)(void*))(*(void***)device)[42])(device);         // EndScene
}

// ---- putting it in ---------------------------------------------------------------------------------------------------------------
static bool Write(void* at, const void* what, size_t n)
{
    DWORD old; if (!VirtualProtect(at, n, PAGE_EXECUTE_READWRITE, &old)) return false;
    memcpy(at, what, n); VirtualProtect(at, n, old, &old); FlushInstructionCache(GetCurrentProcess(), at, n); return true;
}

static void Install()
{
    static const DWORD was[15] = { 0x4FD0, 0x4FE0, 0x4590, 0x5000, 0x5040, 0x5050, 0x5060, 0x56A0, 0x5070, 0x5080, 0x50A0, 0x50C0, 0x50F0, 0x5100, 0x5110 };
    void* ours[15] = { &Name, &Detect, nullptr, &NewPlayer, &Variables, &RunningThread, &Threads, nullptr, &Natives, &Tick, &Kill, &Hash, &Window, &Device, &Present };
    void** table = (void**)(g_sh + kTable);
    for (int i = 0; i < 15; i++) if (table[i] != g_sh + was[i]) { Log("ScriptHook.dll is changed already (answer %d): left alone", i); return; }
    static const BYTE call[] = { 0xFF, 0xD2, 0x8B, 0x48, 0x04, 0x41, 0x89, 0x48, 0x04 };       // the one call that wants the thread number
    if (memcmp(g_sh + kNumberCall - 2, call, sizeof call)) { Log("ScriptHook.dll: the thread number call is not where it should be: left alone"); return; }
    for (int i = 0; i < 15; i++) if (!ours[i]) ours[i] = table[i];
    if (!Write(table, ours, sizeof ours)) { Log("ScriptHook.dll cannot be written to (error %lu)", GetLastError()); return; }
    void** loop = (void**)(g_sh + 0x3E87C); void* mine = &Loop; const bool cure = *loop == g_sh + 0x3AF0 && Write(loop, &mine, 4);
    Log("ScriptHook 0.5.1 at %p answers for Complete Edition; script loop %s", g_sh, cure ? "cured" : "left as it is");
}

static BYTE* g_entry; static BYTE g_entryBytes[5];
static BOOL WINAPI Entry(HINSTANCE h, DWORD reason, LPVOID reserved)            // stands before ScriptHook's DllMain, once
{
    Write(g_entry, g_entryBytes, 5);
    Install();
    return ((BOOL(WINAPI*)(HINSTANCE, DWORD, LPVOID))g_entry)(h, reason, reserved);
}

struct Name16 { USHORT bytes, room; const wchar_t* text; };
struct Loaded { ULONG flags; const Name16* full; const Name16* name; void* base; ULONG size; };
static void CALLBACK OnLoad(ULONG reason, const Loaded* d, void*)                // Windows: a DLL is mapped, none of its code has run
{
    static const wchar_t want[] = L"ScriptHook.dll";
    if (reason != 1 || g_sh || d->name->bytes != sizeof want - 2 || _wcsnicmp(d->name->text, want, sizeof want / 2 - 1)) return;
    BYTE* b = (BYTE*)d->base; auto* nt = (IMAGE_NT_HEADERS*)(b + ((IMAGE_DOS_HEADER*)b)->e_lfanew);
    if (nt->FileHeader.TimeDateStamp != 0x4C00493C || nt->OptionalHeader.SizeOfImage != 499712 || nt->OptionalHeader.AddressOfEntryPoint != 0x231F9) {
        Log("another ScriptHook.dll (stamp %08lX): only 0.5.1 is known, left alone", nt->FileHeader.TimeDateStamp); return;
    }
    static const BYTE start[] = { 0x8B, 0xFF, 0x55, 0x8B, 0xEC };
    g_sh = b; g_entry = b + 0x231F9; memcpy(g_entryBytes, g_entry, 5);
    if (memcmp(g_entryBytes, start, 5)) { Log("ScriptHook.dll starts differently: left alone"); return; }
    BYTE jump[5] = { 0xE9 }; *(int*)(jump + 1) = (int)((BYTE*)&Entry - (g_entry + 5));
    if (!Write(g_entry, jump, 5)) Log("ScriptHook.dll cannot be written to (error %lu)", GetLastError());
}

static bool OlderHelper(const wchar_t* folder)
{
    static const wchar_t* const sub[] = { L"", L"plugins\\", L"scripts\\", L"update\\" };
    for (auto* s : sub) { wchar_t p[MAX_PATH]; if (swprintf_s(p, L"%s%saCompleteEditionHook.asi", folder, s) > 0 && GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES) return true; }
    return false;
}

static void Start()
{
    wchar_t folder[MAX_PATH]; GetModuleFileNameW(nullptr, folder, MAX_PATH);
    if (wchar_t* s = wcsrchr(folder, L'\\')) s[1] = 0;
    swprintf_s(g_log, L"%sIV6ScriptHook.log", folder); DeleteFileW(g_log);
    if (OlderHelper(folder)) { Log("aCompleteEditionHook.asi is installed: it does this job, nothing changed. Remove it to use this one"); return; }
    if (GetModuleHandleW(L"ScriptHook.dll")) { Log("ScriptHook.dll was loaded before this file: too late. This file has to come first by name"); return; }
    Image im; const char* missing = Open(GameModule(), im) ? FindGame(im) : "code";
    if (missing) { Log("this version of the game is not known (%s): nothing changed, scripts will not run", missing); return; }
    auto add = (LONG(NTAPI*)(ULONG, void*, void*, void**))GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "LdrRegisterDllNotification");
    static void* cookie; const LONG e = add ? add(0, (void*)&OnLoad, nullptr, &cookie) : -1;
    if (e) { Log("Windows does not tell when ScriptHook.dll loads (%08lX): nothing changed", e); return; }
    const DWORD b = (DWORD)(uintptr_t)im.base - 0x400000; auto n = [&](const void* p) { return p ? (DWORD)(uintptr_t)p - b : 0; };
    Log("game found: threads %X number %X running %X variables %X natives %X tick %X kill %X player %X %X window %X device %X", n(g.threads), n(g.threadNumber),
        n(g.running), n(g.globals), n(g.natives), n(g.tick), n(g.kill), n(g.playerIndex), n(g.players), n(g.window), n(g.device));
}

BOOL APIENTRY DllMain(HMODULE self, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = self; DisableThreadLibraryCalls(self);
        HMODULE stay; GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, (LPCWSTR)&DllMain, &stay);
        Start();
    }
    return TRUE;
}
