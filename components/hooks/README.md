# IV6 1.5 script integration

The source here covers the components below for GTA IV Complete Edition 1.2.0.59 on Windows x86. The 1.5 package was checked against the corresponding local build outputs by SHA-256. Those checks identify the build folders. A fresh build may produce different bytes.

| Source | Output | Purpose |
| --- | --- | --- |
| `hook/` | `0_IV6ScriptHook.asi` | IV6 compatibility helper for Aru's unmodified ScriptHook 0.5.1. |
| `store/` | `0_IV6Store.asi` | Redirects denied IV6 settings and state writes to `%LOCALAPPDATA%\ProjectIV6\VirtualStore`. Back that folder up along with your scripts and saves. |
| `standin/` | `GTAIV.EFLC.FusionFix.asi` | Small IV6 compatibility placeholder for Standard only. The actual Standard fix is `IV6Fix.asi`. Keep the RTX package's own FusionFix when using RTX. |
| `shdn/ScriptHookDotNet/` | `ScriptHookDotNet.asi` | IV6's modified 1.7.2.1 C++/CLI assembly, based on HazardX's project and the Priler fork with contributions from Tomasak. |

## Native builds

Use the x86 Native Tools Command Prompt for Visual Studio with Desktop development with C++ and the Windows SDK installed. Start in this directory with a fresh local output directory. Do not build inside the game folder.

```bat
mkdir out
set "MH=..\..\third_party\minhook"
rc /nologo /fo out\hook.res hook\hook.rc
cl /nologo /std:c++20 /O2 /Oi /GS /MT /W4 /utf-8 /Foout\ hook\hook.cpp out\hook.res /LD /Feout\0_IV6ScriptHook.asi /link /DYNAMICBASE /NXCOMPAT /IMPLIB:out\hook.lib user32.lib
cl /nologo /O2 /MT /LD /EHsc /W3 /std:c++17 /D_CRT_SECURE_NO_WARNINGS /DUNICODE /I"%MH%\include" store\IV6Store.cpp "%MH%\src\buffer.c" "%MH%\src\hook.c" "%MH%\src\trampoline.c" "%MH%\src\hde\hde32.c" /Foout\ /Feout\0_IV6Store.asi /link /DLL /IMPLIB:out\store.lib user32.lib
rc /nologo /fo out\standin.res standin\standin.rc
cl /nologo /O1 /GS- /W4 /utf-8 /Foout\ standin\standin.cpp out\standin.res /LD /Feout\GTAIV.EFLC.FusionFix.asi /link /NODEFAULTLIB /ENTRY:Entry /DYNAMICBASE /NXCOMPAT /IMPLIB:out\standin.lib kernel32.lib
```

## Managed build prerequisites

The managed component requires the C++/CLI toolset, .NET Framework 4.8 developer pack, x86 legacy DirectX 9 SDK headers and D3DX9 import library, and a compatible ScriptHook 0.5.1 SDK and x86 import library. Supply those dependencies separately in a disposable local build tree. The relative includes expect the ScriptHook headers under `shdn/ScriptHook/` alongside `shdn/ScriptHookDotNet/`. Keep the SDK, libraries, compiled output and debug data out of commits.

Build the included `.cpp` files under `shdn/ScriptHookDotNet/` as a Win32 C++/CLI dynamic library using `/clr /EHa /O2 /MD` and definitions `WIN32 NDEBUG _WINDOWS _USRDLL _WINDLL _SHDN UNICODE _UNICODE`. Reference System, System.Core, System.Drawing, System.Windows.Forms, System.Design, Microsoft.CSharp and System.Dynamic. Compile `iv6version.rc` with the Windows resource compiler. Link the resource and object files with x86 ScriptHook, D3DX9, mscoree and user32 import libraries. Name the resulting managed DLL `ScriptHookDotNet.asi`.

The tree contains the translation units used in the IV6 build. Unused samples, test utilities, SDK directories, proprietary import libraries and private build-machine configuration are excluded. A commented local path was removed from `Main.cpp`. This source snapshot does not supply Aru's ScriptHook runtime source. Use the unchanged runtime from the official IV6 package.

## Notices

- [ScriptHookDotNet notice](shdn/LICENSE.txt) and [SlimDX notice](shdn/LICENSE-SlimDX.txt) cover the respective MIT-licensed portions.
- The four Scripting and nScripting binding headers carry Aru's redistribution notice and identify Hazard's adaptations. Preserve these notices. [Aru's ScriptHook terms](shdn/LICENSE-ScriptHook.txt) apply to the separate SDK and runtime.
- The store uses [MinHook](../../third_party/minhook/LICENSE.txt). See the [IV6 package notices](../../docs/LICENSES.txt) for other components.
