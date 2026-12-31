// ---- compile cache for ScriptHookDotNet's .cs scripts (ScriptCache=1 in CharacterSwitch.ini, default on).
// Every session start (each switch, each save load) SHDN compiles every scripts\*.cs again by launching csc.exe through
// CodeDom: ~0.5 s each, ~7 s for 15 scripts (profiled 2026-11-17). Here CreateProcessW is watched: for a csc.exe launch
// with an @response file, the response file and every source it names are hashed; if that exact compile was done before,
// the cached assembly is copied to the /out: path and a trivial process (cmd /c exit 0) runs instead of csc - CodeDom sees
// a successful, silent compile. A miss runs the real csc and stores its result once it exits with 0. Any doubt = real csc.
// The .cs files stay where they are: other tools that edit or copy them are not affected (an edit = a new hash).
#include <string>
static bool g_scriptCache = true;
typedef BOOL(WINAPI* CreateProcessW_t)(LPCWSTR, LPWSTR, LPSECURITY_ATTRIBUTES, LPSECURITY_ATTRIBUTES, BOOL, DWORD, LPVOID, LPCWSTR, LPSTARTUPINFOW, LPPROCESS_INFORMATION);
static CreateProcessW_t oCreateProcessW;
static unsigned long long Fnv(const void* p, size_t n, unsigned long long h) { const unsigned char* b = (const unsigned char*)p; for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 1099511628211ULL; } return h; }
static bool ReadAll(const std::wstring& path, std::string& out) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD sz = GetFileSize(f, 0), got = 0; out.resize(sz); BOOL ok = sz == 0 || ReadFile(f, &out[0], sz, &got, 0); CloseHandle(f);
    return ok && got == sz;
}
static std::wstring Widen(const std::string& s) { int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), 0, 0); std::wstring w(n, 0); MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n); return w; }
// the response file: options separated by spaces / new lines, paths in quotes
static void Tokens(const std::string& s, std::vector<std::string>& t) {
    size_t i = 0;
    while (i < s.size()) {
        while (i < s.size() && (s[i] == ' ' || s[i] == '\r' || s[i] == '\n' || s[i] == '\t')) i++;
        if (i >= s.size()) break;
        std::string cur; bool q = false;
        while (i < s.size() && (q || (s[i] != ' ' && s[i] != '\r' && s[i] != '\n' && s[i] != '\t'))) { if (s[i] == '"') q = !q; else cur += s[i]; i++; }
        t.push_back(cur);
    }
}
static void IndexAdd(unsigned long long sh, const std::wstring& dllLeaf);      // (scriptvfs.inc)
struct Pending { HANDLE proc; std::wstring out, cache; unsigned long long srcH; };
static DWORD WINAPI StoreWhenDone(LPVOID p) {
    Pending* pd = (Pending*)p; DWORD code = 1;
    WaitForSingleObject(pd->proc, 120000); GetExitCodeProcess(pd->proc, &code); CloseHandle(pd->proc);
    if (code == 0 && CopyFileW(pd->out.c_str(), pd->cache.c_str(), FALSE)) { Log("script cache: stored %S", pd->cache.c_str() + pd->cache.rfind(L'\\') + 1); if (pd->srcH) IndexAdd(pd->srcH, pd->cache.substr(pd->cache.rfind(L'\\') + 1)); }
    delete pd; return 0;
}
static BOOL WINAPI hCreateProcessW(LPCWSTR app, LPWSTR cmd, LPSECURITY_ATTRIBUTES pa, LPSECURITY_ATTRIBUTES ta, BOOL inh, DWORD flags, LPVOID env, LPCWSTR dir, LPSTARTUPINFOW si, LPPROCESS_INFORMATION pi) {
    if (!g_scriptCache || !cmd) return oCreateProcessW(app, cmd, pa, ta, inh, flags, env, dir, si, pi);
    std::wstring c = cmd; std::wstring lc = c; for (auto& ch : lc) ch = towlower(ch);
    size_t at = lc.find(L"csc.exe"), rsp = c.find(L"@\"");
    if (at == std::wstring::npos || rsp == std::wstring::npos) return oCreateProcessW(app, cmd, pa, ta, inh, flags, env, dir, si, pi);
    size_t e = c.find(L'"', rsp + 2); if (e == std::wstring::npos) return oCreateProcessW(app, cmd, pa, ta, inh, flags, env, dir, si, pi);
    std::wstring rspPath = c.substr(rsp + 2, e - rsp - 2);
    std::string rs; if (!ReadAll(rspPath, rs)) return oCreateProcessW(app, cmd, pa, ta, inh, flags, env, dir, si, pi);
    std::vector<std::string> t; Tokens(rs, t);
    std::wstring out; unsigned long long h = 1469598103934665603ULL, srcH = 0; int sources = 0;
    h = Fnv(L"v2", 4, h);
    for (auto& s : t) {
        if (_strnicmp(s.c_str(), "/out:", 5) == 0) { out = Widen(s.substr(5)); continue; }      // (a temp name: not part of the key)
        if (_strnicmp(s.c_str(), "/doc:", 5) == 0) continue;
        size_t n = s.size();
        if (n > 3 && _stricmp(s.c_str() + n - 3, ".cs") == 0) {      // a source: its content is the key (CodeDom writes it to a fresh temp name)
            std::string src; if (!ReadAll(Widen(s), src)) return oCreateProcessW(app, cmd, pa, ta, inh, flags, env, dir, si, pi);
            h = Fnv(src.data(), src.size(), h); sources++;
            { size_t bo = src.size() >= 3 && (unsigned char)src[0] == 0xEF && (unsigned char)src[1] == 0xBB && (unsigned char)src[2] == 0xBF ? 3 : 0; srcH = Fnv(src.data() + bo, src.size() - bo, 1469598103934665603ULL); }
            continue;
        }
        std::string low = s; for (auto& ch : low) ch = (char)tolower((unsigned char)ch);
        // a referenced assembly counts by its size and date too: a different ScriptHookDotNet at the same path (1.7.1.8 <->
        // 1.7.1.9) must not get builds made against the other one
        if (low.compare(0, 3, "/r:") == 0 || low.compare(0, 11, "/reference:") == 0) {
            WIN32_FILE_ATTRIBUTE_DATA fa; std::string rp = s.substr(s.find(':') + 1);
            if (GetFileAttributesExA(rp.c_str(), GetFileExInfoStandard, &fa)) { h = Fnv(&fa.nFileSizeLow, 4, h); h = Fnv(&fa.ftLastWriteTime, 8, h); }
        }
        if (low.find("\\temp\\") != std::string::npos || low.find("\\tmp") != std::string::npos) continue;      // other temp paths change every time
        h = Fnv(s.c_str(), s.size() + 1, h);
    }
    if (out.empty() || !sources) return oCreateProcessW(app, cmd, pa, ta, inh, flags, env, dir, si, pi);
    wchar_t base[MAX_PATH]; MultiByteToWideChar(CP_ACP, 0, g_dir, -1, base, MAX_PATH);
    std::wstring dirc = std::wstring(base) + L"CharacterSwitch\\script_cache"; CreateDirectoryW((std::wstring(base) + L"CharacterSwitch").c_str(), 0); CreateDirectoryW(dirc.c_str(), 0);
    wchar_t name[40]; swprintf(name, 40, L"\\%016llx.dll", h); std::wstring cache = dirc + name;
    if (sources == 1 && srcH && GetFileAttributesW(cache.c_str()) != INVALID_FILE_ATTRIBUTES) IndexAdd(srcH, cache.substr(cache.rfind(L'\\') + 1));
    if (GetFileAttributesW(cache.c_str()) != INVALID_FILE_ATTRIBUTES && CopyFileW(cache.c_str(), out.c_str(), FALSE)) {
        static PROCESS_INFORMATION done; static bool haveDone;
        if (!haveDone) {      // one process that has already ended with 0, kept for every hit
            wchar_t sys0[MAX_PATH]; GetSystemDirectoryW(sys0, MAX_PATH);
            std::wstring s0 = std::wstring(L"\"") + sys0 + L"\\cmd.exe\" /c exit 0"; std::vector<wchar_t> b0(s0.begin(), s0.end()); b0.push_back(0);
            STARTUPINFOW si0 = { sizeof si0 };
            if (oCreateProcessW(0, b0.data(), 0, 0, FALSE, CREATE_NO_WINDOW, 0, 0, &si0, &done)) { WaitForSingleObject(done.hProcess, 5000); haveDone = true; }
        }
        if (haveDone && pi) {
            HANDLE hp = 0, ht = 0;
            if (DuplicateHandle(GetCurrentProcess(), done.hProcess, GetCurrentProcess(), &hp, 0, FALSE, DUPLICATE_SAME_ACCESS) &&
                DuplicateHandle(GetCurrentProcess(), done.hThread, GetCurrentProcess(), &ht, 0, FALSE, DUPLICATE_SAME_ACCESS)) {
                pi->hProcess = hp; pi->hThread = ht; pi->dwProcessId = done.dwProcessId; pi->dwThreadId = done.dwThreadId;
                static int hits0; if (hits0++ < 40) Log("script cache: hit for %d source(s) -> %S (no process)", sources, out.c_str() + out.rfind(L'\\') + 1);
                return TRUE;
            }
            if (hp) CloseHandle(hp);
        }
        // hit: a process that ends at once with 0 takes csc's place (same handles, so CodeDom's output capture still works)
        wchar_t sys[MAX_PATH]; GetSystemDirectoryW(sys, MAX_PATH);
        std::wstring stub = std::wstring(L"\"") + sys + L"\\cmd.exe\" /c exit 0"; std::vector<wchar_t> buf(stub.begin(), stub.end()); buf.push_back(0);
        static int hits; if (hits++ < 40) Log("script cache: hit for %d source(s) -> %S", sources, out.c_str() + out.rfind(L'\\') + 1);
        return oCreateProcessW(0, buf.data(), pa, ta, inh, flags, env, dir, si, pi);
    }
    BOOL ok = oCreateProcessW(app, cmd, pa, ta, inh, flags, env, dir, si, pi);
    if (ok && pi && pi->hProcess) {
        HANDLE dup = 0;
        if (DuplicateHandle(GetCurrentProcess(), pi->hProcess, GetCurrentProcess(), &dup, SYNCHRONIZE | PROCESS_QUERY_INFORMATION, FALSE, 0)) {
            Pending* pd = new Pending{ dup, out, cache, sources == 1 ? srcH : 0 }; CreateThread(0, 0, StoreWhenDone, pd, 0, 0);
            Log("script cache: miss (%d source(s)) - compiling, will keep the result", sources);
            static int dumped; if (!dumped++) { std::string all; for (auto& s : t) { all += s; all += " | "; } Log("script cache: response file: %.900s", all.c_str()); }
        }
    }
    return ok;
}
static void HookCsc() {
    if (!g_scriptCache) return;
    if (MH_CreateHookApi(L"kernel32", "CreateProcessW", (LPVOID)hCreateProcessW, (LPVOID*)&oCreateProcessW) == MH_OK && MH_EnableHook(MH_ALL_HOOKS) == MH_OK) Log("script cache on");
    else Log("script cache: hook failed");
}
