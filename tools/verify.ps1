# Run in a separate PowerShell process on an isolated Windows test desktop.
param([string]$Exe="build/x64/MacroTool.exe",[switch]$SkipMetrics,[switch]$Record)
$ErrorActionPreference="Stop"
if(Get-Process -Name MacroTool -ErrorAction SilentlyContinue) { throw "MacroTool already running" }
Set-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)
$exePath=(Resolve-Path -LiteralPath $Exe).Path
$dst=(New-Item -Type Directory -Force docs/native).FullName
Add-Type -ReferencedAssemblies System.Drawing -Path "$PSScriptRoot/verify.cs"
[UI]::Start($dst)
$root=(New-Item -Type Directory -Force build).FullName
$tmp=New-Item -ItemType Directory -Path (Join-Path $root ("原生 验证 "+[guid]::NewGuid()))
$primary=Join-Path $tmp.FullName "主 实例"
$second=Join-Path $tmp.FullName "副本"
$enc=[Text.UTF8Encoding]::new($false)
function SaveJson($f,$v) { [IO.File]::WriteAllText($f, (ConvertTo-Json -InputObject $v -Depth 50),$enc) }
function ReadJson($f) { ConvertFrom-Json ([IO.File]::ReadAllText($f)) }
function Require($ok,$title) { if (!$ok){throw $title} }
function Wait-Document($path,$field,$expected) {
 $timer=[Diagnostics.Stopwatch]::StartNew()
 do {
   $data=ReadJson $path
   if ($data.$field.Count -eq $expected) { return $data }
   Start-Sleep -Milliseconds 40
 } while($timer.ElapsedMilliseconds -lt 3000)
 throw "expected $expected $field, found $($data.$field.Count)"
}
function Launch($dir) {
 $si=New-Object System.Diagnostics.ProcessStartInfo
 $si.FileName=Join-Path $dir "MacroTool.exe"
 $si.UseShellExecute=$false
 $si.WorkingDirectory=$dir
 $si.EnvironmentVariables["PATH"]="$env:SystemRoot\System32"
 [Diagnostics.Process]::Start($si)
}
function StartCheck {
 $watch=[Diagnostics.Stopwatch]::StartNew()
 $script:proc=Launch $primary
 [UI]::pid=$proc.Id
 [UI]::main=[UI]::Wait("MacroTool.Main",5000)
 Require ([UI]::main -ne [IntPtr]::Zero) ("main not shown "+[UI]::Title([UI]::Find('#32770')))
 $null=[UI]::Sync([UI]::main,0,0)
 $script:ms=[Math]::Round($watch.Elapsed.TotalMilliseconds,2)
 Start-Sleep -Milliseconds 200
}
function Post($m,$l=0) { $null=[UI]::PostMessage([UI]::main,$m,1,$l) }
function CloseCheck {
 Post 16
 Require ($proc.WaitForExit(3000) -and $proc.ExitCode -eq 0) "exit failed"
}
function Dialog {
 $d=[UI]::Wait('#32770',1500)
 Require ($d -ne [IntPtr]::Zero) "missing dialog"
 $d
}
function Activate($dir=$second) {
 $child=Launch $dir
 try { Require ($child.WaitForExit(2500) -and $child.ExitCode -eq 0) "activation subprocess" }
 finally { if (!$child.HasExited) { $child.Kill(); $child.WaitForExit() } }
 Start-Sleep -Milliseconds 200
 Require (@(Get-ChildItem -LiteralPath $second).Count -eq 1) "secondary wrote data"
 Require (![UI]::IsIconic([UI]::main) -and [UI]::Find("MacroTool.Main") -eq [UI]::main) "not restored"
}
try {
 foreach($dir in $primary,$second) {
   New-Item -Type Directory -Path $dir | Out-Null
   Copy-Item -LiteralPath $exePath -Destination (Join-Path $dir "MacroTool.exe")
 }
 $prefs=Join-Path $primary "settings.json"
 StartCheck
 Require (Test-Path $prefs) "missing settings"
 Post 16
 $d=Dialog
 [UI]::Shot($d,"close")
 $null=[UI]::PostMessage($d,16,0,0)
 Start-Sleep -Milliseconds 200
 Require ($null -eq (ReadJson $prefs).ui.close) "cancel changed preference"
 Post 16
 $d=Dialog
 [UI]::Button($d,22)
 [UI]::Button($d,21)
 Require ($proc.WaitForExit(3000)) "remember exit"
 Require ((ReadJson $prefs).ui.close -eq "exit") "not remembered"
 "fresh launch and remembered exit OK"
 Copy-Item examples/* $primary -Recurse -Force
 $p=ReadJson $prefs
 $p.ui | Add-Member -NotePropertyMembers @{close=$null;auto_record=$false;auto_play=$false} -Force
 SaveJson $prefs $p
 StartCheck
 "DPI $([UI]::Dpi())"
 [UI]::Resize(1198,780)
 [UI]::Shot([UI]::main,"events")
 [UI]::PinTest()
 "pin x20 and hit tests OK"
 [UI]::Click(155,60)
 [UI]::Shot([UI]::main,"groups")
 [UI]::Resize(903,460)
 [UI]::Shot([UI]::main,"small")
 [UI]::Click(-161,20)
 $d=Dialog
 [UI]::Shot($d,"settings")
 Activate $primary
 Require ((Dialog) -eq $d) "duplicate dialog"
 [UI]::Button($d,15)
 [UI]::Button($d,1)
 Require ((ReadJson $prefs).ui.auto_record) "settings not saved"
 [UI]::Click(-68,20)
 Require ([UI]::IsIconic([UI]::main)) "minimize"
 Activate
 Post 16
 [UI]::Button((Dialog),21)
 Require ($proc.WaitForExit(3000)) "unchecked exit"
 Require ($null -eq (ReadJson $prefs).ui.close) "unchecked persisted"
 $p.ui.close='exit'
 "cross-directory activation OK"
 if (!$SkipMetrics) {
   foreach($keys in $false,$true) {
     if ($keys) { $p.hotkeys.play=@(3,121); $p.hotkeys.record=@(3,120) }
     SaveJson $prefs $p
     foreach($i in 1..6) {
       StartCheck
       Require ([UI]::Find("#32770") -eq [IntPtr]::Zero) "unexpected startup warning"
       $proc.Refresh()
       "keys=$keys, ms=$ms, workingSetMiB=$([Math]::Round($proc.WorkingSet64/1MB,2)), privateMiB=$([Math]::Round($proc.PrivateMemorySize64/1MB,2))"
       CloseCheck
     }
   }
 }
 $p=ReadJson (Resolve-Path examples/settings.json).Path
 $p.ui | Add-Member -NotePropertyMembers @{close='exit';auto_record=$false;auto_play=$false} -Force
 SaveJson $prefs $p
 StartCheck
 [UI]::Resize(1198,780)
 [UI]::Click(-210,193)
 $d=Dialog
 [UI]::Edit($d,23,"-40")
 [UI]::Edit($d,24,"88")
 [UI]::Shot($d,"add")
 [UI]::Button($d,1)
 [UI]::Click(-55,154)
 $macro=Wait-Document "$primary/config/macros/101.json" actions 6
 Require ($macro.actions.Count -eq 6 -and $macro.actions[1].duration_us -eq 100000 -and $macro.actions[4].duration_us -eq 50000 -and $macro.actions[3].x -eq -40) "add click"
 [UI]::Shot([UI]::main,"added")
 [UI]::Click(-42,269)
 [UI]::Click(-55,154)
 Require ((Wait-Document "$primary/config/macros/101.json" actions 3).actions.Count -eq 3) "delete merged click"
 [UI]::Click(155,60)
 [UI]::Click(-100,115)
 $d=Dialog
 [UI]::Shot($d,"pause")
 [UI]::Button($d,1)
 [UI]::Click(-55,154)
 Require ((Wait-Document "$primary/config/chains/1.json" steps 7).steps.Count -eq 7) "insert pause"
 CloseCheck
 "event and group editing OK"
 $p.ui.floating=$false
 foreach($file in Get-ChildItem "$primary/config/macros/*.json") {
   $event=ReadJson $file.FullName
   $event.actions=@(@{type="wait";duration_us=60000000})
   SaveJson $file.FullName $event
 }
 foreach($ar in $false,$true) {
   foreach($ap in $false,$true) {
     $p.ui.auto_record=$ar
     $p.ui.auto_play=$ap
     $p.ui.floating=($ar -ne $ap)
     SaveJson $prefs $p
     StartCheck
     [UI]::Resize(1198,780)
     foreach($test in "执行中","录制中") {
       if ($test -eq "录制中") {
         if (!$Record) {continue}
         $expect=$ar
         [UI]::Click(710,115)
       } else {
         $expect=$ap
         [UI]::Click(300,-32)
       }
       Start-Sleep -Milliseconds 220
       Require ([UI]::Title([UI]::main) -like "*$test") "state $test"
       Require ([UI]::IsIconic([UI]::main) -eq $expect) "minimized $test"
       $bar=[UI]::Find("MacroTool.Bar")
       Require (($bar -ne [IntPtr]::Zero) -eq $p.ui.floating) "floating"
       if ($ar -and $ap) {
         Activate
         Require ([UI]::Title([UI]::main) -like "*$test") "task interrupted by activation"
         if ($test -eq "录制中") { [UI]::Click(710,115) } else { [UI]::Click(300,-32) }
       } elseif ($bar -ne [IntPtr]::Zero) {
         $null=[UI]::PostMessage($bar,16,0,0)
       } else { Post 0x802A }
       Start-Sleep -Milliseconds 300
       Require (![UI]::IsIconic([UI]::main) -and [UI]::Title([UI]::main) -eq "MacroTool") "restore $test"
       "ar=$ar ap=$ap $test OK"
     }
     CloseCheck
   }
 }
 $p.ui.page="chains"
 SaveJson $prefs $p
 StartCheck
 [UI]::Click(300,-32)
 Start-Sleep -Milliseconds 250
 Require ([UI]::Title([UI]::main) -like "*执行中" -and [UI]::IsIconic([UI]::main)) "group execution"
 Activate
 [UI]::Click(-68,20)
 Post 0x802A
 Start-Sleep -Milliseconds 300
 Require ([UI]::Title([UI]::main) -eq "MacroTool" -and [UI]::IsIconic([UI]::main)) "manual minimize"
 Activate
 [UI]::Click(300,-32)
 Start-Sleep -Milliseconds 250
 Require ([UI]::Title([UI]::main) -like "*执行中") "group running"
 CloseCheck
 "group manual minimize, exit during playback OK"
 $a=Launch $primary
 $b=Launch $second
 try {
   Start-Sleep -Milliseconds 1000
   Require ($a.HasExited -xor $b.HasExited) "concurrent launch"
   if($b.HasExited){ $script:proc=$a } else { $script:proc=$b }
   [UI]::pid=$proc.Id
   [UI]::main=[UI]::Wait("MacroTool.Main",2000)
   Require ([UI]::main -ne [IntPtr]::Zero) "race primary missing"
   $proc.Kill()
   $proc.WaitForExit()
 } finally {
   foreach($child in $a,$b){ if(!$child.HasExited){ $child.Kill(); $child.WaitForExit() } }
 }
 "concurrent launch OK"
 $p.ui.close=$null
 SaveJson $prefs $p
 StartCheck
 Post 0x8004 0x205
 $menu=[UI]::Wait("#32768",1200)
 if ($menu -ne [IntPtr]::Zero) { [UI]::Shot($menu,"tray") } else { "menu unavailable" }
 Post 31
 Start-Sleep -Milliseconds 200
 Post 16
 [UI]::Button((Dialog),20)
 Start-Sleep -Milliseconds 200
 if([UI]::Find("MacroTool.Main") -eq [IntPtr]::Zero) {
   Post 0x8004 0x203
   Require ([UI]::Wait("MacroTool.Main",2000) -eq [UI]::main) "tray restore"
   "tray hide/restore OK"
 } else {
   $d=Dialog
   "tray unavailable, dialog $([UI]::Title($d))"
   $null=[UI]::PostMessage($d,16,0,0)
   Start-Sleep -Milliseconds 300
   Require ([UI]::Find("#32770") -eq [IntPtr]::Zero) "tray warning did not close"
   [UI]::Click(-68,20)
   Post 0x8004 0x203
   Start-Sleep -Milliseconds 300
   Require (![UI]::IsIconic([UI]::main)) "simulated tray double click"
 }
 Post 16
 [UI]::Button((Dialog),21)
 Require ($proc.WaitForExit(3000)) "tray test exit"
} finally {
 if($proc -and !$proc.HasExited) { $proc.Kill(); $proc.WaitForExit() }
 $where=(Resolve-Path -LiteralPath $tmp.FullName).Path
 if($where -eq $tmp.FullName -and $where.StartsWith($root)) { Remove-Item -LiteralPath $where -Recurse -Force }
}
