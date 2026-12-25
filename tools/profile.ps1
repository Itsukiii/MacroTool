# Only use with a MEASURE build and no other running MacroTool instance.
param([string]$Exe='build/measure/MacroTool.exe')
$ErrorActionPreference='Stop'
if(Get-Process -Name MacroTool -ErrorAction SilentlyContinue) { throw "MacroTool already running" }
Set-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)
Add-Type -ReferencedAssemblies System.Drawing -Path "$PSScriptRoot/verify.cs"
. "$PSScriptRoot/demo.ps1"
function SaveJson($f,$v) { [IO.File]::WriteAllText($f, (ConvertTo-Json -InputObject $v -Depth 50),[Text.UTF8Encoding]::new($false)) }
[UI]::Start((New-Item -Force -Type Directory 'build/screenshots').FullName)
$dir=(New-Item -Type Directory "build/profile-$([guid]::NewGuid())").FullName
Write-DemoLibrary $dir
Copy-Item -LiteralPath $Exe -Destination $dir
$file="$dir/settings.json"
$prefs=ConvertFrom-Json ([IO.File]::ReadAllText($file))
$prefs.ui.close='exit'
try {
 foreach($dpi in 96,120,144,192){
   $prefs.ui.page="events"
   [IO.File]::WriteAllText($file,(ConvertTo-Json $prefs -Depth 30),[Text.UTF8Encoding]::new($false))
   $si=New-Object Diagnostics.ProcessStartInfo
   $si.WorkingDirectory=$dir
   $si.FileName="$dir/MacroTool.exe"
   $si.UseShellExecute=$false
   $si.EnvironmentVariables["MT_TEST_DPI"]="$dpi"
   $proc=[Diagnostics.Process]::Start($si)
   try {
     [UI]::pid=$proc.Id
     [UI]::main=[UI]::Wait("MacroTool.Main",4000)
     if([UI]::main -eq [IntPtr]::Zero){throw 'Missing main window'}
     [UI]::Shot([UI]::main,"layout-$dpi")
     "WM_GETICON $dpi $([UI]::WindowIcons([UI]::main))"
     $null=[UI]::PostMessage([UI]::main,16,0,0)
     if(!$proc.WaitForExit(3000)){throw 'Exit failed'}
     "dpi=$dpi ms from initialization"
     Get-Content -LiteralPath "$dir/startup.txt"
   } finally { if(!$proc.HasExited){$proc.Kill();$proc.WaitForExit()} }
 }
} finally {
 $path=(Resolve-Path -LiteralPath $dir).Path
 if($path -eq $dir -and $path.StartsWith((Resolve-Path build).Path+'\profile-')){Remove-Item -LiteralPath $path -Force -Recurse}
}
