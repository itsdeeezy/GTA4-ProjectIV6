// ---- sampling profiler of the game's main thread during a switch (Debug Profile=1): every 5 ms the main thread is
// suspended just long enough to copy its registers and the top of its stack (no allocation while it is suspended: it may
// hold the heap lock), then the copy is scanned for return addresses into GTAIV.exe. At the end the hottest places are
// logged: the instruction pointer (module+offset), the first GTAIV caller, and the chain of the first 4 GTAIV callers.
#include <map>
#include <string>
#include <vector>
#include <algorithm>
#include <array>
static volatile LONG g_profOn; static bool g_profile, g_profAll;
static uintptr_t g_exeLo, g_exeHi;
static void ExeRange() {
    uintptr_t base = (uintptr_t)GetModuleHandleA(0);
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
    g_exeLo = base + 0x1000; g_exeHi = base + nt->OptionalHeader.SizeOfImage;
}
static bool CallBefore(uintptr_t v) {
    if (v < g_exeLo || v >= g_exeHi) return false;
    unsigned char* b = (unsigned char*)v;
    return b[-5] == 0xE8 || (b[-2] == 0xFF && (b[-1] & 0x38) == 0x10) || (b[-3] == 0xFF && (b[-2] & 0x38) == 0x10) || (b[-6] == 0xFF && (b[-5] & 0x38) == 0x10) || (b[-7] == 0xFF && (b[-6] & 0x38) == 0x10);
}
static int Sample(HANDLE h, uintptr_t* eip, uintptr_t* stack, int max) {      // no objects here (__try)
    CONTEXT c; memset(&c, 0, sizeof c); c.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER; int words = 0;
    if (SuspendThread(h) == (DWORD)-1) return -1;
    if (GetThreadContext(h, &c)) { __try { for (; words < max; words++) stack[words] = ((uintptr_t*)c.Esp)[words]; } __except (1) {} }
    ResumeThread(h);
    *eip = c.Eip; return words;
}
static int Callers(const uintptr_t* stack, int words, uintptr_t* out, int max) {
    int got = 0;
    __try { for (int i = 0; i < words && got < max; i++) if (CallBefore(stack[i])) out[got++] = stack[i]; } __except (1) {}
    return got;
}
static std::string Name(uintptr_t a) { char w[300]; Where((void*)a, w, sizeof w); return w; }
static int AnyCallers(const uintptr_t* stack, int words, uintptr_t* out, int max) {      // return addresses in any module (after the resume)
    int got = 0;
    for (int i = 0; i < words && i < 400 && got < max; i++) {
        uintptr_t v = stack[i]; if (v < 0x10000) continue;
        MEMORY_BASIC_INFORMATION mi; if (!VirtualQuery((void*)v, &mi, sizeof mi) || mi.State != MEM_COMMIT || !(mi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))) continue;
        bool call = false; unsigned char* b = (unsigned char*)v;
        __try { call = b[-5] == 0xE8 || (b[-2] == 0xFF && (b[-1] & 0x38) == 0x10) || (b[-3] == 0xFF && (b[-2] & 0x38) == 0x10) || (b[-6] == 0xFF && (b[-5] & 0x38) == 0x10) || (b[-7] == 0xFF && (b[-6] & 0x38) == 0x10); } __except (1) {}
        if (call) out[got++] = v;
    }
    return got;
}
static DWORD WINAPI ProfThread(LPVOID secs) {
    HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, g_mainTid);
    if (!h) { Log("profile: OpenThread failed"); g_profOn = 0; return 0; }
    static uintptr_t stack[768];
    std::map<uintptr_t, int> eips, callers; std::map<std::string, int> chains;
    DWORD t0 = GetTickCount(), end = t0 + (DWORD)(uintptr_t)secs * 1000; int n = 0;
    Log("profile: sampling the main thread %lu for %u s", g_mainTid, (unsigned)(uintptr_t)secs);
    std::vector<std::pair<DWORD, uintptr_t>> timeline;      // (ms, first caller) every 100 ms: what phase is when
    std::vector<std::pair<DWORD, uintptr_t>> allE; allE.reserve(6000);      // every sample's eip: modules per 250 ms
    std::vector<std::array<uintptr_t, 7>> foreign;      // samples with no GTAIV caller: eip + 6 return addresses anywhere
    while (GetTickCount() < end) {
        uintptr_t eip = 0; int words = Sample(h, &eip, stack, 768);
        if (words >= 0 && eip) {
            n++; eips[eip]++;
            uintptr_t cs[4]; int got = Callers(stack, words, cs, 4);
            std::string key; for (int i = 0; i < got; i++) { char b[16]; sprintf(b, "%08X ", (unsigned)(cs[i] - (uintptr_t)GetModuleHandleA(0) + 0x400000)); key += b; }
            chains[key]++; if (got) callers[cs[0]]++;
            if (!got) { std::array<uintptr_t, 7> fa = {}; fa[0] = eip; AnyCallers(stack, words, &fa[1], 6); foreign.push_back(fa); }
            if (n % 20 == 0) timeline.push_back({ GetTickCount() - t0, got ? cs[got - 1] : eip });
            allE.push_back({ GetTickCount() - t0, eip });
        }
        Sleep(5);
    }
    CloseHandle(h);
    Log("profile: %d samples", n);
    { std::vector<std::pair<int, uintptr_t>> v; for (auto& e : eips) v.push_back({ e.second, e.first }); std::sort(v.rbegin(), v.rend());
      for (size_t i = 0; i < v.size() && i < 25; i++) Log("profile  eip %5.1f%%  %s", 100.0 * v[i].first / n, Name(v[i].second).c_str()); }
    { std::vector<std::pair<int, uintptr_t>> v; for (auto& e : callers) v.push_back({ e.second, e.first }); std::sort(v.rbegin(), v.rend());
      for (size_t i = 0; i < v.size() && i < 25; i++) Log("profile  caller %5.1f%%  %s", 100.0 * v[i].first / n, Name(v[i].second).c_str()); }
    { std::vector<std::pair<int, std::string>> v; for (auto& e : chains) v.push_back({ e.second, e.first }); std::sort(v.rbegin(), v.rend());
      for (size_t i = 0; i < v.size() && i < 40; i++) Log("profile  chain %5.1f%%  %s", 100.0 * v[i].first / n, v[i].second.c_str()); }
    for (auto& e : timeline) Log("profile  t %5lu ms  deepest %s", e.first, Name(e.second).c_str());
    {   std::map<std::string, int> fc;
        for (auto& f : foreign) { std::string k; for (int i = 0; i < 7 && f[i]; i++) { if (i) k += " < "; k += Name(f[i]); } fc[k]++; }
        std::vector<std::pair<int, std::string>> v; for (auto& e : fc) v.push_back({ e.second, e.first }); std::sort(v.rbegin(), v.rend());
        Log("profile: %u samples outside GTAIV's own call chains", (unsigned)foreign.size());
        for (size_t i = 0; i < v.size() && i < 16; i++) Log("profile  foreign %4d  %s", v[i].first, v[i].second.c_str()); }
    {   // where the main thread is, by module, every 250 ms (the managed script loading shows as clr / clrjit / *.ni.dll)
        std::map<uintptr_t, std::string> mods;
        auto Mod = [&](uintptr_t a) -> std::string {
            MEMORY_BASIC_INFORMATION mi; if (!VirtualQuery((void*)a, &mi, sizeof mi)) return "?";
            uintptr_t b = (uintptr_t)mi.AllocationBase; auto it = mods.find(b); if (it != mods.end()) return it->second;
            char nm[MAX_PATH] = "(jit/anon)"; if (b && GetModuleFileNameA((HMODULE)b, nm, MAX_PATH)) { const char* s = strrchr(nm, '\\'); if (s) memmove(nm, s + 1, strlen(s)); }
            mods[b] = nm; return nm;
        };
        size_t i = 0;
        while (i < allE.size()) {
            DWORD b = allE[i].first / 250; std::map<std::string, int> c; int tot = 0;
            for (; i < allE.size() && allE[i].first / 250 == b; i++) { c[Mod(allE[i].second)]++; tot++; }
            std::vector<std::pair<int, std::string>> v; for (auto& e : c) v.push_back({ e.second, e.first }); std::sort(v.rbegin(), v.rend());
            std::string line; for (size_t k = 0; k < v.size() && k < 4; k++) { char t2[96]; _snprintf(t2, 96, "%s %d%%  ", v[k].second.c_str(), 100 * v[k].first / tot); line += t2; }
            Log("profile  mod %5lu ms  %s", b * 250, line.c_str());
        }
    }
    g_profOn = 0;
    return 0;
}
// every thread of the game, every 10 ms (the main thread mostly WAITS during the restart and the script loading, x44):
// which thread does the work, in which module, called from where in GTAIV
#include <tlhelp32.h>
struct TS { DWORD tid; DWORD t; uintptr_t eip, gta; };
static std::string ModOf(uintptr_t a, std::map<uintptr_t, std::string>& mods) {
    MEMORY_BASIC_INFORMATION mi; if (!VirtualQuery((void*)a, &mi, sizeof mi)) return "?";
    uintptr_t b = (uintptr_t)mi.AllocationBase; auto it = mods.find(b); if (it != mods.end()) return it->second;
    char nm[MAX_PATH] = "(jit/anon)"; if (b && GetModuleFileNameA((HMODULE)b, nm, MAX_PATH)) { const char* s = strrchr(nm, '\\'); if (s) memmove(nm, s + 1, strlen(s)); }
    mods[b] = nm; return nm;
}
static int SampleOne(HANDLE h, uintptr_t* eip, uintptr_t* gta) {      // no objects here (__try)
    CONTEXT c; memset(&c, 0, sizeof c); c.ContextFlags = CONTEXT_CONTROL;
    if (SuspendThread(h) == (DWORD)-1) return 0;
    int ok = GetThreadContext(h, &c) ? 1 : 0; *gta = 0;
    if (ok) { __try { uintptr_t* s = (uintptr_t*)c.Esp; for (int i = 0; i < 160; i++) if (CallBefore(s[i])) { *gta = s[i]; break; } } __except (1) {} }
    ResumeThread(h);
    *eip = c.Eip; return ok;
}
static DWORD WINAPI ProfAllThread(LPVOID secs) {
    typedef LONG(WINAPI* NtQIT_t)(HANDLE, int, PVOID, ULONG, PULONG);
    NtQIT_t qit = (NtQIT_t)GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtQueryInformationThread");
    std::map<DWORD, HANDLE> hs; std::map<DWORD, uintptr_t> starts; std::vector<TS> v; v.reserve(400000);
    DWORD me = GetCurrentThreadId(), pid = GetCurrentProcessId(), t0 = GetTickCount(), end = t0 + (DWORD)(uintptr_t)secs * 1000, lastList = 0;
    std::vector<std::pair<DWORD, HANDLE>> list;
    while (GetTickCount() < end) {
        DWORD now = GetTickCount();
        if (now - lastList > 500 || list.empty()) {
            lastList = now; list.clear();
            HANDLE sn = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0); THREADENTRY32 te = { sizeof te };
            for (BOOL k = Thread32First(sn, &te); k; k = Thread32Next(sn, &te)) {
                if (te.th32OwnerProcessID != pid || te.th32ThreadID == me) continue;
                HANDLE& h = hs[te.th32ThreadID];
                if (!h) { h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, te.th32ThreadID); uintptr_t sa = 0; if (h && qit) qit(h, 9, &sa, sizeof sa, 0); starts[te.th32ThreadID] = sa; }
                if (h) list.push_back({ te.th32ThreadID, h });
            }
            CloseHandle(sn);
        }
        for (auto& e : list) { uintptr_t eip = 0, gta = 0; if (SampleOne(e.second, &eip, &gta) && v.size() < v.capacity()) v.push_back({ e.first, now - t0, eip, gta }); }
        Sleep(10);
    }
    std::map<uintptr_t, std::string> mods;
    auto Idle = [&](const std::string& m) { return m == "ntdll.dll" || m == "win32u.dll" || m == "KERNELBASE.dll" || m == "kernel32.dll" || m == "KERNEL32.DLL"; };
    struct Agg { int all = 0, busy = 0; std::map<std::string, int> m; std::map<uintptr_t, int> g; };
    std::map<DWORD, Agg> per;
    std::map<DWORD, std::map<DWORD, int>> tl;      // 500 ms bucket -> tid -> busy samples
    for (auto& s : v) {
        std::string m = ModOf(s.eip, mods); Agg& a = per[s.tid]; a.all++;
        if (Idle(m)) continue;
        a.busy++; a.m[m]++; if (s.gta) a.g[s.gta]++; tl[s.t / 500][s.tid]++;
    }
    std::vector<std::pair<int, DWORD>> order; for (auto& p : per) order.push_back({ p.second.busy, p.first }); std::sort(order.rbegin(), order.rend());
    Log("profile-all: %u samples, %u threads", (unsigned)v.size(), (unsigned)per.size());
    for (size_t i = 0; i < order.size() && i < 14; i++) {
        Agg& a = per[order[i].second]; if (a.busy < 5) break;
        std::string line; char b[300];
        std::vector<std::pair<int, std::string>> mm; for (auto& e : a.m) mm.push_back({ e.second, e.first }); std::sort(mm.rbegin(), mm.rend());
        for (size_t k = 0; k < mm.size() && k < 4; k++) { _snprintf(b, 300, "%s %d%% ", mm[k].second.c_str(), 100 * mm[k].first / a.busy); line += b; }
        std::vector<std::pair<int, uintptr_t>> gg; for (auto& e : a.g) gg.push_back({ e.second, e.first }); std::sort(gg.rbegin(), gg.rend());
        line += "| gta "; for (size_t k = 0; k < gg.size() && k < 4; k++) { _snprintf(b, 300, "%08X %d%% ", (unsigned)(gg[k].second - g_d), 100 * gg[k].first / a.busy); line += b; }
        Log("profile-all tid %5lu start %s busy %d of %d | %s", order[i].second, Name(starts[order[i].second]).c_str(), a.busy, a.all, line.c_str());
    }
    for (auto& b : tl) {
        std::vector<std::pair<int, DWORD>> o; for (auto& e : b.second) o.push_back({ e.second, e.first }); std::sort(o.rbegin(), o.rend());
        std::string line; char x[64]; for (size_t k = 0; k < o.size() && k < 5; k++) { _snprintf(x, 64, "%lu:%d ", o[k].second, o[k].first); line += x; }
        Log("profile-all t %5lu ms busy (tid:samples of 50) %s", b.first * 500, line.c_str());
    }
    for (auto& e : hs) if (e.second) CloseHandle(e.second);
    return 0;
}
static void ProfileStart(int secs) {
    if (!g_profile || g_profOn || !g_mainTid) return;
    g_profOn = 1; ExeRange();
    CreateThread(0, 0, ProfThread, (LPVOID)(uintptr_t)secs, 0, 0);
    if (g_profAll) CreateThread(0, 0, ProfAllThread, (LPVOID)(uintptr_t)secs, 0, 0);
}
