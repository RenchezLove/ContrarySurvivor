# Run in a Visual Studio Developer PowerShell (x64), with NumPy in Python.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$BaseFbxDirectory,
    [Parameter(Mandatory)][string]$OutputDirectory,
    [Parameter(Mandatory)][string]$EngineDirectory,
    [string]$Python = 'python'
)
$ErrorActionPreference = 'Stop'
$base = (Resolve-Path -LiteralPath $BaseFbxDirectory).Path
$out = [IO.Path]::GetFullPath($OutputDirectory)
if ($base -eq $out) { throw 'Choose a different output folder to protect the base FBXs.' }
New-Item -ItemType Directory -Force -Path $out | Out-Null
$work = Join-Path ([IO.Path]::GetTempPath()) ('marevo-armor-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $work | Out-Null
$sdk = Join-Path $EngineDirectory 'Source/ThirdParty/FBX/2020.2'
$bin = Join-Path $work 'armor.exe'
$env:PATH = (Join-Path $EngineDirectory 'Binaries/Win64') + ';' + $env:PATH
Push-Location $work
try {
    & cl.exe /nologo /EHsc /std:c++17 /MD /DFBXSDK_SHARED "/I$sdk/include" "$PSScriptRoot/armor.cpp" "/Fe:$bin" /link "/LIBPATH:$sdk/lib/vs2017/x64/release" libfbxsdk.lib
    if ($LASTEXITCODE) { throw 'FBX SDK converter compilation failed' }
    $models = @(foreach ($tier in 'T2','T3') { foreach ($slot in 'Head','Torso','Legs') { "SK_Armor_${tier}_${slot}" } })
    foreach ($name in $models) {
        & $bin "$base/$name.fbx" dump "$work/$name.base"
        if ($LASTEXITCODE) { throw "Cannot inspect $name" }
    }
    & $Python "$PSScriptRoot/design.py" $work
    if ($LASTEXITCODE) { throw 'Panel generation failed' }
    foreach ($name in $models) {
        & $bin "$base/$name.fbx" merge "$work/$name.add" "$out/$name.fbx"
        if ($LASTEXITCODE) { throw "Cannot export $name" }
    }
} finally {
    Pop-Location
}
