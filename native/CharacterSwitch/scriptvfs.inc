// ---- precompiled scripts (PrecompiledScripts=1, needs ScriptCache): ScriptHookDotNet builds every scripts\*.cs through
// CodeDom on each session start, ~2.5 s for 15 scripts even when csc itself is skipped (x47-x51); a ready .net.dll loads
// in a few ms. So each .cs whose CURRENT source has a cached build is shown to it as <name>.net.dll instead:
//  - the "*.cs" listing of scripts\ leaves it out, the "*.net.dll" listing adds <name>.net.dll,
//  - opening scripts\<name>.net.dll (it reads the file with a FileStream) opens the cached build.
// Nothing is written into scripts\. The match is by the source text itself (UTF-8, BOM ignored): an edited script is
// built the normal way (and cached for next time), a deleted one is gone, anything unusual = the normal path.
#include <vector>
#include <set>
static bool g_vfs = true;
static std::wstring g_scrDir;      // <game>\scripts\ lower case
struct VEnt { std::wstring cs, net, dll; };      // lower-case leaf names, full dll path
static std::vector<VEnt> g_virt; static DWORD g_virtAt; static CRITICAL_SECTION g_vfsCs; static bool g_vfsCsInit;
static std::wstring Lower(std::wstring s) { for (auto& c : s) c = towlower(c); return s; }
static unsigned long long SrcHash(const std::string& b) {      // the source text: UTF-8 BOM ignored
    size_t o = b.size() >= 3 && (unsigned char)b[0] == 0xEF && (unsigned char)b[1] == 0xBB && (unsigned char)b[2] == 0xBF ? 3 : 0;
    return Fnv(b.data() + o, b.size() - o, 1469598103934665603ULL);
}
static std::wstring CacheDir() { wchar_t base[MAX_PATH]; MultiByteToWideChar(CP_ACP, 0, g_dir, -1, base, MAX_PATH); return std::wstring(base) + L"CharacterSwitch\\script_cache\\"; }
// index lines: <source hash> <dll file name>
static std::set<unsigned long long> g_indexed; static bool g_indexLoaded;
static void IndexAdd(unsigned long long sh, const std::wstring& dllLeaf) {
    std::wstring ip = CacheDir() + L"index.txt";
    if (!g_indexLoaded) { g_indexLoaded = true; std::string all; if (ReadAll(ip, all)) { size_t q = 0; while (q < all.size()) { unsigned long long h; if (sscanf(all.c_str() + q, "%llx", &h) == 1) g_indexed.insert(h); size_t e = all.find('\n', q); if (e == std::string::npos) break; q = e + 1; } } }
    if (!g_indexed.insert(sh).second) return;
    FILE* f = _wfopen(ip.c_str(), L"ab"); if (!f) return;
    fprintf(f, "%016llx %S\r\n", sh, dllLeaf.c_str()); fclose(f);
}
typedef HANDLE(WINAPI* FFFEx_t)(LPCWSTR, FINDEX_INFO_LEVELS, LPVOID, FINDEX_SEARCH_OPS, LPVOID, DWORD); static FFFEx_t oFindFirstFileExW;
typedef BOOL(WINAPI* FNF_t)(HANDLE, LPWIN32_FIND_DATAW); static FNF_t oFindNextFileW;
typedef BOOL(WINAPI* FC_t)(HANDLE); static FC_t oFindClose;
static void BuildVirt() {      // (under g_vfsCs) which scripts\*.cs have a build of exactly their current source
    if (GetTickCount() - g_virtAt < 1500 && g_virtAt) return;
    g_virtAt = GetTickCount(); g_virt.clear();
    std::map<unsigned long long, std::wstring> idx;
    { std::string all; if (ReadAll(CacheDir() + L"index.txt", all)) {
        size_t p = 0; while (p < all.size()) { size_t e = all.find('\n', p); if (e == std::string::npos) e = all.size();
            std::string l = all.substr(p, e - p); p = e + 1; unsigned long long h; char nm[64];
            if (sscanf(l.c_str(), "%llx %63s", &h, nm) == 2) idx[h] = Widen(nm); } } }
    if (idx.empty()) return;
    WIN32_FIND_DATAW d; HANDLE h = oFindFirstFileExW((g_scrDir + L"*.cs").c_str(), FindExInfoBasic, &d, FindExSearchNameMatch, 0, 0);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        std::wstring cs = Lower(d.cFileName); if (cs.size() < 4 || cs.compare(cs.size() - 3, 3, L".cs")) continue;
        std::string src; if (!ReadAll(g_scrDir + cs, src)) continue;
        auto it = idx.find(SrcHash(src)); if (it == idx.end()) continue;
        std::wstring dll = CacheDir() + it->second; if (GetFileAttributesW(dll.c_str()) == INVALID_FILE_ATTRIBUTES) continue;
        std::wstring net = cs.substr(0, cs.size() - 3) + L".net.dll";
        if (GetFileAttributesW((g_scrDir + net).c_str()) != INVALID_FILE_ATTRIBUTES) continue;      // a real one is there: leave both alone
        g_virt.push_back({ cs, net, dll });
    } while (oFindNextFileW(h, &d));
    oFindClose(h);
    static int n; if (n++ < 20) Log("precompiled scripts: %u of the .cs scripts load from their cached builds", (unsigned)g_virt.size());
}
struct FakeFind { DWORD magic; std::vector<WIN32_FIND_DATAW> v; size_t i; };
static std::set<HANDLE> g_fakes;
static bool InScripts(LPCWSTR name, std::wstring& leaf) {      // a path straight inside <game>\scripts\ -> its lower-case leaf
    if (!name || g_scrDir.empty()) return false;
    wchar_t full[MAX_PATH * 2]; DWORD n = GetFullPathNameW(name, MAX_PATH * 2, full, 0); if (!n || n >= MAX_PATH * 2) return false;
    std::wstring f = Lower(full); if (f.size() <= g_scrDir.size() || f.compare(0, g_scrDir.size(), g_scrDir)) return false;
    leaf = f.substr(g_scrDir.size()); return leaf.find(L'\\') == std::wstring::npos && leaf.find(L'/') == std::wstring::npos;
}
static const VEnt* Virt(const std::wstring& leaf) { for (auto& v : g_virt) if (v.net == leaf) return &v; return 0; }
static HANDLE MakeFake(std::vector<WIN32_FIND_DATAW>& v, LPVOID out) {
    if (v.empty()) { SetLastError(ERROR_FILE_NOT_FOUND); return INVALID_HANDLE_VALUE; }
    FakeFind* ff = new FakeFind{ 0xC5F1FD00, v, 1 }; *(WIN32_FIND_DATAW*)out = v[0];
    g_fakes.insert((HANDLE)ff); return (HANDLE)ff;
}
static bool FindDataOf(const std::wstring& path, const std::wstring& asName, WIN32_FIND_DATAW& d) {
    HANDLE h = oFindFirstFileExW(path.c_str(), FindExInfoBasic, &d, FindExSearchNameMatch, 0, 0); if (h == INVALID_HANDLE_VALUE) return false;
    oFindClose(h); wcsncpy(d.cFileName, asName.c_str(), MAX_PATH - 1); d.cFileName[MAX_PATH - 1] = 0; d.cAlternateFileName[0] = 0; return true;
}
static HANDLE WINAPI hFindFirstFileExW(LPCWSTR name, FINDEX_INFO_LEVELS lvl, LPVOID data, FINDEX_SEARCH_OPS op, LPVOID filt, DWORD fl) {
    std::wstring leaf;
    if (!g_vfs || op != FindExSearchNameMatch || !InScripts(name, leaf)) return oFindFirstFileExW(name, lvl, data, op, filt, fl);
    bool cs = leaf == L"*.cs", net = leaf == L"*.net.dll";
    EnterCriticalSection(&g_vfsCs);
    HANDLE r = INVALID_HANDLE_VALUE; bool done = false;
    {
        if (cs || net) {
            BuildVirt();
            if (!g_virt.empty()) {
                std::vector<WIN32_FIND_DATAW> v; WIN32_FIND_DATAW d;
                HANDLE h = oFindFirstFileExW(name, lvl, &d, op, filt, fl);
                if (h != INVALID_HANDLE_VALUE) {
                    do { std::wstring nm = Lower(d.cFileName); bool hide = false; if (cs) for (auto& e : g_virt) if (e.cs == nm) hide = true; if (!hide) v.push_back(d); } while (oFindNextFileW(h, &d));
                    oFindClose(h);
                }
                if (net) for (auto& e : g_virt) { WIN32_FIND_DATAW vd; std::wstring shown = e.cs.substr(0, e.cs.size() - 3) + L".net.dll"; if (FindDataOf(e.dll, shown, vd)) v.push_back(vd); }
                r = MakeFake(v, data); done = true;
            }
        } else if (const VEnt* e = Virt(leaf)) {      // the virtual file itself
            std::vector<WIN32_FIND_DATAW> v; WIN32_FIND_DATAW vd; if (FindDataOf(e->dll, e->net, vd)) v.push_back(vd);
            r = MakeFake(v, data); done = true;
        }
    }
    LeaveCriticalSection(&g_vfsCs);
    return done ? r : oFindFirstFileExW(name, lvl, data, op, filt, fl);
}
static BOOL WINAPI hFindNextFileW(HANDLE h, LPWIN32_FIND_DATAW d) {
    EnterCriticalSection(&g_vfsCs); bool mine = g_fakes.count(h) != 0; BOOL r = FALSE;
    if (mine) { FakeFind* ff = (FakeFind*)h; if (ff->i < ff->v.size()) { *d = ff->v[ff->i++]; r = TRUE; } else SetLastError(ERROR_NO_MORE_FILES); }
    LeaveCriticalSection(&g_vfsCs);
    return mine ? r : oFindNextFileW(h, d);
}
static BOOL WINAPI hFindClose(HANDLE h) {
    EnterCriticalSection(&g_vfsCs); bool mine = g_fakes.erase(h) != 0; if (mine) delete (FakeFind*)h; LeaveCriticalSection(&g_vfsCs);
    return mine ? TRUE : oFindClose(h);
}
// the virtual file's path -> its cached build (read access only), else 0
static bool VirtPath(LPCWSTR name, std::wstring& dll) {
    std::wstring leaf; if (!g_vfs || !InScripts(name, leaf)) return false;
    if (leaf.size() < 9 || leaf.compare(leaf.size() - 8, 8, L".net.dll")) return false;
    EnterCriticalSection(&g_vfsCs); const VEnt* e = Virt(leaf); if (e) dll = e->dll; LeaveCriticalSection(&g_vfsCs);
    return e != 0;
}
typedef HANDLE(WINAPI* CFW_t)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE); static CFW_t oKbCreateFileW;
static HANDLE WINAPI hKbCreateFileW(LPCWSTR n, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES sa, DWORD c, DWORD f, HANDLE t) {
    std::wstring dll;
    if (!(a & (GENERIC_WRITE | FILE_WRITE_DATA | FILE_APPEND_DATA | DELETE)) && (c == OPEN_EXISTING) && VirtPath(n, dll)) {
        HANDLE h = oKbCreateFileW(dll.c_str(), a, s | FILE_SHARE_READ, sa, c, f, t);
        static int k; if (k++ < 60) Log("precompiled scripts: %S -> cached build (%s)", n, h != INVALID_HANDLE_VALUE ? "ok" : "failed");
        if (h != INVALID_HANDLE_VALUE) return h;
    }
    return oKbCreateFileW(n, a, s, sa, c, f, t);
}
typedef BOOL(WINAPI* GFAEx_t)(LPCWSTR, GET_FILEEX_INFO_LEVELS, LPVOID); static GFAEx_t oGetFileAttributesExW;
static BOOL WINAPI hGetFileAttributesExW(LPCWSTR n, GET_FILEEX_INFO_LEVELS l, LPVOID d) {
    std::wstring dll; if (VirtPath(n, dll)) return oGetFileAttributesExW(dll.c_str(), l, d);
    return oGetFileAttributesExW(n, l, d);
}
typedef DWORD(WINAPI* GFA_t)(LPCWSTR); static GFA_t oGetFileAttributesW;
static DWORD WINAPI hGetFileAttributesW(LPCWSTR n) {
    std::wstring dll; if (VirtPath(n, dll)) return oGetFileAttributesW(dll.c_str());
    return oGetFileAttributesW(n);
}
static void HookVfs() {
    if (!g_vfs || !g_scriptCache) { g_vfs = false; return; }
    InitializeCriticalSection(&g_vfsCs);
    wchar_t base[MAX_PATH]; MultiByteToWideChar(CP_ACP, 0, g_dir, -1, base, MAX_PATH);
    wchar_t full[MAX_PATH]; GetFullPathNameW((std::wstring(base) + L"scripts\\").c_str(), MAX_PATH, full, 0); g_scrDir = Lower(full);
    bool ok = MH_CreateHookApi(L"kernelbase", "FindFirstFileExW", (LPVOID)hFindFirstFileExW, (LPVOID*)&oFindFirstFileExW) == MH_OK
           && MH_CreateHookApi(L"kernelbase", "FindNextFileW", (LPVOID)hFindNextFileW, (LPVOID*)&oFindNextFileW) == MH_OK
           && MH_CreateHookApi(L"kernelbase", "FindClose", (LPVOID)hFindClose, (LPVOID*)&oFindClose) == MH_OK
           && MH_CreateHookApi(L"kernelbase", "CreateFileW", (LPVOID)hKbCreateFileW, (LPVOID*)&oKbCreateFileW) == MH_OK
           && MH_CreateHookApi(L"kernelbase", "GetFileAttributesExW", (LPVOID)hGetFileAttributesExW, (LPVOID*)&oGetFileAttributesExW) == MH_OK
           && MH_CreateHookApi(L"kernelbase", "GetFileAttributesW", (LPVOID)hGetFileAttributesW, (LPVOID*)&oGetFileAttributesW) == MH_OK;
    if (ok && MH_EnableHook(MH_ALL_HOOKS) == MH_OK) Log("precompiled scripts on (%S)", g_scrDir.c_str());
    else { g_vfs = false; Log("precompiled scripts: hooks failed - off"); }
}
