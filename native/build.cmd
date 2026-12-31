@echo off
setlocal EnableExtensions DisableDelayedExpansion
cd /d "%~dp0"
if /i not "%VSCMD_ARG_TGT_ARCH%"=="x86" (
    echo Open an x86 Native Tools Command Prompt for Visual Studio.
    exit /b 1
)
if "%~1"=="" (
    echo Usage: build.cmd "path to the full Project IV6 1.5 ZIP or released VIMinimap.asi"
    exit /b 1
)
if not defined IV6PY set "IV6PY=python"
if not exist out\obj mkdir out\obj
if errorlevel 1 exit /b 1
"%IV6PY%" -I VIMinimap\packdata.py "%~1"
if errorlevel 1 exit /b 1

set "MH=..\third_party\minhook"
set "HOOK=%MH%\src\buffer.c %MH%\src\hook.c %MH%\src\trampoline.c %MH%\src\hde\hde32.c"
set "COMMON=/nologo /O2 /MT /LD /W3 /D_CRT_SECURE_NO_WARNINGS /I%MH%\include /I..\third_party\bridge_api /Foout\obj\"
set "LINKFLAGS=/link /DLL /MACHINE:X86 /OPT:REF"
cl %COMMON% /EHa CharacterSwitch\CharacterSwitch.cpp %HOOK% /Feout\CharacterSwitch.asi %LINKFLAGS% user32.lib gdi32.lib
if errorlevel 1 exit /b 1
cl %COMMON% /EHa GunplayMirror\GunplayMirror.cpp %HOOK% /Feout\GunplayMirror.asi %LINKFLAGS%
if errorlevel 1 exit /b 1
cl /nologo /O1 /GS- /LD iFruitRT\iFruitRT.c /Foout\obj\iFruitRT.obj /Feout\iFruitRT.asi /link /DLL /MACHINE:X86 /NODEFAULTLIB /ENTRY:DllMain kernel32.lib
if errorlevel 1 exit /b 1
rc /nologo /fo out\obj\IV6CrashLog.res IV6CrashLog\src\IV6CrashLog.rc
if errorlevel 1 exit /b 1
cl %COMMON% /Oy- /EHsc /GS /std:c++17 /DNOMINMAX /D_WIN32_WINNT=0x0601 /DWIN32_LEAN_AND_MEAN IV6CrashLog\src\IV6CrashLog.cpp %HOOK% /Feout\0_IV6CrashLog.asi out\obj\IV6CrashLog.res %LINKFLAGS% /OPT:ICF /SAFESEH kernel32.lib user32.lib advapi32.lib
if errorlevel 1 exit /b 1
cl %COMMON% /bigobj /EHa /std:c++17 /DNOMINMAX VIMinimap\VIMinimap.cpp %HOOK% /Feout\obj\MinimapCode.asi %LINKFLAGS% d3d9.lib dinput8.lib dxguid.lib windowscodecs.lib ole32.lib user32.lib
if errorlevel 1 exit /b 1
"%IV6PY%" -I VIMinimap\packdata.py "%~1" out\obj\MinimapCode.asi out\VIMinimap.asi
if errorlevel 1 exit /b 1
echo Five native plugins built in native\out.
