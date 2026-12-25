# Copyright (C) 2026 Itsukiii
# SPDX-License-Identifier: GPL-3.0-only
param([switch]$Ninja,[switch]$NoPublish)
$ErrorActionPreference="Stop"
Set-Location -LiteralPath $PSScriptRoot
function Invoke-NativeBuildStep {
    param([string]$Tool,[string[]]$Arguments)
    & $Tool @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Tool failed ($LASTEXITCODE)" }
}
if ($Ninja) {
    $dir="build/x64"
    $generator=@("-G","Ninja","-DCMAKE_BUILD_TYPE=Release")
    $out=$dir
} else {
    $dir="build/vs2022"
    $generator=@("-G","Visual Studio 17 2022","-A","x64")
    $out="$dir/Release"
}
Invoke-NativeBuildStep cmake (@("-S",".","-B",$dir,"-DBUILD_TESTING=ON")+$generator)
Invoke-NativeBuildStep cmake @("--build",$dir,"--config","Release","--parallel","4")
Invoke-NativeBuildStep ctest @("--test-dir",$dir,"-C","Release","--output-on-failure")
if (!$NoPublish) {
    $version=([regex]::Match([IO.File]::ReadAllText("$PWD/CMakeLists.txt"),"project\(MacroTool VERSION ([\d.]+)")).Groups[1].Value
    if(!$version){throw "Missing application version"}
    $dest=Join-Path $PWD "dist/$version-final"
    New-Item -ItemType Directory -Force "$dest/MacroTool" | Out-Null
    Copy-Item -LiteralPath "$out/MacroTool.exe" -Destination "$dest/MacroTool/MacroTool.exe" -Force
    Push-Location "$dest/MacroTool"
    try { Invoke-NativeBuildStep cmake @("-E","tar","cf","$dest/MacroTool-win-x64.zip","--format=zip","--","MacroTool.exe") }
    finally { Pop-Location }
    Write-Host "Ready: $dest/MacroTool/MacroTool.exe"
}
