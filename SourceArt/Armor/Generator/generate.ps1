# Run inside x64 Native Tools for Visual Studio. Python needs NumPy. Surface generation needs Node.js and sharp.
# Supply meshoptimizer v0.25 (6daea4695c48338363b08022d2fb15deaef6ac09).
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$CharacterAssets,
    [Parameter(Mandatory)][string]$MeshoptimizerDirectory,
    [Parameter(Mandatory)][string]$OutputDirectory,
    [Parameter(Mandatory)][string]$EngineDirectory,
    [string]$Python = 'python'
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path -LiteralPath $CharacterAssets).Path
$sdk = Join-Path (Resolve-Path -LiteralPath $EngineDirectory).Path 'Source/ThirdParty/FBX/2020.2'
$meshopt = Join-Path (Resolve-Path -LiteralPath $MeshoptimizerDirectory).Path 'src'
$out = [IO.Path]::GetFullPath($OutputDirectory)
$work = Join-Path ([IO.Path]::GetTempPath()) ('marevo-armor-' + [guid]::NewGuid().ToString('N'))
$data = Join-Path $work 'data'
New-Item -ItemType Directory -Force -Path $out,$data | Out-Null
$bin = Join-Path $work 'armor.exe'
$env:PATH = (Join-Path $EngineDirectory 'Binaries/Win64') + ';' + $env:PATH
$templates = [ordered]@{
    Head  = "$root/hero_tripo/SK_Cloth_T0_Head.fbx"
    Torso = "$root/armor_t1_tripo/SK_Armor_T1_Torso.fbx"
    Legs  = "$root/armor_t1_tripo/SK_Armor_T1_Legs.fbx"
}
Push-Location $work
try {
    & cl.exe /nologo /EHsc /std:c++17 /MD /DFBXSDK_SHARED "/I$sdk/include" "$PSScriptRoot/armor.cpp" "/Fe:$bin" /link "/LIBPATH:$sdk/lib/vs2017/x64/release" libfbxsdk.lib
    if ($LASTEXITCODE) { throw 'FBX SDK converter compilation failed' }
    & cl.exe /nologo /O2 /EHsc /std:c++17 /MD /LD "/I$meshopt" "$PSScriptRoot/reduce.cpp" "$meshopt/simplifier.cpp" "$meshopt/allocator.cpp" /link "/OUT:$work/reduce.dll"
    if ($LASTEXITCODE) { throw 'Mesh reducer compilation failed' }
    foreach ($template in $templates.Values) {
        $stem = [IO.Path]::GetFileNameWithoutExtension($template)
        & $bin $template dump "$data/$stem.mesh"
        if ($LASTEXITCODE) { throw "Cannot inspect $template" }
    }
    & $Python -B "$PSScriptRoot/design.py" $data $root $out
    if ($LASTEXITCODE) { throw 'Wearable construction failed' }
    foreach ($tier in 2,3) {
        $sum = 0
        foreach ($slot in $templates.Keys) {
            $name = "SK_Armor_T${tier}_${slot}"
            $file = "$out/$name.fbx"
            & $bin $templates[$slot] build "$data/$name.model" $file
            if ($LASTEXITCODE) { throw "Cannot export $name" }
            & $bin $file dump "$data/$name.export"
            if ($LASTEXITCODE) { throw "Cannot reopen $name" }
            $count = @(Select-String -LiteralPath "$data/$name.export" -Pattern '^f ').Count
            $expected = @(Select-String -LiteralPath "$data/$name.model" -Pattern '^f ').Count
            if ($count -ne $expected -or $count -eq 0) { throw "Triangle mismatch for $name" }
            $sum += $count
        }
        if ($sum -gt 1500) { throw "Tier $tier exceeds 1500 triangles" }
        Write-Output "Tier $tier exported: $sum triangles"
    }
    Write-Output "Exported wearables to $out. Round-trip dumps at $data"
} finally {
    Pop-Location
}
