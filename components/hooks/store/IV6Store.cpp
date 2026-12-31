// 0_IV6Store.asi - Project IV6 (2026-12-09): settings, money, trunks and photos on a game folder the player cannot write to.
//
// Steam installs GTA IV under C:\Program Files (x86)\ by default, and GTAIV.exe is "asInvoker", so Windows' own VirtualStore
// is off there: every write into the game folder fails with "access denied". That silently broke every settings switch (VI
// menu, the phone's Settings), the bank / garage / trunk state files and the phone's photos (Nexus B11, P4, P3, B6...).
// This loads before every other plugin (0_) and does what VirtualStore would, for our files only:
//  - a write into the game folder that Windows refuses goes to %LOCALAPPDATA%\ProjectIV6\VirtualStore\<the same path>,
//    the file's contents copied there first; from then on that copy IS the file: reads, attributes, deletes, moves,
//    replaces, copies, ini reads / writes (GetPrivateProfile*, WritePrivateProfile*) and folder listings all see it.
//  - only files with our extensions (ini state txt log json cfg tmp bak jpg png csv dat2) and folders; the game's own
//    data is never touched, and on a folder he can write to nothing changes (no write is refused, no copy exists).
//  - <game>\IV6Store_force.txt (test runs only): every such write goes to the copy, as if refused.
// Log: %LOCALAPPDATA%\ProjectIV6\VirtualStore\IV6Store.log (one line per file, the first time).
#include <windows.h>
#include <string>
#include <vector>
#include <mutex>
#include <set>
#include <stdio.h>
#include <MinHook.h>

static std::wstring g_game, g_store;      // both lower case for the compare, with a trailing backslash; g_storeReal as typed
static std::wstring g_storeReal;
static bool g_force = false, g_on = false;
static thread_local int t_in = 0;
struct Guard { Guard() { t_in++; } ~Guard() { t_in--; } };
static std::mutex g_lm; static std::set<std::wstring> g_said; static FILE* g_log = nullptr;

typedef HANDLE(WINAPI* CreateFileW_t)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
typedef HANDLE(WINAPI* CreateFileA_t)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
typedef DWORD(WINAPI* GetAttrW_t)(LPCWSTR); typedef DWORD(WINAPI* GetAttrA_t)(LPCSTR);
typedef BOOL(WINAPI* GetAttrExW_t)(LPCWSTR, GET_FILEEX_INFO_LEVELS, LPVOID); typedef BOOL(WINAPI* GetAttrExA_t)(LPCSTR, GET_FILEEX_INFO_LEVELS, LPVOID);
typedef BOOL(WINAPI* SetAttrW_t)(LPCWSTR, DWORD);
typedef BOOL(WINAPI* DeleteW_t)(LPCWSTR); typedef BOOL(WINAPI* DeleteA_t)(LPCSTR);
typedef BOOL(WINAPI* MoveExW_t)(LPCWSTR, LPCWSTR, DWORD);
typedef BOOL(WINAPI* MoveProgW_t)(LPCWSTR, LPCWSTR, LPPROGRESS_ROUTINE, LPVOID, DWORD);
typedef BOOL(WINAPI* ReplaceW_t)(LPCWSTR, LPCWSTR, LPCWSTR, DWORD, LPVOID, LPVOID);
typedef BOOL(WINAPI* CopyW_t)(LPCWSTR, LPCWSTR, BOOL);
typedef BOOL(WINAPI* CopyExW_t)(LPCWSTR, LPCWSTR, LPPROGRESS_ROUTINE, LPVOID, LPBOOL, DWORD);
typedef BOOL(WINAPI* MkDirW_t)(LPCWSTR, LPSECURITY_ATTRIBUTES); typedef BOOL(WINAPI* MkDirA_t)(LPCSTR, LPSECURITY_ATTRIBUTES);
typedef HANDLE(WINAPI* FindExW_t)(LPCWSTR, FINDEX_INFO_LEVELS, LPVOID, FINDEX_SEARCH_OPS, LPVOID, DWORD);
typedef DWORD(WINAPI* PrStrA_t)(LPCSTR, LPCSTR, LPCSTR, LPSTR, DWORD, LPCSTR); typedef DWORD(WINAPI* PrStrW_t)(LPCWSTR, LPCWSTR, LPCWSTR, LPWSTR, DWORD, LPCWSTR);
typedef UINT(WINAPI* PrIntA_t)(LPCSTR, LPCSTR, INT, LPCSTR); typedef UINT(WINAPI* PrIntW_t)(LPCWSTR, LPCWSTR, INT, LPCWSTR);
typedef DWORD(WINAPI* PrSecA_t)(LPCSTR, LPSTR, DWORD, LPCSTR); typedef DWORD(WINAPI* PrSecW_t)(LPCWSTR, LPWSTR, DWORD, LPCWSTR);
typedef BOOL(WINAPI* WrStrA_t)(LPCSTR, LPCSTR, LPCSTR, LPCSTR); typedef BOOL(WINAPI* WrStrW_t)(LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR);
typedef BOOL(WINAPI* WrSecA_t)(LPCSTR, LPCSTR, LPCSTR); typedef BOOL(WINAPI* WrSecW_t)(LPCWSTR, LPCWSTR, LPCWSTR);

static CreateFileW_t oCreateFileW; static CreateFileA_t oCreateFileA; static GetAttrW_t oGetAttrW; static GetAttrA_t oGetAttrA;
static GetAttrExW_t oGetAttrExW; static GetAttrExA_t oGetAttrExA; static SetAttrW_t oSetAttrW; static DeleteW_t oDeleteW; static DeleteA_t oDeleteA;
static MoveExW_t oMoveExW; static MoveProgW_t oMoveProgW; static ReplaceW_t oReplaceW; static CopyW_t oCopyW; static CopyExW_t oCopyExW;
static MkDirW_t oMkDirW; static MkDirA_t oMkDirA; static FindExW_t oFindExW;
static PrStrA_t oPrStrA; static PrStrW_t oPrStrW; static PrIntA_t oPrIntA; static PrIntW_t oPrIntW; static PrSecA_t oPrSecA; static PrSecW_t oPrSecW;
static WrStrA_t oWrStrA; static WrStrW_t oWrStrW; static WrSecA_t oWrSecA; static WrSecW_t oWrSecW;

static void Log(const wchar_t* what, const std::wstring& rel)
{
    std::lock_guard<std::mutex> l(g_lm);
    std::wstring k = std::wstring(what) + rel; if (g_said.count(k) || g_said.size() > 400) return; g_said.insert(k);
    if (!g_log) { Guard g; std::wstring p = g_storeReal + L"IV6Store.log"; g_log = _wfopen(p.c_str(), L"a, ccs=UTF-8"); if (!g_log) return; }
    SYSTEMTIME t; GetLocalTime(&t);
    fwprintf(g_log, L"%04d-%02d-%02d %02d:%02d:%02d  %s %s\n", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, what, rel.c_str()); fflush(g_log);
}
static std::wstring Lower(std::wstring s) { for (auto& c : s) c = (wchar_t)towlower(c); return s; }
static std::wstring Wide(LPCSTR a) { if (!a) return L""; int n = MultiByteToWideChar(CP_ACP, 0, a, -1, nullptr, 0); std::wstring w(n > 0 ? n - 1 : 0, L'\0'); if (n > 1) MultiByteToWideChar(CP_ACP, 0, a, -1, &w[0], n); return w; }
static std::string Narrow(const std::wstring& w) { int n = WideCharToMultiByte(CP_ACP, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr); std::string a(n > 0 ? n - 1 : 0, '\0'); if (n > 1) WideCharToMultiByte(CP_ACP, 0, w.c_str(), -1, &a[0], n, nullptr, nullptr); return a; }

// the game-folder path -> its copy in the store (false: not ours). anyName: folders and files without an extension too.
static bool Map(LPCWSTR n, std::wstring& m, std::wstring* relOut = nullptr, bool anyName = true)
{
    if (!g_on || !n || !n[0]) return false;
    std::wstring s(n); for (auto& c : s) if (c == L'/') c = L'\\';
    if (s.compare(0, 4, L"\\\\?\\") == 0) s = s.substr(4);
    wchar_t full[MAX_PATH * 2]; DWORD k = GetFullPathNameW(s.c_str(), MAX_PATH * 2, full, nullptr); if (!k || k >= MAX_PATH * 2) return false;
    std::wstring f(full), lf = Lower(f);
    if (lf.size() <= g_game.size() || lf.compare(0, g_game.size(), g_game) != 0) return false;
    if (lf.compare(0, g_store.size(), g_store) == 0) return false;
    std::wstring rel = f.substr(g_game.size());
    size_t sl = lf.find_last_of(L'\\'), dot = lf.find_last_of(L'.');
    {   // the test rig's command files (written from outside the game) and the store's own switch stay where they are
        std::wstring nm = lf.substr(sl == std::wstring::npos ? 0 : sl + 1);
        if (nm.find(L"_test") != std::wstring::npos || nm.compare(0, 9, L"headless_") == 0 || nm.compare(0, 8, L"iv6store") == 0 || nm == L"switch_cs.txt" || nm == L"phone_goto.txt") return false;
        // (test force only: the rig reads the logs in the game folder - ScriptHookDotNet.log says the world is up - and
        // FusionFix's cfg is its own to restore; a real refused folder still sends these to the store)
        if (g_force && ((nm.size() > 4 && nm.compare(nm.size() - 4, 4, L".log") == 0) || Lower(rel).compare(0, 8, L"plugins\\") == 0)) return false;
    }
    if (dot != std::wstring::npos && (sl == std::wstring::npos || dot > sl))
    {
        static const wchar_t* ok[] = { L".ini", L".state", L".txt", L".log", L".json", L".cfg", L".tmp", L".bak", L".jpg", L".png", L".csv", L".dat2", L".prev" };
        std::wstring ext = lf.substr(dot); bool good = false; for (auto e : ok) if (ext == e) good = true;
        if (!good) { if (lf.size() > 4 && (lf.find(L".ini.") != std::wstring::npos || lf.find(L".state.") != std::wstring::npos)) good = true; }      // VIBank.state.1, x.ini.bak2
        if (!good) return false;
    }
    else if (!anyName) return false;
    m = g_storeReal + rel; if (relOut) *relOut = rel; return true;
}
static bool Has(const std::wstring& p) { return oGetAttrW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
static bool IsDir(const std::wstring& p) { DWORD a = oGetAttrW(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY); }
static void MakeParents(const std::wstring& p)
{
    for (size_t i = g_storeReal.size(); i < p.size(); i++) if (p[i] == L'\\') { std::wstring d = p.substr(0, i); if (!IsDir(d)) oMkDirW(d.c_str(), nullptr); }
}
// the copy, made the first time a write is refused (keep = the file's current contents go first)
static void MakeCopy(LPCWSTR orig, const std::wstring& m, const std::wstring& rel, bool keep)
{
    MakeParents(m);
    if (keep && Has(orig) && !IsDir(orig)) { if (oCopyW(orig, m.c_str(), TRUE)) oSetAttrW(m.c_str(), FILE_ATTRIBUTE_NORMAL); }
    Log(g_force ? L"write -> copy (test force):" : L"write refused -> copy:", rel);
}
static bool Refused(DWORD e) { return e == ERROR_ACCESS_DENIED || e == ERROR_WRITE_PROTECT || e == ERROR_PRIVILEGE_NOT_HELD; }

static HANDLE WINAPI CreateFileW_hk(LPCWSTR n, DWORD acc, DWORD sh, LPSECURITY_ATTRIBUTES sa, DWORD disp, DWORD fl, HANDLE tpl)
{
    std::wstring m, rel;
    if (t_in || !Map(n, m, &rel, false)) return oCreateFileW(n, acc, sh, sa, disp, fl, tpl);
    Guard g;
    if (Has(m)) return oCreateFileW(m.c_str(), acc, sh, sa, disp, fl, tpl);      // the copy is the file
    const bool wr = (acc & (GENERIC_WRITE | GENERIC_ALL | FILE_WRITE_DATA | FILE_APPEND_DATA | DELETE)) != 0 || disp == CREATE_ALWAYS || disp == CREATE_NEW || disp == TRUNCATE_EXISTING;
    if (!wr) return oCreateFileW(n, acc, sh, sa, disp, fl, tpl);
    if (!g_force)
    {
        HANDLE h = oCreateFileW(n, acc, sh, sa, disp, fl, tpl); if (h != INVALID_HANDLE_VALUE) return h;
        DWORD e = GetLastError(); if (!Refused(e)) { SetLastError(e); return h; }
    }
    MakeCopy(n, m, rel, disp != CREATE_ALWAYS && disp != CREATE_NEW && disp != TRUNCATE_EXISTING);
    return oCreateFileW(m.c_str(), acc, sh, sa, disp, fl, tpl);
}
static HANDLE WINAPI CreateFileA_hk(LPCSTR n, DWORD acc, DWORD sh, LPSECURITY_ATTRIBUTES sa, DWORD disp, DWORD fl, HANDLE tpl)
{
    std::wstring m; if (t_in || !n) return oCreateFileA(n, acc, sh, sa, disp, fl, tpl);
    std::wstring w = Wide(n); if (!Map(w.c_str(), m, nullptr, false)) return oCreateFileA(n, acc, sh, sa, disp, fl, tpl);
    return CreateFileW_hk(w.c_str(), acc, sh, sa, disp, fl, tpl);
}
static DWORD WINAPI GetAttrW_hk(LPCWSTR n) { std::wstring m; if (!t_in && Map(n, m)) { Guard g; if (Has(m)) return oGetAttrW(m.c_str()); } return oGetAttrW(n); }
static DWORD WINAPI GetAttrA_hk(LPCSTR n) { std::wstring m; if (!t_in && n) { std::wstring w = Wide(n); if (Map(w.c_str(), m)) { Guard g; if (Has(m)) return oGetAttrW(m.c_str()); } } return oGetAttrA(n); }
static BOOL WINAPI GetAttrExW_hk(LPCWSTR n, GET_FILEEX_INFO_LEVELS l, LPVOID d) { std::wstring m; if (!t_in && Map(n, m)) { Guard g; if (Has(m)) return oGetAttrExW(m.c_str(), l, d); } return oGetAttrExW(n, l, d); }
static BOOL WINAPI GetAttrExA_hk(LPCSTR n, GET_FILEEX_INFO_LEVELS l, LPVOID d) { std::wstring m; if (!t_in && n) { std::wstring w = Wide(n); if (Map(w.c_str(), m)) { Guard g; if (Has(m)) return oGetAttrExW(m.c_str(), l, d); } } return oGetAttrExA(n, l, d); }
static BOOL WINAPI SetAttrW_hk(LPCWSTR n, DWORD a) { std::wstring m; if (!t_in && Map(n, m)) { Guard g; if (Has(m)) return oSetAttrW(m.c_str(), a); } return oSetAttrW(n, a); }
static BOOL WINAPI DeleteW_hk(LPCWSTR n)
{
    std::wstring m; if (t_in || !Map(n, m)) return oDeleteW(n);
    Guard g; if (!Has(m)) return oDeleteW(n);
    BOOL r = oDeleteW(m.c_str()); DWORD e = GetLastError();
    if (!g_force) oDeleteW(n);      // the original too, when Windows lets us (else it shows again - as VirtualStore)
    SetLastError(e); return r;
}
static BOOL WINAPI DeleteA_hk(LPCSTR n) { if (t_in || !n) return oDeleteA(n); std::wstring w = Wide(n), m; if (!Map(w.c_str(), m)) return oDeleteA(n); return DeleteW_hk(w.c_str()); }
// move / rename: in the store when either end already lives there, or when Windows refuses
static BOOL MoveCore(LPCWSTR s, LPCWSTR d, DWORD fl, bool viaProg, LPPROGRESS_ROUTINE pr, LPVOID pd)
{
    auto orig = [&](LPCWSTR a, LPCWSTR b) -> BOOL { return viaProg ? oMoveProgW(a, b, pr, pd, fl) : oMoveExW(a, b, fl); };
    std::wstring ms, md, rel; bool sm = Map(s, ms), dm = d && Map(d, md, &rel);
    if (t_in || (!sm && !dm)) return orig(s, d);
    Guard g; bool sIn = sm && Has(ms), dIn = dm && Has(md);
    if (!sIn && !dIn && !g_force) { BOOL r = orig(s, d); if (r || !Refused(GetLastError()) || !dm) return r; }
    if (!dm) return sIn ? oMoveExW(ms.c_str(), d, fl | MOVEFILE_COPY_ALLOWED) : orig(s, d);
    MakeParents(md); Log(L"move -> copy:", rel);
    if (sIn) return oMoveExW(ms.c_str(), md.c_str(), fl | MOVEFILE_COPY_ALLOWED);
    BOOL r = oCopyW(s, md.c_str(), (fl & MOVEFILE_REPLACE_EXISTING) ? FALSE : TRUE); if (r) { oSetAttrW(md.c_str(), FILE_ATTRIBUTE_NORMAL); if (!g_force) oDeleteW(s); }
    return r;
}
static BOOL WINAPI MoveExW_hk(LPCWSTR s, LPCWSTR d, DWORD fl) { return MoveCore(s, d, fl, false, nullptr, nullptr); }
static BOOL WINAPI MoveProgW_hk(LPCWSTR s, LPCWSTR d, LPPROGRESS_ROUTINE pr, LPVOID pd, DWORD fl) { return MoveCore(s, d, fl, true, pr, pd); }
static BOOL WINAPI ReplaceW_hk(LPCWSTR target, LPCWSTR repl, LPCWSTR bak, DWORD fl, LPVOID x, LPVOID y)
{
    std::wstring mt, mr, mb, rel; bool tm = Map(target, mt, &rel), rm = Map(repl, mr), bm = bak && Map(bak, mb);
    if (t_in || (!tm && !rm)) return oReplaceW(target, repl, bak, fl, x, y);
    Guard g; bool tIn = tm && Has(mt), rIn = rm && Has(mr);
    if (!tIn && !rIn && !g_force) { BOOL r = oReplaceW(target, repl, bak, fl, x, y); if (r || !Refused(GetLastError()) || !tm) return r; }
    if (!tm) return oReplaceW(target, rIn ? mr.c_str() : repl, bak, fl, x, y);
    if (!tIn) MakeCopy(target, mt, rel, true);
    std::wstring R = rIn ? mr : std::wstring(repl);
    if (!rIn && rm) { MakeParents(mr); if (oCopyW(repl, mr.c_str(), FALSE)) { oSetAttrW(mr.c_str(), FILE_ATTRIBUTE_NORMAL); R = mr; } }
    if (bm) MakeParents(mb);
    return oReplaceW(mt.c_str(), R.c_str(), bak ? (bm ? mb.c_str() : bak) : nullptr, fl, x, y);
}
static BOOL CopyCore(LPCWSTR s, LPCWSTR d, BOOL failIfExists, bool ex, LPPROGRESS_ROUTINE pr, LPVOID pd, LPBOOL cancel, DWORD fl)
{
    auto orig = [&](LPCWSTR a, LPCWSTR b) -> BOOL { return ex ? oCopyExW(a, b, pr, pd, cancel, fl) : oCopyW(a, b, failIfExists); };
    std::wstring ms, md, rel; bool sm = Map(s, ms), dm = Map(d, md, &rel);
    if (t_in || (!sm && !dm)) return orig(s, d);
    Guard g; std::wstring S = (sm && Has(ms)) ? ms : std::wstring(s);
    if (dm && Has(md)) return orig(S.c_str(), md.c_str());
    if (!g_force || !dm) { BOOL r = orig(S.c_str(), d); if (r || !dm || !Refused(GetLastError())) return r; }
    MakeParents(md); Log(L"copy -> copy:", rel);
    BOOL r = orig(S.c_str(), md.c_str()); if (r) oSetAttrW(md.c_str(), FILE_ATTRIBUTE_NORMAL); return r;
}
static BOOL WINAPI CopyW_hk(LPCWSTR s, LPCWSTR d, BOOL f) { return CopyCore(s, d, f, false, nullptr, nullptr, nullptr, 0); }
static BOOL WINAPI CopyExW_hk(LPCWSTR s, LPCWSTR d, LPPROGRESS_ROUTINE pr, LPVOID pd, LPBOOL c, DWORD fl) { return CopyCore(s, d, (fl & COPY_FILE_FAIL_IF_EXISTS) != 0, true, pr, pd, c, fl); }
static BOOL WINAPI MkDirW_hk(LPCWSTR n, LPSECURITY_ATTRIBUTES sa)
{
    std::wstring m, rel; if (t_in || !Map(n, m, &rel)) return oMkDirW(n, sa);
    Guard g; if (IsDir(m)) { SetLastError(ERROR_ALREADY_EXISTS); return FALSE; }
    if (!g_force) { BOOL r = oMkDirW(n, sa); if (r || !Refused(GetLastError())) return r; }
    else if (IsDir(n)) { SetLastError(ERROR_ALREADY_EXISTS); return FALSE; }
    MakeParents(m + L"\\"); Log(L"folder -> copy:", rel); return IsDir(m) ? TRUE : oMkDirW(m.c_str(), sa);
}
static BOOL WINAPI MkDirA_hk(LPCSTR n, LPSECURITY_ATTRIBUTES sa) { if (t_in || !n) return oMkDirA(n, sa); std::wstring w = Wide(n), m; if (!Map(w.c_str(), m)) return oMkDirA(n, sa); return MkDirW_hk(w.c_str(), sa); }
// a listing: the store's folder when the game folder has none of its own (a folder made in the store, e.g. iFruit Photos)
static HANDLE WINAPI FindExW_hk(LPCWSTR pat, FINDEX_INFO_LEVELS l, LPVOID d, FINDEX_SEARCH_OPS so, LPVOID f, DWORD fl)
{
    if (t_in || !pat) return oFindExW(pat, l, d, so, f, fl);
    std::wstring p(pat); size_t sl = p.find_last_of(L"\\/"); if (sl == std::wstring::npos) return oFindExW(pat, l, d, so, f, fl);
    std::wstring dir = p.substr(0, sl), m; if (!Map(dir.c_str(), m)) return oFindExW(pat, l, d, so, f, fl);
    Guard g; if (IsDir(dir) || !IsDir(m)) return oFindExW(pat, l, d, so, f, fl);
    std::wstring q = m + p.substr(sl); return oFindExW(q.c_str(), l, d, so, f, fl);
}
// ini files: reads from the copy when there is one; a refused write makes the copy
static bool IniPath(LPCWSTR f) { return f && (wcschr(f, L'\\') || wcschr(f, L'/') || wcschr(f, L':')); }
static std::wstring IniRead(LPCWSTR f) { std::wstring m; if (!t_in && IniPath(f) && Map(f, m)) { Guard g; if (Has(m)) return m; } return f ? std::wstring(f) : L""; }
template <class W> static BOOL IniWrite(LPCWSTR f, W write)
{
    std::wstring m, rel; if (t_in || !IniPath(f) || !Map(f, m, &rel)) return write(f);
    Guard g; if (Has(m)) return write(m.c_str());
    if (!g_force) { BOOL r = write(f); if (r || !Refused(GetLastError())) return r; }
    MakeCopy(f, m, rel, true); return write(m.c_str());
}
static DWORD WINAPI PrStrW_hk(LPCWSTR a, LPCWSTR k, LPCWSTR d, LPWSTR o, DWORD n, LPCWSTR f) { std::wstring p = IniRead(f); return oPrStrW(a, k, d, o, n, f ? p.c_str() : nullptr); }
static DWORD WINAPI PrStrA_hk(LPCSTR a, LPCSTR k, LPCSTR d, LPSTR o, DWORD n, LPCSTR f) { if (!f || t_in) return oPrStrA(a, k, d, o, n, f); std::wstring w = Wide(f), p = IniRead(w.c_str()); if (p == w) return oPrStrA(a, k, d, o, n, f); std::string pa = Narrow(p); return oPrStrA(a, k, d, o, n, pa.c_str()); }
static UINT WINAPI PrIntW_hk(LPCWSTR a, LPCWSTR k, INT d, LPCWSTR f) { std::wstring p = IniRead(f); return oPrIntW(a, k, d, f ? p.c_str() : nullptr); }
static UINT WINAPI PrIntA_hk(LPCSTR a, LPCSTR k, INT d, LPCSTR f) { if (!f || t_in) return oPrIntA(a, k, d, f); std::wstring w = Wide(f), p = IniRead(w.c_str()); if (p == w) return oPrIntA(a, k, d, f); std::string pa = Narrow(p); return oPrIntA(a, k, d, pa.c_str()); }
static DWORD WINAPI PrSecW_hk(LPCWSTR a, LPWSTR o, DWORD n, LPCWSTR f) { std::wstring p = IniRead(f); return oPrSecW(a, o, n, f ? p.c_str() : nullptr); }
static DWORD WINAPI PrSecA_hk(LPCSTR a, LPSTR o, DWORD n, LPCSTR f) { if (!f || t_in) return oPrSecA(a, o, n, f); std::wstring w = Wide(f), p = IniRead(w.c_str()); if (p == w) return oPrSecA(a, o, n, f); std::string pa = Narrow(p); return oPrSecA(a, o, n, pa.c_str()); }
static BOOL WINAPI WrStrW_hk(LPCWSTR a, LPCWSTR k, LPCWSTR v, LPCWSTR f) { return IniWrite(f, [&](LPCWSTR p) { return oWrStrW(a, k, v, p); }); }
static BOOL WINAPI WrStrA_hk(LPCSTR a, LPCSTR k, LPCSTR v, LPCSTR f) { if (!f || t_in) return oWrStrA(a, k, v, f); std::wstring w = Wide(f); return IniWrite(w.c_str(), [&](LPCWSTR p) { std::string pa = Narrow(p); return oWrStrA(a, k, v, pa.c_str()); }); }
static BOOL WINAPI WrSecW_hk(LPCWSTR a, LPCWSTR s, LPCWSTR f) { return IniWrite(f, [&](LPCWSTR p) { return oWrSecW(a, s, p); }); }
static BOOL WINAPI WrSecA_hk(LPCSTR a, LPCSTR s, LPCSTR f) { if (!f || t_in) return oWrSecA(a, s, f); std::wstring w = Wide(f); return IniWrite(w.c_str(), [&](LPCWSTR p) { std::string pa = Narrow(p); return oWrSecA(a, s, pa.c_str()); }); }

template <class T> static int Hook(HMODULE m, const char* name, T* hk, T** og)
{
    if (!m) return 0; void* fn = (void*)GetProcAddress(m, name); if (!fn) return 0;
    return MH_CreateHook(fn, (void*)hk, (void**)og) == MH_OK && MH_EnableHook(fn) == MH_OK ? 1 : 0;
}
static void Start()
{
    wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH); std::wstring e(exe); size_t sl = e.find_last_of(L'\\'); if (sl == std::wstring::npos) return;
    std::wstring game = e.substr(0, sl + 1);
    wchar_t la[MAX_PATH]; DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", la, MAX_PATH); if (!n || n >= MAX_PATH) return;
    g_storeReal = std::wstring(la) + L"\\ProjectIV6\\VirtualStore\\"; g_store = Lower(g_storeReal); g_game = Lower(game);
    g_force = GetFileAttributesW((game + L"IV6Store_force.txt").c_str()) != INVALID_FILE_ATTRIBUTES;
    CreateDirectoryW((std::wstring(la) + L"\\ProjectIV6").c_str(), nullptr); CreateDirectoryW(g_storeReal.c_str(), nullptr);
    // is the game folder writable? (only for the log line; the hooks decide per write)
    std::wstring probe = game + L"IV6Store_probe.tmp";
    HANDLE h = CreateFileW(probe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    const bool writable = h != INVALID_HANDLE_VALUE; DWORD perr = writable ? 0 : GetLastError(); if (writable) CloseHandle(h);
    if (MH_Initialize() != MH_OK && MH_Initialize() != MH_ERROR_ALREADY_INITIALIZED) return;
    HMODULE kb = GetModuleHandleW(L"kernelbase.dll"), k32 = GetModuleHandleW(L"kernel32.dll");
    auto H2 = [&](const char* nm, auto hk, auto og) { return Hook(kb, nm, hk, og) || Hook(k32, nm, hk, og); };
    int c = 0;
    c += H2("CreateFileW", &CreateFileW_hk, &oCreateFileW); c += H2("CreateFileA", &CreateFileA_hk, &oCreateFileA);
    c += H2("GetFileAttributesW", &GetAttrW_hk, &oGetAttrW); c += H2("GetFileAttributesA", &GetAttrA_hk, &oGetAttrA);
    c += H2("GetFileAttributesExW", &GetAttrExW_hk, &oGetAttrExW); c += H2("GetFileAttributesExA", &GetAttrExA_hk, &oGetAttrExA);
    c += H2("SetFileAttributesW", &SetAttrW_hk, &oSetAttrW);
    c += H2("DeleteFileW", &DeleteW_hk, &oDeleteW); c += H2("DeleteFileA", &DeleteA_hk, &oDeleteA);
    c += H2("MoveFileExW", &MoveExW_hk, &oMoveExW); c += H2("MoveFileWithProgressW", &MoveProgW_hk, &oMoveProgW);
    c += H2("ReplaceFileW", &ReplaceW_hk, &oReplaceW); c += H2("CopyFileW", &CopyW_hk, &oCopyW); c += H2("CopyFileExW", &CopyExW_hk, &oCopyExW);
    c += H2("CreateDirectoryW", &MkDirW_hk, &oMkDirW); c += H2("CreateDirectoryA", &MkDirA_hk, &oMkDirA); c += H2("FindFirstFileExW", &FindExW_hk, &oFindExW);
    c += Hook(k32, "GetPrivateProfileStringA", &PrStrA_hk, &oPrStrA); c += Hook(k32, "GetPrivateProfileStringW", &PrStrW_hk, &oPrStrW);
    c += Hook(k32, "GetPrivateProfileIntA", &PrIntA_hk, &oPrIntA); c += Hook(k32, "GetPrivateProfileIntW", &PrIntW_hk, &oPrIntW);
    c += Hook(k32, "GetPrivateProfileSectionA", &PrSecA_hk, &oPrSecA); c += Hook(k32, "GetPrivateProfileSectionW", &PrSecW_hk, &oPrSecW);
    c += Hook(k32, "WritePrivateProfileStringA", &WrStrA_hk, &oWrStrA); c += Hook(k32, "WritePrivateProfileStringW", &WrStrW_hk, &oWrStrW);
    c += Hook(k32, "WritePrivateProfileSectionA", &WrSecA_hk, &oWrSecA); c += Hook(k32, "WritePrivateProfileSectionW", &WrSecW_hk, &oWrSecW);
    // the functions the hooks call must exist even where a hook failed
    if (!oCreateFileW || !oGetAttrW || !oSetAttrW || !oDeleteW || !oCopyW || !oMkDirW || !oMoveExW) { Log(L"IV6Store: core functions missing - off", L""); MH_DisableHook(MH_ALL_HOOKS); return; }
    g_on = true;
    wchar_t msg[200]; swprintf(msg, 200, L"IV6Store 1.1: %d hooks; game folder %s%s; store", c, writable ? L"writable" : L"NOT writable (error ", writable ? L"" : (std::to_wstring(perr) + L") - settings, money, trunks and photos are kept in the store").c_str());
    Log(msg, g_storeReal + (g_force ? L"  [TEST FORCE ON]" : L""));
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD r, LPVOID)
{
    if (r == DLL_PROCESS_ATTACH) { DisableThreadLibraryCalls(h); Start(); }
    return TRUE;
}
