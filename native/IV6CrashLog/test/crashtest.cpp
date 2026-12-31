// crashtest.exe <mode> - loads 0_IV6CrashLog.asi like the ASI loader does, then crashes on purpose.
// Modes: clean av avread so ff ffraise cxx chain dllmain thread term term3 exit3 unloaded
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdexcept>

static void Out(const char* s) { printf("%s\n", s); fflush(stdout); }

static void ChainLog(const char* s)
{
    HANDLE h = CreateFileA("chain.txt", FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, 0, NULL);
    if (h != INVALID_HANDLE_VALUE) { DWORD w; WriteFile(h, s, (DWORD)strlen(s), &w, NULL); WriteFile(h, "\r\n", 2, &w, NULL); CloseHandle(h); }
}

static LPTOP_LEVEL_EXCEPTION_FILTER g_prevB;
static LONG WINAPI FilterA(EXCEPTION_POINTERS*) { ChainLog("FilterA (set BEFORE the asi loaded) called"); return EXCEPTION_EXECUTE_HANDLER; }
static LONG WINAPI FilterB(EXCEPTION_POINTERS* ep)
{
    char t[200]; sprintf(t, "FilterB (set AFTER the asi loaded) called, prev returned to it = %s", g_prevB == FilterA ? "FilterA" : g_prevB ? "other" : "NULL");
    ChainLog(t);
    return g_prevB ? g_prevB(ep) : EXCEPTION_EXECUTE_HANDLER;
}

extern "C" __declspec(noinline) void CrashWrite(int* p) { *p = 0x1234; }
extern "C" __declspec(noinline) int CrashRead(volatile int* p) { return *p; }
extern "C" __declspec(noinline) void Level3(int mode)
{
    volatile int pad[4] = { mode, 2, 3, 4 };
    if (mode == 1) CrashWrite(NULL);
    else CrashRead((volatile int*)0x10);
    (void)pad;
}
extern "C" __declspec(noinline) void Level2(int mode) { volatile int x = mode; Level3(x); }
extern "C" __declspec(noinline) void Level1(int mode) { volatile int x = mode; Level2(x); }

#pragma warning(disable : 4717)
extern "C" __declspec(noinline) int Recurse(int n)
{
    volatile char buf[2048];
    buf[0] = (char)n; buf[2047] = (char)n;
    return Recurse(n + 1) + buf[n & 2047];
}

__declspec(noinline) void ThrowIt() { throw std::runtime_error("IV6 test exception from ThrowIt"); }
extern "C" __declspec(noinline) void FastFailIt() { __fastfail(7); }
extern "C" __declspec(noinline) void RaiseGs() { RaiseException(0xC0000409, EXCEPTION_NONCONTINUABLE, 0, NULL); }

static DWORD WINAPI CrashThread(void*) { Level1(1); return 0; }

int main(int argc, char** argv)
{
    const char* mode = argc > 1 ? argv[1] : "clean";
    // no WER dialog in tests (the crash report still runs: the top-level filter is called first)
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    typedef HRESULT(WINAPI* WSF)(DWORD);
    WSF wsf = (WSF)GetProcAddress(GetModuleHandleA("kernel32.dll"), "WerSetFlags");
    if (wsf) wsf(0x20 /*WER_FAULT_REPORTING_NO_UI*/);

    if (!strcmp(mode, "chain")) SetUnhandledExceptionFilter(FilterA);

    HMODULE asi = LoadLibraryA("0_IV6CrashLog.asi");
    printf("mode=%s asi=%p\n", mode, asi); fflush(stdout);
    if (!asi) return 2;
    typedef DWORD(*SS)(DWORD*); SS ss = (SS)GetProcAddress(asi, "IV6CL_StartState");
    if (ss) { DWORD ex = 0; DWORD st = ss(&ex); printf("asi start state=%lu exc=0x%08lX\n", st, ex); fflush(stdout); }

    if (!strcmp(mode, "chain")) g_prevB = SetUnhandledExceptionFilter(FilterB);

    // some loads for the session log
    LoadLibraryA("winmm.dll");
    LoadLibraryA("dsound.dll");
    LoadLibraryA("xinput1_4.dll");
    CopyFileA("sample.txt","VIMinimap\\VIMinimap.log",FALSE);
    Sleep(1650);

    if (!strcmp(mode, "clean")) { Out("clean return from main"); return 0; }
    if (!strcmp(mode, "av")) { Out("AV write in Level1>Level2>Level3>CrashWrite"); Level1(1); }
    if (!strcmp(mode, "avread")) { Out("AV read"); Level1(2); }
    if (!strcmp(mode, "chain")) { Out("AV with two foreign filters"); Level1(1); }
    if (!strcmp(mode, "so")) { Out("stack overflow"); Recurse(0); }
    if (!strcmp(mode, "ff")) { Out("__fastfail(7)"); FastFailIt(); }
    if (!strcmp(mode, "ffraise")) { Out("RaiseException 0xC0000409"); RaiseGs(); }
    if (!strcmp(mode, "cxx")) { Out("unhandled C++ throw"); ThrowIt(); }
    if (!strcmp(mode, "dllmain")) { Out("crash in a DllMain (loader lock held)"); HMODULE h = LoadLibraryA("crashdll.dll"); printf("LoadLibrary(crashdll) returned %p err %lu\n", h, GetLastError()); fflush(stdout); }
    if (!strcmp(mode, "thread")) { Out("AV on a second thread"); HANDLE t = CreateThread(NULL, 0, CrashThread, NULL, 0, NULL); WaitForSingleObject(t, INFINITE); }
    if (!strcmp(mode, "crtparam")) {
        // what an old (VS2005/2008) CRT does on an invalid parameter: drop the filter, call the UEF directly
        Out("old-CRT invalid parameter path: SetUnhandledExceptionFilter(NULL) + UnhandledExceptionFilter(0xC0000417)");
        EXCEPTION_RECORD er = {}; CONTEXT ctx = {}; ctx.ContextFlags = CONTEXT_FULL; RtlCaptureContext(&ctx);
        er.ExceptionCode = 0xC0000417; er.ExceptionAddress = (PVOID)ctx.Eip;
        EXCEPTION_POINTERS ep = { &er, &ctx };
        SetUnhandledExceptionFilter(NULL);
        UnhandledExceptionFilter(&ep);
        TerminateProcess(GetCurrentProcess(), 0xC0000417);
    }
    if (!strcmp(mode, "unloaded")) {                                     // calls into a DLL that was freed: the report has to name it
        Out("call into an unloaded DLL"); HMODULE h = LoadLibraryA("glu32.dll"); FARPROC f = h ? GetProcAddress(h, "gluGetString") : NULL;
        if (h) while (GetModuleHandleA("glu32.dll")) FreeLibrary(h);
        printf("glu32 %p, function %p\n", h, f); fflush(stdout); ((void(WINAPI*)(DWORD))f)(0);
    }
    if (!strcmp(mode, "term")) { Out("TerminateProcess(self, 0)"); TerminateProcess(GetCurrentProcess(), 0); }
    if (!strcmp(mode, "term3")) { Out("TerminateProcess(self, 3)"); TerminateProcess(GetCurrentProcess(), 3); }
    if (!strcmp(mode, "exit3")) { Out("ExitProcess(3)"); ExitProcess(3); }
    Out("still alive at the end of main");
    return 1;
}
