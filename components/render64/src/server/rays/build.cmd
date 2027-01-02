@echo off
cd /d "%~dp0"
set SKY_AT=128
set DXC="C:\Program Files (x86)\Windows Kits\10\bin\10.0.26100.0\x64\dxc.exe"
%DXC% -T cs_6_5 -E gather -HV 2021 -O3 -D SKY_AT=%SKY_AT% -Vn GatherDXIL -Fh GatherDXIL.h Light.hlsl || exit /b 1
%DXC% -T cs_6_5 -E compose -HV 2021 -O3 -D SKY_AT=%SKY_AT% -Vn ComposeDXIL -Fh ComposeDXIL.h Light.hlsl || exit /b 1
%DXC% -T cs_6_5 -E soften -HV 2021 -O3 -D SKY_AT=%SKY_AT% -Vn SoftenDXIL -Fh SoftenDXIL.h Light.hlsl || exit /b 1
%DXC% -T cs_6_5 -E polish -HV 2021 -O3 -D SKY_AT=%SKY_AT% -Vn PolishDXIL -Fh PolishDXIL.h Light.hlsl || exit /b 1
%DXC% -T cs_6_5 -E water -HV 2021 -O3 -D SKY_AT=%SKY_AT% -Vn WaterDXIL -Fh WaterDXIL.h Light.hlsl || exit /b 1
%DXC% -T cs_6_5 -E drift -HV 2021 -O3 -Vn DriftDXIL -Fh DriftDXIL.h Drift.hlsl || exit /b 1
%DXC% -T cs_6_5 -E fallen -HV 2021 -O3 -Vn FallenDXIL -Fh FallenDXIL.h Drift.hlsl || exit /b 1
