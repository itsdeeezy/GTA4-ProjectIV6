// Stand-in under the file name of FusionFix. Own code, a few KB, does nothing by itself.
// The fix of Project IV6 is plugins\IV6Fix.asi. This file takes the place of a plugins\GTAIV.EFLC.FusionFix.asi that a player had
// before: unpacked over an old installation there is then one fix in the game and not two, and a plug-in that only asks whether a
// file of this name is there goes on. It has no export of the original on purpose: whoever looks for those finds IV6Fix.asi.
#include <windows.h>
extern "C" __declspec(dllexport) int __cdecl IV6Fix_StandIn(void) { return 1; }
BOOL WINAPI Entry(HINSTANCE m, DWORD why, void*) { if (why == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(m); return TRUE; }
