# Builds LivingWater.asi (Release, x86) with the installed Visual Studio / Build Tools.
# usage: powershell -ExecutionPolicy Bypass -File build.ps1   ->   build\LivingWater.asi
$ErrorActionPreference = 'Stop'
(Get-Process -Id $PID).PriorityClass = 'BelowNormal'
$root = $PSScriptRoot

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) { throw "vswhere.exe not found: install Visual Studio or the Build Tools (C++ workload)" }
$vs = & $vswhere -latest -prerelease -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { $vs = & $vswhere -latest -prerelease -products * -property installationPath }
$vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvarsall.bat'
if (-not (Test-Path $vcvars)) { throw "vcvarsall.bat not found under $vs" }
"Visual Studio: $vs"

$out = Join-Path $root 'build'
$obj = Join-Path $out 'obj'
New-Item -ItemType Directory -Force $obj | Out-Null
Remove-Item "$obj\*.obj" -ErrorAction SilentlyContinue

$mh = Join-Path $root 'deps\minhook'
$mhSrc = @('src\buffer.c', 'src\hook.c', 'src\trampoline.c', 'src\hde\hde32.c') | ForEach-Object { '"' + (Join-Path $mh $_) + '"' }
$ourSrc = Get-ChildItem (Join-Path $root 'src') -Filter *.cpp | ForEach-Object { '"' + $_.FullName + '"' }

$common = '/nologo /c /O2 /MT /GS /Gy /Zi /DNDEBUG /DWIN32 /D_WINDOWS /DNOMINMAX /DWIN32_LEAN_AND_MEAN /D_CRT_SECURE_NO_WARNINGS'
$ccMinHook = "cl $common /W3 /Fo`"$obj\\`" /Fd`"$obj\minhook.pdb`" $($mhSrc -join ' ')"
$ccOurs = "cl $common /std:c++20 /EHsc /permissive- /W4 /WX /utf-8 /I`"$mh\include`" /I`"$root\deps\pocketfft`" /Fo`"$obj\\`" /Fd`"$obj\livingwater.pdb`" $($ourSrc -join ' ')"
$link = "link /nologo /DLL /OPT:REF /OPT:ICF /DEBUG /OUT:`"$out\LivingWater.asi`" /PDB:`"$out\LivingWater.pdb`" /IMPLIB:`"$obj\LivingWater.lib`" `"$obj\*.obj`" kernel32.lib psapi.lib"

$env:PATH = (Split-Path $vswhere) + ';' + $env:PATH   # vcvarsall calls vswhere itself
$cmd = "call `"$vcvars`" x86 >nul && $ccMinHook && $ccOurs && $link"
cmd /c $cmd
if ($LASTEXITCODE -ne 0) { throw "build failed ($LASTEXITCODE)" }

Copy-Item (Join-Path $root 'LivingWater.ini') $out -Force
Copy-Item (Join-Path $root 'LivingWater.city') $out -Force
Get-Item "$out\LivingWater.asi" | Select-Object FullName, Length, LastWriteTime
