# Copyright (C) 2026 Itsukiii
# SPDX-License-Identifier: GPL-3.0-only
param([switch]$Ninja,[string]$MakeAppx)
$ErrorActionPreference='Stop'
Set-Location -LiteralPath $PSScriptRoot
if(!$MakeAppx){
    $sdk=Get-Command makeappx.exe -All -ErrorAction SilentlyContinue |
        Where-Object { $_.Source -match '\\x64\\' } | Select-Object -First 1
    if($sdk){ $MakeAppx=$sdk.Source }
    else {
        $MakeAppx=(Get-ChildItem "$([Environment]::GetFolderPath('ProgramFilesX86'))\Windows Kits\10\bin\*\x64\makeappx.exe" |
            Sort-Object FullName -Descending | Select-Object -First 1).FullName
    }
}
if(!$MakeAppx){throw 'Install the Windows SDK or pass -MakeAppx <path to x64 makeappx.exe>'}
$MakeAppx=(Resolve-Path -LiteralPath $MakeAppx).Path
if($MakeAppx -notmatch '\\x64\\makeappx.exe$'){throw 'Use Windows SDK x64 MakeAppx.exe'}
& "$PSScriptRoot/build.ps1" -Ninja:$Ninja
function Digest($file){
    $hash=[Security.Cryptography.SHA256]::Create()
    try { [BitConverter]::ToString($hash.ComputeHash([IO.File]::ReadAllBytes($file))).Replace('-','').ToLowerInvariant() }
    finally { $hash.Dispose() }
}
$work=(New-Item -Type Directory -Path "build/store-$([guid]::NewGuid())").FullName
$stage=(New-Item -Type Directory "$work/stage").FullName
$check="$work/check"
$manifest="$stage/AppxManifest.xml"
Copy-Item packaging/store/AppxManifest.xml.in $manifest
$xml=[xml][IO.File]::ReadAllText($manifest)
$id=$xml.Package.Identity
$version=[version]$id.Version
if($version.Major -lt 1 -or $version.Revision -ne 0 -or $id.ProcessorArchitecture -ne 'x64'){throw 'Invalid Store version or architecture'}
$package="MacroTool_" + $id.Version + "_x64.msix"
$appVersion=[regex]::Match([IO.File]::ReadAllText("$PWD/CMakeLists.txt"),'project\(MacroTool VERSION ([\d.]+)').Groups[1].Value
$dest="$PWD/dist/$appVersion-final"
$exe=Get-Item -LiteralPath "$dest/MacroTool/MacroTool.exe"
$info=$exe.VersionInfo

if($info.ProductVersion -ne $appVersion -or $info.FileVersion -ne $appVersion -or
    "$($info.FileMajorPart).$($info.FileMinorPart).$($info.FileBuildPart).$($info.FilePrivatePart)" -ne "$appVersion.0"){throw 'EXE version mismatch'}
$files=@('MacroTool.exe','LICENSE','NOTICE.txt','third_party/nlohmann/LICENSE.MIT',
    'third_party/nlohmann/Apache-2.0.txt','third_party/fluent/LICENSE','third_party/octicons/LICENSE')
Add-Type -AssemblyName System.IO.Compression.FileSystem,System.Drawing
$archive=[IO.Compression.ZipFile]::OpenRead("$dest/MacroTool-win-x64.zip")
try {
    if(Compare-Object @('MacroTool.exe') @($archive.Entries.FullName)){throw 'Unexpected portable ZIP contents'}
    foreach($file in $files){
        $target=Join-Path $stage $file
        New-Item -Type Directory -Force (Split-Path $target) | Out-Null
        if($file -eq "MacroTool.exe"){ [IO.Compression.ZipFileExtensions]::ExtractToFile($archive.GetEntry($file),$target) }
        else { Copy-Item -LiteralPath $file -Destination $target }
        $original=if($file -eq 'MacroTool.exe'){$exe.FullName}else{"$PWD/$file"}
        if((Digest $original) -ne (Digest $target)){throw "Portable ZIP mismatch: $file"}
    }
} finally { $archive.Dispose() }
& powershell.exe -NoProfile -STA -ExecutionPolicy Bypass -File tools/icons.ps1 -StoreAssets "$stage/Assets"
if($LASTEXITCODE){throw 'Store PNG generation failed'}
& $MakeAppx pack /d $stage /p "$work/$package" /o
if($LASTEXITCODE){throw 'MakeAppx validation failed'}
& $MakeAppx unpack /p "$work/$package" /d $check /o
if($LASTEXITCODE){throw 'MakeAppx unpack failed'}
$logos=@{'StoreLogo'=50;'Square44x44Logo'=44;'Square150x150Logo'=150}
foreach($logo in $logos.Keys){
    $file="Assets/$logo.png"
    $files+=$file
    $img=[Drawing.Bitmap]::new("$check/$file")
    try {
        $n=$logos[$logo]
        if($img.Width -ne $n -or $img.Height -ne $n){throw $file}
        foreach($x in 0,($n-1)){foreach($y in 0,($n-1)){if($img.GetPixel($x,$y).A -gt 10){throw 'Opaque corner'}}}
        $light=0;$dark=0
        for($x=0;$x -lt $n;$x++){for($y=0;$y -lt $n;$y++){
            $c=$img.GetPixel($x,$y)
            if($c.A -gt 240){if($c.R -gt 245){$light++}elseif($c.R -lt 100){$dark++}}
        }}
        if(!$dark -or !$light){throw "Invalid artwork: $file"}
        Write-Host "$file $n px white=$light dark=$dark"
    } finally { $img.Dispose() }
}
$files+='AppxManifest.xml'
foreach($file in $files){
    if((Digest "$stage/$file") -ne (Digest "$check/$file")){throw "MSIX mismatch: $file"}
}
$entries=[IO.Compression.ZipFile]::OpenRead("$work/$package")
try {
    $names=@($entries.Entries.FullName)
    if(Compare-Object ($files+@('AppxBlockMap.xml','[Content_Types].xml')) $names){throw "Unexpected MSIX contents: $names"}
} finally { $entries.Dispose() }
Copy-Item "$work/$package" "$dest/$package" -Force
@("Application $appVersion / Store $version x64",$id.Name,$id.Publisher,$xml.Package.Properties.PublisherDisplayName,
    "EXE SHA256 $(Digest $exe.FullName)","MSIX SHA256 $(Digest "$work/$package")",$names) |
    Tee-Object -FilePath "$work/verification.txt"
Write-Host "Validated $dest/$package. Unsigned. Evidence: $work"
