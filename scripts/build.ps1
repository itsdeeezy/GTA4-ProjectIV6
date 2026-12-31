param([Parameter(Mandatory=$true)][string]$ScriptHookDotNet)
$ErrorActionPreference='Stop'
$ref=(Resolve-Path -LiteralPath $ScriptHookDotNet).Path
$out=Join-Path $PSScriptRoot 'out'
New-Item -ItemType Directory -Force -Path $out | Out-Null
$compiler="$env:SystemRoot\Microsoft.NET\Framework\v4.0.30319\csc.exe"
function Build-IV6Script([string]$Module, [string[]]$Files) {
    & $compiler /nologo /optimize+ /unsafe /t:library "/r:$ref" /r:System.Core.dll /r:System.Drawing.dll /r:System.Windows.Forms.dll "/out:$out\$Module.net.dll" @Files "$PSScriptRoot\shared\Disk.cs"
    if ($LASTEXITCODE) {throw "Build failed for $Module"}
}
foreach ($file in Get-ChildItem $PSScriptRoot -Filter '*.cs') {Build-IV6Script $file.BaseName @($file.FullName)}
Build-IV6Script VIWinter (Get-ChildItem "$PSScriptRoot\VIWinter" -Filter '*.cs').FullName
Build-IV6Script VIRecordedCars (Get-ChildItem "$PSScriptRoot\RecordedCars" -Filter '*.cs').FullName
