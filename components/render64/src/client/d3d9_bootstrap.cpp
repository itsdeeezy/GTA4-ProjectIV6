/*
 * Copyright (c) 2022-2023, NVIDIA CORPORATION. All rights reserved.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the "Software"),
 * to deal in the Software without restriction, including without limitation
 * the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL
 * THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
 * DEALINGS IN THE SOFTWARE.
 */
#include <stdio.h>
#include <stdint.h>

#include "d3d9_lss.h"
#include <winternl.h>

#include "detours.cpp"
#include "creatwth.cpp"
#include "disasm.cpp"
#include "image.cpp"
#include "modules.cpp"

#define API_HOOK_DECL(x) decltype(x)* orig_##x = x
#define API_HOOK_DECL2(x) decltype(x)* orig_##x = nullptr
#define API_ATTACH(x) DetourAttach(&(PVOID&)orig_##x, Hooked##x)
#define API_DETACH(x) DetourDetach(&(PVOID&)orig_##x, Hooked##x)
#define GETPROC_ORIG(h, x) \
  orig_##x = reinterpret_cast<decltype(x)*>(::GetProcAddress(h, #x))

API_HOOK_DECL2(Direct3DCreate9);
API_HOOK_DECL2(Direct3DCreate9Ex);

#ifdef WITH_FULL_D3D9_HOOK
API_HOOK_DECL(D3DPERF_BeginEvent);
API_HOOK_DECL(D3DPERF_EndEvent);
API_HOOK_DECL(D3DPERF_SetMarker);
API_HOOK_DECL(D3DPERF_SetRegion);
API_HOOK_DECL(D3DPERF_QueryRepeatFrame);
API_HOOK_DECL(D3DPERF_SetOptions);
API_HOOK_DECL(D3DPERF_GetStatus);
#endif

extern bool RemixAttach(HMODULE);
extern void RemixDetach();
extern std::chrono::steady_clock::time_point gTimeStart;

static HMODULE ghSystemD3D9;
static bool gRemixAttached = false;


// IV6: without the 64-bit program the game keeps Windows' own Direct3D. Our snow archives would fill the 32-bit game's memory there, so
// their folders are left out when the game's folders are listed (FusionFix lists "update" when the game loads its archives). Nothing on
// the disk changes, the next start tries the 64-bit program again.
extern bool gRender64Failed;
extern void showRefusedText();
static decltype(::FindFirstFileExW)* orig_FindFirstFileExW = ::FindFirstFileExW;
static decltype(::FindNextFileW)* orig_FindNextFileW = ::FindNextFileW;
static bool isWinterFolder(const WIN32_FIND_DATAW& f) {
  static const wchar_t* const kNames[] = { L"iv6winter", L"0_iv6trees", L"0_iv6rink" };
  if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
    for (const wchar_t* name : kNames) {
      if (_wcsicmp(f.cFileName, name) == 0) {
        Logger::info(format_string("left out: update\\%ls", name));
        return true;
      }
    }
  }
  return false;
}
static BOOL WINAPI HookedFindNextFileW(HANDLE h, LPWIN32_FIND_DATAW f) {
  BOOL ok;
  do {
    ok = orig_FindNextFileW(h, f);
  } while (ok && isWinterFolder(*f));
  return ok;
}
static HANDLE WINAPI HookedFindFirstFileExW(LPCWSTR name, FINDEX_INFO_LEVELS level, LPVOID data, FINDEX_SEARCH_OPS op, LPVOID filter, DWORD flags) {
  const HANDLE h = orig_FindFirstFileExW(name, level, data, op, filter, flags);
  // a plain question about one folder is answered as always, only listings are cut
  if (h != INVALID_HANDLE_VALUE && name && wcschr(name, L'*') && isWinterFolder(*(WIN32_FIND_DATAW*) data) && !HookedFindNextFileW(h, (WIN32_FIND_DATAW*) data)) {
    FindClose(h);
    SetLastError(ERROR_FILE_NOT_FOUND);
    return INVALID_HANDLE_VALUE;
  }
  return h;
}
static void goOnWithoutUs() {
  static bool s_done = false;
  if (!s_done) {
    s_done = true;
    showRefusedText();
    DetourTransactionBegin();
    DetourUpdateThread(GetCurrentThread());
    DetourAttach(&(PVOID&) orig_FindFirstFileExW, HookedFindFirstFileExW);
    DetourAttach(&(PVOID&) orig_FindNextFileW, HookedFindNextFileW);
    Logger::info(format_string("The game draws as it does without our mod, without winter (hooks: %ld).", DetourTransactionCommit()));
  }
}

static HRESULT WINAPI HookedDirect3DCreate9Ex(UINT SDKVersion, IDirect3D9Ex** ppDeviceEx) {
  const HRESULT hr = gRender64Failed ? D3DERR_NOTAVAILABLE : LssDirect3DCreate9Ex(SDKVersion, ppDeviceEx);
  if (gRender64Failed) {
    goOnWithoutUs();
    return orig_Direct3DCreate9Ex(SDKVersion, ppDeviceEx);
  }
  return hr;
}

static IDirect3D9* WINAPI HookedDirect3DCreate9(UINT SDKVersion) {
  IDirect3D9* const d3d = gRender64Failed ? nullptr : LssDirect3DCreate9(SDKVersion);
  if (gRender64Failed) {
    goOnWithoutUs();
    return orig_Direct3DCreate9(SDKVersion);
  }
  return d3d;
}

// IV6: a 32-bit DXVK inside the game: FusionFix's "Vulkan" setting (vulkan.dll beside GTAIV.exe, chosen by its forwarding d3d9.dll) or a
// player's own as d3d9.dll. The game would fill its small memory there and Windows' Direct3D, where our hook sits, is never asked. So we
// stand in front of that file as well. ReShade, ENB and other wrappers stay: they ask Windows' Direct3D themselves and end at us.
static decltype(::Direct3DCreate9)* orig_dxvkCreate9 = nullptr;
static decltype(::Direct3DCreate9Ex)* orig_dxvkCreate9Ex = nullptr;
static void* gDllCookie = nullptr;

static IDirect3D9* WINAPI HookedDxvkCreate9(UINT SDKVersion) {
  IDirect3D9* const d3d = gRender64Failed ? nullptr : LssDirect3DCreate9(SDKVersion);
  if (gRender64Failed) {
    goOnWithoutUs();
    return orig_dxvkCreate9(SDKVersion);
  }
  return d3d;
}
static HRESULT WINAPI HookedDxvkCreate9Ex(UINT SDKVersion, IDirect3D9Ex** ppDeviceEx) {
  const HRESULT hr = gRender64Failed ? D3DERR_NOTAVAILABLE : LssDirect3DCreate9Ex(SDKVersion, ppDeviceEx);
  if (gRender64Failed) {
    goOnWithoutUs();
    return orig_dxvkCreate9Ex(SDKVersion, ppDeviceEx);
  }
  return hr;
}
static bool isDxvk(HMODULE module) {
  const HRSRC version = FindResourceA(module, MAKEINTRESOURCEA(1), (LPCSTR) RT_VERSION);
  const HGLOBAL loaded = version ? LoadResource(module, version) : nullptr;
  const wchar_t* const text = loaded ? (const wchar_t*) LockResource(loaded) : nullptr;
  const size_t n = text ? SizeofResource(module, version) / 2 : 0;
  for (size_t i = 0; i + 4 <= n; i++) {
    if (wmemcmp(text + i, L"DXVK", 4) == 0) {
      return true;
    }
  }
  return false;
}
static void takeOverFrom(HMODULE module) {
  if (!module || module == ghSystemD3D9 || GetProcAddress(module, "remixapi_InitializeLibrary") || !isDxvk(module)) {
    return;
  }
  orig_dxvkCreate9 = (decltype(orig_dxvkCreate9)) GetProcAddress(module, "Direct3DCreate9");
  orig_dxvkCreate9Ex = (decltype(orig_dxvkCreate9Ex)) GetProcAddress(module, "Direct3DCreate9Ex");
  if (!orig_dxvkCreate9 || !orig_dxvkCreate9Ex) {
    return;
  }
  DetourTransactionBegin();
  DetourUpdateThread(GetCurrentThread());
  DetourAttach(&(PVOID&) orig_dxvkCreate9, HookedDxvkCreate9);
  DetourAttach(&(PVOID&) orig_dxvkCreate9Ex, HookedDxvkCreate9Ex);
  char path[MAX_PATH] = {};
  GetModuleFileNameA(module, path, MAX_PATH);
  Logger::info(format_string("In front of the 32-bit DXVK %s (%ld).", path, DetourTransactionCommit()));
}
// one that is loaded after us
struct DllNote { ULONG flags; const UNICODE_STRING* fullName; const UNICODE_STRING* baseName; PVOID base; ULONG size; };
static VOID CALLBACK onDll(ULONG reason, const DllNote* note, PVOID) {
  if (reason == 1 && note->baseName) {
    const size_t n = note->baseName->Length / 2;
    if ((n == 10 && _wcsnicmp(note->baseName->Buffer, L"vulkan.dll", 10) == 0) || (n == 8 && _wcsnicmp(note->baseName->Buffer, L"d3d9.dll", 8) == 0)) {
      takeOverFrom((HMODULE) note->base);
    }
  }
}
static void watchForDxvk(bool on) {
  const HMODULE nt = GetModuleHandleA("ntdll.dll");
  if (on) {
    takeOverFrom(GetModuleHandleA("vulkan.dll"));
    takeOverFrom(GetModuleHandleA("d3d9.dll"));
    const auto add = (LONG(NTAPI*)(ULONG, PVOID, PVOID, PVOID*)) GetProcAddress(nt, "LdrRegisterDllNotification");
    if (add) {
      add(0, (PVOID) onDll, nullptr, &gDllCookie);
    }
  } else if (gDllCookie) {
    const auto off = (LONG(NTAPI*)(PVOID)) GetProcAddress(nt, "LdrUnregisterDllNotification");
    if (off) {
      off(gDllCookie);
    }
    gDllCookie = nullptr;
  }
}

#ifdef WITH_FULL_D3D9_HOOK
static int WINAPI HookedD3DPERF_BeginEvent(D3DCOLOR col, LPCWSTR wszName) {
  return 0;
}

static int WINAPI HookedD3DPERF_EndEvent(void) {
  return 0;
}

static void WINAPI HookedD3DPERF_SetMarker(D3DCOLOR col, LPCWSTR wszName) {
}

static void WINAPI HookedD3DPERF_SetRegion(D3DCOLOR col, LPCWSTR wszName) {
}

static BOOL WINAPI HookedD3DPERF_QueryRepeatFrame(void) {
  return FALSE;
}

static void WINAPI HookedD3DPERF_SetOptions(DWORD dwOptions) {
}

static DWORD WINAPI HookedD3DPERF_GetStatus(void) {
  return 0;
}
#endif

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD dwReason, LPVOID reserved) {
  (void) hinst;
  (void) reserved;

  bool InitRemixFolder(HMODULE hModule);

  if (DetourIsHelperProcess()) {
    return TRUE;
  }

  if (dwReason == DLL_PROCESS_ATTACH) {
    // IV6: this file is an .asi. With RTX Remix (its d3d9.dll is loaded, the game imports it) there is nothing to do.
    {
      const HMODULE loaded = GetModuleHandleA("d3d9.dll");
      if (loaded && loaded != hinst && GetProcAddress(loaded, "remixapi_InitializeLibrary")) {
        return TRUE;
      }
      DisableThreadLibraryCalls(hinst);
    }

    if (!InitRemixFolder(hinst)) {
      OutputDebugStringA("Fatal: Unable to initialize Remix folder...\n");
      return FALSE;
    }

    // Attempt to pull in system imports first.
    char szSystemD3D9[1024];
    GetSystemDirectoryA(szSystemD3D9, sizeof(szSystemD3D9));
    StringCchCatA(szSystemD3D9, sizeof(szSystemD3D9), "\\d3d9.dll");

    if (ghSystemD3D9 = LoadLibrary(szSystemD3D9)) {
      GETPROC_ORIG(ghSystemD3D9, Direct3DCreate9);
      GETPROC_ORIG(ghSystemD3D9, Direct3DCreate9Ex);
    } else {
      OutputDebugStringA("Fatal: system d3d9.dll cannot be loaded. Unable to attach Remix...\n");
      return FALSE;
    }

    DetourRestoreAfterWith();

    DetourTransactionBegin();
    DetourUpdateThread(GetCurrentThread());

    API_ATTACH(Direct3DCreate9Ex);
    API_ATTACH(Direct3DCreate9);
#ifdef WITH_FULL_D3D9_HOOK
    API_ATTACH(D3DPERF_BeginEvent);
    API_ATTACH(D3DPERF_EndEvent);
    API_ATTACH(D3DPERF_SetMarker);
    API_ATTACH(D3DPERF_SetRegion);
    API_ATTACH(D3DPERF_QueryRepeatFrame);
    API_ATTACH(D3DPERF_SetOptions);
    API_ATTACH(D3DPERF_GetStatus);
#endif
    const LONG error = DetourTransactionCommit();

    if (error != NO_ERROR) {
      OutputDebugStringA("Error detouring d3d9...\n");
    } else if (RemixAttach(hinst)) {
      gTimeStart = std::chrono::high_resolution_clock::now();
      gRemixAttached = true;
      watchForDxvk(true);
      return TRUE;
    }
    return FALSE;
  } else if (dwReason == DLL_PROCESS_DETACH) {
    if (!gRemixAttached) {
      return TRUE;
    }
    watchForDxvk(false);
    {
      RemixDetach();

      const auto timeEnd = std::chrono::high_resolution_clock::now();
      std::stringstream uptimeSS;
      uptimeSS << "[Uptime]: ";
      uptimeSS <<
        std::chrono::duration_cast<std::chrono::seconds>(timeEnd - gTimeStart).count();
      uptimeSS << "s";
      Logger::info(uptimeSS.str());
    }

    DetourTransactionBegin();
    DetourUpdateThread(GetCurrentThread());

    API_DETACH(Direct3DCreate9Ex);
    API_DETACH(Direct3DCreate9);
#ifdef WITH_FULL_D3D9_HOOK
    API_DETACH(D3DPERF_BeginEvent);
    API_DETACH(D3DPERF_EndEvent);
    API_DETACH(D3DPERF_SetMarker);
    API_DETACH(D3DPERF_SetRegion);
    API_DETACH(D3DPERF_QueryRepeatFrame);
    API_DETACH(D3DPERF_SetOptions);
    API_DETACH(D3DPERF_GetStatus);
#endif
    DetourTransactionCommit();
  }

  return TRUE;
}
