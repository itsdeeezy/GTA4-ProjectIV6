// CharacterSwitch.asi - GTA IV CE 1.2.0.59: live Niko / Johnny / Luis switch through the game's own save + load.
// The SHDN script (CharacterSwitch.cs) asks for a save or a load through the exports below; the work runs on the
// main thread inside the game's per-frame process (hook on 0x5C2670), exactly like the pause menu does it:
//   save: 0x8C7700(slot)  (the game processes the queued save by itself; state [0x11730F8] back to 0 when done)
//   load: 0x8C7670(slot), then poll 0x8C8F90 every frame (1 = reading, 0 = done, 2 = failed); on 0 the menu's own
//         success steps: 0x9B6740(this 0x128E310, 0, 0, 1), byte [0x18B6EFC] = 1, 0x5A2A80(). The main loop then
//         restarts the session in the save's episode (0x5C1980, [0x1173240]) - in process, no relaunch.
// Test channel: lines in <game>\switch_test.txt ("save <slot>", "load <slot>", "ep") are run from the frame hook.
#include <windows.h>
#include <stdio.h>
#include <intrin.h>
#include <MinHook.h>

static FILE* g_log; static DWORD g_t0; static uintptr_t g_d; static CRITICAL_SECTION g_cs; static char g_dir[MAX_PATH];
static void Log(const char* fmt, ...) {
    if (!g_log) return;
    EnterCriticalSection(&g_cs);
    SYSTEMTIME st; GetLocalTime(&st);
    fprintf(g_log, "%02d:%02d:%02d.%03d %8.3f ", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, (GetTickCount() - g_t0) / 1000.0);
    va_list a; va_start(a, fmt); vfprintf(g_log, fmt, a); va_end(a);
    fputc('\n', g_log); fflush(g_log);
    LeaveCriticalSection(&g_cs);
}
template <class T> static T* P(uintptr_t va) { return (T*)(va + g_d); }
static DWORD g_mainTid; static void ProfileStart(int secs); static bool g_rtLoadOpt = true; extern "C" void RtOffForLoad(); extern "C" void RtOnSoon(DWORD ms); static bool g_trace0; static volatile LONG g_rebuildArm;

static uintptr_t FindPattern(const char* pat) {
    BYTE b[64]; bool m[64]; int n = 0;
    for (const char* p = pat; *p && n < 64;) {
        while (*p == ' ') p++; if (!*p) break;
        if (*p == '?') { m[n] = false; b[n++] = 0; while (*p == '?') p++; }
        else { m[n] = true; b[n++] = (BYTE)strtoul(p, nullptr, 16); p += 2; }
    }
    uintptr_t base = (uintptr_t)GetModuleHandleA(0);
    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)base; IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    IMAGE_SECTION_HEADER* sh = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++, sh++) {
        if (!(sh->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        BYTE* lo = (BYTE*)(base + sh->VirtualAddress); BYTE* hi = lo + sh->Misc.VirtualSize - n;
        for (BYTE* q = lo; q < hi; q++) { int k = 0; for (; k < n; k++) if (m[k] && q[k] != b[k]) break; if (k == n) return (uintptr_t)q; }
    }
    return 0;
}
#include "overlay.inc"

// ---- game functions (file VAs) ----
typedef int(__cdecl* SaveSlot_t)(int); typedef int(__cdecl* LoadSlot_t)(int); typedef int(__cdecl* LoadPoll_t)();
typedef void(__thiscall* Fe9B6740_t)(void*, int, int, int); typedef void(__cdecl* CloseFe_t)(); typedef void(__thiscall* BufInit_t)(void*);
#define FN(t, va) ((t)(uintptr_t)((va) + g_d))

// ---- requests from the script / test channel ----
static volatile LONG g_reqSave = -100, g_reqLoad = -100, g_reqLoadEp = -1;
static int g_loadStage, g_loadSlot, g_loadEp, g_saveStage, g_saveSlot; static DWORD g_stageT;
static volatile LONG g_loadResult = 0, g_saveResult = 0;      // 0 idle, 1 working, 2 done ok, 3 failed

extern "C" __declspec(dllexport) int CS_Episode() { return *P<int>(0x11D6FD0); }
extern "C" __declspec(dllexport) int CS_LoadedEpisode() { return *P<int>(0x11D6FD4); }
extern "C" __declspec(dllexport) int CS_Save(int slot) { if (g_saveResult == 1) return 0; g_saveResult = 1; InterlockedExchange(&g_reqSave, slot); return 1; }
extern "C" __declspec(dllexport) int CS_SaveResult() { return g_saveResult; }
// episode: the save's episode (0 IV, 1 TLAD, 2 TBoGT) - the session restarts in it; -1 = keep the current one
extern "C" __declspec(dllexport) int CS_Load(int slot, int episode) { if (g_loadResult == 1) return 0; g_loadResult = 1; g_reqLoadEp = episode; InterlockedExchange(&g_reqLoad, slot); return 1; }
extern "C" __declspec(dllexport) int CS_LoadResult() { return g_loadResult; }
// 0 = running; 1 = not GTA IV 1.2.0.59 (nothing hooked); 2 = the frame hook failed. The script asks before anything
// else (CS_Episode reads game memory at 1.2.0.59 addresses) and tells the player instead of doing nothing.
static int g_status = 2;
extern "C" __declspec(dllexport) int CS_Status() { return g_status; }
extern "C" __declspec(dllexport) int CS_Version() { return 5; }
// the arrival spot goes into the save data itself: once the file is read, his saved position (the exact floats the
// script recorded when it saved him) is replaced by the spot, so the game spawns him there and streams that area during
// its own load (no second load after a teleport)
static volatile LONG g_patchOn, g_spawnPending; static float g_patchOld[3], g_patchNew[3];
// after a load the game puts him at the safe house nearest to where he was saved (0x8C7FC0: entry [0x1032110] of the table
// at 0x12DDB00, 64 bytes each, x y z at +0) and streams that area (the long "load all requested" wait). For the one call
// after a switch the arrival spot is written into that entry and put back right after: he spawns at the spot and the
// game streams the right area during its own load.
// ---- natives from the asi: ScriptHook.dll's own handler table (the lookup VIMinimap uses: its object at +0x4FE04,
// vtbl +0x2C = name hash, +0x1C = the open-addressed table of {hash, handler}); call context {ret*, argc, args*, 0}
typedef unsigned(__thiscall* ShHash_t)(void*, const char*); typedef void*(__thiscall* ShTable_t)(void*); typedef void(__cdecl* Native_t)(void*);
static Native_t NativeFn(const char* name) {
    HMODULE sh = GetModuleHandleA("ScriptHook.dll"); if (!sh) return 0;
    __try {
        void* obj = *(void**)((char*)sh + 0x4FE04); if (!obj) return 0;
        void** vt = *(void***)obj;
        void* tab = ((ShTable_t)vt[0x1C / 4])(obj); unsigned* ents = *(unsigned**)tab; unsigned size = ((unsigned*)tab)[1];
        if (!ents || !size) return 0;
        unsigned h = ((ShHash_t)vt[0x2C / 4])(obj, name), idx = h % size, k = h;
        for (int g = 0; g < 400; g++) { unsigned eh = ents[idx * 2]; if (eh <= 1) break; if (eh == h) return (Native_t)ents[idx * 2 + 1]; k = (k >> 1) + 1; idx = (k + idx) % size; }
    } __except (1) {}
    return 0;
}
static int CallNative(Native_t f, int argc, int a0, int a1, int a2, bool* ok) {
    static int ret[4], args[8], ctx[4];
    ctx[0] = (int)(uintptr_t)ret; ctx[1] = argc; ctx[2] = (int)(uintptr_t)args; ctx[3] = 0; ret[0] = 0; args[0] = a0; args[1] = a1; args[2] = a2;
    *ok = true; __try { f(ctx); } __except (1) { *ok = false; }
    return ret[0];
}
// what the arrival scene needs (his ride, a prop, a clip set) is asked for right before the game's own "load all requested"
// at the spawn: it streams in with his area instead of ~1.3 s after the scripts start
static volatile LONG g_preRide, g_preProp; static char g_preAnims[64];
extern "C" __declspec(dllexport) void CS_Preload(int ride, int prop, const char* anims) {
    g_preRide = ride; g_preProp = prop; strncpy(g_preAnims, anims ? anims : "", 63); g_preAnims[63] = 0;
}
static void Preload() {
    if (!g_preRide && !g_preProp && !g_preAnims[0]) return;
    static Native_t req, reqA;
    if (!req) req = NativeFn("REQUEST_MODEL");
    if (!reqA) reqA = NativeFn("REQUEST_ANIMS");
    if (g_trace0 && req) { unsigned char* b = (unsigned char*)req; char hx[200]; int n = 0; for (int i = 0; i < 48; i++) n += sprintf(hx + n, "%02X", b[i]); Log("REQUEST_MODEL handler va %08X: %s", (unsigned)((uintptr_t)req - g_d), hx); }
    bool ok = false;
    if (req && g_preRide) { CallNative(req, 1, g_preRide, 0, 0, &ok); Log("preload: ride %08X requested (%s)", (unsigned)g_preRide, ok ? "ok" : "EXCEPTION"); }
    if (req && g_preProp) { CallNative(req, 1, g_preProp, 0, 0, &ok); Log("preload: prop %08X requested (%s)", (unsigned)g_preProp, ok ? "ok" : "EXCEPTION"); }
    if (reqA && g_preAnims[0]) { CallNative(reqA, 1, (int)(uintptr_t)g_preAnims, 0, 0, &ok); Log("preload: anims %s requested (%s)", g_preAnims, ok ? "ok" : "EXCEPTION"); }
    if (!req || !reqA) Log("preload: native handlers %p %p", req, reqA);
    g_preRide = 0; g_preProp = 0; g_preAnims[0] = 0;
}

// the streaming "load all" waits for each pending item with a polling loop (0xD5B2F0): not done -> push 10; call
// 0x403EF0 (sleep 10 ms, ~15.6 at the default timer) and look again. The items take a millisecond or two, so the whole
// game sits idle in those sleeps (x45: every thread < 25% busy through the 2.9 s spawn streaming). During a switch's
// restart the 10 becomes 0 (a yield): the same work, back to back. Put back once the main loop runs again.
#include "../Sites.h"      // every change of ours in the game's code: look first, step back, say so
static bool g_fastStream = true; static volatile LONG g_fastOn;
static void FastStream(bool on) {
    unsigned char* b = P<unsigned char>(0xD5B355);      // 6A 0A E8 (push 10; call)
    if (!(b[0] == 0x6A && b[2] == 0xE8 && (b[1] == 0x0A || b[1] == 0x00))) { static int n; if (!n++) Log("fast streaming: bytes differ (%02X %02X %02X) - off", b[0], b[1], b[2]); return; }
    static int was = -1; if (was < 0) was = b[1];      // a newer FusionFix keeps this wait at 0 for good: then there is nothing to do, and nothing of theirs to undo
    if (was == 0) { static int n; if (!n++) Log("fast streaming: another mod keeps that wait at 0 already"); return; }
    unsigned char want = on ? 0x00 : 0x0A; if (b[1] == want) return;
    DWORD old; if (VirtualProtect(b + 1, 1, PAGE_EXECUTE_READWRITE, &old)) { b[1] = want; VirtualProtect(b + 1, 1, old, &old); FlushInstructionCache(GetCurrentProcess(), b, 3); }
    g_fastOn = on; Log("fast streaming %s", on ? "on (the load-all poll yields instead of sleeping 10 ms)" : "off");
}

// From the switch's load until the arrival script runs, the main thread's timed sleeps become yields (x46 profile: of
// ScriptHookDotNet's ~2.4 s script reload, ~1.3 s is managed Thread.Sleep on the main thread - polling waits - and the
// restart has more sleep-polls). Only sleeps up to 1 s, only on the main thread, only in that window (max 30 s).
typedef LONG(NTAPI* NtDelay_t)(BOOLEAN, PLARGE_INTEGER); static NtDelay_t oNtDelay;
static volatile LONG g_yieldSleeps, g_yieldN; static DWORD g_yieldUntil; static bool g_yieldOpt = true;
static volatile LONG g_yieldAll, g_yieldAllN; static bool g_yieldAllOpt;
static LONG NTAPI hNtDelay(BOOLEAN alertable, PLARGE_INTEGER iv) {
    if (g_yieldAll && iv && iv->QuadPart < 0 && iv->QuadPart >= -10000000LL && GetTickCount() < g_yieldUntil) {      // (test: every thread, between the restart and the arrival)
        InterlockedIncrement(&g_yieldAllN); LARGE_INTEGER z; z.QuadPart = 0; return oNtDelay(alertable, &z);
    }
    if (g_yieldSleeps && g_mainTid && GetCurrentThreadId() == g_mainTid && iv && iv->QuadPart < 0 && iv->QuadPart >= -10000000LL) {
        if (GetTickCount() < g_yieldUntil) { InterlockedIncrement(&g_yieldN); LARGE_INTEGER z; z.QuadPart = 0; return oNtDelay(alertable, &z); }
        g_yieldSleeps = 0;
    }
    return oNtDelay(alertable, iv);
}
static void YieldSleeps(bool on) {
    if (!g_yieldOpt || !oNtDelay) return;
    if (on) { g_yieldN = 0; g_yieldUntil = GetTickCount() + 30000; g_yieldSleeps = 1; Log("main-thread sleeps -> yields (switch window)"); }
    else if (g_yieldSleeps) { g_yieldSleeps = 0; Log("main-thread sleeps back to normal (%ld turned into yields)", g_yieldN); }
    if (!on && g_yieldAll) { g_yieldAll = 0; Log("all-thread yields off (%ld)", g_yieldAllN); }
}
extern "C" __declspec(dllexport) void CS_ArrivalStarted() { YieldSleeps(false); }

// the in-game loading screens (common\data\loadingscreens_ingame_pc.dat, TLAD / TBoGT \common\data\loadingscreens_ingame.dat:
// 8000 / 3000 ms screens) seem to hold the new session back after a fast restart (x46-x48: the scripts start ~6.5-7 s after
// the restart begins, however early the load is done). Test: their opens go to shortened copies in CharacterSwitch\ls\
// (iv_ / tlad_ / tbogt_ + the file name), the game files are not touched.
static bool g_lsOpt;
static bool LsReplacement(const char* n, char* out) {
    char low[MAX_PATH]; int i = 0; for (; n[i] && i < MAX_PATH - 1; i++) low[i] = (char)tolower((unsigned char)n[i]); low[i] = 0;
    if (!strstr(low, "loadingscreens")) return false;
    const char* leaf = strrchr(low, '\\'); const char* l2 = strrchr(low, '/'); if (l2 > leaf) leaf = l2; leaf = leaf ? leaf + 1 : low;
    const char* pre = strstr(low, "tlad") ? "tlad_" : strstr(low, "tbogt") ? "tbogt_" : "iv_";
    _snprintf(out, MAX_PATH, "%sCharacterSwitch\\ls\\%s%s", g_dir, pre, leaf);
    return GetFileAttributesA(out) != INVALID_FILE_ATTRIBUTES;
}
typedef HANDLE(WINAPI* CreateFileA_t)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE); static CreateFileA_t oCreateFileA;
static HANDLE WINAPI hCreateFileA(LPCSTR n, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES sa, DWORD c, DWORD f, HANDLE t) {
    if (g_lsOpt && n && strlen(n) < MAX_PATH - 1) {
        char low[MAX_PATH]; int i = 0; for (; n[i]; i++) low[i] = (char)tolower((unsigned char)n[i]); low[i] = 0;
        if (strstr(low, "loadingscreens")) {
            char rep[MAX_PATH];
            if (LsReplacement(n, rep)) { HANDLE h = oCreateFileA(rep, a, s, sa, c, f, t); Log("loading screens: %s -> %s (%s)", n, rep, h != INVALID_HANDLE_VALUE ? "ok" : "failed"); if (h != INVALID_HANDLE_VALUE) return h; }
            else Log("loading screens opened: %s", n);
        }
    }
    return oCreateFileA(n, a, s, sa, c, f, t);
}
typedef HANDLE(WINAPI* CreateFileW_t)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE); static CreateFileW_t oCreateFileW;
static HANDLE WINAPI hCreateFileW(LPCWSTR n, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES sa, DWORD c, DWORD f, HANDLE t) {
    if (g_lsOpt && n && wcslen(n) < MAX_PATH - 1) {
        char na[MAX_PATH]; WideCharToMultiByte(CP_ACP, 0, n, -1, na, MAX_PATH, 0, 0);
        char low[MAX_PATH]; int i = 0; for (; na[i]; i++) low[i] = (char)tolower((unsigned char)na[i]); low[i] = 0;
        if (strstr(low, "loadingscreens")) {
            char rep[MAX_PATH];
            if (LsReplacement(na, rep)) { HANDLE h = oCreateFileA(rep, a, s, sa, c, f, t); Log("loading screens (W): %s -> %s (%s)", na, rep, h != INVALID_HANDLE_VALUE ? "ok" : "failed"); if (h != INVALID_HANDLE_VALUE) return h; }
            else Log("loading screens opened (W): %s", na);
        }
    }
    return oCreateFileW(n, a, s, sa, c, f, t);
}

// the game's "load all requested" (0x8D8570 -> streaming vtbl +0x18): every long one is logged with who asked for it
typedef void(__cdecl* LoadAll_t)(int); static LoadAll_t oLoadAll; static volatile LONG g_loadAllLog;
static void __cdecl hLoadAll(int a) {
    DWORD t0 = GetTickCount();
    oLoadAll(a);
    DWORD dt = GetTickCount() - t0;
    if (g_loadAllLog && dt >= 40) {
        uintptr_t* sp = (uintptr_t*)_AddressOfReturnAddress(); char chain[160]; int n = 0, got = 0;
        uintptr_t lo = (uintptr_t)GetModuleHandleA(0) + 0x1000, hi = lo + 0xE00000;
        __try { for (int i = 0; i < 400 && got < 7; i++) { uintptr_t v = sp[i]; if (v < lo || v >= hi) continue; unsigned char* b = (unsigned char*)v; if (b[-5] != 0xE8 && !(b[-2] == 0xFF) && !(b[-6] == 0xFF)) continue; n += sprintf(chain + n, "%08X ", (unsigned)(v - g_d)); got++; } } __except (1) {}
        Log("load-all(%d) %u ms from %s", a, dt, chain);
    }
}

typedef void(__cdecl* Place_t)(int); static Place_t oPlace;
static void __cdecl hPlace(int a) {
    int idx = *P<int>(0x1032110);
    if (g_spawnPending && idx >= 0 && idx < 64) {
        g_spawnPending = 0;
        float* e = P<float>(0x12DDB00 + idx * 64); float keep[3] = { e[0], e[1], e[2] };
        e[0] = g_patchNew[0]; e[1] = g_patchNew[1]; e[2] = g_patchNew[2] + 1.0f;
        Log("spawn: safe house %d (%.1f %.1f %.1f) -> the arrival spot (%.1f %.1f %.1f) for this load", idx, keep[0], keep[1], keep[2], e[0], e[1], e[2]);
        DWORD t0 = GetTickCount();
        Preload();
        oPlace(a);
        e[0] = keep[0]; e[1] = keep[1]; e[2] = keep[2];
        Log("spawn: placed and streamed in %u ms", GetTickCount() - t0);
        return;
    }
    if (g_spawnPending) { Log("spawn: no safe house index (%d) - normal placement", idx); g_spawnPending = 0; }
    DWORD t0 = GetTickCount(); oPlace(a); Log("spawn: normal placement + streaming %u ms", GetTickCount() - t0);
}
extern "C" __declspec(dllexport) int CS_LoadAt(int slot, int episode, float ox, float oy, float oz, float nx, float ny, float nz) {
    g_patchOld[0] = ox; g_patchOld[1] = oy; g_patchOld[2] = oz; g_patchNew[0] = nx; g_patchNew[1] = ny; g_patchNew[2] = nz; g_patchOn = 1; g_spawnPending = 1;
    return CS_Load(slot, episode);
}
static int PatchPosition() {      // x and y exact (z can be stored at another height: matrix vs feet), z re-based
    unsigned char* buf = *P<unsigned char*>(0x1172FE0); unsigned size = *P<unsigned>(0x1172FE4);
    if (!buf || size < 64 || size > 64 * 1024 * 1024) return -1;
    int n = 0;
    __try {
        for (unsigned i = 0; i + 12 <= size; i += 4) {
            float* f = (float*)(buf + i);
            if (f[0] == g_patchOld[0] && f[1] == g_patchOld[1]) {
                float dz = f[2] - g_patchOld[2];
                if (n >= 8) { Log("  more than 8 matches - not the position, stopped"); return n; }
                Log("  position at buffer +0x%X (z %.3f, %.3f from the recorded one)", i, f[2], dz);
                f[0] = g_patchNew[0]; f[1] = g_patchNew[1]; if (dz > -3.f && dz < 3.f) f[2] = g_patchNew[2] + dz; n++;      // a 0 z stays 0 (found from the ground)
            }
        }
    } __except (1) { Log("patch: exception"); return -2; }
    return n;
}

static void StepSave() {
    LONG r = InterlockedExchange(&g_reqSave, -100);
    if (r != -100) { g_saveSlot = r; g_saveStage = 1; g_stageT = GetTickCount(); }
    if (g_saveStage == 1) {
        int rc = FN(SaveSlot_t, 0x8C7700)(g_saveSlot);
        Log("save slot %d -> request %d (state %d)", g_saveSlot, rc, *P<int>(0x11730F8));
        if (rc == 0) { g_saveStage = 2; g_stageT = GetTickCount(); }
        else if (GetTickCount() - g_stageT > 10000) { g_saveStage = 0; g_saveResult = 3; Log("save: storage busy for 10 s, given up"); }
    } else if (g_saveStage == 2) {
        int st = *P<int>(0x11730F8), q = *P<int>(0x1172F54);
        if (st == 0 && q == 0) {
            bool ok = *P<char>(0x1173116) != 0; g_saveStage = 0; g_saveResult = ok ? 2 : 3;
            // the save leaves the shared save/load buffer (0x1172FE0) in its write state (size kept, mode byte 0): the next
            // load's first pass then reads garbage and the load ends "damaged" (runs x7-x11). Its memory is already freed
            // here, so put the object back to its fresh state with the game's own init (0x8CA600), as a new session has it.
            unsigned* b = P<unsigned>(0x1172FE0);
            if (b[0] == 0) { Log("save buffer after the save: size %u mode %u -> reset", b[1], b[2] & 0xFF); FN(BufInit_t, 0x8CA600)(b); }
            else Log("save buffer still holds memory (%08X) - not reset", b[0]);
            Log("save slot %d finished, ok=%d (%u ms)", g_saveSlot, ok, GetTickCount() - g_stageT);
        }
        else if (GetTickCount() - g_stageT > 30000) { g_saveStage = 0; g_saveResult = 3; Log("save slot %d: no finish in 30 s (state %d queued %d)", g_saveSlot, st, q); }
    }
}

static void StepLoad() {
    LONG r = InterlockedExchange(&g_reqLoad, -100);
    if (r != -100) { g_loadSlot = r; g_loadEp = g_reqLoadEp; g_loadStage = 1; g_stageT = GetTickCount(); }
    if (g_loadStage == 1) {
        // Every save and every load leaves the shared save/load buffer (0x1172FE0) as it used it: size kept, memory freed. The next
        // load of another episode then reads garbage in its first pass: "The save game data file appears to be damaged" (Snow1160:
        // TLAD, then TBoGT without a save of ours in between). StepSave cleans up after our own saves; the game's autosave and a
        // load before this one do not, so look again here.
        unsigned* b = P<unsigned>(0x1172FE0);
        const bool idle = *P<int>(0x11730F8) == 0 && *P<int>(0x11730FC) == 0;
        if (idle && b[0] == 0 && (b[1] || (b[2] & 0xFF) != 1 || b[0x90 / 4] || b[3])) { Log("save buffer before the load: size %u mode %u +C %u +90 %u -> reset", b[1], b[2] & 0xFF, b[3], b[0x90 / 4]); FN(BufInit_t, 0x8CA600)(b); }
        else Log("save buffer before the load: memory %08X size %u mode %u, storage %s", b[0], b[1], b[2] & 0xFF, idle ? "idle" : "busy");
        int rc = FN(LoadSlot_t, 0x8C7670)(g_loadSlot);
        Log("load slot %d -> request %d (episode now %d)", g_loadSlot, rc, *P<int>(0x11D6FD0));
        if (rc == 0) { g_loadStage = 2; g_stageT = GetTickCount(); }
        else if (GetTickCount() - g_stageT > 10000) { g_loadStage = 0; g_loadResult = 3; Log("load: storage busy for 10 s, given up"); }
    } else if (g_loadStage == 2) {
        int pr = FN(LoadPoll_t, 0x8C8F90)();
        if (pr == 0) {
            int was = *P<int>(0x1173240);
            if (g_patchOn && g_patchOld[0] == 0.f && g_patchOld[1] == 0.f) g_patchOn = 0;      // no recorded position (first switch to him): nothing to look for
            if (g_patchOn) { g_patchOn = 0; int n = PatchPosition(); Log("arrival spot written into the save data: %d place(s) (%.2f %.2f %.2f -> %.2f %.2f %.2f)", n, g_patchOld[0], g_patchOld[1], g_patchOld[2], g_patchNew[0], g_patchNew[1], g_patchNew[2]); }
            if (g_loadEp >= 0) *P<int>(0x1173240) = g_loadEp;      // the restart handler starts the session in this episode
            Log("load slot %d read in %u ms, session episode %d (was %d) -> restarting the session", g_loadSlot, GetTickCount() - g_stageT, *P<int>(0x1173240), was);
            FN(Fe9B6740_t, 0x9B6740)(P<void>(0x128E310), 0, 0, 1);
            *P<char>(0x18B6EFC) = 1; ProfileStart(22); g_loadAllLog = 1; g_rebuildArm = 1;
            if (g_fastStream) FastStream(true);
            YieldSleeps(true);
            if (g_rtLoadOpt) RtOffForLoad();
            FN(CloseFe_t, 0x5A2A80)();
            g_loadStage = 0; g_loadResult = 2;
        } else if (pr == 2) { g_loadStage = 0; g_loadResult = 3; Log("load slot %d FAILED (poll 2)", g_loadSlot); }
        else if (GetTickCount() - g_stageT > 60000) { g_loadStage = 0; g_loadResult = 3; Log("load slot %d: no answer in 60 s", g_loadSlot); }
    }
}

static DWORD g_nextCmd;
// Run QA loads through the same story check as the picker. No native calls
// into the mission VM from the render hook. Never defer a request to a new scene.
static volatile LONG qaLoadRequest = 0;
static DWORD qaRequestedAt = 0;
extern "C" __declspec(dllexport) int CS_TakeTestLoad() {
    LONG req = InterlockedExchange(&qaLoadRequest, 0);
    return (req && GetTickCount() - qaRequestedAt < 1000u) ? req : 0;
}
static void TestChannel() {
    if (GetTickCount() < g_nextCmd) return;
    g_nextCmd = GetTickCount() + 250;
    char p[MAX_PATH]; _snprintf(p, MAX_PATH, "%sswitch_test.txt", g_dir);
    FILE* f = fopen(p, "rb"); if (!f) return;
    char buf[2048]; size_t n = fread(buf, 1, sizeof buf - 1, f); fclose(f); buf[n] = 0;
    if (!n) return;
    f = fopen(p, "wb"); if (f) fclose(f);
    for (char* line = strtok(buf, "\r\n"); line; line = strtok(0, "\r\n")) {
        int v;
        if (sscanf(line, "save %d", &v) == 1) { Log("test: save %d", v); CS_Save(v); }
        else if (sscanf(line, "load %d", &v) == 1) { int e = -1; sscanf(line, "load %*d %d", &e); if (v >= 0 && v <= 12 && e >= -1 && e <= 2) {
            qaRequestedAt = GetTickCount();
            InterlockedExchange(&qaLoadRequest, (v+1) | ((e+1)<<8));
            Log("test: requesting checked load %d episode %d", v, e);
        } else Log("test: invalid load request"); }
        else if (!strncmp(line, "ep", 2)) Log("test: episode %d loaded %d", CS_Episode(), CS_LoadedEpisode());
        else if (!strncmp(line, "capture", 7)) CS_CaptureSky();
        else if (sscanf(line, "cover %d", &v) == 1) CS_Overlay(v);
    }
}


// ---- trace hooks (Debug Trace=1): the session restart 0x5C1980 and the episode manager's swap 0x935AB0 ----
static bool g_trace;
static void* oRestart;
static void __cdecl LogRestart(int ep, int dl, int a1, int a2) {
    Log("TRACE restart(ep %d, dl %d, %d, %d) cur %d content %d f2c %d", ep, dl & 0xFF, a1, a2, *P<int>(0x11D6FD0), *P<int>(0x11D6FD4), *P<char>(0x1031F2C));
}
static __declspec(naked) void hRestart() {
    __asm {
        pushad
        push dword ptr [esp + 0x28]
        push dword ptr [esp + 0x28]
        push edx
        push ecx
        call LogRestart
        add esp, 16
        popad
        jmp dword ptr [oRestart]
    }
}
typedef int(__fastcall* Swap_t)(void*, void*, int, int); static Swap_t oSwap;
static int __fastcall hSwap(void* mgr, void* edx, int ep, int flag) {
    Log("TRACE swap(ep %d, flag %d) before: content %d", ep, flag, *P<int>(0x11D6FD4));
    int r = oSwap(mgr, edx, ep, flag);
    Log("TRACE swap(ep %d, flag %d) -> %d, content %d", ep, flag, r, *P<int>(0x11D6FD4));
    return r;
}

typedef char(__cdecl* Deser_t)(void*, int); static Deser_t oDeser;
static char __cdecl hDeser(void* buf, int verify) {
    unsigned* b = (unsigned*)buf;
    Log("TRACE deserialize(buf %p, verify %d) writing %d stored id %08X%08X buf+0..10 %08X %08X %08X %08X %08X", buf, verify, *P<char>(0x116D27D),
        *P<unsigned>(0x117335C), *P<unsigned>(0x1173358), b[0], b[1], b[2], b[3], b[4]);
    char r = oDeser(buf, verify);
    Log("TRACE deserialize -> %d (no-msg flag %d, 116d278 %d 116d280 %d 116d284 %d)", r, *P<char>(0x1173247), *P<int>(0x116D278), *P<int>(0x116D280), *P<int>(0x116D284));
    return r;
}

// the gates in front of the game's per-frame script processing (0x94DD40): what holds the scripts back after a load
static int g_gv[11] = { -99, -99, -99, -99, -99, -99, -99, -99, -99, -99, -99 };
static void TraceGates() {
    int v[11] = { *P<unsigned char>(0x11D6FCC), *P<unsigned char>(0x1173590), *P<unsigned char>(0x1173591), *P<int>(0x11F7060), *P<int>(0x12088B4),
                  *P<int>(0xF1C040), *P<int>(0x1037720), *P<unsigned char>(0x1160C3D), *P<unsigned char>(0x105B48F), *P<unsigned char>(0x17ED8D1), 0 };
    if (memcmp(v, g_gv, sizeof v)) { Log("GATES paused %d s590 %d s591 %d f7060 %d 88b4 %d/%d 37720 %d c3d %d b48f %d d8d1 %d", v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8], v[9]); memcpy(g_gv, v, sizeof v); }
}
static int g_tv[6] = { -99, -99, -99, -99, -99, -99 };
static void TraceVars() {
    TraceGates();
    int v[6] = { *P<char>(0x1031F2C), *P<int>(0x1BB564C), *P<char>(0x18B6EFC), *P<int>(0x11730F8), *P<int>(0x11730FC), *P<int>(0x1173240) };
    if (memcmp(v, g_tv, sizeof v)) { Log("TRACE f2c %d loadfsm %d loadflag %d storage %d/%d sessionEp %d", v[0], v[1], v[2], v[3], v[4], v[5]); memcpy(g_tv, v, sizeof v); }
}

typedef void(__cdecl* Frame_t)(); static Frame_t oFrame;
static int g_lastEp = -99, g_lastLoaded = -99;
static void __cdecl hFrame() {
    if (!g_mainTid) g_mainTid = GetCurrentThreadId();
    __try {
        // the session restart frees the game's resources (our textures with them): rebuild after the FIRST stall that follows a
        // load only - the next stall (ScriptHookDotNet loading its scripts) frees nothing, and a rebuilt 1920x1080 texture
        // draws as nothing under Remix for ~0.5 s (x44: the still vanished right before the whip)
        { static DWORD lastFrame; DWORD nowT = GetTickCount();
          if (lastFrame && nowT - lastFrame > 1500 && g_fx != FX_NONE) { bool re = g_rebuildArm != 0; g_rebuildArm = 0; Log("main loop back after %u ms%s", nowT - lastFrame, re ? " - rebuilding the effect textures" : ""); if (re) FxReupload(); else { FxReuploadSoft(); } if (g_fastOn) FastStream(false); if (re) RtOnSoon(600);
            if (re && g_yieldAllOpt && g_yieldSleeps) { g_yieldAllN = 0; g_yieldAll = 1; Log("all-thread sleeps -> yields until the arrival"); } }
          lastFrame = nowT; }
        HookPresent(); TestChannel(); StepSave(); StepLoad(); if (g_trace) TraceVars();
        if (g_trace && g_hookedDev) {      // presents vs game frames, once a second (the new session's first frames bypass our hooks?)
            static DWORD sec, frames; static LONG lastSc, lastDev; frames++;
            DWORD s = GetTickCount() / 1000;
            if (s != sec) {
                IDirect3DDevice9* cur = g_devGlobal ? *(IDirect3DDevice9**)g_devGlobal : 0; void* scp = 0;
                IDirect3DSwapChain9* sc = 0; if (cur && SUCCEEDED(cur->GetSwapChain(0, &sc)) && sc) { scp = (*(void***)sc)[3]; sc->Release(); }
                if (g_fx != FX_NONE || frames < 20) Log("TRACE frames %lu, sc presents %ld, dev presents %ld, device %p (hooked %p), sc present fn %p, fx %ld", frames, g_scPresents - lastSc, g_devPresents - lastDev, cur, g_hookedDev, scp, (LONG)g_fx);
                lastSc = g_scPresents; lastDev = g_devPresents; frames = 0; sec = s;
            }
        }
        int e = *P<int>(0x11D6FD0), l = *P<int>(0x11D6FD4);
        if (e != g_lastEp || l != g_lastLoaded) { Log("episode %d (content %d)", e, l); if (l != g_lastLoaded && g_lastLoaded != -99) FxReuploadSoft(); g_lastEp = e; g_lastLoaded = l; }
    } __except (1) { Log("exception in the frame hook"); }
    oFrame();
}

// ---- crash diagnostics (test builds: CrashLog=1 in CharacterSwitch.ini) ----
static void Where(void* p, char* out, size_t n) {
    HMODULE m = 0; char name[MAX_PATH] = "?";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)p, &m) && m) {
        GetModuleFileNameA(m, name, MAX_PATH); const char* s = strrchr(name, '\\'); s = s ? s + 1 : name;
        uintptr_t off = (uintptr_t)p - (uintptr_t)m;
        if (m == GetModuleHandleA(0)) _snprintf(out, n, "GTAIV va %08X", (unsigned)(off + 0x400000)); else _snprintf(out, n, "%s+%X", s, (unsigned)off);
    } else _snprintf(out, n, "%p", p);
}
static bool IsCode(uintptr_t v) {
    MEMORY_BASIC_INFORMATION mi;
    if (v < 0x10000 || !VirtualQuery((void*)v, &mi, sizeof mi)) return false;
    return mi.State == MEM_COMMIT && (mi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY));
}
static void ScanStack(uintptr_t esp) {
    int found = 0;
    for (int i = 0; i < 1024 && found < 24; i++) {
        uintptr_t v; __try { v = ((uintptr_t*)esp)[i]; } __except (1) { break; }
        if (!IsCode(v)) continue;
        unsigned char* b = (unsigned char*)v; bool call = false;
        __try { call = b[-5] == 0xE8 || (b[-2] == 0xFF && (b[-1] & 0x38) == 0x10) || (b[-3] == 0xFF && (b[-2] & 0x38) == 0x10) || (b[-6] == 0xFF && (b[-5] & 0x38) == 0x10) || (b[-7] == 0xFF && (b[-6] & 0x38) == 0x10); } __except (1) {}
        if (!call) continue;
        char w[300]; Where((void*)v, w, sizeof w); Log("     [esp+%03X] %s", i * 4, w); found++;
    }
}
static void* g_seen[400]; static volatile LONG g_nseen;
static LONG CALLBACK Veh(EXCEPTION_POINTERS* e) {
    DWORD c = e->ExceptionRecord->ExceptionCode;
    if (c != EXCEPTION_ACCESS_VIOLATION && c != 0xC0000409 && c != 0xC0000374 && c != 0xC00000FD && c != 0xC000001D) return EXCEPTION_CONTINUE_SEARCH;
    void* at = e->ExceptionRecord->ExceptionAddress;
    for (LONG i = 0; i < g_nseen; i++) if (g_seen[i] == at) return EXCEPTION_CONTINUE_SEARCH;
    LONG n = InterlockedIncrement(&g_nseen); if (n > 400) return EXCEPTION_CONTINUE_SEARCH; g_seen[n - 1] = at;
    char w[300]; Where(at, w, sizeof w);
    Log("EXCEPTION %08X at %s (thread %lu) info %p %p", c, w, GetCurrentThreadId(),
        (void*)(e->ExceptionRecord->NumberParameters > 0 ? e->ExceptionRecord->ExceptionInformation[0] : 0),
        (void*)(e->ExceptionRecord->NumberParameters > 1 ? e->ExceptionRecord->ExceptionInformation[1] : 0));
    ScanStack(e->ContextRecord->Esp);
    return EXCEPTION_CONTINUE_SEARCH;
}

#include "profiler.inc"
#include "csccache.inc"
#include "scriptvfs.inc"

BOOL APIENTRY DllMain(HMODULE m, DWORD r, LPVOID) {
    if (r != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(m);
    InitializeCriticalSection(&g_cs); InitializeCriticalSection(&g_ovCs); g_t0 = GetTickCount();
    g_d = (uintptr_t)GetModuleHandleA(0) - 0x400000;
    GetModuleFileNameA(m, g_dir, MAX_PATH); *(strrchr(g_dir, '\\') + 1) = 0;
    char p[MAX_PATH]; _snprintf(p, MAX_PATH, "%sCharacterSwitch.log", g_dir); g_log = fopen(p, "w");
    _snprintf(p, MAX_PATH, "%sCharacterSwitch.ini", g_dir);
    bool crashLog = GetPrivateProfileIntA("Debug", "CrashLog", 0, p) != 0;
    // the 1.2.0.59 check: the frame function's first bytes
    unsigned char* f = P<unsigned char>(0x5C2670);
    static const unsigned char kFrame[] = { 0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF0, 0x83, 0xEC, 0x18 };
    if (IsBadReadPtr(f, 9) || (memcmp(f, kFrame, sizeof kFrame) && !(f[0] == 0xE9 && Site::strange(f)))) { g_status = 1; Log("not GTA IV 1.2.0.59 - switch off"); return TRUE; }
    MH_Initialize();
    if (!Site::hook(0x5C2670, kFrame, sizeof kFrame, (void*)hFrame, (void**)&oFrame, "main loop", "Character Switch is off")) { g_status = 2; Log("frame hook failed"); return TRUE; }
    g_status = 0;
    if (crashLog) AddVectoredExceptionHandler(1, Veh);
    if (Site::hook(0x8C7FC0, kFrame, sizeof kFrame, (void*)hPlace, (void**)&oPlace, "spawn placement", "The arrival starts where the game puts him")) Log("spawn placement hooked");
    g_scriptCache = GetPrivateProfileIntA("Speed", "ScriptCache", 1, p) != 0; HookCsc();
    g_vfs = GetPrivateProfileIntA("Speed", "PrecompiledScripts", 1, p) != 0; HookVfs();
    g_fastStream = GetPrivateProfileIntA("Speed", "FastStreaming", 1, p) != 0;
    g_yieldOpt = GetPrivateProfileIntA("Speed", "NoSleepWhileLoading", 1, p) != 0;
    g_yieldAllOpt = GetPrivateProfileIntA("Speed", "NoSleepAllThreads", 0, p) != 0;
    g_fgOpt = GetPrivateProfileIntA("Look", "FrameGenOff", 1, p) != 0;
    g_frameLogOpt = GetPrivateProfileIntA("Debug", "FrameLog", 0, p) != 0;
    g_uiTrigger = GetPrivateProfileIntA("Look", "UiTrigger", 1, p) != 0;
    g_rtLoadOpt = GetPrivateProfileIntA("Look", "RayTracingOffWhileLoading", 0, p) != 0;      // (x60: turning it back on glitched - off)
    g_texDefault = GetPrivateProfileIntA("Look", "DefaultPoolTextures", 1, p) != 0;
    g_lsOpt = GetPrivateProfileIntA("Speed", "ShortLoadingScreens", 0, p) != 0;      // (x49: no gain - off)
    if (g_lsOpt) {
        bool okA = MH_CreateHookApi(L"kernel32", "CreateFileA", (LPVOID)hCreateFileA, (LPVOID*)&oCreateFileA) == MH_OK;
        bool okW = MH_CreateHookApi(L"kernel32", "CreateFileW", (LPVOID)hCreateFileW, (LPVOID*)&oCreateFileW) == MH_OK;
        MH_EnableHook(MH_ALL_HOOKS); Log("loading screen redirect hooks %d %d", okA, okW);
    }
    if (g_yieldOpt && MH_CreateHookApi(L"ntdll", "NtDelayExecution", (LPVOID)hNtDelay, (LPVOID*)&oNtDelay) == MH_OK && MH_EnableHook(MH_ALL_HOOKS) == MH_OK) Log("sleep hook in");
    g_trace = GetPrivateProfileIntA("Debug", "Trace", 0, p) != 0; g_profile = GetPrivateProfileIntA("Debug", "Profile", 0, p) != 0; g_trace0 = g_trace;
    g_profAll = GetPrivateProfileIntA("Debug", "ProfileAllThreads", 0, p) != 0;
    { unsigned char kLoad[6] = { 0x8B, 0x0D }; *(DWORD*)(kLoad + 2) = (DWORD)(uintptr_t)P<void>(0x1305348);      // mov ecx, [0x1305348]
      if (Site::hook(0x8D8570, kLoad, sizeof kLoad, (void*)hLoadAll, (void**)&oLoadAll, "load all requested", "The arrival's things stream in a moment later")) Log("load-all hooked"); }
    if (g_trace) {
        static const unsigned char kRestart[] = { 0x83, 0xEC, 0x08, 0x53, 0x56, 0x57, 0x8B, 0x3D }, kSwap[] = { 0x53, 0x56, 0x8B, 0xF1, 0xE8, 0xF7, 0xEA, 0xFF, 0xFF }, kDeser[] = { 0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF0, 0x81, 0xEC, 0xCC, 0x01, 0x00, 0x00 };
        Site::hook(0x5C1980, kRestart, sizeof kRestart, (void*)hRestart, (void**)&oRestart, "trace, restart", "Not traced");
        Site::hook(0x935AB0, kSwap, sizeof kSwap, (void*)hSwap, (void**)&oSwap, "trace, swap", "Not traced");
        Site::hook(0x8CB530, kDeser, sizeof kDeser, (void*)hDeser, (void**)&oDeser, "trace, load", "Not traced");
    }
    Site::sum();
    Log("CharacterSwitch v1 up (exe base %p, crash log %d)", GetModuleHandleA(0), crashLog);
    return TRUE;
}
