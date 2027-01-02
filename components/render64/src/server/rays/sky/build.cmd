@echo off
cd /d "%~dp0"
set DXC="C:\Program Files (x86)\Windows Kits\10\bin\10.0.26100.0\x64\dxc.exe"
for %%i in (Single Multi SkyLight Noise Clouds Shadow Composite Night Mist) do start "" /b cmd /c "%DXC% /T cs_6_5 /HV 2021 /O3 /Qstrip_debug /Qstrip_reflect /E %%i /Vn iv6Sky%%i /Fh %%iWeather.inc SkySeason.hlsl || echo FAILED %%i"
