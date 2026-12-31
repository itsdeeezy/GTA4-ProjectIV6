// crashdll.dll - access violation inside DllMain (simulates an ASI that crashes while the loader lock is held)
#include <windows.h>
extern "C" __declspec(noinline) void CrashInDllMain(int* p) { *p = 42; }
BOOL APIENTRY DllMain(HMODULE, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH) CrashInDllMain(NULL);
    return TRUE;
}
