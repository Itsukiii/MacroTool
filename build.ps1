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
    New-Item -ItemType Directory -Force dist/MacroTool,dist/diagnostics | Out-Null
    Copy-Item -LiteralPath "$out/MacroTool.exe" -Destination dist/MacroTool/MacroTool.exe -Force
    Copy-Item -LiteralPath "$out/pointer_probe.exe" -Destination dist/diagnostics/pointer_probe.exe -Force
    $zip=Join-Path $PWD "dist/MacroTool-win-x64.zip"
    Push-Location $out
    try { Invoke-NativeBuildStep cmake @("-E","tar","cf",$zip,"--format=zip","--","MacroTool.exe") }
    finally { Pop-Location }
    Write-Host "Ready: dist/MacroTool/MacroTool.exe"
}
