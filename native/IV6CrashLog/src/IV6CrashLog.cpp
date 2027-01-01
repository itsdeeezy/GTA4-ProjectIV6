// IV6CrashLog - Project IV6 crash logger for GTA IV / EFLC (32-bit ASI, Ultimate ASI Loader).
//
// Ship as "0_IV6CrashLog.asi" in the game root so it loads before every other ASI.
//   * IV6_Logs\session.log : environment at start, every DLL load/unload with time, heartbeat, exit.
//   * IV6_Logs\crash_YYYYMMDD_HHMMSS.txt (+ .dmp) on an unhandled exception, summary on the clipboard,
//     message box (IV6CrashLog.ini: ShowMessageBox).
//   * Next launch notes when the previous session ended without a clean exit (and what Windows logged).
//
// Crash path rules: no CRT, no heap in the text report (static buffers, NtCreateFile relative to a
// pre-opened folder handle), re-entry guard, stack overflow handled on a pre-created worker thread.

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#include <windows.h>
#include <winternl.h>
#include <psapi.h>
#include <dbghelp.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <intrin.h>
#include "MinHook.h"

#define IV6CL_VERSION "1.1.2"
#define IV6_PACK_VERSION "1.6"

#ifndef FILE_OPEN
#define FILE_OPEN 0x00000001
#endif
#ifndef FILE_OVERWRITE_IF
#define FILE_OVERWRITE_IF 0x00000005
#endif
#ifndef FILE_CREATE
#define FILE_CREATE 0x00000002
#endif
#ifndef FILE_SYNCHRONOUS_IO_NONALERT
#define FILE_SYNCHRONOUS_IO_NONALERT 0x00000020
#endif
#ifndef FILE_NON_DIRECTORY_FILE
#define FILE_NON_DIRECTORY_FILE 0x00000040
#endif

// ------------------------------------------------------------------------------------------------
// globals
// ------------------------------------------------------------------------------------------------
static HMODULE g_self;
static wchar_t g_gameDir[MAX_PATH];      // with trailing backslash
static wchar_t g_logDir[MAX_PATH];       // with trailing backslash
static wchar_t g_exePath[MAX_PATH];
static wchar_t g_selfPath[MAX_PATH];
static char g_exeNameA[80];
static char g_logDirShown[MAX_PATH * 3]; // "IV6_Logs" or full fallback path (UTF-8)
static HANDLE g_hLog = INVALID_HANDLE_VALUE;
static HANDLE g_hLogDir = INVALID_HANDLE_VALUE;
static HANDLE g_hGameDir = INVALID_HANDLE_VALUE;
static SRWLOCK g_logLock = SRWLOCK_INIT;
static LARGE_INTEGER g_qpcFreq, g_qpcStart;
static DWORD g_mainTid;
static int g_cfgMsgBox = 0, g_cfgDump = 0;
static bool g_active;
static volatile DWORD g_startStep, g_startExc;

static char g_ring[40][320];
static int g_ringNext, g_ringCount;
static char g_lastLoaded[200];
static DWORD g_lastLoadedMs;
static volatile LONG g_notifCount;

static char g_envSum[1100];              // built at start, used in the crash summary
static char g_prevStatus[900];
static char g_prevStartIso[40];
static bool g_prevUnclean;

// hooks
typedef LPTOP_LEVEL_EXCEPTION_FILTER(WINAPI* SetUEF_t)(LPTOP_LEVEL_EXCEPTION_FILTER);
typedef VOID(NTAPI* RtlExitUserProcess_t)(NTSTATUS);
typedef BOOL(WINAPI* TerminateProcess_t)(HANDLE, UINT);
static SetUEF_t g_origSetUEF_kb, g_origSetUEF_k32, g_realSetUEF;
static RtlExitUserProcess_t g_origExitUser;
typedef VOID(NTAPI* RtlGetUnloadEventTraceEx_t)(PULONG*, PULONG*, PVOID*);
static RtlGetUnloadEventTraceEx_t g_pUnloaded;
static TerminateProcess_t g_origTerminate;
static volatile LPTOP_LEVEL_EXCEPTION_FILTER g_next;
static PVOID g_veh;
static PVOID g_ldrCookie;
static bool g_mhInit;
static volatile LONG g_exitCode = -1;
static volatile LONG g_exitRequested;
static volatile LONG g_cleanLogged;

// crash state
static volatile LONG g_crashTid;
static volatile LONG g_reportDone;
static volatile LONG g_chainDepth;
static char g_rep[256 * 1024];
static char g_sum[1700];
static char g_tmp[24 * 1024];
static wchar_t g_wtmp[2048];
static wchar_t g_crashName[64];
static wchar_t g_dumpName[64];
static char g_crashNameA[64];
static bool g_clipOk;

struct ModInfo { DWORD base, size, ts; bool sys; wchar_t name[64]; wchar_t path[MAX_PATH]; };
static wchar_t g_winDir[MAX_PATH];
static int g_winDirLen;
static ModInfo g_mods[1024];
static int g_nMods;

// worker
static HANDLE g_worker, g_evJob, g_evJobDone;
static volatile LONG g_workerReady;
static DWORD g_workerTid;
static volatile LONG g_job;          // 1 = report, 2 = message box
static EXCEPTION_POINTERS* volatile g_jobEp;
static volatile DWORD g_jobTid;
static const char* volatile g_jobVia;
static volatile LONG g_workerBusy;

// ------------------------------------------------------------------------------------------------
// small crash-safe helpers
// ------------------------------------------------------------------------------------------------
static int W2U(const wchar_t* w, int wlen, char* out, int outsz)
{
    if (outsz <= 0) return 0;
    out[0] = 0;
    if (!w) return 0;
    if (wlen < 0) { wlen = 0; while (w[wlen]) wlen++; }
    if (wlen == 0) return 0;
    int r = WideCharToMultiByte(CP_UTF8, 0, w, wlen, out, outsz - 1, NULL, NULL);
    if (r <= 0) {
        int i = 0;
        for (; i < wlen && i < outsz - 1; i++) out[i] = (w[i] < 128 && w[i] >= 32) ? (char)w[i] : '?';
        r = i;
    }
    out[r] = 0;
    return r;
}

struct SB {
    char* b; int cap; int n;
    SB(char* buf, int c) : b(buf), cap(c), n(0) { if (c) b[0] = 0; }
    SB& s(const char* t) { if (!t) t = "(null)"; while (*t && n < cap - 1) b[n++] = *t++; b[n] = 0; return *this; }
    SB& sn(const char* t, int len) { for (int i = 0; i < len && t[i] && n < cap - 1; i++) b[n++] = t[i]; b[n] = 0; return *this; }
    SB& ch(char c) { if (n < cap - 1) { b[n++] = c; b[n] = 0; } return *this; }
    SB& w(const wchar_t* t, int len = -1) { if (n < cap - 1) n += W2U(t, len, b + n, cap - n); return *this; }
    SB& hx(DWORD v, int digits = 8) {
        char t[9]; for (int i = 7; i >= 0; i--) { t[i] = "0123456789ABCDEF"[v & 15]; v >>= 4; } t[8] = 0;
        if (digits < 1) digits = 1; if (digits > 8) digits = 8; return s(t + (8 - digits));
    }
    SB& h(DWORD v) { s("0x"); int d = 1; DWORD x = v; while (x >>= 4) d++; return hx(v, d); }
    SB& u(unsigned long long v) { char t[24]; int i = 23; t[i] = 0; do { t[--i] = (char)('0' + (int)(v % 10)); v /= 10; } while (v && i > 0); return s(t + i); }
    SB& i(long long v) { if (v < 0) { ch('-'); v = -v; } return u((unsigned long long)v); }
    SB& u2(unsigned v) { if (v < 10) ch('0'); return u(v); }
    SB& u3(unsigned v) { if (v < 100) ch('0'); if (v < 10) ch('0'); return u(v); }
    SB& pad(int col) { while (n < col && n < cap - 1) ch(' '); return *this; }
    SB& nl() { return s("\r\n"); }
};

static DWORD UptimeMs()
{
    LARGE_INTEGER q; QueryPerformanceCounter(&q);
    if (!g_qpcFreq.QuadPart) return 0;
    return (DWORD)((q.QuadPart - g_qpcStart.QuadPart) * 1000 / g_qpcFreq.QuadPart);
}

static void AppendUptime(SB& sb, DWORD ms)
{
    DWORD s = ms / 1000;
    sb.u(s / 3600).ch('h').u2((s / 60) % 60).ch('m').u2(s % 60).s("s");
}

static bool WEndsWithI(const wchar_t* s, const wchar_t* suf)
{
    size_t a = wcslen(s), b = wcslen(suf);
    return a >= b && _wcsicmp(s + a - b, suf) == 0;
}

static bool FileExistsW(const wchar_t* p) { DWORD a = GetFileAttributesW(p); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
static bool DirExistsW(const wchar_t* p) { DWORD a = GetFileAttributesW(p); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY); }

static void GamePath(wchar_t* out, const wchar_t* rel) { _snwprintf(out, MAX_PATH, L"%s%s", g_gameDir, rel); out[MAX_PATH - 1] = 0; }

// ------------------------------------------------------------------------------------------------
// session log
// ------------------------------------------------------------------------------------------------
static void LogWrite(const char* text, bool crashPath)
{
    if (g_hLog == INVALID_HANDLE_VALUE) return;
    char line[1500];
    SB sb(line, sizeof line);
    SYSTEMTIME st; GetLocalTime(&st);
    DWORD up = UptimeMs();
    sb.u2(st.wHour).ch(':').u2(st.wMinute).ch(':').u2(st.wSecond).ch('.').u3(st.wMilliseconds);
    sb.s(" +").u(up / 1000).ch('.').u3(up % 1000).ch(' ').pad(22);
    sb.s(text);
    bool locked = false;
    if (crashPath) {
        for (int k = 0; k < 200; k++) { if (TryAcquireSRWLockExclusive(&g_logLock)) { locked = true; break; } Sleep(1); }
    } else { AcquireSRWLockExclusive(&g_logLock); locked = true; }
    int len = sb.n < 319 ? sb.n : 319;
    memcpy(g_ring[g_ringNext], line, len); g_ring[g_ringNext][len] = 0;
    g_ringNext = (g_ringNext + 1) % 40; if (g_ringCount < 40) g_ringCount++;
    sb.nl();
    DWORD wr; WriteFile(g_hLog, line, sb.n, &wr, NULL);
    if (locked) ReleaseSRWLockExclusive(&g_logLock);
}

static void Logf(const char* fmt, ...)
{
    char t[1300]; va_list a; va_start(a, fmt);
    int r = _vsnprintf(t, sizeof t - 1, fmt, a); va_end(a);
    t[sizeof t - 1] = 0; (void)r;
    LogWrite(t, false);
}

static void RawWrite(const char* t)
{
    if (g_hLog == INVALID_HANDLE_VALUE) return;
    AcquireSRWLockExclusive(&g_logLock);
    DWORD wr; WriteFile(g_hLog, t, (DWORD)strlen(t), &wr, NULL); WriteFile(g_hLog, "\r\n", 2, &wr, NULL);
    ReleaseSRWLockExclusive(&g_logLock);
}

static void Rawf(const char* fmt, ...)
{
    char t[2000]; va_list a; va_start(a, fmt);
    _vsnprintf(t, sizeof t - 1, fmt, a); va_end(a); t[sizeof t - 1] = 0;
    RawWrite(t);
}

// ------------------------------------------------------------------------------------------------
// file version / file info (start-up path, heap is fine here)
// ------------------------------------------------------------------------------------------------
typedef DWORD(WINAPI* GFVIS_t)(LPCWSTR, LPDWORD);
typedef BOOL(WINAPI* GFVI_t)(LPCWSTR, DWORD, DWORD, LPVOID);
typedef BOOL(WINAPI* VQV_t)(LPCVOID, LPCWSTR, LPVOID*, PUINT);
static GFVIS_t pGFVIS; static GFVI_t pGFVI; static VQV_t pVQV;

static void InitVersionApi()
{
    HMODULE kb = GetModuleHandleW(L"kernelbase.dll");
    if (kb) {
        pGFVIS = (GFVIS_t)GetProcAddress(kb, "GetFileVersionInfoSizeW");
        pGFVI = (GFVI_t)GetProcAddress(kb, "GetFileVersionInfoW");
        pVQV = (VQV_t)GetProcAddress(kb, "VerQueryValueW");
    }
    if (!pGFVIS || !pGFVI || !pVQV) {
        wchar_t p[MAX_PATH]; UINT n = GetSystemDirectoryW(p, MAX_PATH - 20);
        if (n) { wcscat(p, L"\\version.dll"); HMODULE v = LoadLibraryW(p);
            if (v) { pGFVIS = (GFVIS_t)GetProcAddress(v, "GetFileVersionInfoSizeW"); pGFVI = (GFVI_t)GetProcAddress(v, "GetFileVersionInfoW"); pVQV = (VQV_t)GetProcAddress(v, "VerQueryValueW"); } }
    }
}

// "1.2.0.59" or "16.11.2026 [product 16.11.2026.1314-d44c930]"; desc gets FileDescription if wanted
static bool GetVer(const wchar_t* path, char* out, int outsz, char* desc = NULL, int descsz = 0)
{
    out[0] = 0; if (desc && descsz) desc[0] = 0;
    if (!pGFVIS || !pGFVI || !pVQV) return false;
    DWORD hnd = 0, sz = pGFVIS(path, &hnd);
    if (!sz || sz > (1u << 20)) return false;
    BYTE* buf = (BYTE*)HeapAlloc(GetProcessHeap(), 0, sz);
    if (!buf) return false;
    bool ok = false;
    if (pGFVI(path, 0, sz, buf)) {
        VS_FIXEDFILEINFO* fi = NULL; UINT l = 0;
        if (pVQV(buf, L"\\", (void**)&fi, &l) && fi && l >= sizeof(VS_FIXEDFILEINFO)) {
            _snprintf(out, outsz, "%u.%u.%u.%u", HIWORD(fi->dwFileVersionMS), LOWORD(fi->dwFileVersionMS), HIWORD(fi->dwFileVersionLS), LOWORD(fi->dwFileVersionLS));
            out[outsz - 1] = 0; ok = true;
        }
        struct LC { WORD lang, cp; } *tr = NULL;
        if (pVQV(buf, L"\\VarFileInfo\\Translation", (void**)&tr, &l) && tr && l >= 4) {
            wchar_t key[96]; wchar_t* pv = NULL; UINT pl = 0;
            _snwprintf(key, 96, L"\\StringFileInfo\\%04x%04x\\ProductVersion", tr[0].lang, tr[0].cp); key[95] = 0;
            if (pVQV(buf, key, (void**)&pv, &pl) && pv && pl > 1) {
                char pva[128]; W2U(pv, -1, pva, sizeof pva);
                // keep only when it says more than the fixed version
                if (!strstr(pva, out) || strlen(pva) > strlen(out) + 1) {
                    size_t n = strlen(out);
                    _snprintf(out + n, outsz - n, "%s[product %s]", n ? " " : "", pva); out[outsz - 1] = 0; ok = true;
                }
            }
            if (desc && descsz) {
                _snwprintf(key, 96, L"\\StringFileInfo\\%04x%04x\\FileDescription", tr[0].lang, tr[0].cp); key[95] = 0;
                if (pVQV(buf, key, (void**)&pv, &pl) && pv && pl > 1) W2U(pv, -1, desc, descsz);
            }
        }
    }
    HeapFree(GetProcessHeap(), 0, buf);
    return ok;
}

static bool FileStat(const wchar_t* path, unsigned long long* size, char* date, int datesz)
{
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (date && datesz) date[0] = 0;
    if (!GetFileAttributesExW(path, GetFileExInfoStandard, &fa)) return false;
    if (size) *size = ((unsigned long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
    // (1.2.4) a mod manager's symlink (Vortex "symlink" deployment) reports 0 bytes here: read the target through a handle
    if (fa.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) {
        HANDLE h = CreateFileW(path, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
        BY_HANDLE_FILE_INFORMATION bi;
        if (h != INVALID_HANDLE_VALUE) {
            if (GetFileInformationByHandle(h, &bi)) {
                if (size) *size = ((unsigned long long)bi.nFileSizeHigh << 32) | bi.nFileSizeLow;
                fa.ftLastWriteTime = bi.ftLastWriteTime;
            }
            CloseHandle(h);
        } else if (size) *size = 0;
    }
    if (date && datesz) {
        FILETIME lft; SYSTEMTIME st; FileTimeToLocalFileTime(&fa.ftLastWriteTime, &lft); FileTimeToSystemTime(&lft, &st);
        _snprintf(date, datesz, "%04u-%02u-%02u %02u:%02u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute); date[datesz - 1] = 0;
    }
    return true;
}

// "name 1.2.3.4 (123456 bytes, 2026-12-14 13:32)" or "name MISSING"
static void DescribeFile(const wchar_t* rel, char* out, int outsz)
{
    wchar_t p[MAX_PATH]; GamePath(p, rel);
    char relA[300]; W2U(rel, -1, relA, sizeof relA);
    unsigned long long sz = 0; char date[40], ver[200];
    if (!FileStat(p, &sz, date, sizeof date)) { _snprintf(out, outsz, "%s MISSING", relA); out[outsz - 1] = 0; return; }
    GetVer(p, ver, sizeof ver);
    _snprintf(out, outsz, "%s %s%s(%llu bytes, %s)", relA, ver, ver[0] ? " " : "", sz, date); out[outsz - 1] = 0;
}

// ------------------------------------------------------------------------------------------------
// registry helpers
// ------------------------------------------------------------------------------------------------
static bool RegStr(HKEY root, const wchar_t* key, const wchar_t* val, char* out, int outsz, REGSAM extra = 0)
{
    out[0] = 0; HKEY k;
    if (RegOpenKeyExW(root, key, 0, KEY_QUERY_VALUE | extra, &k) != ERROR_SUCCESS) return false;
    wchar_t buf[512]; DWORD type = 0, cb = sizeof(buf) - 2;
    LONG r = RegQueryValueExW(k, val, NULL, &type, (BYTE*)buf, &cb);
    RegCloseKey(k);
    if (r != ERROR_SUCCESS) return false;
    if (type == REG_SZ || type == REG_EXPAND_SZ) { buf[cb / 2] = 0; W2U(buf, -1, out, outsz); return true; }
    if (type == REG_DWORD) { _snprintf(out, outsz, "%u", *(DWORD*)buf); out[outsz - 1] = 0; return true; }
    if (type == REG_QWORD) { _snprintf(out, outsz, "%llu", *(unsigned long long*)buf); out[outsz - 1] = 0; return true; }
    if (type == REG_BINARY && cb == 4) { _snprintf(out, outsz, "%u", *(DWORD*)buf); out[outsz - 1] = 0; return true; }
    return false;
}

// ------------------------------------------------------------------------------------------------
// NT file helpers (crash path: no DOS path conversion -> no heap)
// ------------------------------------------------------------------------------------------------
typedef NTSTATUS(NTAPI* NtCreateFile_t)(PHANDLE, ACCESS_MASK, POBJECT_ATTRIBUTES, PIO_STATUS_BLOCK, PLARGE_INTEGER, ULONG, ULONG, ULONG, ULONG, PVOID, ULONG);
static NtCreateFile_t pNtCreateFile;

static HANDLE OpenRel(HANDLE root, const wchar_t* rel, bool write, bool readToo = false)
{
    if (root == INVALID_HANDLE_VALUE || !root || !pNtCreateFile) return INVALID_HANDLE_VALUE;
    UNICODE_STRING us; int n = 0; while (rel[n]) n++;
    us.Buffer = (PWSTR)rel; us.Length = (USHORT)(n * 2); us.MaximumLength = us.Length;
    OBJECT_ATTRIBUTES oa; InitializeObjectAttributes(&oa, &us, OBJ_CASE_INSENSITIVE, root, NULL);
    IO_STATUS_BLOCK iosb; HANDLE h = NULL;
    ACCESS_MASK acc = SYNCHRONIZE | (write ? (GENERIC_WRITE | (readToo ? GENERIC_READ : 0)) : GENERIC_READ);
    NTSTATUS st = pNtCreateFile(&h, acc, &oa, &iosb, NULL, FILE_ATTRIBUTE_NORMAL,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, write ? FILE_OVERWRITE_IF : FILE_OPEN,
        FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE, NULL, 0);
    if (st < 0 || !h) return INVALID_HANDLE_VALUE;
    return h;
}

// ------------------------------------------------------------------------------------------------
// modules (PEB walk, no loader lock, no heap)
// ------------------------------------------------------------------------------------------------
struct LdrEntry32 {
    LIST_ENTRY InLoadOrderLinks; LIST_ENTRY InMemoryOrderLinks; LIST_ENTRY InInitOrderLinks;
    PVOID DllBase; PVOID EntryPoint; ULONG SizeOfImage; UNICODE_STRING FullDllName; UNICODE_STRING BaseDllName;
};

static void CopyUS(wchar_t* dst, int dstCount, const UNICODE_STRING* us)
{
    int n = us->Length / 2; if (n > dstCount - 1) n = dstCount - 1;
    for (int i = 0; i < n; i++) dst[i] = us->Buffer[i];
    dst[n] = 0;
}

static void SnapshotModules()
{
    g_nMods = 0;
    __try {
        BYTE* peb = (BYTE*)__readfsdword(0x30);
        BYTE* ldr = *(BYTE**)(peb + 0x0C);
        LIST_ENTRY* head = (LIST_ENTRY*)(ldr + 0x0C);
        int guard = 0;
        for (LIST_ENTRY* e = head->Flink; e && e != head && g_nMods < 1024 && guard < 4096; e = e->Flink, guard++) {
            LdrEntry32* m = (LdrEntry32*)e;
            if (!m->DllBase) continue;
            ModInfo& mi = g_mods[g_nMods];
            mi.base = (DWORD)m->DllBase; mi.size = m->SizeOfImage; mi.ts = 0;
            mi.name[0] = mi.path[0] = 0; mi.sys = false;
            __try {
                CopyUS(mi.name, 64, &m->BaseDllName);
                CopyUS(mi.path, MAX_PATH, &m->FullDllName);
                mi.sys = g_winDirLen > 0 && _wcsnicmp(mi.path, g_winDir, g_winDirLen) == 0;
                IMAGE_DOS_HEADER* d = (IMAGE_DOS_HEADER*)mi.base;
                if (d->e_magic == IMAGE_DOS_SIGNATURE) {
                    IMAGE_NT_HEADERS32* nt = (IMAGE_NT_HEADERS32*)(mi.base + d->e_lfanew);
                    if (nt->Signature == IMAGE_NT_SIGNATURE) mi.ts = nt->FileHeader.TimeDateStamp;
                }
            } __except (EXCEPTION_EXECUTE_HANDLER) {}
            g_nMods++;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

static int FindMod(DWORD a)
{
    for (int i = 0; i < g_nMods; i++) if (a >= g_mods[i].base && a - g_mods[i].base < g_mods[i].size) return i;
    return -1;
}

static bool NearestExport(int mi, DWORD addr, const char** name, DWORD* off)
{
    *name = NULL; *off = 0;
    __try {
        DWORD base = g_mods[mi].base;
        IMAGE_DOS_HEADER* d = (IMAGE_DOS_HEADER*)base;
        IMAGE_NT_HEADERS32* nt = (IMAGE_NT_HEADERS32*)(base + d->e_lfanew);
        IMAGE_DATA_DIRECTORY dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
        if (!dir.VirtualAddress || !dir.Size) return false;
        IMAGE_EXPORT_DIRECTORY* ex = (IMAGE_EXPORT_DIRECTORY*)(base + dir.VirtualAddress);
        DWORD* funcs = (DWORD*)(base + ex->AddressOfFunctions);
        DWORD* names = (DWORD*)(base + ex->AddressOfNames);
        WORD* ords = (WORD*)(base + ex->AddressOfNameOrdinals);
        DWORD rva = addr - base, best = 0; const char* bestName = NULL;
        for (DWORD i = 0; i < ex->NumberOfNames && i < 20000; i++) {
            WORD o = ords[i]; if (o >= ex->NumberOfFunctions) continue;
            DWORD f = funcs[o];
            if (f >= dir.VirtualAddress && f < dir.VirtualAddress + dir.Size) continue; // forwarder
            if (f <= rva && f >= best) { best = f; bestName = (const char*)(base + names[i]); }
        }
        if (bestName && rva - best < 0x4000) { *name = bestName; *off = rva - best; return true; }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return false;
}

static void AddrStr(SB& sb, DWORD a, bool withExport = true)
{
    int m = FindMod(a);
    if (m < 0) { sb.s("0x").hx(a); return; }
    sb.w(g_mods[m].name).s("+").h(a - g_mods[m].base);
    if (withExport && m != 0) {
        const char* en; DWORD off;
        if (NearestExport(m, a, &en, &off)) {
            sb.s(" (");
            for (int i = 0; i < 80 && en[i]; i++) sb.ch(en[i]);
            sb.s("+").h(off).s(")");
        }
    }
}

static bool IsExecutable(DWORD a)
{
    MEMORY_BASIC_INFORMATION mbi;
    if (!VirtualQuery((void*)a, &mbi, sizeof mbi)) return false;
    return mbi.State == MEM_COMMIT && (mbi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY));
}

static bool LooksLikeReturn(DWORD a)
{
    if (FindMod(a) < 0 || !IsExecutable(a) || !IsExecutable(a - 7)) return false;
    __try {
        const BYTE* p = (const BYTE*)a;
        if (p[-5] == 0xE8) return true;                                                           // call rel32
        if (p[-6] == 0xFF && (p[-5] & 0x38) == 0x10 && ((p[-5] & 0xC7) == 0x05 || (p[-5] & 0xC0) == 0x80)) return true; // call [disp32] / [reg+disp32]
        if (p[-7] == 0xFF && (p[-6] & 0x38) == 0x10 && (p[-6] & 0xC0) == 0x80 && (p[-6] & 7) == 4) return true;          // [sib+disp32]
        if (p[-3] == 0xFF && (p[-2] & 0x38) == 0x10 && (p[-2] & 0xC0) == 0x40 && (p[-2] & 7) != 4) return true;          // [reg+disp8]
        if (p[-4] == 0xFF && (p[-3] & 0x38) == 0x10 && (p[-3] & 0xC0) == 0x40 && (p[-3] & 7) == 4) return true;          // [sib+disp8]
        if (p[-2] == 0xFF && (p[-1] & 0x38) == 0x10 && ((p[-1] & 0xC0) == 0xC0 || ((p[-1] & 0xC0) == 0 && (p[-1] & 7) != 4 && (p[-1] & 7) != 5))) return true; // call reg / [reg]
        if (p[-3] == 0xFF && (p[-2] & 0x38) == 0x10 && (p[-2] & 0xC7) == 0x04) return true;                              // [sib]
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return false;
}

static void StackRange(DWORD esp, DWORD* hi)
{
    *hi = esp;
    MEMORY_BASIC_INFORMATION mbi;
    if (!VirtualQuery((void*)esp, &mbi, sizeof mbi)) return;
    DWORD alloc = (DWORD)mbi.AllocationBase;
    DWORD top = (DWORD)mbi.BaseAddress + (DWORD)mbi.RegionSize;
    for (int i = 0; i < 64; i++) {
        if (!VirtualQuery((void*)top, &mbi, sizeof mbi) || (DWORD)mbi.AllocationBase != alloc) break;
        top += (DWORD)mbi.RegionSize;
    }
    *hi = top;
}

static bool ReadDword(DWORD a, DWORD* v)
{
    __try { *v = *(volatile DWORD*)a; return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

static const char* ExcName(DWORD c)
{
    switch (c) {
    case 0xC0000005: return "ACCESS_VIOLATION";
    case 0xC0000006: return "IN_PAGE_ERROR";
    case 0xC000001D: return "ILLEGAL_INSTRUCTION";
    case 0xC0000025: return "NONCONTINUABLE_EXCEPTION";
    case 0xC0000026: return "INVALID_DISPOSITION";
    case 0xC000008C: return "ARRAY_BOUNDS_EXCEEDED";
    case 0xC000008D: return "FLOAT_DENORMAL_OPERAND";
    case 0xC000008E: return "FLOAT_DIVIDE_BY_ZERO";
    case 0xC000008F: return "FLOAT_INEXACT_RESULT";
    case 0xC0000090: return "FLOAT_INVALID_OPERATION";
    case 0xC0000091: return "FLOAT_OVERFLOW";
    case 0xC0000092: return "FLOAT_STACK_CHECK";
    case 0xC0000093: return "FLOAT_UNDERFLOW";
    case 0xC0000094: return "INTEGER_DIVIDE_BY_ZERO";
    case 0xC0000095: return "INTEGER_OVERFLOW";
    case 0xC0000096: return "PRIVILEGED_INSTRUCTION";
    case 0xC00000FD: return "STACK_OVERFLOW";
    case 0xC0000135: return "DLL_NOT_FOUND";
    case 0xC0000142: return "DLL_INIT_FAILED";
    case 0xC0000017: return "NO_MEMORY";
    case 0xC0000374: return "HEAP_CORRUPTION";
    case 0xC0000409: return "STACK_BUFFER_OVERRUN / FAST_FAIL";
    case 0xC0000417: return "INVALID_CRT_PARAMETER";
    case 0xC0000602: return "FAIL_FAST_EXCEPTION";
    case 0x80000003: return "BREAKPOINT";
    case 0x80000004: return "SINGLE_STEP";
    case 0x80000001: return "GUARD_PAGE";
    case 0xE06D7363: return "C++ EXCEPTION (unhandled throw)";
    case 0xE0434352: return ".NET (CLR) EXCEPTION";
    case 0xE0434F4D: return ".NET (CLR) EXCEPTION (v2)";
    case 0x406D1388: return "SET_THREAD_NAME";
    }
    return "UNKNOWN";
}

// ------------------------------------------------------------------------------------------------
// crash report
// ------------------------------------------------------------------------------------------------
static void FlushPart(HANDLE f, SB& sb, int* written)
{
    if (f != INVALID_HANDLE_VALUE && sb.n > *written) { DWORD w; WriteFile(f, sb.b + *written, sb.n - *written, &w, NULL); }
    *written = sb.n;
}

static void AppendTail(SB& sb, HANDLE root, const wchar_t* rel, int maxLines, int maxBytes)
{
    sb.nl().s("[").w(rel).s(" - last ").u(maxLines).s(" lines]").nl();
    HANDLE f = OpenRel(root, rel, false);
    if (f == INVALID_HANDLE_VALUE) {
        wchar_t p[MAX_PATH]; GamePath(p, rel);
        if (root == g_hGameDir && GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES) sb.s("(file exists but is locked by its writer - IV6_CollectLogs.bat copies it after the game has closed)").nl();
        else sb.s("(not present)").nl();
        return;
    }
    LARGE_INTEGER size; size.QuadPart = 0; GetFileSizeEx(f, &size);
    if (maxBytes > (int)sizeof(g_tmp) - 1) maxBytes = sizeof(g_tmp) - 1;
    LARGE_INTEGER pos; pos.QuadPart = size.QuadPart > maxBytes ? size.QuadPart - maxBytes : 0;
    SetFilePointerEx(f, pos, NULL, FILE_BEGIN);
    DWORD rd = 0; ReadFile(f, g_tmp, maxBytes, &rd, NULL);
    CloseHandle(f);
    // UTF-16 logs: drop the zero bytes
    int zeros = 0; for (DWORD i = 0; i < rd; i++) if (!g_tmp[i]) zeros++;
    DWORD n = 0;
    for (DWORD i = 0; i < rd; i++) {
        unsigned char c = (unsigned char)g_tmp[i];
        if (!c) continue;
        if (zeros > (int)rd / 4 && (c == 0xFF || c == 0xFE) && i < 2) continue;
        g_tmp[n++] = (char)c;
    }
    g_tmp[n] = 0;
    int start = 0;
    if (pos.QuadPart > 0) { while (start < (int)n && g_tmp[start] != '\n') start++; if (start < (int)n) start++; }
    int lines = 0, i = (int)n - 1;
    while (i > start && (g_tmp[i] == '\n' || g_tmp[i] == '\r')) i--;
    for (; i > start; i--) if (g_tmp[i] == '\n') { if (++lines >= maxLines) { start = i + 1; break; } }
    if (start >= (int)n) { sb.s("(empty)").nl(); return; }
    // normalise line ends to CRLF
    for (int k = start; k < (int)n; k++) {
        char c = g_tmp[k];
        if (c == '\r') continue;
        if (c == '\n') sb.nl(); else sb.ch(c);
    }
    if (sb.n >= 2 && !(sb.b[sb.n - 2] == '\r' && sb.b[sb.n - 1] == '\n')) sb.nl();
}

static void CopyToClipboard(const char* utf8)
{
    g_clipOk = false;
    int wl = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, g_wtmp, 2048);
    if (wl <= 0) return;
    HWND hw = CreateWindowExW(0, L"STATIC", L"IV6CrashLog", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, NULL, NULL);
    bool open = false;
    for (int k = 0; k < 20; k++) { if (OpenClipboard(hw)) { open = true; break; } Sleep(25); }
    if (open) {
        EmptyClipboard();
        HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, (SIZE_T)wl * 2);
        if (g) {
            void* p = GlobalLock(g);
            if (p) { memcpy(p, g_wtmp, (size_t)wl * 2); GlobalUnlock(g); }
            if (p && SetClipboardData(CF_UNICODETEXT, g)) g_clipOk = true; else GlobalFree(g);
        }
        CloseClipboard();
    }
    if (hw) DestroyWindow(hw);
}

typedef BOOL(WINAPI* MDWD_t)(HANDLE, DWORD, HANDLE, MINIDUMP_TYPE, PMINIDUMP_EXCEPTION_INFORMATION, PMINIDUMP_USER_STREAM_INFORMATION, PMINIDUMP_CALLBACK_INFORMATION);

static unsigned long long WriteDump(EXCEPTION_POINTERS* ep, DWORD tid, char* err, int errsz)
{
    err[0] = 0;
    HMODULE dh = GetModuleHandleW(L"dbghelp.dll");
    if (!dh) {
        wchar_t p[MAX_PATH]; UINT n = GetSystemDirectoryW(p, MAX_PATH - 20);
        if (n) { wcscat(p, L"\\dbghelp.dll"); dh = LoadLibraryW(p); }
    }
    MDWD_t mdwd = dh ? (MDWD_t)GetProcAddress(dh, "MiniDumpWriteDump") : NULL;
    if (!mdwd) { lstrcpynA(err, "dbghelp.dll not available", errsz); return 0; }
    HANDLE f = OpenRel(g_hLogDir, g_dumpName, true, true);
    if (f == INVALID_HANDLE_VALUE) { lstrcpynA(err, "could not create the .dmp file", errsz); return 0; }
    HANDLE proc = OpenProcess(PROCESS_ALL_ACCESS, FALSE, GetCurrentProcessId());
    if (!proc) proc = GetCurrentProcess();
    MINIDUMP_EXCEPTION_INFORMATION mei; mei.ThreadId = tid; mei.ExceptionPointers = ep; mei.ClientPointers = FALSE;
    BOOL ok = mdwd(proc, GetCurrentProcessId(), f, (MINIDUMP_TYPE)(MiniDumpNormal | MiniDumpWithIndirectlyReferencedMemory), &mei, NULL, NULL);
    LARGE_INTEGER sz; sz.QuadPart = 0; GetFileSizeEx(f, &sz);
    if (ok && sz.QuadPart > 5 * 1024 * 1024) { // too big: plain dump
        LARGE_INTEGER z; z.QuadPart = 0; SetFilePointerEx(f, z, NULL, FILE_BEGIN); SetEndOfFile(f);
        ok = mdwd(proc, GetCurrentProcessId(), f, MiniDumpNormal, &mei, NULL, NULL);
        GetFileSizeEx(f, &sz);
    }
    if (!ok) { _snprintf(err, errsz, "MiniDumpWriteDump failed (error %u)", GetLastError()); err[errsz - 1] = 0; }
    CloseHandle(f);
    if (proc != GetCurrentProcess()) CloseHandle(proc);
    return ok ? (unsigned long long)sz.QuadPart : 0;
}

struct Frame { DWORD addr; DWORD where; };   // where = stack address (scan) or frame ebp
static Frame g_fp[64], g_scan[64], g_fpTail[16];
static int g_nfp, g_nscan, g_fpTotal, g_nTail;

static void WalkStack(CONTEXT* c)
{
    g_nfp = g_nscan = 0;
    DWORD hi; StackRange(c->Esp, &hi);
    g_fp[g_nfp].addr = c->Eip; g_fp[g_nfp].where = c->Ebp; g_nfp++;
    // frame-pointer chain
    DWORD ebp = c->Ebp;
    g_fpTotal = 1; g_nTail = 0;
    for (int i = 0; i < 200000; i++) {
        if (ebp < c->Esp || ebp + 8 > hi || (ebp & 3)) break;
        DWORD next, ret;
        if (!ReadDword(ebp, &next) || !ReadDword(ebp + 4, &ret)) break;
        if (!ret || FindMod(ret) < 0) break;
        if (g_nfp < 64) { g_fp[g_nfp].addr = ret; g_fp[g_nfp].where = ebp; g_nfp++; }
        else { g_fpTail[g_nTail % 16].addr = ret; g_fpTail[g_nTail % 16].where = ebp; g_nTail++; }
        g_fpTotal++;
        if (next <= ebp) break;
        ebp = next;
    }
    // raw scan for return addresses
    DWORD end = c->Esp + 32 * 1024; if (end > hi || end < c->Esp) end = hi;
    for (DWORD a = c->Esp & ~3u; a + 4 <= end && g_nscan < 64; a += 4) {
        DWORD v; if (!ReadDword(a, &v)) break;
        if (LooksLikeReturn(v)) { g_scan[g_nscan].addr = v; g_scan[g_nscan].where = a; g_nscan++; }
    }
}

static void AppendSummaryStack(SB& sb)
{
    // frame chain when it is useful, else the scan; repeated frames (recursion) collapsed
    const Frame* fr = g_fp; int n = g_nfp; bool scan = false;
    if (g_nfp <= 2 && g_nscan > 0) { fr = g_scan; n = g_nscan; scan = true; }
    sb.s("Stack").s(scan ? " (scan)" : "").s(": ");
    int shown = 0;
    if (scan) { AddrStr(sb, g_fp[0].addr, false); shown = 1; }
    for (int i = 0; i < n && shown < 8; i++) {
        if (scan && fr[i].addr == g_fp[0].addr) continue;
        int rep = 1; while (i + rep < n && fr[i + rep].addr == fr[i].addr) rep++;
        if (shown) sb.s(" < ");
        AddrStr(sb, fr[i].addr, false); shown++;
        if (rep > 1) { sb.s(" (x").u(rep).s(i + rep >= n && !scan && g_fpTotal > n ? "+, recursion" : "").s(")"); i += rep - 1; }
    }
    if (!scan && g_fpTotal > g_nfp) sb.s(" ... ").u(g_fpTotal).s(" frames in total");
    sb.nl();
    // when the crash is inside Windows code, name the first game/mod frame
    int m0 = FindMod(g_fp[0].addr);
    if (m0 >= 0 && g_mods[m0].sys) {
        for (int pass = 0; pass < 2; pass++) {
            const Frame* f = pass ? g_scan : g_fp; int k = pass ? g_nscan : g_nfp;
            for (int i = 0; i < k; i++) {
                int m = FindMod(f[i].addr);
                if (m >= 0 && !g_mods[m].sys) { sb.s("First game/mod frame: "); AddrStr(sb, f[i].addr, false); sb.nl(); return; }
            }
        }
    }
}

static void MemoryLine(SB& sb, bool full)
{
    MEMORYSTATUSEX ms; ms.dwLength = sizeof ms;
    if (GlobalMemoryStatusEx(&ms)) {
        unsigned long long used = ms.ullTotalVirtual - ms.ullAvailVirtual;
        sb.s("Address space: ").u(used >> 20).s(" MB used of ").u(ms.ullTotalVirtual >> 20).s(" MB");
        if (full) {
            // largest free block (fragmentation)
            DWORD largest = 0, a = 0x10000; MEMORY_BASIC_INFORMATION mbi;
            for (int k = 0; k < 200000 && VirtualQuery((void*)a, &mbi, sizeof mbi); k++) {
                if (mbi.State == MEM_FREE && mbi.RegionSize > largest) largest = (DWORD)mbi.RegionSize;
                DWORD nx = (DWORD)mbi.BaseAddress + (DWORD)mbi.RegionSize; if (nx <= a) break; a = nx;
            }
            sb.s(", largest free block ").u(largest >> 20).s(" MB");
        }
        sb.s(" | RAM ").u(ms.dwMemoryLoad).s("% used of ").u((ms.ullTotalPhys + (1 << 29)) >> 30).s(" GB");
    }
    if (full) {
        PROCESS_MEMORY_COUNTERS pmc; pmc.cb = sizeof pmc;
        if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof pmc))
            sb.s(" | working set ").u(pmc.WorkingSetSize >> 20).s(" MB, private ").u(pmc.PagefileUsage >> 20).s(" MB");
        DWORD hc = 0; if (GetProcessHandleCount(GetCurrentProcess(), &hc)) sb.s(", handles ").u(hc);
    }
}

static void CxxInfo(SB& sb, EXCEPTION_RECORD* er)
{
    if (er->ExceptionCode != 0xE06D7363 || er->NumberParameters < 3) return;
    __try {
        DWORD obj = (DWORD)er->ExceptionInformation[1];
        DWORD ti = (DWORD)er->ExceptionInformation[2];
        if (!ti) return;
        DWORD cta = *(DWORD*)(ti + 12);                       // ThrowInfo.pCatchableTypeArray
        if (cta && *(int*)cta > 0) {
            DWORD ct = *(DWORD*)(cta + 4);                   // first CatchableType
            DWORD td = *(DWORD*)(ct + 4);                    // TypeDescriptor
            const char* nm = (const char*)(td + 8);
            sb.s("C++ type: ");
            for (int i = 0; i < 120 && nm[i]; i++) sb.ch(nm[i]);
            sb.nl();
            // std::exception layout on x86 MSVC: vfptr, const char* what, bool
            bool isStd = false;
            for (int k = 0; k < *(int*)cta && k < 8; k++) {
                DWORD ctk = *(DWORD*)(cta + 4 + 4 * k); DWORD tdk = *(DWORD*)(ctk + 4);
                if (strstr((const char*)(tdk + 8), "exception@std@@")) isStd = true;
            }
            if (isStd && obj) {
                const char* what = *(const char**)(obj + 4);
                if (what) { sb.s("what(): "); for (int i = 0; i < 300 && what[i]; i++) sb.ch(what[i] >= 32 ? what[i] : ' '); sb.nl(); }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

static void BuildNames()
{
    SYSTEMTIME st; GetLocalTime(&st);
    _snwprintf(g_crashName, 64, L"crash_%04u%02u%02u_%02u%02u%02u.txt", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    g_crashName[63] = 0;
    // do not overwrite an existing report from the same second
    wchar_t p[MAX_PATH];
    _snwprintf(p, MAX_PATH, L"%s%s", g_logDir, g_crashName); p[MAX_PATH - 1] = 0;
    if (GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES)
        _snwprintf(g_crashName, 64, L"crash_%04u%02u%02u_%02u%02u%02u_%03u.txt", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    g_crashName[63] = 0;
    wcscpy(g_dumpName, g_crashName);
    size_t l = wcslen(g_dumpName); if (l > 4) wcscpy(g_dumpName + l - 4, L".dmp");
    W2U(g_crashName, -1, g_crashNameA, sizeof g_crashNameA);
}

static HANDLE support=INVALID_HANDLE_VALUE;
static char lastRun[8193], sample[131073];
static FILETIME startedAt,oldTime; static DWORD oldLen=0;
static LONG ended=0;
static void LineOut(const char* t) {
    if(support==INVALID_HANDLE_VALUE)return;
    DWORD n=0; WriteFile(support,t,(DWORD)lstrlenA(t),&n,NULL);
}
static void BeginSupport() {
    wchar_t path[MAX_PATH];
    if(_snwprintf(path,MAX_PATH,L"%sIV6_Report.txt",g_logDir)<0)return;
    FILETIME x,y,z; GetProcessTimes(GetCurrentProcess(),&startedAt,&x,&y,&z);
    wchar_t vim[MAX_PATH];WIN32_FILE_ATTRIBUTE_DATA infoBefore={};
    if(_snwprintf(vim,MAX_PATH,L"%sVIMinimap\\VIMinimap.log",g_gameDir)>=0 && GetFileAttributesExW(vim,GetFileExInfoStandard,&infoBefore)){
        oldTime=infoBefore.ftLastWriteTime;oldLen=infoBefore.nFileSizeLow;
    }
    HANDLE prev=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    if(prev!=INVALID_HANDLE_VALUE){
        DWORD n=0;ReadFile(prev,lastRun,8192,&n,NULL);lastRun[n]=0;CloseHandle(prev);
    }
    support=CreateFileW(path,FILE_APPEND_DATA,FILE_SHARE_READ,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
    if(support==INVALID_HANDLE_VALUE)return;
    // Keep the last failure for one restart. Never copy raw environment or session logs.
    const char* last=nullptr;
    for(const char* q=lastRun;(q=strstr(q,"Project IV6 " IV6_PACK_VERSION "    "))!=nullptr;++q)last=q;
    if(last && g_prevUnclean){LineOut("Previous run\r\n"); LineOut(last); LineOut("\r\n");}
    SYSTEMTIME now;GetLocalTime(&now);
    char head[256];sprintf_s(head,"Project IV6 " IV6_PACK_VERSION "    %04d-%02d-%02d  %02d:%02d:%02d local\r\n",now.wYear,now.wMonth,now.wDay,now.wHour,now.wMinute,now.wSecond);
    LineOut(head);
    const char* stop=strstr(g_envSum,"ASIs: ");
    char info[1100];SB b(info,sizeof info);b.sn(g_envSum,stop?(int)(stop-g_envSum):1000);
    LineOut(info);
    if(g_prevUnclean)LineOut("Previous session did not close normally.\r\n");
    LineOut("Session started. A missing exit line can mean the game stopped unexpectedly.\r\n");
    FlushFileBuffers(support);
}
static bool garageSeen=false, limitsSeen=false, trafficSeen=false, skipSeen=false;
static void GarageStatus() {
    if(support==INVALID_HANDLE_VALUE || ended || g_crashTid || trafficSeen || skipSeen)return;
    wchar_t path[MAX_PATH]; if(_snwprintf(path,MAX_PATH,L"%sVIMinimap\\VIMinimap.log",g_gameDir)<0)return;
    HANDLE f=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,NULL,OPEN_EXISTING,0,NULL);
    if(f==INVALID_HANDLE_VALUE)return;
    FILETIME stamp;DWORD n=0;
    if(GetFileTime(f,NULL,NULL,&stamp) && (CompareFileTime(&stamp,&startedAt)>=0 || GetFileSize(f,NULL)!=oldLen || CompareFileTime(&oldTime,&stamp)!=0))ReadFile(f,sample,sizeof(sample)-1,&n,NULL);
    CloseHandle(f);sample[n]=0;
    if(!n)return;
    const char* p;unsigned a,b,c,d;char line[180];
    if(!limitsSeen && (p=strstr(sample,"ExtendedLimits = ")) && sscanf_s(p,"ExtendedLimits = %u, VehicleBudget = %u",&a,&b)==2){
        sprintf_s(line,"FusionFix settings    ExtendedLimits %u    VehicleBudget %u\r\n",a,b);LineOut(line);limitsSeen=true;
    }
    if(!garageSeen && (p=strstr(sample,"distinct models registered, vehicle store "))){
        while(p>sample && p[-1]!='\n')--p;
        p=strstr(p,"import garage: ");
        if(p && sscanf_s(p,"import garage: %u/%u distinct models registered, vehicle store %u/%u",&a,&b,&c,&d)==4){
            sprintf_s(line,"Import Garage         %u/%u models registered    %u/%u vehicle slots used\r\n",a,b,c,d);LineOut(line);garageSeen=true;
        }
    }
    if((p=strstr(sample,"traffic - ")) && sscanf_s(p,"traffic - %u base cars put in their groups, %u not defined",&a,&b)==2){
        sprintf_s(line,"Traffic               %u entries added    %u missing\r\n",a,b);LineOut(line);trafficSeen=true;
    }
    if(strstr(sample,"PROBLEM import garage:") || strstr(sample,"PROBLEM car store:") || strstr(sample,"import garage: not installed")){
        LineOut("Import Garage unavailable. Check the car files, FusionFix and available slots.\r\n");skipSeen=true;
    }
}
static void EndSupport(UINT code){
    if(g_crashTid || InterlockedExchange(&ended,1))return;
    char text[128];SB b(text,sizeof text);
    b.s(code?"Exit with code ":"Clean exit    code ").u(code).s("    after ").u(UptimeMs()/1000).s(" s").nl();
    LineOut(text);
}

static void DoReport(EXCEPTION_POINTERS* ep, DWORD tid, const char* via)
{
    EXCEPTION_RECORD* er = ep->ExceptionRecord;
    CONTEXT* c = ep->ContextRecord;
    DWORD up = UptimeMs();
    SnapshotModules();
    BuildNames();
    WalkStack(c);

    // ---------------- summary (clipboard) ----------------
    SB s(g_sum, 1500);
    s.s("Project IV6 crash report (IV6CrashLog " IV6CL_VERSION ")").nl();
    s.s("Crash: ").s(ExcName(er->ExceptionCode)).s(" (0x").hx(er->ExceptionCode).s(")");
    if ((er->ExceptionCode == 0xC0000005 || er->ExceptionCode == 0xC0000006) && er->NumberParameters >= 2) {
        DWORD k = (DWORD)er->ExceptionInformation[0];
        s.s(k == 0 ? " reading " : k == 1 ? " writing " : k == 8 ? " executing " : " at ").s("0x").hx((DWORD)er->ExceptionInformation[1]);
    }
    s.nl().s("At: "); AddrStr(s, (DWORD)er->ExceptionAddress);
    s.s(" | thread ").u(tid).s(tid == g_mainTid ? " (main)" : "").s(" | after "); AppendUptime(s, up); s.nl();
    static char brief[1200];
    SB briefText(brief,sizeof brief);
    briefText.s("Crash    ").s(ExcName(er->ExceptionCode)).s("  0x").hx(er->ExceptionCode).s("    after ").u(up/1000).s(" s").nl();
    briefText.s("Fault location    "); AddrStr(briefText,(DWORD)er->ExceptionAddress,false);briefText.nl();
    AppendSummaryStack(briefText);MemoryLine(briefText,false);briefText.nl();
    LineOut(brief);
    if(support!=INVALID_HANDLE_VALUE)FlushFileBuffers(support);
    AppendSummaryStack(s);
    if (g_lastLoaded[0]) { s.s("Last DLL loaded: ").s(g_lastLoaded).s(" at +").u(g_lastLoadedMs / 1000).s("s").nl(); }
    MemoryLine(s, false); s.nl();
    s.s(g_envSum);
    if (s.n > 0 && s.b[s.n - 1] != '\n') s.nl();
    s.s("Report: ").s(g_logDirShown).s(g_crashNameA).nl();

    // ---------------- full report ----------------
    HANDLE f = OpenRel(g_hLogDir, g_crashName, true);
    if (f == INVALID_HANDLE_VALUE) {
        wchar_t p[MAX_PATH]; _snwprintf(p, MAX_PATH, L"%s%s", g_logDir, g_crashName); p[MAX_PATH - 1] = 0;
        f = CreateFileW(p, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    }
    int written = 0;
    SB r(g_rep, sizeof g_rep);
    r.s(g_sum);
    r.s("==============================================================================").nl();
    r.s("Paste the block above in a comment on the Project IV6 Nexus page (Bugs tab).").nl();
    r.s("Everything below is for the developer.").nl();
    r.s("==============================================================================").nl();
    FlushPart(f, r, &written);

    r.nl().s("[Exception]").nl();
    r.s("Code:      0x").hx(er->ExceptionCode).s(" ").s(ExcName(er->ExceptionCode)).nl();
    r.s("Flags:     0x").hx(er->ExceptionFlags).s(er->ExceptionFlags & EXCEPTION_NONCONTINUABLE ? " (noncontinuable)" : "").nl();
    r.s("Address:   0x").hx((DWORD)er->ExceptionAddress).s("  "); AddrStr(r, (DWORD)er->ExceptionAddress); r.nl();
    {
        int m = FindMod((DWORD)er->ExceptionAddress);
        if (m >= 0) r.s("Module:    ").w(g_mods[m].path).s("  base 0x").hx(g_mods[m].base).s(" PE time 0x").hx(g_mods[m].ts).nl();
        else r.s("Module:    (address is not inside any loaded module - jump through a bad pointer or a freed DLL)").nl();
    }
    if (er->NumberParameters) {
        r.s("Params:   ");
        for (DWORD i = 0; i < er->NumberParameters && i < EXCEPTION_MAXIMUM_PARAMETERS; i++) r.s(" 0x").hx((DWORD)er->ExceptionInformation[i]);
        r.nl();
    }
    CxxInfo(r, er);
    r.s("Caught by: ").s(via).nl();
    r.s("Thread:    ").u(tid).s(tid == g_mainTid ? " (main thread)" : "").nl();
    r.s("Uptime:    "); AppendUptime(r, up); r.s(" (").u(up).s(" ms)").nl();
    r.s("Process:   ").w(g_exePath).s(" pid ").u(GetCurrentProcessId()).nl();
    FlushPart(f, r, &written);

    r.nl().s("[Registers]").nl();
    {
        const char* nm[] = { "EAX", "EBX", "ECX", "EDX", "ESI", "EDI", "EBP", "ESP", "EIP" };
        DWORD v[] = { c->Eax, c->Ebx, c->Ecx, c->Edx, c->Esi, c->Edi, c->Ebp, c->Esp, c->Eip };
        for (int i = 0; i < 9; i++) {
            r.s(nm[i]).s("=").hx(v[i]);
            if (FindMod(v[i]) >= 0) { r.s("  "); AddrStr(r, v[i], false); }
            r.nl();
        }
        r.s("EFLAGS=").hx(c->EFlags).s(" CS=").hx(c->SegCs, 4).s(" DS=").hx(c->SegDs, 4).s(" SS=").hx(c->SegSs, 4).s(" FS=").hx(c->SegFs, 4).nl();
    }
    r.nl().s("[Code at EIP]").nl();
    {
        r.s("0x").hx(c->Eip - 16).s(": ");
        for (int i = -16; i < 16; i++) {
            if (i == 0) r.s("[");
            BYTE bt = 0; bool ok = false;
            __try { bt = *(volatile BYTE*)(c->Eip + i); ok = true; } __except (EXCEPTION_EXECUTE_HANDLER) {}
            if (ok) r.hx(bt, 2); else r.s("??");
            if (i == 0) r.s("]");
            r.ch(' ');
        }
        r.nl();
    }
    FlushPart(f, r, &written);

    r.nl().s("[Call stack - frame pointer chain]").nl();
    for (int i = 0; i < g_nfp; i++) {
        r.s(" #").u(i).pad(r.n + (i < 10 ? 2 : 1)).s(" 0x").hx(g_fp[i].addr).s("  "); AddrStr(r, g_fp[i].addr); r.nl();
    }
    if (g_fpTotal > g_nfp) {
        r.s(" ... ").u(g_fpTotal - g_nfp - (g_nTail < 16 ? g_nTail : 16)).s(" frames not listed (").u(g_fpTotal).s(" in total) ...").nl();
        int cnt = g_nTail < 16 ? g_nTail : 16, first = g_nTail < 16 ? 0 : g_nTail - 16;
        for (int k = 0; k < cnt; k++) {
            int i = first + k; DWORD a = g_fpTail[i % 16].addr;
            r.s(" #").u(g_fpTotal - cnt + k).s("  0x").hx(a).s("  "); AddrStr(r, a); r.nl();
        }
    }
    r.nl().s("[Call stack - return addresses found by scanning the stack (can include stale entries)]").nl();
    for (int i = 0; i < g_nscan; i++) {
        r.s(" ESP+0x").hx(g_scan[i].where - c->Esp, 4).s("  0x").hx(g_scan[i].addr).s("  "); AddrStr(r, g_scan[i].addr); r.nl();
    }
    if (!g_nscan) r.s(" (none found)").nl();
    FlushPart(f, r, &written);

    r.nl().s("[Stack memory at ESP]").nl();
    for (int i = 0; i < 48; i++) {
        DWORD a = c->Esp + i * 4, v;
        if (!ReadDword(a, &v)) { r.s(" (unreadable)").nl(); break; }
        r.s(" ").hx(a).s(": ").hx(v);
        if (FindMod(v) >= 0) { r.s("  "); AddrStr(r, v, false); }
        r.nl();
    }
    FlushPart(f, r, &written);

    r.nl().s("[Memory]").nl(); MemoryLine(r, true); r.nl();
    if (g_lastLoaded[0]) r.s("Last DLL loaded: ").s(g_lastLoaded).s(" at +").u(g_lastLoadedMs).s(" ms").nl();
    FlushPart(f, r, &written);

    r.nl().s("[Environment]").nl().s(g_envSum);
    if (g_prevStatus[0]) r.s("Previous session: ").s(g_prevStatus).nl();
    FlushPart(f, r, &written);

    r.nl().s("[Modules] (").u(g_nMods).s(", load order)").nl();
    for (int i = 0; i < g_nMods; i++) {
        r.s(" ").hx(g_mods[i].base).s(" ").hx(g_mods[i].size).s(" ").hx(g_mods[i].ts).s("  ").w(g_mods[i].name).pad(r.n).s("  ").w(g_mods[i].path).nl();
        if ((i & 15) == 15) FlushPart(f, r, &written);
    }
    FlushPart(f, r, &written);

    // Windows remembers the last 64 DLLs that were unloaded. A crash in one of them (a callback that was left behind) otherwise points at
    // whatever module lies at that address now.
    if (g_pUnloaded) {
        struct Unloaded { DWORD base, size, seq, ts, sum; WCHAR name[32]; DWORD ver[2]; };
        ULONG *esz = NULL, *cnt = NULL; void* list = NULL;
        g_pUnloaded(&esz, &cnt, &list);
        BYTE* a = list ? *(BYTE**)list : NULL;
        if (esz && cnt && a && *esz >= offsetof(Unloaded, ver) && *cnt <= 1024) {
            r.nl().s("[Unloaded modules]").nl();
            for (ULONG i = 0; i < *cnt; i++) {
                const Unloaded* u = (const Unloaded*)(a + i * *esz); if (!u->base) continue;
                WCHAR nm[33]; memcpy(nm, u->name, 64); nm[32] = 0;
                r.s(" ").hx(u->base).s(" ").hx(u->size).s(" ").hx(u->ts).s("  #").u(u->seq).s("  ").w(nm);
                const DWORD at = (DWORD)er->ExceptionAddress;
                if (at >= u->base && at - u->base < u->size) r.s("   <- the crash address was in here: +0x").hx(at - u->base);
                r.nl();
                if ((i & 15) == 15) FlushPart(f, r, &written);
            }
            FlushPart(f, r, &written);
        }
    }

    r.nl().s("[session.log - last ").u(g_ringCount).s(" lines]").nl();
    {
        bool locked = false;
        for (int k = 0; k < 100; k++) { if (TryAcquireSRWLockShared(&g_logLock)) { locked = true; break; } Sleep(1); }
        int startIdx = (g_ringNext - g_ringCount + 40) % 40;
        for (int i = 0; i < g_ringCount; i++) r.s(g_ring[(startIdx + i) % 40]).nl();
        if (locked) ReleaseSRWLockShared(&g_logLock);
    }
    FlushPart(f, r, &written);

    AppendTail(r, g_hGameDir, L"ScriptHookDotNet.log", 30, 6000); FlushPart(f, r, &written);
    AppendTail(r, g_hGameDir, L"scripthook.log", 30, 6000); FlushPart(f, r, &written);
    AppendTail(r, g_hGameDir, L"VIMinimap\\VIMinimap.log", 30, 6000); FlushPart(f, r, &written);

    // session.log line (before the slow parts)
    {
        char t[600]; SB l(t, sizeof t);
        l.s("CRASH 0x").hx(er->ExceptionCode).s(" ").s(ExcName(er->ExceptionCode)).s(" at "); AddrStr(l, (DWORD)er->ExceptionAddress, false);
        l.s(" thread ").u(tid).s(tid == g_mainTid ? " (main)" : "").s(" via ").s(via).s(" -> ").s(g_logDirShown).s(g_crashNameA);
        LogWrite(t, true);
    }

    // Reports stay local. Do not overwrite the player clipboard.
    r.nl().s("[Clipboard] ").s(g_clipOk ? "summary copied" : "disabled").nl();
    FlushPart(f, r, &written);

    if (g_cfgDump) {
        char err[160];
        unsigned long long dsz = WriteDump(ep, tid, err, sizeof err);
        r.s("[Minidump] ");
        if (dsz) r.w(g_dumpName).s(" (").u(dsz / 1024).s(" KB)").nl(); else r.s("not written: ").s(err).nl();
    } else r.s("[Minidump] disabled in IV6CrashLog.ini").nl();
    r.s("[End of report]").nl();
    FlushPart(f, r, &written);
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    LogWrite(g_cfgDump ? "crash report finished (text, minidump)" : "crash report finished (text)", true);
}

static void ShowBox()
{
    wchar_t msg[1024];
    wchar_t dir[MAX_PATH * 2]; MultiByteToWideChar(CP_UTF8, 0, g_logDirShown, -1, dir, MAX_PATH * 2);
    _snwprintf(msg, 1024,
        L"GTA IV crashed. A crash report was saved to IV6_Logs%s - review it before sharing. "
        L"Run IV6_CollectLogs.bat to make a zip with everything.\n\nReport: %s%s",
        g_clipOk ? L" and copied to your clipboard" : L"", dir, g_crashName);
    msg[1023] = 0;
    MessageBoxW(NULL, msg, L"Project IV6 - GTA IV crashed", MB_OK | MB_ICONERROR);
}

typedef VOID(WINAPI* GCTSL_t)(PULONG_PTR, PULONG_PTR);
static GCTSL_t g_pGCTSL;

static DWORD StackLeft()
{
    GCTSL_t p = g_pGCTSL;
    DWORD esp = (DWORD)_AddressOfReturnAddress();
    if (p) { ULONG_PTR lo = 0, hi = 0; p(&lo, &hi); if (lo && esp > lo) return esp - (DWORD)lo; }
    NT_TIB* tib = (NT_TIB*)NtCurrentTeb();
    return esp - (DWORD)tib->StackLimit;
}

// returns: 0 = reported now, 1 = already reported (chain on), -1 = nested inside our own report
static LONG HandleCrash(EXCEPTION_POINTERS* ep, const char* via)
{
    DWORD me = GetCurrentThreadId();
    LONG prev = InterlockedCompareExchange(&g_crashTid, (LONG)me, 0);
    if (prev == (LONG)me) return g_reportDone ? 1 : -1;
    if (prev != 0) { for (int i = 0; i < 600 && !g_reportDone; i++) Sleep(100); return 1; }

    bool stackLow = ep->ExceptionRecord->ExceptionCode == 0xC00000FD || StackLeft() < 96 * 1024;
    bool viaWorker = stackLow && g_workerReady && me != g_workerTid;
    if (viaWorker) {
        g_jobEp = ep; g_jobTid = me; g_jobVia = via; g_job = 1;
        ResetEvent(g_evJobDone); SetEvent(g_evJob);
        WaitForSingleObject(g_evJobDone, 60000);
    } else {
        __try { DoReport(ep, me, via); } __except (EXCEPTION_EXECUTE_HANDLER) { LogWrite("crash report: an exception happened while writing the report (report may be partial)", true); }
    }
    if (g_cfgMsgBox) {
        if (g_workerReady && me != g_workerTid && !g_workerBusy) {
            g_job = 2; ResetEvent(g_evJobDone); SetEvent(g_evJob);
            WaitForSingleObject(g_evJobDone, 10 * 60 * 1000);
        } else if (!stackLow) {
            __try { ShowBox(); } __except (EXCEPTION_EXECUTE_HANDLER) {}
        }
    }
    g_reportDone = 1;
    return 0;
}

static LONG WINAPI OurFilter(EXCEPTION_POINTERS* ep)
{
    LONG r = HandleCrash(ep, "unhandled-exception filter");
    if (r < 0) return EXCEPTION_CONTINUE_SEARCH;
    if (InterlockedIncrement(&g_chainDepth) > 1) return EXCEPTION_CONTINUE_SEARCH; // filters that call each other in a loop
    LPTOP_LEVEL_EXCEPTION_FILTER nx = g_next;
    if (nx && nx != OurFilter) {
        __try { return nx(ep); } __except (EXCEPTION_EXECUTE_HANDLER) { return EXCEPTION_CONTINUE_SEARCH; }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

static volatile LONG g_loaderExcCount;

static void LogLoaderException(EXCEPTION_POINTERS* ep)
{
    char t[700]; SB l(t, sizeof t);
    CONTEXT* c = ep->ContextRecord;
    l.s("EXCEPTION 0x").hx(ep->ExceptionRecord->ExceptionCode).s(" ").s(ExcName(ep->ExceptionRecord->ExceptionCode)).s(" while loading a DLL (inside DllMain, loader lock held) at ");
    SnapshotModules();
    AddrStr(l, (DWORD)ep->ExceptionRecord->ExceptionAddress, false);
    l.s(" | last loaded: ").s(g_lastLoaded).s(" | stack:");
    DWORD ebp = c->Ebp;
    for (int i = 0; i < 6; i++) {
        DWORD next, ret;
        if (!ReadDword(ebp, &next) || !ReadDword(ebp + 4, &ret) || FindMod(ret) < 0) break;
        l.s(" < "); AddrStr(l, ret, false);
        if (next <= ebp) break; ebp = next;
    }
    LogWrite(t, false);
}

static bool HoldsLoaderLock()
{
    __try {
        BYTE* peb = (BYTE*)__readfsdword(0x30);
        RTL_CRITICAL_SECTION* cs = *(RTL_CRITICAL_SECTION**)(peb + 0xA0);
        return cs && (DWORD)(ULONG_PTR)cs->OwningThread == GetCurrentThreadId();
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

static LONG CALLBACK OurVeh(EXCEPTION_POINTERS* ep)
{
    DWORD c = ep->ExceptionRecord->ExceptionCode;
    if ((c == 0xC0000005 || c == 0xC000001D || c == 0xC0000096 || c == 0xC0000094) && g_loaderExcCount < 20 && !g_crashTid && HoldsLoaderLock()) {
        static volatile LONG inLog;
        if (!InterlockedExchange(&inLog, 1)) {
            InterlockedIncrement(&g_loaderExcCount);
            __try { LogLoaderException(ep); } __except (EXCEPTION_EXECUTE_HANDLER) {}
            InterlockedExchange(&inLog, 0);
        }
    }
    if (c == 0xC00000FD || c == 0xC0000409 || c == 0xC0000374 || c == 0xC0000602)
        HandleCrash(ep, "vectored handler (fatal exception code)");
    return EXCEPTION_CONTINUE_SEARCH;
}

// ------------------------------------------------------------------------------------------------
// hooks
// ------------------------------------------------------------------------------------------------
static void ModuleOfAddr(const void* a, char* out, int outsz)
{
    HMODULE m = NULL; out[0] = 0;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)a, &m) && m) {
        wchar_t p[MAX_PATH]; DWORD n = GetModuleFileNameW(m, p, MAX_PATH);
        if (n) { const wchar_t* b = wcsrchr(p, L'\\'); W2U(b ? b + 1 : p, -1, out, outsz); _snprintf(out + strlen(out), outsz - strlen(out), "+0x%X", (DWORD)a - (DWORD)m); out[outsz - 1] = 0; return; }
    }
    _snprintf(out, outsz, "0x%08X", (DWORD)a); out[outsz - 1] = 0;
}

static LPTOP_LEVEL_EXCEPTION_FILTER SetUEFCommon(LPTOP_LEVEL_EXCEPTION_FILTER f, SetUEF_t orig, void* caller)
{
    if (f == OurFilter) return orig(f);
    LPTOP_LEVEL_EXCEPTION_FILTER prev = (LPTOP_LEVEL_EXCEPTION_FILTER)InterlockedExchangePointer((PVOID*)&g_next, (PVOID)f);
    char by[200], fm[200]; ModuleOfAddr(caller, by, sizeof by);
    if (f) ModuleOfAddr((void*)f, fm, sizeof fm); else strcpy(fm, "NULL");
    Logf("SetUnhandledExceptionFilter(%s) called by %s - IV6CrashLog stays first and chains to it", fm, by);
    return prev == OurFilter ? NULL : prev;
}
static LPTOP_LEVEL_EXCEPTION_FILTER WINAPI Hook_SetUEF_kb(LPTOP_LEVEL_EXCEPTION_FILTER f) { return SetUEFCommon(f, g_origSetUEF_kb, _ReturnAddress()); }
static LPTOP_LEVEL_EXCEPTION_FILTER WINAPI Hook_SetUEF_k32(LPTOP_LEVEL_EXCEPTION_FILTER f) { return SetUEFCommon(f, g_origSetUEF_k32, _ReturnAddress()); }

// put our filter back on top if something bypassed the hook (patched kernelbase etc.)
static void ReArm()
{
    if (!g_realSetUEF) return;
    LPTOP_LEVEL_EXCEPTION_FILTER cur = g_realSetUEF(OurFilter);
    if (cur != OurFilter) {
        InterlockedExchangePointer((PVOID*)&g_next, (PVOID)cur);
        char fm[200]; if (cur) ModuleOfAddr((void*)cur, fm, sizeof fm); else strcpy(fm, "NULL");
        Logf("crash filter had been replaced by %s (hook bypassed) - re-armed, chaining to it", fm);
    }
}

static VOID NTAPI Hook_RtlExitUserProcess(NTSTATUS code)
{
    g_exitCode = code;
    if (!InterlockedExchange(&g_exitRequested, 1)) Logf("EXIT-REQUEST ExitProcess(%d / 0x%X)", (int)code, (DWORD)code);
    g_origExitUser(code);
}

static BOOL WINAPI Hook_TerminateProcess(HANDLE h, UINT code)
{
    if (h == GetCurrentProcess() || GetProcessId(h) == GetCurrentProcessId()) {
        EndSupport(code);
        char by[200]; ModuleOfAddr(_ReturnAddress(), by, sizeof by);
        if (code == 0) {
            if (!InterlockedExchange(&g_cleanLogged, 1)) Logf("SESSION-END clean exit (TerminateProcess, code 0, called by %s)", by);
        } else Logf("EXIT-TERMINATE TerminateProcess(self, code %d / 0x%X) called by %s", (int)code, code, by);
    }
    return g_origTerminate(h, code);
}

// ------------------------------------------------------------------------------------------------
// DLL notifications
// ------------------------------------------------------------------------------------------------
struct LdrNotif { ULONG Flags; const UNICODE_STRING* FullDllName; const UNICODE_STRING* BaseDllName; PVOID DllBase; ULONG SizeOfImage; };
typedef VOID(CALLBACK* LdrNotifFn)(ULONG, const LdrNotif*, PVOID);
typedef NTSTATUS(NTAPI* LdrRegisterDllNotification_t)(ULONG, LdrNotifFn, PVOID, PVOID*);
typedef NTSTATUS(NTAPI* LdrUnregisterDllNotification_t)(PVOID);

static VOID CALLBACK DllNotify(ULONG reason, const LdrNotif* d, PVOID)
{
    if (!d) return;
    LONG n = InterlockedIncrement(&g_notifCount);
    char name[200], path[700];
    W2U(d->BaseDllName ? d->BaseDllName->Buffer : NULL, d->BaseDllName ? d->BaseDllName->Length / 2 : 0, name, sizeof name);
    if (reason == 1) {
        lstrcpynA(g_lastLoaded, name, sizeof g_lastLoaded); g_lastLoadedMs = UptimeMs();
        if (n <= 3000) {
            W2U(d->FullDllName ? d->FullDllName->Buffer : NULL, d->FullDllName ? d->FullDllName->Length / 2 : 0, path, sizeof path);
            Logf("LOAD   %-28s base=0x%08X size=0x%08X  %s", name, (DWORD)d->DllBase, d->SizeOfImage, path);
        }
        ReArm();
    } else if (reason == 2 && n <= 3000) {
        Logf("UNLOAD %s", name);
    }
}

// ------------------------------------------------------------------------------------------------
// environment (start-up)
// ------------------------------------------------------------------------------------------------
static void WindowsVersion(char* out, int outsz)
{
    typedef NTSTATUS(NTAPI* RGV)(PRTL_OSVERSIONINFOW);
    RTL_OSVERSIONINFOW v = { sizeof v };
    RGV p = (RGV)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion");
    if (p) p(&v);
    char prod[128], disp[64], ubr[32], ed[64];
    const wchar_t* k = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
    RegStr(HKEY_LOCAL_MACHINE, k, L"ProductName", prod, sizeof prod, KEY_WOW64_64KEY);
    RegStr(HKEY_LOCAL_MACHINE, k, L"DisplayVersion", disp, sizeof disp, KEY_WOW64_64KEY);
    RegStr(HKEY_LOCAL_MACHINE, k, L"UBR", ubr, sizeof ubr, KEY_WOW64_64KEY);
    RegStr(HKEY_LOCAL_MACHINE, k, L"EditionID", ed, sizeof ed, KEY_WOW64_64KEY);
    if (v.dwBuildNumber >= 22000 && !strncmp(prod, "Windows 10", 10)) { prod[8] = '1'; prod[9] = '1'; }
    _snprintf(out, outsz, "%s %s (%u.%u.%u%s%s)", prod[0] ? prod : "Windows", disp, v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber, ubr[0] ? "." : "", ubr);
    out[outsz - 1] = 0;
    typedef const char*(CDECL* WGV)(void);
    WGV wine = (WGV)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version");
    if (wine) { size_t n = strlen(out); _snprintf(out + n, outsz - n, " | Wine/Proton %s", wine()); out[outsz - 1] = 0; }
}

static void GpuInfo(char* out, int outsz, char* shortOut, int shortsz)
{
    out[0] = 0; shortOut[0] = 0;
    // adapters driving a desktop
    wchar_t seen[4][128]; int nseen = 0;
    for (DWORD i = 0; i < 16 && nseen < 4; i++) {
        DISPLAY_DEVICEW dd; dd.cb = sizeof dd;
        if (!EnumDisplayDevicesW(NULL, i, &dd, 0)) break;
        if (!(dd.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP)) continue;
        bool dup = false; for (int k = 0; k < nseen; k++) if (!wcscmp(seen[k], dd.DeviceString)) dup = true;
        if (dup) continue;
        wcsncpy(seen[nseen], dd.DeviceString, 127); seen[nseen][127] = 0; nseen++;
    }
    // driver versions / VRAM from the display class key (all adapters, also the unused iGPU)
    HKEY ck;
    const wchar_t* cls = L"SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e968-e325-11ce-bfc1-08002be10318}";
    int pos = 0;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, cls, 0, KEY_ENUMERATE_SUB_KEYS, &ck) == ERROR_SUCCESS) {
        for (DWORD i = 0; i < 16; i++) {
            wchar_t sub[16]; DWORD sl = 16;
            if (RegEnumKeyExW(ck, i, sub, &sl, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
            if (sub[0] < L'0' || sub[0] > L'9') continue;
            wchar_t kp[200]; _snwprintf(kp, 200, L"%s\\%s", cls, sub); kp[199] = 0;
            char desc[160], drv[64], mem[32];
            if (!RegStr(HKEY_LOCAL_MACHINE, kp, L"DriverDesc", desc, sizeof desc)) continue;
            RegStr(HKEY_LOCAL_MACHINE, kp, L"DriverVersion", drv, sizeof drv);
            if (!RegStr(HKEY_LOCAL_MACHINE, kp, L"HardwareInformation.qwMemorySize", mem, sizeof mem))
                RegStr(HKEY_LOCAL_MACHINE, kp, L"HardwareInformation.MemorySize", mem, sizeof mem);
            bool active = false;
            for (int k = 0; k < nseen; k++) { char sn[256]; W2U(seen[k], -1, sn, sizeof sn); if (!strcmp(sn, desc)) active = true; }
            unsigned long long mb = mem[0] ? _strtoui64(mem, NULL, 10) >> 20 : 0;
            pos += _snprintf(out + pos, outsz - pos, "%s%s (driver %s%s%llu MB VRAM)%s", pos ? "; " : "", desc, drv, mb ? ", " : "", mb, active ? " [in use]" : "");
            if (pos >= outsz) { pos = outsz - 1; break; }
            if (active && !shortOut[0]) { _snprintf(shortOut, shortsz, "%s (driver %s)", desc, drv); shortOut[shortsz - 1] = 0; }
        }
        RegCloseKey(ck);
    }
    out[outsz - 1] = 0;
    if (!out[0]) {
        for (int k = 0; k < nseen; k++) { char sn[256]; W2U(seen[k], -1, sn, sizeof sn); pos += _snprintf(out + pos, outsz - pos, "%s%s", k ? "; " : "", sn); if (pos >= outsz) break; }
        out[outsz - 1] = 0;
    }
    if (!shortOut[0] && nseen) W2U(seen[0], -1, shortOut, shortsz);
}

static void ListFiles(const wchar_t* sub, const wchar_t* const* exts, int nexts, char* namesOut, int namesSz)
{
    wchar_t pat[MAX_PATH]; _snwprintf(pat, MAX_PATH, L"%s%s*", g_gameDir, sub); pat[MAX_PATH - 1] = 0;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileExW(pat, FindExInfoBasic, &fd, FindExSearchNameMatch, NULL, FIND_FIRST_EX_LARGE_FETCH);
    char subA[100]; W2U(sub, -1, subA, sizeof subA);
    if (h == INVALID_HANDLE_VALUE) { Rawf("  %s: (folder not present)", subA[0] ? subA : "game folder"); return; }
    int count = 0, np = namesOut ? (int)strlen(namesOut) : 0;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        bool match = false; for (int i = 0; i < nexts; i++) if (WEndsWithI(fd.cFileName, exts[i])) match = true;
        if (!match) continue;
        wchar_t full[MAX_PATH]; _snwprintf(full, MAX_PATH, L"%s%s%s", g_gameDir, sub, fd.cFileName); full[MAX_PATH - 1] = 0;
        char nm[300], ver[200], date[40];
        W2U(fd.cFileName, -1, nm, sizeof nm);
        unsigned long long sz = ((unsigned long long)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
        FILETIME lft; SYSTEMTIME st; FileTimeToLocalFileTime(&fd.ftLastWriteTime, &lft); FileTimeToSystemTime(&lft, &st);
        _snprintf(date, sizeof date, "%04u-%02u-%02u %02u:%02u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute); date[39] = 0;
        ver[0] = 0;
        if (WEndsWithI(fd.cFileName, L".asi") || (WEndsWithI(fd.cFileName, L".dll") && !WEndsWithI(fd.cFileName, L".net.dll")) || WEndsWithI(fd.cFileName, L".exe")) GetVer(full, ver, sizeof ver);
        Rawf("  %s%-40s %11llu  %s  %s", subA, nm, sz, date, ver);
        count++;
        if (namesOut && WEndsWithI(fd.cFileName, L".asi") && np < namesSz - 60) np += _snprintf(namesOut + np, namesSz - np, "%s%s%s", np ? ", " : "", subA, nm);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    if (!count) Rawf("  %s: (no matching files)", subA[0] ? subA : "game folder");
}

static int CountFiles(const wchar_t* sub, const wchar_t* pattern, char* names, int namesSz)
{
    wchar_t pat[MAX_PATH]; _snwprintf(pat, MAX_PATH, L"%s%s%s", g_gameDir, sub, pattern); pat[MAX_PATH - 1] = 0;
    WIN32_FIND_DATAW fd; int n = 0, np = 0;
    if (names && namesSz) names[0] = 0;
    HANDLE h = FindFirstFileExW(pat, FindExInfoBasic, &fd, FindExSearchNameMatch, NULL, 0);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
        n++;
        if (names && np < namesSz - 80) { char nm[200]; W2U(fd.cFileName, -1, nm, sizeof nm); np += _snprintf(names + np, namesSz - np, "%s%s", np ? ", " : "", nm); }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    if (names && namesSz) names[namesSz - 1] = 0;
    return n;
}

static void CollectEnvironment(DWORD t0)
{
    char b[400], c[400], d[400], e[400];
    SYSTEMTIME st; GetLocalTime(&st);
    SYSTEMTIME us; GetSystemTime(&us);
    Rawf("==============================================================================");
    Rawf("Project IV6 session log - IV6CrashLog %s", IV6CL_VERSION);
    Rawf("==============================================================================");
    Rawf("Started: %04u-%02u-%02u %02u:%02u:%02u local | pid %u | main thread %u [start_utc=%04u-%02u-%02uT%02u:%02u:%02u.000Z]",
        st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, GetCurrentProcessId(), g_mainTid,
        us.wYear, us.wMonth, us.wDay, us.wHour, us.wMinute, us.wSecond);
    Rawf("Previous session: %s", g_prevStatus);

    // exe
    char exeVer[200]; GetVer(g_exePath, exeVer, sizeof exeVer);
    unsigned long long exeSize = 0; char exeDate[40]; FileStat(g_exePath, &exeSize, exeDate, sizeof exeDate);
    DWORD peTime = 0; bool laa = false;
    __try {
        BYTE* base = (BYTE*)GetModuleHandleW(NULL);
        IMAGE_NT_HEADERS32* nt = (IMAGE_NT_HEADERS32*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
        peTime = nt->FileHeader.TimeDateStamp; laa = (nt->FileHeader.Characteristics & IMAGE_FILE_LARGE_ADDRESS_AWARE) != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    char exeA[MAX_PATH * 3]; W2U(g_exePath, -1, exeA, sizeof exeA);
    Rawf("Game exe: %s | version %s | %llu bytes | modified %s | PE time 0x%08X | LargeAddressAware %s", exeA, exeVer[0] ? exeVer : "?", exeSize, exeDate, peTime, laa ? "yes" : "NO");
    MEMORYSTATUSEX ms; ms.dwLength = sizeof ms; GlobalMemoryStatusEx(&ms);
    BOOL wow = FALSE; IsWow64Process(GetCurrentProcess(), &wow);
    Rawf("Address space: %llu MB (%s) | 64-bit Windows: %s", ms.ullTotalVirtual >> 20, (ms.ullTotalVirtual >> 20) > 2100 ? "4 GB, LAA active" : "2 GB, LAA NOT active", wow ? "yes" : "no");
    char win[300]; WindowsVersion(win, sizeof win);
    Rawf("Windows: %s", win);
    DWORD tWin = UptimeMs();
    char cpu[200]; RegStr(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"ProcessorNameString", cpu, sizeof cpu);
    SYSTEM_INFO si; GetNativeSystemInfo(&si);
    Rawf("CPU: %s | %u logical processors", cpu, si.dwNumberOfProcessors);
    Rawf("RAM: %.1f GB total, %.1f GB free (%u%% used)", ms.ullTotalPhys / 1073741824.0, ms.ullAvailPhys / 1073741824.0, ms.dwMemoryLoad);
    char gpu[900], gpuShort[300]; GpuInfo(gpu, sizeof gpu, gpuShort, sizeof gpuShort);
    Rawf("GPU: %s", gpu);
    DWORD tGpu = UptimeMs();
    DWORD tMisc = UptimeMs();
    // RTX Remix
    wchar_t p[MAX_PATH];
    GamePath(p, L".trex"); bool trex = DirExistsW(p);
    GamePath(p, L".trex\\NvRemixBridge.exe"); bool bridge = FileExistsW(p);
    GamePath(p, L"d3d9.dll"); bool d3d9 = FileExistsW(p);
    GamePath(p, L"a_gta4-rtx.asi"); bool rtxAsi = FileExistsW(p);
    if (!rtxAsi) { GamePath(p, L"plugins\\a_gta4-rtx.asi"); rtxAsi = FileExistsW(p); }
    GamePath(p, L"rtx.conf"); bool rtxConf = FileExistsW(p);
    GamePath(p, L"rtx-remix"); bool rtxDir = DirExistsW(p);
    bool rtx = d3d9 && (trex || bridge);
    DescribeFile(L"d3d9.dll", b, sizeof b);
    Rawf("RTX Remix: %s | bridge .trex\\NvRemixBridge.exe %s | %s | gta4-rtx asi %s | rtx.conf %s | rtx-remix folder %s",
        rtx ? "YES" : "no", bridge ? "yes" : "no", b, rtxAsi ? "yes" : "no", rtxConf ? "yes" : "no", rtxDir ? "yes" : "no");
    if (d3d9 && !rtx) Rawf("  note: d3d9.dll present without the Remix bridge (DXVK, ENB, ReShade or another wrapper)");

    // loaders / frameworks
    DescribeFile(L"dinput8.dll", b, sizeof b);
    char others[300] = "";
    const wchar_t* proxies[] = { L"xlive.dll", L"dsound.dll", L"version.dll", L"winmm.dll", L"vorbisFile.dll", L"d3d8.dll", L"dxgi.dll" };
    for (int i = 0; i < 7; i++) { GamePath(p, proxies[i]); if (FileExistsW(p)) { size_t n = strlen(others); _snprintf(others + n, sizeof others - n, "%s%ls", n ? ", " : "", proxies[i]); others[sizeof others - 1] = 0; } }
    Rawf("ASI loader: %s | other proxy DLLs in game folder: %s", b, others[0] ? others : "none");
    DescribeFile(L"plugins\\GTAIV.EFLC.FusionFix.asi", c, sizeof c);
    Rawf("FusionFix: %s", c);
    DescribeFile(L"ScriptHook.dll", d, sizeof d);
    DescribeFile(L"ScriptHookDotNet.asi", e, sizeof e);
    char ceh[200]; DescribeFile(L"aCompleteEditionHook.asi", ceh, sizeof ceh);
    Rawf("ScriptHook: %s | %s | %s", d, e, ceh);
    char net[64]; bool hasNet = RegStr(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\NET Framework Setup\\NDP\\v4\\Full", L"Release", net, sizeof net, KEY_WOW64_64KEY);
    DWORD rel = hasNet ? strtoul(net, NULL, 10) : 0;
    Rawf(".NET Framework 4: %s", !hasNet ? "NOT FOUND (ScriptHookDotNet scripts need it)" :
        rel >= 533320 ? "4.8.1" : rel >= 528040 ? "4.8" : rel >= 461808 ? "4.7.2" : rel >= 460798 ? "4.7" : "older than 4.7");

    // IV6
    char vim[400]; DescribeFile(L"VIMinimap.asi", vim, sizeof vim);
    GamePath(p, L"VIMinimap"); bool vimDir = DirExistsW(p);
    int vimFiles = vimDir ? CountFiles(L"VIMinimap\\", L"*", NULL, 0) : 0;
    GamePath(p, L"VIMinimap\\VIMinimap.ini"); bool vimIni = FileExistsW(p);
    char netNames[1200]; int nNet = CountFiles(L"scripts\\", L"*.net.dll", netNames, sizeof netNames);
    char viNames[200]; int nVi = CountFiles(L"scripts\\", L"VI*.net.dll", viNames, sizeof viNames);
    Rawf("IV6: %s | VIMinimap\\ folder %s (%d entries, VIMinimap.ini %s) | scripts\\VI*.net.dll: %d", vim, vimDir ? "yes" : "MISSING", vimFiles, vimIni ? "yes" : "MISSING", nVi);
    {
        const wchar_t* core[] = { L"0_IV6Store.asi", L"CharacterSwitch.asi", L"GunplayMirror.asi", L"iFruitRT.asi", L"scripts\\VIMinimap.net.dll", L"scripts\\iFruitOS.net.dll", L"scripts\\VIOptions.net.dll", L"scripts\\VIHud.net.dll", L"common\\data\\iv6garage.ide" };
        char t[700] = ""; int n = 0;
        for (int i = 0; i < 9; i++) { GamePath(p, core[i]); n += _snprintf(t + n, sizeof t - n, "%s%ls %s", i ? ", " : "", core[i], FileExistsW(p) ? "yes" : "no"); if (n >= (int)sizeof t) break; }
        t[sizeof t - 1] = 0;
        Rawf("IV6 files: %s", t);
    }
    Rawf("scripts\\*.net.dll (%d): %s", nNet, netNames);
    char upd[800]; int nUpd = CountFiles(L"update\\", L"*", upd, sizeof upd);
    Rawf("update\\ (%d entries): %s", nUpd, upd);

    // file lists
    char asiNames[700] = "";
    DWORD tMods = UptimeMs();
    Rawf("Files in the game folder (.asi .dll .exe):");
    const wchar_t* e1[] = { L".asi", L".dll", L".exe" };
    ListFiles(L"", e1, 3, asiNames, sizeof asiNames);
    Rawf("Files in plugins\\:");
    const wchar_t* e2[] = { L".asi", L".dll", L".ini", L".cfg" };
    ListFiles(L"plugins\\", e2, 4, asiNames, sizeof asiNames);
    Rawf("Files in scripts\\ (.asi .dll .cs .vb):");
    const wchar_t* e3[] = { L".asi", L".dll", L".cs", L".vb" };
    ListFiles(L"scripts\\", e3, 4, asiNames, sizeof asiNames);

    // modules loaded before us
    SnapshotModules();
    {
        char t[1600]; int n = 0;
        for (int i = 0; i < g_nMods; i++) { char nm[100]; W2U(g_mods[i].name, -1, nm, sizeof nm); n += _snprintf(t + n, sizeof t - n, "%s%s", i ? ", " : "", nm); if (n >= (int)sizeof t) break; }
        t[sizeof t - 1] = 0;
        Rawf("Modules loaded before IV6CrashLog (%d): %s", g_nMods, t);
    }

    // short environment summary for crash reports
    {
        char fv[100] = "", t[200];
        GamePath(p, L"plugins\\GTAIV.EFLC.FusionFix.asi");
        if (FileExistsW(p)) { GetVer(p, t, sizeof t); _snprintf(fv, sizeof fv, "%s", t[0] ? t : "present"); } else strcpy(fv, "not installed");
        fv[sizeof fv - 1] = 0;
        char shv[64] = "missing"; GamePath(p, L"ScriptHook.dll"); if (FileExistsW(p)) { GetVer(p, shv, sizeof shv); if (!shv[0]) strcpy(shv, "present"); }
        GamePath(p, L"ScriptHookDotNet.asi"); bool shdn = FileExistsW(p);
        unsigned long long vsz = 0; char vdate[40] = ""; GamePath(p, L"VIMinimap.asi"); bool vimOk = FileStat(p, &vsz, vdate, sizeof vdate);
        char nm[80]; W2U(wcsrchr(g_exePath, L'\\') ? wcsrchr(g_exePath, L'\\') + 1 : g_exePath, -1, nm, sizeof nm);
        SB s(g_envSum, 1000);
        s.s("Game: ").s(nm).s(" ").s(exeVer[0] ? exeVer : "?").s(laa ? ", LAA" : ", NOT LAA").s(" | ").s(win).nl();
        s.s("PC: RAM ").u((ms.ullTotalPhys + (1 << 29)) >> 30).s(" GB | GPU ").s(gpuShort[0] ? gpuShort : "?").nl();
        s.s("Mods: RTX Remix ").s(rtx ? "YES" : "no").s(" | FusionFix ").s(fv).s(" | ScriptHook ").s(shv).s(" | SHDN ").s(shdn ? "yes" : "MISSING").s(" | .NET4 ").s(hasNet ? "yes" : "MISSING").nl();
        s.s("IV6: VIMinimap.asi ");
        if (vimOk) s.u(vsz).s(" bytes ").s(vdate); else s.s("MISSING");
        s.s(" | VI scripts ").u(nVi).s(" | data folder ").s(vimDir ? "yes" : "MISSING").nl();
        s.s("ASIs: ").s(asiNames).nl();
        if (g_prevUnclean) s.s("Previous session: ").s(g_prevStatus).nl();
    }
    DWORD tEnd = UptimeMs();
    Rawf("Init (environment) took %u ms (exe+windows %u, gpu %u, misc %u, mods %u, file lists %u)", tEnd - t0, tWin - t0, tGpu - tWin, tMisc - tGpu, tMods - tMisc, tEnd - tMods);
    Rawf("------------------------------------------------------------------------------");
}

// previous session.log: how did it end?
static void AnalyzePrevious()
{
    wchar_t path[MAX_PATH], prev[MAX_PATH];
    _snwprintf(path, MAX_PATH, L"%ssession.log", g_logDir); path[MAX_PATH - 1] = 0;
    _snwprintf(prev, MAX_PATH, L"%ssession_prev.log", g_logDir); prev[MAX_PATH - 1] = 0;
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) { strcpy(g_prevStatus, "none (first start with IV6CrashLog)"); return; }
    static char head[2048], tail[65537];
    DWORD rd = 0; ReadFile(h, head, sizeof head - 1, &rd, NULL); head[rd] = 0;
    LARGE_INTEGER sz; GetFileSizeEx(h, &sz);
    LARGE_INTEGER pos; pos.QuadPart = sz.QuadPart > 65536 ? sz.QuadPart - 65536 : 0;
    SetFilePointerEx(h, pos, NULL, FILE_BEGIN);
    rd = 0; ReadFile(h, tail, 65536, &rd, NULL); tail[rd] = 0;
    CloseHandle(h);
    for (DWORD i = 0; i < rd; i++) if (!tail[i]) tail[i] = ' ';
    const char* body = tail;
    if (pos.QuadPart == 0) { const char* sep = strstr(tail, "\n-------------------------"); if (sep) body = sep + 1; }
    const char* su = strstr(head, "[start_utc=");
    if (su) { su += 11; int i = 0; while (su[i] && su[i] != ']' && i < 39) { g_prevStartIso[i] = su[i]; i++; } g_prevStartIso[i] = 0; }
    char started[32] = "?"; const char* sl = strstr(head, "Started: ");
    if (sl) { sl += 9; int i = 0; while (sl[i] && sl[i] != ' ' && i < 10) { started[i] = sl[i]; i++; } started[i] = ' '; int j = 0; const char* t2 = sl + i + 1; while (t2[j] && t2[j] != ' ' && j < 8) { started[i + 1 + j] = t2[j]; j++; } started[i + 1 + j] = 0; }
    // last non-empty line
    char last[300] = ""; {
        int e = (int)rd - 1; while (e >= 0 && (tail[e] == '\r' || tail[e] == '\n')) e--;
        int s = e; while (s > 0 && tail[s - 1] != '\n') s--;
        int n = e - s + 1; if (n > 299) n = 299; if (n > 0) { memcpy(last, tail + s, n); last[n] = 0; }
    }
    const char* crash = NULL; for (const char* q = strstr(body, " CRASH 0x"); q; q = strstr(q + 1, " CRASH 0x")) crash = q;
    const char* clean = strstr(body, "SESSION-END");
    const char* term = NULL; for (const char* q = strstr(body, "EXIT-TERMINATE"); q; q = strstr(q + 1, "EXIT-TERMINATE")) term = q;
    const char* req = strstr(body, "EXIT-REQUEST");
    if (crash) {
        const char* arrow = strstr(crash, "-> "); char file[200] = "";
        if (arrow) { arrow += 3; int i = 0; while (arrow[i] && arrow[i] != '\r' && arrow[i] != '\n' && i < 199) { file[i] = arrow[i]; i++; } file[i] = 0; }
        _snprintf(g_prevStatus, sizeof g_prevStatus, "started %s, CRASHED - report %s", started, file[0] ? file : "(see crash_*.txt)");
        g_prevUnclean = true;
    } else if (clean) {
        _snprintf(g_prevStatus, sizeof g_prevStatus, "started %s, ended with a clean exit", started);
    } else if (term) {
        char t[200]; int i = 0; while (term[i] && term[i] != '\r' && term[i] != '\n' && i < 199) { t[i] = term[i]; i++; } t[i] = 0;
        _snprintf(g_prevStatus, sizeof g_prevStatus, "started %s, the game terminated itself with an error code: %s", started, t);
        g_prevUnclean = true;
    } else if (req) {
        _snprintf(g_prevStatus, sizeof g_prevStatus, "started %s, asked to exit but never finished (hang or crash while shutting down). Last line: %s", started, last);
        g_prevUnclean = true;
    } else {
        _snprintf(g_prevStatus, sizeof g_prevStatus, "started %s, ended WITHOUT a clean exit and without a crash report (killed, frozen and closed, fast-fail crash or power loss). Last line: %s", started, last);
        g_prevUnclean = true;
    }
    g_prevStatus[sizeof g_prevStatus - 1] = 0;
    MoveFileExW(path, prev, MOVEFILE_REPLACE_EXISTING);
}

// Windows event log: what did WER record for the previous session? (worker thread, only after an unclean end)
typedef HANDLE EVT_H;
typedef EVT_H(WINAPI* EvtQuery_t)(EVT_H, LPCWSTR, LPCWSTR, DWORD);
typedef BOOL(WINAPI* EvtNext_t)(EVT_H, DWORD, EVT_H*, DWORD, DWORD, PDWORD);
typedef BOOL(WINAPI* EvtRender_t)(EVT_H, EVT_H, DWORD, DWORD, PVOID, PDWORD, PDWORD);
typedef BOOL(WINAPI* EvtClose_t)(EVT_H);

static bool XmlField(const wchar_t* xml, const wchar_t* name, wchar_t* out, int outCount)
{
    out[0] = 0;
    wchar_t key[64]; _snwprintf(key, 64, L"Name='%s'>", name); key[63] = 0;
    const wchar_t* p = wcsstr(xml, key);
    if (!p) { _snwprintf(key, 64, L"Name=\"%s\">", name); key[63] = 0; p = wcsstr(xml, key); }
    if (!p) return false;
    p += wcslen(key);
    int i = 0; while (p[i] && p[i] != L'<' && i < outCount - 1) { out[i] = p[i] == L'\r' || p[i] == L'\n' ? L' ' : p[i]; i++; }
    out[i] = 0; return true;
}

static void EventLogLookup()
{
    wchar_t testSince[40];
    if (GetEnvironmentVariableW(L"IV6CL_TEST_EVENT_SINCE", testSince, 40)) W2U(testSince, -1, g_prevStartIso, sizeof g_prevStartIso);
    if (!g_prevStartIso[0]) return;
    wchar_t sys[MAX_PATH]; UINT n = GetSystemDirectoryW(sys, MAX_PATH - 20); if (!n) return;
    wcscat(sys, L"\\wevtapi.dll");
    HMODULE w = LoadLibraryW(sys); if (!w) { Logf("event log: wevtapi.dll not available"); return; }
    EvtQuery_t q = (EvtQuery_t)GetProcAddress(w, "EvtQuery"); EvtNext_t nx = (EvtNext_t)GetProcAddress(w, "EvtNext");
    EvtRender_t rd = (EvtRender_t)GetProcAddress(w, "EvtRender"); EvtClose_t cl = (EvtClose_t)GetProcAddress(w, "EvtClose");
    if (!q || !nx || !rd || !cl) return;
    wchar_t iso[40]; MultiByteToWideChar(CP_UTF8, 0, g_prevStartIso, -1, iso, 40);
    wchar_t query[600];
    _snwprintf(query, 600, L"*[System[(EventID=1000 or EventID=1002 or EventID=1026) and TimeCreated[@SystemTime>='%s']]]", iso); query[599] = 0;
    EVT_H res = q(NULL, L"Application", query, 0x1 /*EvtQueryChannelPath*/ | 0x200 /*EvtQueryReverseDirection*/);
    if (!res) { Logf("event log: query failed (error %u)", GetLastError()); return; }
    wchar_t exeName[80]; const wchar_t* bn = wcsrchr(g_exePath, L'\\'); wcsncpy(exeName, bn ? bn + 1 : g_exePath, 79); exeName[79] = 0;
    GetEnvironmentVariableW(L"IV6CL_TEST_EVENT_EXE", exeName, 80);   // tests only
    _wcslwr(exeName);
    int found = 0;
    static wchar_t xml[16384], lower[16384];
    for (int round = 0; round < 10 && found < 3; round++) {
        EVT_H ev[10]; DWORD got = 0;
        if (!nx(res, 10, ev, 2000, 0, &got) || !got) break;
        for (DWORD i = 0; i < got; i++) {
            DWORD used = 0, props = 0;
            if (found < 3 && rd(NULL, ev[i], 1 /*EvtRenderEventXml*/, sizeof xml - 2, xml, &used, &props)) {
                xml[sizeof xml / 2 - 1] = 0;
                wcsncpy(lower, xml, 16383); lower[16383] = 0; _wcslwr(lower);
                if (wcsstr(lower, exeName)) {
                    wchar_t t[64] = L"", app[100], ver[64], mod[200], mver[64], code[32], off[32], mp[300];
                    const wchar_t* tc = wcsstr(xml, L"SystemTime='"); if (!tc) tc = wcsstr(xml, L"SystemTime=\"");
                    if (tc) { tc += 12; int k = 0; while (tc[k] && tc[k] != L'\'' && tc[k] != L'"' && k < 63) { t[k] = tc[k]; k++; } t[k] = 0; }
                    char line[1200];
                    if (wcsstr(xml, L"<EventID>1000<") || wcsstr(xml, L">1000</EventID>")) {
                        XmlField(xml, L"AppName", app, 100); XmlField(xml, L"AppVersion", ver, 64); XmlField(xml, L"ModuleName", mod, 200);
                        XmlField(xml, L"ModuleVersion", mver, 64); XmlField(xml, L"ExceptionCode", code, 32); XmlField(xml, L"FaultingOffset", off, 32); XmlField(xml, L"ModulePath", mp, 300);
                        char s1[100], s2[64], s3[200], s4[64], s5[32], s6[32], s7[300], s0[64];
                        W2U(app, -1, s1, 100); W2U(ver, -1, s2, 64); W2U(mod, -1, s3, 200); W2U(mver, -1, s4, 64); W2U(code, -1, s5, 32); W2U(off, -1, s6, 32); W2U(mp, -1, s7, 300); W2U(t, -1, s0, 64);
                        _snprintf(line, sizeof line, "PREVIOUS SESSION (Windows event log, Application Error 1000 at %s UTC): %s %s crashed in %s %s, exception 0x%s at offset 0x%s (%s)", s0, s1, s2, s3, s4, s5, s6, s7);
                    } else if (wcsstr(xml, L">1002</EventID>")) {
                        char s0[64]; W2U(t, -1, s0, 64);
                        _snprintf(line, sizeof line, "PREVIOUS SESSION (Windows event log, Application Hang 1002 at %s UTC): the game stopped responding and was closed", s0);
                    } else {
                        const wchar_t* dd = wcsstr(xml, L"<Data>"); wchar_t msg[400] = L"";
                        if (dd) { dd += 6; int k = 0; while (dd[k] && dd[k] != L'<' && k < 399) { msg[k] = (dd[k] == L'\r' || dd[k] == L'\n') ? L' ' : dd[k]; k++; } msg[k] = 0; }
                        char s0[64], s1[900]; W2U(t, -1, s0, 64); W2U(msg, -1, s1, 900);
                        _snprintf(line, sizeof line, "PREVIOUS SESSION (Windows event log, .NET Runtime 1026 at %s UTC): %s", s0, s1);
                    }
                    line[sizeof line - 1] = 0;
                    Logf("%s", line);
                    found++;
                }
            }
            cl(ev[i]);
        }
    }
    cl(res);
    if (!found) Logf("event log: Windows recorded no crash/hang of %ls since the previous start (%s)", exeName, g_prevStartIso);
}

static int CmpW(const void* a, const void* b) { return _wcsicmp((const wchar_t*)a, (const wchar_t*)b); }

static void CleanupOld(const wchar_t* pattern, int keep)
{
    static wchar_t names[200][64];
    wchar_t pat[MAX_PATH]; _snwprintf(pat, MAX_PATH, L"%s%s", g_logDir, pattern); pat[MAX_PATH - 1] = 0;
    WIN32_FIND_DATAW fd; int n = 0;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && wcslen(fd.cFileName) < 64 && n < 200) wcscpy(names[n++], fd.cFileName); } while (FindNextFileW(h, &fd));
    FindClose(h);
    if (n <= keep) return;
    qsort(names, n, sizeof names[0], CmpW);
    for (int i = 0; i < n - keep; i++) { wchar_t p[MAX_PATH]; _snwprintf(p, MAX_PATH, L"%s%s", g_logDir, names[i]); p[MAX_PATH - 1] = 0; DeleteFileW(p); }
}

static void Heartbeat()
{
    char t[400]; SB s(t, sizeof t);
    s.s("alive | "); MemoryLine(s, true);
    LogWrite(t, false);
    ReArm();
}

static DWORD WINAPI Worker(void*)
{
    g_workerTid = GetCurrentThreadId();
    InterlockedExchange(&g_workerReady, 1);
    wchar_t tv[8];
    if (g_prevUnclean || GetEnvironmentVariableW(L"IV6CL_TEST_EVENT_SINCE", tv, 8)) { __try { EventLogLookup(); } __except (EXCEPTION_EXECUTE_HANDLER) {} }
    CleanupOld(L"crash_*.txt", 20);
    CleanupOld(L"crash_*.dmp", 5);
    DWORD beats = 0, polls = 0;
    for (;;) {
        DWORD wait = polls<60 ? 1000 : (beats<10 ? 60000 : 300000);
        DWORD r = WaitForSingleObject(g_evJob, wait);
        if (r == WAIT_TIMEOUT) { if(polls<120 && !trafficSeen && !skipSeen)GarageStatus(); if(++polls<60)continue; beats++; Heartbeat(); continue; }
        if (r != WAIT_OBJECT_0) { Sleep(1000); continue; }
        LONG job = g_job;
        InterlockedExchange(&g_workerBusy, 1);
        if (job == 1) { __try { DoReport(g_jobEp, g_jobTid, g_jobVia); } __except (EXCEPTION_EXECUTE_HANDLER) {} }
        else if (job == 2) { __try { ShowBox(); } __except (EXCEPTION_EXECUTE_HANDLER) {} }
        InterlockedExchange(&g_workerBusy, 0);
        SetEvent(g_evJobDone);
    }
#pragma warning(suppress : 4702)
    return 0;
}

// ------------------------------------------------------------------------------------------------
// start / stop
// ------------------------------------------------------------------------------------------------
static void InstallHooks()
{
    HMODULE kb = GetModuleHandleW(L"kernelbase.dll");
    HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
    HMODULE nt = GetModuleHandleW(L"ntdll.dll");
    void* pKb = kb ? (void*)GetProcAddress(kb, "SetUnhandledExceptionFilter") : NULL;
    void* pK32 = (void*)GetProcAddress(k32, "SetUnhandledExceptionFilter");
    g_realSetUEF = (SetUEF_t)(pKb ? pKb : pK32);
    char st[400] = "";
    bool hooked = false;
    if (MH_Initialize() == MH_OK) {
        g_mhInit = true;
        bool kbHook = pKb && MH_CreateHook(pKb, (void*)Hook_SetUEF_kb, (void**)&g_origSetUEF_kb) == MH_OK && MH_QueueEnableHook(pKb) == MH_OK;
        // kernel32 export: only when it is a real function, not a jmp [import] into kernelbase
        bool k32stub = false, k32Hook = false;
        __try { const BYTE* b = (const BYTE*)pK32; if (b[0] == 0xFF && b[1] == 0x25) k32stub = true; if (b[0] == 0xE9) k32stub = true; } __except (EXCEPTION_EXECUTE_HANDLER) {}
        if (pK32 && pK32 != pKb && !k32stub) {
            k32Hook = MH_CreateHook(pK32, (void*)Hook_SetUEF_k32, (void**)&g_origSetUEF_k32) == MH_OK && MH_QueueEnableHook(pK32) == MH_OK;
        }
        void* pExit = (void*)GetProcAddress(nt, "RtlExitUserProcess");
        if (pExit && MH_CreateHook(pExit, (void*)Hook_RtlExitUserProcess, (void**)&g_origExitUser) == MH_OK) MH_QueueEnableHook(pExit);
        void* pTerm = kb ? (void*)GetProcAddress(kb, "TerminateProcess") : NULL;
        if (!pTerm) pTerm = (void*)GetProcAddress(k32, "TerminateProcess");
        if (pTerm && MH_CreateHook(pTerm, (void*)Hook_TerminateProcess, (void**)&g_origTerminate) == MH_OK) MH_QueueEnableHook(pTerm);
        if (MH_ApplyQueued() == MH_OK) {   // one thread freeze for all hooks
            if (kbHook) { hooked = true; g_realSetUEF = g_origSetUEF_kb; }
            if (k32Hook) { hooked = true; if (!kbHook) g_realSetUEF = g_origSetUEF_k32; }
        } else { g_origExitUser = NULL; g_origTerminate = NULL; }
    }
    LPTOP_LEVEL_EXCEPTION_FILTER prev = g_realSetUEF(OurFilter);
    g_next = prev == OurFilter ? NULL : prev;
    char pm[200]; if (g_next) ModuleOfAddr((void*)g_next, pm, sizeof pm); else strcpy(pm, "none");
    g_veh = AddVectoredExceptionHandler(1, OurVeh);
    _snprintf(st, sizeof st, "Crash capture: unhandled-exception filter %s (previous filter: %s) | vectored handler for fatal codes %s | exit hooks %s",
        hooked ? "installed + SetUnhandledExceptionFilter hooked" : "installed (hook FAILED, re-arm only)", pm, g_veh ? "on" : "FAILED", g_origExitUser ? "on" : "off");
    st[sizeof st - 1] = 0;
    RawWrite(st);
}

static bool OpenLogDir()
{
    wchar_t dir[MAX_PATH];
    _snwprintf(dir, MAX_PATH, L"%sIV6_Logs", g_gameDir); dir[MAX_PATH - 1] = 0;
    CreateDirectoryW(dir, NULL);
    // writable?
    wchar_t probe[MAX_PATH]; _snwprintf(probe, MAX_PATH, L"%s\\write_test_%u.tmp", dir, GetCurrentProcessId()); probe[MAX_PATH - 1] = 0;
    HANDLE t = CreateFileW(probe, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, NULL);
    if (t != INVALID_HANDLE_VALUE) {
        CloseHandle(t);
        _snwprintf(g_logDir, MAX_PATH, L"%s\\", dir); g_logDir[MAX_PATH - 1] = 0;
        strcpy(g_logDirShown, "IV6_Logs\\");
    } else {
        // read-only game folder (Program Files): use %LOCALAPPDATA%\IV6_Logs
        wchar_t la[MAX_PATH]; DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", la, MAX_PATH);
        if (!n || n >= MAX_PATH - 20) return false;
        _snwprintf(dir, MAX_PATH, L"%s\\IV6_Logs", la); dir[MAX_PATH - 1] = 0;
        CreateDirectoryW(dir, NULL);
        _snwprintf(g_logDir, MAX_PATH, L"%s\\", dir); g_logDir[MAX_PATH - 1] = 0;
        strcpy(g_logDirShown, "%LOCALAPPDATA%\\IV6_Logs\\");   // no user name in text that gets pasted publicly
    }
    return true;
}

// Windows marks every file of a downloaded ZIP as coming from the internet and .NET then refuses to load it:
// ScriptHookDotNet ends the game with 0xE0434352 some seconds after the start. Only the files of Project IV6
// lose the mark, nobody else's. This plugin is loaded first, so they are free before they are asked for.
static int g_unmarked;
static void UnmarkOwnFiles()
{
    static const wchar_t* const own[] = { L"ScriptHook.dll", L"ScriptHookDotNet.asi",
        L"scripts\\CharacterSwitch.net.dll", L"scripts\\Gunplay.net.dll", L"scripts\\VIAtms.net.dll", L"scripts\\VIBank.net.dll", L"scripts\\VIBody.net.dll",
        L"scripts\\VICityEvents.net.dll", L"scripts\\VIDrive.net.dll", L"scripts\\VIDriveCam.net.dll", L"scripts\\VIDrugs.net.dll", L"scripts\\VIExtras.net.dll",
        L"scripts\\VIFast.net.dll", L"scripts\\VIFuel.net.dll", L"scripts\\VIGarage.net.dll", L"scripts\\VIHost.net.dll", L"scripts\\VIHud.net.dll",
        L"scripts\\VIMinimap.net.dll", L"scripts\\VIModShop.net.dll", L"scripts\\VIOptions.net.dll", L"scripts\\VIPlaces.net.dll", L"scripts\\VIPolice.net.dll",
        L"scripts\\VIRadio.net.dll", L"scripts\\VIRecordedCars.net.dll", L"scripts\\VIRob.net.dll", L"scripts\\VIRyde.net.dll", L"scripts\\VISafe.net.dll",
        L"scripts\\VIScenes.net.dll", L"scripts\\VISkills.net.dll", L"scripts\\VISling.net.dll", L"scripts\\VIStreet.net.dll", L"scripts\\VITrunk.net.dll",
        L"scripts\\VIWaink.net.dll", L"scripts\\VIWinter.net.dll", L"scripts\\iFruitOS.net.dll",
    };
    wchar_t p[MAX_PATH + 64];
    for (int i = 0; i < (int)(sizeof own / sizeof *own); i++) {
        if (wcslen(g_gameDir) + wcslen(own[i]) + 20 > MAX_PATH) continue;
        wcscpy(p, g_gameDir); wcscat(p, own[i]); wcscat(p, L":Zone.Identifier");
        if (DeleteFileW(p)) g_unmarked++;
    }
}

static void Start()
{
    DWORD t0 = 0;
    QueryPerformanceFrequency(&g_qpcFreq); QueryPerformanceCounter(&g_qpcStart);
    g_mainTid = GetCurrentThreadId();
    pNtCreateFile = (NtCreateFile_t)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtCreateFile");
    g_pUnloaded = (RtlGetUnloadEventTraceEx_t)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetUnloadEventTraceEx");
    g_pGCTSL = (GCTSL_t)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetCurrentThreadStackLimits");
    g_winDirLen = (int)GetWindowsDirectoryW(g_winDir, MAX_PATH);
    if (g_winDirLen <= 0 || g_winDirLen >= MAX_PATH - 1) g_winDirLen = 0; else { g_winDir[g_winDirLen++] = L'\\'; g_winDir[g_winDirLen] = 0; }

    GetModuleFileNameW(NULL, g_exePath, MAX_PATH);
    wcscpy(g_gameDir, g_exePath);
    wchar_t* sl = wcsrchr(g_gameDir, L'\\'); if (sl) sl[1] = 0;
    GetModuleFileNameW(g_self, g_selfPath, MAX_PATH);
    UnmarkOwnFiles();
    W2U(sl ? wcsrchr(g_exePath, L'\\') + 1 : g_exePath, -1, g_exeNameA, sizeof g_exeNameA);

    // ini next to the asi (fallback: game folder)
    wchar_t ini[MAX_PATH]; wcscpy(ini, g_selfPath);
    wchar_t* s2 = wcsrchr(ini, L'\\'); if (s2) s2[1] = 0; else ini[0] = 0;
    wcscat(ini, L"IV6CrashLog.ini");
    if (!FileExistsW(ini)) GamePath(ini, L"IV6CrashLog.ini");
    int enabled = GetPrivateProfileIntW(L"IV6CrashLog", L"Enabled", 1, ini);
    g_cfgMsgBox = GetPrivateProfileIntW(L"IV6CrashLog", L"ShowMessageBox", 0, ini);
    g_cfgDump = GetPrivateProfileIntW(L"IV6CrashLog", L"WriteMinidump", 0, ini);
    g_startStep = 1;
    if (!enabled) return;
    g_startStep = 2;

    if (!OpenLogDir()) return;
    g_startStep = 3;
    InitVersionApi();
    AnalyzePrevious();

    wchar_t lp[MAX_PATH]; _snwprintf(lp, MAX_PATH, L"%ssession.log", g_logDir); lp[MAX_PATH - 1] = 0;
    g_hLog = CreateFileW(lp, FILE_APPEND_DATA | SYNCHRONIZE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (g_hLog == INVALID_HANDLE_VALUE) return;
    g_startStep = 4;
    { DWORD w; WriteFile(g_hLog, "\xEF\xBB\xBF", 3, &w, NULL); }
    g_hLogDir = CreateFileW(g_logDir, FILE_LIST_DIRECTORY | FILE_TRAVERSE | SYNCHRONIZE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
    g_hGameDir = CreateFileW(g_gameDir, FILE_LIST_DIRECTORY | FILE_TRAVERSE | SYNCHRONIZE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
    g_active = true;

    CollectEnvironment(t0);
    BeginSupport();
    g_startStep = 5;
    char cfg[300], selfA[MAX_PATH * 3]; W2U(g_selfPath, -1, selfA, sizeof selfA);
    _snprintf(cfg, sizeof cfg, "IV6CrashLog: %s | ShowMessageBox=%d WriteMinidump=%d | logs in %s", selfA, g_cfgMsgBox, g_cfgDump, g_logDirShown); cfg[sizeof cfg - 1] = 0;
    RawWrite(cfg);
    if (g_unmarked) { _snprintf(cfg, sizeof cfg, "%d Project IV6 files carried the mark of a download, removed so that .NET loads them", g_unmarked); cfg[sizeof cfg - 1] = 0; RawWrite(cfg); }
    DWORD tH = UptimeMs();
    InstallHooks();
    Logf("hooks installed in %u ms", UptimeMs() - tH);

    LdrRegisterDllNotification_t reg = (LdrRegisterDllNotification_t)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "LdrRegisterDllNotification");
    if (reg) reg(0, DllNotify, NULL, &g_ldrCookie);
    g_startStep = 6;

    g_evJob = CreateEventW(NULL, FALSE, FALSE, NULL);
    g_evJobDone = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (g_evJob && g_evJobDone) g_worker = CreateThread(NULL, 256 * 1024, Worker, NULL, 0, NULL);
    g_startStep = 7;
    Logf("IV6CrashLog ready (%u ms) - DLL loads, heartbeat and crashes are logged below", UptimeMs());
}

static void Stop(bool processExit)
{
    if (!g_active) return;
    if (processExit) {
        EndSupport((UINT)g_exitCode);
        // other threads are gone: never block on the log lock
        if (!InterlockedExchange(&g_cleanLogged, 1)) {
            char t[120]; _snprintf(t, sizeof t, "SESSION-END clean exit (process exit code %d)", (int)g_exitCode); t[sizeof t - 1] = 0;
            LogWrite(t, true);
        }
        return;
    }
    // FreeLibrary (tests): undo everything
    LogWrite("IV6CrashLog unloaded (FreeLibrary)", false);
    typedef NTSTATUS(NTAPI* Unreg_t)(PVOID);
    Unreg_t un = (Unreg_t)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "LdrUnregisterDllNotification");
    if (un && g_ldrCookie) un(g_ldrCookie);
    if (g_veh) RemoveVectoredExceptionHandler(g_veh);
    if (g_worker) TerminateThread(g_worker, 0);
    if (g_mhInit) { MH_DisableHook(MH_ALL_HOOKS); MH_Uninitialize(); }
    SetUnhandledExceptionFilter(g_next);
    if(support!=INVALID_HANDLE_VALUE){CloseHandle(support);support=INVALID_HANDLE_VALUE;}
    CloseHandle(g_hLog); g_hLog = INVALID_HANDLE_VALUE;
    g_active = false;
}

extern "C" __declspec(dllexport) DWORD IV6CL_StartState(DWORD* exc) { if (exc) *exc = g_startExc; return g_startStep; }

BOOL APIENTRY DllMain(HMODULE h, DWORD reason, LPVOID reserved)
{
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = h;
        DisableThreadLibraryCalls(h);
        __try { Start(); } __except (g_startExc = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) {}
    } else if (reason == DLL_PROCESS_DETACH) {
        __try { Stop(reserved != NULL); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    }
    return TRUE;
}
