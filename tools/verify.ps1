# Run in a separate PowerShell process on an isolated Windows test desktop.
param([string]$Exe="build/x64/MacroTool.exe",[switch]$ClickOnly,[switch]$TriggerOnly,[switch]$PickerOnly,[switch]$SkipMetrics,[switch]$Record,[switch]$MixedOnly,[switch]$GeometryOnly,[switch]$ScreensOnly,[string]$UnpackedExe)
$ErrorActionPreference="Stop"
if(Get-Process -Name MacroTool -ErrorAction SilentlyContinue) { throw "MacroTool already running" }
Set-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)
$exePath=(Resolve-Path -LiteralPath $Exe).Path
$dst=(New-Item -Type Directory -Force build/screenshots).FullName
Add-Type -ReferencedAssemblies System.Drawing -Path "$PSScriptRoot/verify.cs"
[UI]::Start($dst)
. "$PSScriptRoot/demo.ps1"
$root=(New-Item -Type Directory -Force build).FullName
$tmp=New-Item -ItemType Directory -Path (Join-Path $root ("原生 验证 "+[guid]::NewGuid()))
$primary=Join-Path $tmp.FullName "主 实例"
$second=Join-Path $tmp.FullName "副本"
$enc=[Text.UTF8Encoding]::new($false)
function SaveJson($f,$v) { [IO.File]::WriteAllText($f, (ConvertTo-Json -InputObject $v -Depth 50),$enc) }
function ReadJson($f) {
 for($i=0;;$i++){
   try { return ConvertFrom-Json ([IO.File]::ReadAllText($f)) }
   catch [IO.IOException] { if($i -ge 15){throw};Start-Sleep -Milliseconds 20 }
 }
}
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
function StartCheck($dir=$primary) {
 $watch=[Diagnostics.Stopwatch]::StartNew()
 $script:proc=Launch $dir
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
function Wait-Successor($directory) {
 $old=$proc.Id
 $file=Join-Path $directory 'MacroTool.exe'
 $deadline=[DateTime]::UtcNow.AddSeconds(8)
 do {
   $children=@(Get-Process MacroTool -ErrorAction SilentlyContinue|Where-Object {$_.Path -eq $file -and $_.Id -ne $old})
   if($children.Count -eq 1){break}
   Start-Sleep -Milliseconds 50
 }while([DateTime]::UtcNow -lt $deadline)
 Require ($children.Count -eq 1) 'expected one restart'
 $script:proc=$children[0];$null=$proc.Handle;[UI]::pid=$proc.Id
 [UI]::main=[UI]::Wait("MacroTool.Main",5000)
 Require ([UI]::main -ne [IntPtr]::Zero) 'restart window missing'
 Start-Sleep -Milliseconds 200
 Require ([UI]::Title([UI]::main) -eq 'MacroTool') 'successor must be idle'
 "Restart $old -> $($proc.Id), idle, $([UI]::Geometry())"
}
function Test-TriggerRecovery {
 $dir=Join-Path $tmp.FullName 'Triggers'
 Write-DemoLibrary $dir
 Copy-Item $exePath "$dir/MacroTool.exe"
 $prefs=ReadJson "$dir/settings.json"
 $prefs.ui.close='exit'
 $prefs.hotkeys.record=@(7,119)
 $prefs.hotkeys.play=@(7,120)
 SaveJson "$dir/settings.json" $prefs
 SaveJson "$dir/config/autoclicker.json" @{format_version=1;button=0;interval_ms=100;low_ms=80;high_ms=120;random=$false;manual=$false;hold_ms=0;limit=1;count=1;duration_ms=1000;vk=121;mods=7;pressed_mode=$true;block=$false}
 function CheckKeys($step,$click=$true){
   $null=[UI]::Sync([UI]::main,0,0)
   $r=[UI]::Reserved(119);$p=[UI]::Reserved(120);$c=[UI]::Reserved(121)
   "$step record=$r play=$p click=$c"
   Require ($r -and $p -and $c -eq $click -and [UI]::Title([UI]::main) -eq 'MacroTool') "hotkey state $step"
 }
 foreach($key in 119..121){Require (![UI]::Reserved($key)) 'test hotkey unavailable'}
 StartCheck $dir
 [UI]::Resize(1198,780)
 CheckKeys 'initial'
 [UI]::Edit([UI]::main,1001,'Draft')
 Post 16;[UI]::Button((Dialog),2)
 CheckKeys 'cancel draft close'
 [UI]::Edit([UI]::main,1001,' ')
 Post 16;[UI]::Button((Dialog),6);[UI]::Button((Dialog),1)
 CheckKeys 'failed save'
 [UI]::Click(-151,20);[UI]::Button((Dialog),2)
 CheckKeys 'settings closed'
 [UI]::Click(290,62)
 [UI]::Edit([UI]::main,2100,'')
 CheckKeys 'empty interval' $false
 [UI]::Click(-151,20);[UI]::Button((Dialog),2)
 CheckKeys 'invalid after settings' $false
 [UI]::Edit([UI]::main,2100,'100')
 CheckKeys 'valid interval'
 [UI]::Click(90,406);[UI]::Edit([UI]::main,2101,'200')
 CheckKeys 'inverted range' $false
 [UI]::Click(60,62)
 CheckKeys 'tab reset'
 Post 16;[UI]::Button((Dialog),7)
 Require ($proc.WaitForExit(5000)) 'exit'
 StartCheck $dir
 Start-Sleep -Milliseconds 550
 $file="$dir/settings.json"
 $original=[IO.File]::ReadAllBytes($file)
 [IO.File]::AppendAllText($file," ")
 Post 16;[UI]::Button((Dialog),7)
 CheckKeys 'cancel after settings write conflict'
 [IO.File]::WriteAllBytes($file,$original)
 CloseCheck
 $prefs.ui.close=$null
 SaveJson $file $prefs
 StartCheck $dir
 Post 16;[UI]::Button((Dialog),2)
 CheckKeys 'cancel close prompt'
 Post 16;[UI]::Button((Dialog),21)
 Require ($proc.WaitForExit(5000)) 'close prompt exit'
 foreach($key in 119..121){Require (![UI]::Reserved($key)) 'leaked hotkey'}
}
function Test-ClickPage {
 $dir=Join-Path $tmp.FullName 'Click'
 New-Item -Type Directory $dir|Out-Null
 Copy-Item $exePath "$dir/MacroTool.exe"
 StartCheck $dir
 [UI]::Resize(1198,780)
 [UI]::Edit([UI]::main,1001,'未保存的事件')
 [UI]::Click(290,62)
 Require ([UI]::Read([UI]::main,2100) -eq '100') 'defaults'
 [UI]::Shot([UI]::main,'click-default')
 [UI]::Resize(903,460)
 [UI]::Shot([UI]::main,'click-unbound-small')
 [UI]::Resize(1198,780)
 [UI]::Click(60,62)
 Require ([UI]::Read([UI]::main,1001) -eq '未保存的事件') 'event draft'
 [UI]::Click(290,62)
 [UI]::Click(900,224)
 [UI]::Shot([UI]::main,'click-listen')
 $null=[UI]::PostMessage([UI]::main,256,27,1)
 Start-Sleep -Milliseconds 130
 [UI]::Click(90,406)
 [UI]::Click(260,518)
 [UI]::Click(1030,360)
 Require (!(ReadJson "$dir/config/autoclicker.json").pressed_mode) "unbound trigger mode changed"
 [UI]::Click(820,518)
 [UI]::Edit([UI]::main,2104,'10')
 [UI]::Edit([UI]::main,2103,'16')
 [UI]::Click(900,224)
 $null=[UI]::PostMessage([UI]::main,523,65536,0)
 Start-Sleep -Milliseconds 260
 [UI]::Click(1030,360)
 [UI]::Click(764,406)
 [UI]::Shot([UI]::main,'click-custom')
 [UI]::Edit([UI]::main,2101,'240')
 [UI]::Shot([UI]::main,'click-error')
 [UI]::Edit([UI]::main,2101,'80')
 [UI]::Resize(903,460)
 [UI]::Shot([UI]::main,'click-small')
 [UI]::Resize(1360,878)
 [UI]::Shot([UI]::main,'click-large')
 [UI]::Resize(1198,780)
 [UI]::Click(60,62)
 $file="$dir/config/autoclicker.json"
 $c=ReadJson $file
 "Click settings $($c|ConvertTo-Json -Compress)"
 Require ($c.random -and $c.manual -and $c.hold_ms -eq 16 -and $c.low_ms -eq 80 -and $c.count -eq 10 -and $c.limit -eq 1 -and $c.vk -eq 5 -and $c.pressed_mode -and $c.block) 'click settings'
 [UI]::Click(290,62)
 [UI]::Click(1110,224)
 [UI]::Click(760,360)
 Require ((ReadJson $file).pressed_mode -and (ReadJson $file).vk -eq 0) "cleared trigger mode changed"
 [UI]::Click(260,518)
 [UI]::Edit([UI]::main,2103,'0')
 [UI]::Edit([UI]::main,2101,'9')
 [UI]::Shot([UI]::main,'click-low')
 Post 16;[UI]::Button((Dialog),21);[UI]::Button((Dialog),7)
 Require ($proc.WaitForExit(5000)) 'click exit'
 StartCheck $dir
 [UI]::Click(290,62)
 Require ([UI]::Read([UI]::main,2101) -eq '9' -and (ReadJson $file).vk -eq 0) 'click persistence'
 Post 16;[UI]::Button((Dialog),21)
 Require ($proc.WaitForExit(5000)) 'click exit after reopening'
 'Clicker page configuration, draft, capture, clear and restart OK'
}

function Test-PhaseSeven {
 $default=Join-Path $tmp.FullName 'MacroTool 示例数据\迁移演示\便携程序\MacroTool 0.10.0'
 $dir=Join-Path $tmp.FullName 'MacroTool 示例数据\独立工作区\办公自动化\我的事件库'
 New-Item -ItemType Directory $default | Out-Null
 Write-DemoLibrary $dir
 Copy-Item -LiteralPath $exePath -Destination "$default/MacroTool.exe"
 $cfg=ReadJson "$dir/settings.json"
 $cfg.ui.close='exit'
 SaveJson "$dir/settings.json" $cfg
 $path="$dir/config/macros/101.json"
 $event=ReadJson $path
 function Wheel([int]$delta,$h=$false) { @{type='wheel';delta=$delta;x=812;y=456;horizontal=$h} }
 function Gap($us) { @{type='wait';duration_us=$us} }
 $event.name='滚轮操作'
 $event.actions=@(
    @{type='key_down';vk=162;scan=29;extended=$false}
    Gap 10000; Wheel 120; Gap 34000; Wheel 120; Gap 20000
    @{type='key_up';vk=162;scan=29;extended=$false}
    Gap 900000
    Wheel -120; Gap 32000; Wheel -120; Gap 28000; Wheel -120; Gap 41000; Wheel -120
    Gap 650000; Wheel 30; Gap 73000; Wheel 30
    Gap 820000; Wheel 120 $true; Gap 59000; Wheel 240 $true
    Gap 610000; Wheel -60 $true; Gap 77000; Wheel -120 $true
 )
 SaveJson $path $event
 $id=(ReadJson "$dir/config/library.json").library_id
 SaveJson "$default/data-location.json" @{version=1;path=$dir;library_id=$id}
 StartCheck $default
 [UI]::Resize(1198,780)
 [UI]::Shot([UI]::main,'wheel')
 [UI]::Click(-300,193)
 [UI]::Shot([UI]::main,'wheel-full')
 [UI]::Click(-300,193)
 function SavedWheel {
    [UI]::Click(-55,154)
    $null=[UI]::Sync([UI]::main,0,0)
    (ReadJson $path).actions
 }
 $rows=@(SavedWheel)
 function CompareWheel($expected){
    $actual=@(SavedWheel)
    Require ($actual.Length -eq $expected.Length) "wheel count $($actual.Length) / $($expected.Length)"
    for($i=0;$i -lt $actual.Length;$i++){
        foreach($key in $expected[$i].psobject.Properties.Name){Require ($actual[$i].$key -ceq $expected[$i].$key) "wheel mapping $i $key"}
    }
 }
 [UI]::Click(811,235);[UI]::Click(-366,193)
 CompareWheel ($rows[0..6]+$rows)
 [UI]::Click(-51,235)
 CompareWheel $rows
 [UI]::Click(811,235);[UI]::Click(-106,193)
 CompareWheel (@($rows[7])+$rows[0..6]+$rows[8..($rows.Length-1)])
 [UI]::Click(290,62);[UI]::Edit([UI]::main,2100,"137")
 [UI]::Click(-151,20);$d=Dialog
 [UI]::Shot($d,'custom')
 [UI]::Button($d,90);$m=Dialog
 Require ([UI]::Read($m,1) -eq '复制并切换') 'copy initial'
 [UI]::Shot($m,'copy')
 [UI]::Button($m,22)
 Require ([UI]::Read($m,1) -eq '移动并切换') 'move label'
 [UI]::Shot($m,'move')
 [UI]::Button($m,2)
 Require (!(Test-Path "$default/settings.json")) 'cancel wrote data'
 [UI]::Button($d,90);$m=Dialog
 Require ([UI]::Read($m,1) -eq '复制并切换') 'copy reset'
 [UI]::Button($m,1)
 Require ($proc.WaitForExit(5000) -and !(Test-Path "$default/data-location.json")) 'switch exit'
 Require ((ReadJson "$default/config/library.json").library_id -eq $id -and (Test-Path $path)) 'copy'
 Wait-Successor $default
 Require ([UI]::Visible([UI]::main,2100) -and [UI]::Read([UI]::main,2100) -eq "137" -and (ReadJson "$default/config/autoclicker.json").interval_ms -eq 137) "restart tab and click config"
 CloseCheck
 SaveJson "$default/data-location.json" @{version=1;path=$dir;library_id=$id}
 StartCheck $default
 [UI]::Click(-151,20);$d=Dialog
 [UI]::Button($d,90);$m=Dialog
 Require ([UI]::Read($m,1) -eq '使用已有数据') 'existing'
 [UI]::Shot($m,'existing')
 [UI]::Button($m,1)
 Require ($proc.WaitForExit(5000)) 'adopt exit'
 Wait-Successor $default
 CloseCheck
 SaveJson "$default/data-location.json" @{version=1;path="$dir/offline";library_id=$id}
 $script:proc=Launch $default
 [UI]::pid=$proc.Id
 $recovery=Dialog
 Require ([UI]::Read($recovery,91) -eq "重新选择") "recovery dialog"
 [UI]::Shot($recovery,'recovery')
 [UI]::Button($recovery,90);[UI]::Button((Dialog),1)
 [UI]::main=[UI]::Wait("MacroTool.Main",5000)
 Require ([UI]::main -ne [IntPtr]::Zero -and !(Test-Path "$dir/offline")) "recovery created missing root"
 CloseCheck
 $moved=Join-Path $tmp.FullName "迁回默认"
 New-Item -ItemType Directory $moved | Out-Null
 Copy-Item $exePath "$moved/MacroTool.exe"
 SaveJson "$moved/data-location.json" @{version=1;path=$dir;library_id=$id}
 StartCheck $moved
 [UI]::Resize(1198,780)
 [UI]::Edit([UI]::main,1001,"迁移前草稿")
 [UI]::Click(-151,20);$d=Dialog
 [UI]::Button($d,90);[UI]::Button((Dialog),2)
 Require ([UI]::Read([UI]::main,1001) -eq "迁移前草稿") "lost draft"
 [UI]::Button($d,90);[UI]::Button((Dialog),6)
 $m=Dialog
 Require ([UI]::Read($m,1) -eq "复制并切换") "no migration after draft"
 [UI]::Button($m,22);[UI]::Button($m,1)
 Require ($proc.WaitForExit(5000) -and !(Test-Path $path) -and (Test-Path $dir)) "move source cleanup"
 Wait-Successor $moved
 Require ((ReadJson "$moved/config/autoclicker.json").interval_ms -eq 137 -and !(Test-Path "$dir/config/autoclicker.json")) "move click config"
 Require ([UI]::Read([UI]::main,1001) -eq "迁移前草稿") "unsaved draft was not transferred"
 CloseCheck
 'Wheel edits, migration cancellation, copy, existing, restart, recovery, draft and move passed'
}

function Test-Keyboard {
 $dir=Join-Path $tmp.FullName '键盘简化'
 Write-DemoLibrary $dir
 Copy-Item -LiteralPath $exePath -Destination "$dir/MacroTool.exe"
 $cfg=ReadJson "$dir/settings.json"
 $cfg.ui.close='exit'
 SaveJson "$dir/settings.json" $cfg
 $path="$dir/config/macros/101.json"
 $event=ReadJson $path
 $event.name='键盘与鼠标混合操作'
 function KeyRow($v,$up=$false) {
    $type=if($up){'key_up'}else{'key_down'}
    @{type=$type;vk=$v;scan=0;extended=$false}
 }
 function DelayRow($us){@{type='wait';duration_us=$us}}
 function Stroke($v){KeyRow $v; DelayRow 48000; KeyRow $v $true}
 function KeySequence($str){
   foreach($c in $str.ToCharArray()){
     if($c -cmatch '[A-Z!]'){KeyRow 160}
     $v=switch($c){','{188} '!'{49} default{[int][char]::ToUpper($c)}}
     Stroke $v
     if($c -cmatch '[A-Z!]'){KeyRow 160 $true}
     DelayRow 74000
   }
 }
 $event.actions=@(
   KeyRow 162;DelayRow 23000;KeyRow 160;Stroke 83;KeyRow 162 $true;KeyRow 160 $true
   DelayRow 250000
   KeySequence 'Hello, World!'
   Stroke 13
   KeyRow 162;Stroke 67;DelayRow 120000;Stroke 86;KeyRow 162 $true
   DelayRow 210000
   @{type='down';button='left';x=456;y=284};DelayRow 82000;@{type='up';button='left';x=456;y=284}
   Stroke 116
   KeySequence '123456789'
   KeySequence ' this is a long keyboard sequence for a preview'
   KeyRow 65;DelayRow 850000;KeyRow 65;KeyRow 65 $true
 )
 SaveJson $path $event
 StartCheck $dir
 [UI]::Resize(1198,780)
 [UI]::Click(-55,154)
 function SavedRows {
   $null=[UI]::Sync([UI]::main,0,0)
   (ReadJson $path).actions
 }
 $base=@(SavedRows)
 function CheckRows($expected,$title){
   [UI]::Click(-55,154)
   $actual=@(SavedRows)
   Require ($actual.Length -eq $expected.Length) $title
   for($i=0;$i -lt $actual.Length;$i++){
     $a=$actual[$i]; $b=$expected[$i]
     Require (@($a.psobject.Properties).Count -eq @($b.psobject.Properties).Count) "$title fields at $i"
     foreach($field in $b.psobject.Properties.Name){
       Require ($a.$field -ceq $b.$field) "$title at $i $field"
     }
   }
 }
 [UI]::Resize(1198,900)
 [UI]::Shot([UI]::main,"keyboard")
 [UI]::Resize(1198,780)
 [UI]::Click(-300,193)
 [UI]::Shot([UI]::main,"keyboard-full")
 [UI]::Click(-300,193)
 CheckRows $base 'toggle changed actions'
 [UI]::Click(811,405)
 [UI]::Click(-51,405)
 CheckRows $base 'shared modifier removed'
 [UI]::Click(-300,193)
 [UI]::Click(811,235)
 [UI]::Click(-366,193)
 CheckRows ($base[0..7]+$base) 'copy chord range'
 [UI]::Click(811,235)
 [UI]::Click(-51,235)
 CheckRows $base 'delete chord range'
 # Find the independent delay before Enter, leaving all Shift transitions in the copy.
 $last=9
 while ($base[$last+2].vk -ne 13){$last++;Require ($last -lt $base.Length) 'missing Enter'}
 [UI]::Click(811,303)
 [UI]::Click(-366,193)
 CheckRows ($base[0..$last]+$base[9..($base.Length-1)]) 'copy text range'
 # Adjacent copies become one continuous input. Restore the fixture in a fresh process.
 CloseCheck
 SaveJson $path $event
 StartCheck $dir
 [UI]::Resize(1198,780)
 [UI]::Click(-51,303)
 CheckRows ($base[0..8]+$base[($last+1)..($base.Length-1)]) 'delete text range'
 CloseCheck
 SaveJson $path $event
 StartCheck $dir
 [UI]::Resize(1198,780)
 [UI]::Click(811,235)
 [UI]::Click(-106,193)
 CheckRows (@($base[8])+$base[0..7]+$base[9..($base.Length-1)]) 'move chord range'
 CloseCheck
 "Keyboard toggle, shared modifier, clone, delete and move passed"
 $tenK=$base[0..7]*1250
 # Overlapping input with an independent leading wait
 function PairKey($v,$scan,$up=$false){$row=KeyRow $v $up;$row.scan=$scan;$row}
 $event.name="交叠输入与长按"
 $event.actions=@(
   DelayRow 1707648
   PairKey 65 30;DelayRow 65964;PairKey 83 31;DelayRow 56003;PairKey 65 30 $true
   DelayRow 21982;PairKey 68 32;DelayRow 35966;PairKey 83 31 $true;DelayRow 58022;PairKey 68 32 $true
   DelayRow 680000
   KeyRow 72;DelayRow 44000;KeyRow 69;DelayRow 37000;KeyRow 72 $true
   KeyRow 76;DelayRow 20000;KeyRow 69 $true;DelayRow 41000;KeyRow 76 $true
   KeyRow 76;DelayRow 39000;KeyRow 79;KeyRow 79 $true;KeyRow 76 $true
   DelayRow 580000
   KeyRow 162;KeyRow 160;DelayRow 85000;KeyRow 162 $true;KeyRow 160 $true
   KeyRow 65;DelayRow 1500000;KeyRow 65 $true;Stroke 66
   DelayRow 650000
   Stroke 97;Stroke 107;Stroke 98;Stroke 110;Stroke 99
   foreach($n in 1..29){Stroke 116}
 )
 $base=$event.actions|ConvertTo-Json -Depth 6|ConvertFrom-Json
 SaveJson $path $event
 StartCheck $dir
 [UI]::Resize(1198,780)
 [UI]::Shot([UI]::main,"overlap")
 [UI]::Click(-300,193)
 [UI]::Resize(1198,1380)
 [UI]::Shot([UI]::main,"overlap-full")
 [UI]::Click(-300,193)
 [UI]::Resize(1198,780)
 CheckRows $base 'overlap toggle'
 [UI]::Click(811,269)
 [UI]::Click(-140,193)
 CheckRows ($base[1..11]+@($base[0])+$base[12..($base.Length-1)]) 'move overlap'
 [UI]::Click(811,235)
 [UI]::Click(-366,193)
 CheckRows ($base[1..11]+$base[1..11]+@($base[0])+$base[12..($base.Length-1)]) 'clone overlap'
 [UI]::Click(-51,235)
 CheckRows (@($base[0])+$base[12..($base.Length-1)]) 'remove overlap'
 [UI]::Resize(1198,1020)
 [UI]::Sweep()
 CloseCheck
 "Overlap toggle, move, clone, remove and sweep passed"
 $event.actions=$tenK
 SaveJson $path $event
 StartCheck $dir
 [UI]::Resize(1198,780)
 $measure=foreach($i in 1..6){
   $null=[UI]::ToggleTime()
   Start-Sleep -Milliseconds 90
   [Math]::Round([UI]::ToggleTime(),2)
   Start-Sleep -Milliseconds 90
 }
 "10k rows, full to simplified command (ms): $measure"
 CloseCheck
}

function Test-Shots {
 $gallery=Join-Path $tmp.FullName '视觉样本'
 Write-DemoLibrary $gallery
 Copy-Item -LiteralPath $exePath -Destination (Join-Path $gallery 'MacroTool.exe')
 StartCheck $gallery
 $dpi=[UI]::Dpi()
 "DPI $dpi"
 [UI]::Resize(1198,780)
 [UI]::Shot([UI]::main,"events")
 [UI]::Click(-151,20)
 $d=Dialog
 Require ([UI]::Read($d,99) -eq "隐私政策") "settings privacy link"
 [UI]::Shot($d,"settings")
 [UI]::DialogShot($d,"settings-window")
 $focus=[UI]::FocusID($d)
 [UI]::Button($d,17)
 $popup=[UI]::Wait("MacroTool.Options",2000)
 Require ($popup -ne [IntPtr]::Zero) "close options did not open"
 [UI]::Shot($popup,"dropdown")
 Require ([UI]::InsideWorkArea($popup)) "popup outside work area"
 $null=[UI]::PostMessage($popup,256,40,0)
 $null=[UI]::PostMessage($popup,256,27,0)
 Start-Sleep -Milliseconds 150
 Require ([UI]::Find("MacroTool.Options") -eq [IntPtr]::Zero) "Esc did not close options"
 Require ([UI]::Read($d,17) -eq "每次询问") "Esc changed selection"
 "dialog focus before options=$focus after Esc=$([UI]::FocusID($d))"
 [UI]::Button($d,17)
 $popup=[UI]::Wait("MacroTool.Options",2000)
 Require ($popup -ne [IntPtr]::Zero) "option re-open"
 $null=[UI]::PostMessage($popup,256,40,0)
 $null=[UI]::PostMessage($popup,256,13,0)
 Start-Sleep -Milliseconds 180
 Require ([UI]::Find("MacroTool.Options") -eq [IntPtr]::Zero) "Enter did not commit options"
 Require ([UI]::Read($d,17) -eq "最小化至托盘") "wrong option after Enter"
 [UI]::Button($d,17)
 $popup=[UI]::Wait("MacroTool.Options",2000)
 Require ($popup -ne [IntPtr]::Zero) "option re-open outside test"
 $null=[UI]::PostMessage($popup,513,1,-1)
 Start-Sleep -Milliseconds 180
 Require ([UI]::Find("MacroTool.Options") -eq [IntPtr]::Zero) "outside did not close options"
 [UI]::Button($d,2)
 [UI]::Click(-300,193)
 [UI]::Shot([UI]::main,"full")
 [UI]::Click(-300,193)
 [UI]::Click(811,235)
 [UI]::Click(-187,193)
 $d=Dialog
 [UI]::Shot($d,"edit")
 [UI]::Button($d,2)
 [UI]::Resize(1027,749)
 [UI]::Shot([UI]::main,"compact")
 [UI]::Resize(1440,900)
 [UI]::Shot([UI]::main,"large")
 [UI]::Resize(1198,780)
 [UI]::Click(155,60)
 [UI]::Shot([UI]::main,"groups")
 [UI]::Click(710,115)
 $d=Dialog
 [UI]::Shot($d,"choose")
 [UI]::Button($d,2)
 [UI]::Resize(903,460)
 [UI]::Shot([UI]::main,"small")
 Post 16
 $d=Dialog
 [UI]::Shot($d,"close")
 [UI]::Button($d,21)
 Require ($proc.WaitForExit(3000)) "screenshot process exit"
 if ($dpi -eq 144) {
   foreach($name in 'events','close','settings'){
     if(Test-Path -LiteralPath "$dst/before/$name.png"){ [UI]::Compare($name) }
   }
 }
}
function Activate($dir=$second) {
 $child=Launch $dir
 try { Require ($child.WaitForExit(2500) -and $child.ExitCode -eq 0) "activation subprocess" }
 finally { if (!$child.HasExited) { $child.Kill(); $child.WaitForExit() } }
 Start-Sleep -Milliseconds 200
 Require (@(Get-ChildItem -LiteralPath $second).Count -eq 1) "secondary wrote data"
 Require (![UI]::IsIconic([UI]::main) -and [UI]::Find("MacroTool.Main") -eq [UI]::main) "not restored"
}
function Test-StopBeforePrompt {
 $p=ReadJson $prefs
 $p.ui.floating=$true
 $p.ui.page="events"
 $p.ui.events=101
 $p.ui.close=$null
 $path="$primary/config/macros/101.json"
 $item=ReadJson $path
 Require ($item.actions.Count -eq 1 -and $item.actions[0].type -eq "wait") "unsafe fixture"
 foreach($test in "执行中","倒计时","录制中") {
   if ($test -eq "录制中" -and !$Record) { continue }
   $item.run.countdown_ms=if ($test -eq "倒计时") {60000} else {0}
   SaveJson $path $item
   SaveJson $prefs $p
   StartCheck
   [UI]::Resize(1198,780)
   if ($test -eq "录制中") { [UI]::Click(710,115) } else { [UI]::Click(300,-32) }
   $bar=[UI]::Wait("MacroTool.Bar",1500)
   Require ($bar -ne [IntPtr]::Zero -and [UI]::Title([UI]::main) -ne 'MacroTool') "task not started"
   if ($test -eq '执行中') { [UI]::Shot($bar,"floating"); [UI]::Shot([UI]::main,"running") }
   if ($test -eq '录制中') { [UI]::Shot([UI]::main,"recording") }
   Post 16
   $d=Dialog
   Require ([UI]::Title([UI]::main) -eq 'MacroTool' -and [UI]::Find("MacroTool.Bar") -eq [IntPtr]::Zero) "prompt before stop"
   [UI]::Button($d,22)
   if ($test -eq '执行中') { [UI]::Button($d,2) }
   if ($test -eq '录制中') { $null=[UI]::PostMessage($d,16,0,0) }
   if ($test -eq '倒计时') { $null=[UI]::PostMessage($d,256,27,0) }
   Start-Sleep -Milliseconds 240
   Require ([UI]::Find('#32770') -eq [IntPtr]::Zero -and [UI]::Title([UI]::main) -eq "MacroTool") "resumed or blocked"
   Post 16
   [UI]::Button((Dialog),21)
   Require ($proc.WaitForExit(3000) -and $null -eq (ReadJson $prefs).ui.close) "cancel or exit"
   "stop before prompt, cancel and exit $test OK"
 }
 $item.run.countdown_ms=0
 SaveJson $path $item
}
try {
 foreach($dir in $primary,$second) {
   New-Item -Type Directory -Path $dir | Out-Null
   Copy-Item -LiteralPath $exePath -Destination (Join-Path $dir "MacroTool.exe")
 }
 $prefs=Join-Path $primary "settings.json"
 if($TriggerOnly){Test-TriggerRecovery;return}
 if($PickerOnly){
   $second=(New-Item -ItemType Directory -Path "$tmp/External").FullName
   Write-DemoLibrary $primary
   $cfg=ReadJson "$primary/settings.json"
   $cfg.ui.close=$null
   SaveJson "$primary/settings.json" $cfg
   StartCheck
   [UI]::Resize(1198,780)
   [UI]::Click(290,62);[UI]::Edit([UI]::main,2100,"175")
   [UI]::Click(-151,20);$d=Dialog
   [UI]::Button($d,91);Start-Sleep -Milliseconds 1100;$p=Dialog
   Require ([UI]::Title($p) -eq '选择数据目录') ("picker unavailable "+[UI]::Title($p))
   Require ([UI]::SetFolder($p,$second)) "edit"
   $null=[UI]::PostMessage([UI]::folderEdit,256,13,1);$null=[UI]::PostMessage([UI]::folderEdit,257,13,1)
   Start-Sleep -Milliseconds 600;$m=Dialog
   if($m -eq $p){[UI]::Button($p,1);Start-Sleep -Milliseconds 600;$m=Dialog}
   Require ([UI]::Read($m,1) -eq '复制并切换') ("copy "+[UI]::Title($m))
   [UI]::Button($m,1)
   Require ($proc.WaitForExit(5000)) 'old window'
   Wait-Successor $primary
   Require ((ReadJson "$primary/data-location.json").path -eq $second -and (ReadJson "$second/config/autoclicker.json").interval_ms -eq 175) "locator"
   Require ([UI]::Visible([UI]::main,2100)) "tab"
   'Custom folder picker, copy to external from default, ask preference, locator and tab OK'
   [UI]::Edit([UI]::main,2100,'244')
   1..5|ForEach-Object { foreach($x in 58,171,290,171,58,290){[UI]::Click($x,62)} }
   Require ([UI]::Visible([UI]::main,2100)) 'rapid'
   [UI]::Click(-151,20);$d=Dialog
   [UI]::Button($d,90)
   for($k=0;$k -lt 30 -and [UI]::Find('#32770') -eq $d;$k++){Start-Sleep -Milliseconds 50}
   $m=Dialog
   Require ([UI]::Read($m,1) -eq '使用已有数据') ("existing "+[UI]::Title($m)+" "+[UI]::Read($m,1))
   [UI]::Button($m,1)
   Require ($proc.WaitForExit(5000)) 'old window'
   Wait-Successor $primary
   Require ([UI]::Read([UI]::main,2100) -eq "175" -and (ReadJson "$second/config/autoclicker.json").interval_ms -eq 244) "unmixed"
   '30 tab changes, separate edits, restore default without overwriting OK'
   Post 16;[UI]::Button((Dialog),21)
   Require ($proc.WaitForExit(5000)) 'exit'
   return
 }
 if($UnpackedExe){
   # Two ordinary processes. Unpacking does not confer MSIX identity.
   $other=(Resolve-Path -LiteralPath $UnpackedExe).Path
   Require ([Convert]::ToBase64String([IO.File]::ReadAllBytes($other)) -ceq [Convert]::ToBase64String([IO.File]::ReadAllBytes($exePath))) "different binaries"
   foreach($first in "Portable","Unpacked"){
     $pair=New-Item -ItemType Directory -Path (Join-Path $tmp.FullName $first)
     $primary=(New-Item -ItemType Directory -Path "$pair/先启动").FullName
     $second=(New-Item -ItemType Directory -Path "$pair/后启动").FullName
     $a,$b=if($first -eq "Portable"){$exePath;$other}else{$other;$exePath}
     Copy-Item -LiteralPath $a -Destination "$primary/MacroTool.exe"
     Copy-Item -LiteralPath $b -Destination "$second/MacroTool.exe"
     $sample=ReadJson (Resolve-Path examples/settings.json).Path
     $sample.capture.keyboard=$false
     $sample.ui | Add-Member -NotePropertyMembers @{close="exit";auto_record=$false;floating=$false} -Force
     SaveJson "$primary/settings.json" $sample
     StartCheck
     [UI]::Resize(1198,780)
     [UI]::Click(-68,20)
     Activate
     Require (Test-Path "$primary/config/library.json") "wrong portable root"
     Post 0x312
     Start-Sleep -Milliseconds 250
     Require ([UI]::Title([UI]::main) -like "*录制中" -and [UI]::Find("#32770") -eq [IntPtr]::Zero) "mouse only notice"
     Post 0x802A
     Start-Sleep -Milliseconds 200
     CloseCheck
     Require (!(ReadJson "$primary/settings.json").keyboard_notice_v1) "mouse granted keyboard consent"
     "$first first: activation, directory isolation, mouse-only start/stop passed (unpackaged)"
   }
   return
 }
 if($MixedOnly){
   Add-Type -AssemblyName System.Windows.Forms
   $screens=[System.Windows.Forms.Screen]::AllScreens
   foreach($s in $screens){"$($s.DeviceName) $($s.Bounds) $($s.WorkingArea) primary=$($s.Primary)"}
   $other=$screens|Where-Object {!$_.Primary}|Select-Object -First 1
   if(!$other){throw 'second display unavailable'}
   $x=$other.WorkingArea.Left+64;$y=$other.WorkingArea.Top+20
   Write-DemoLibrary $primary
   $cfg=ReadJson $prefs
   $cfg.ui.close="exit"
   SaveJson $prefs $cfg
   "file=$prefs"
   foreach($size in @(@(1040,690),@(1136,734))){
     StartCheck
     [UI]::Resize(1040,690)
     "A $([UI]::Geometry())"
     [UI]::MoveOnly($x,$y)
     "B before resize $([UI]::Geometry())"
     [UI]::ResizeHere($size[0],$size[1])
     "B resized $([UI]::Geometry())"
     CloseCheck
     foreach($i in 1..10){
       $prior=(ReadJson $prefs).ui.geometry
       StartCheck
       $view=[UI]::Geometry()
       if($i -eq 3){[UI]::Click(-151,20);[UI]::Button((Dialog),2)}
       CloseCheck
       "$i read=$prior view=$view saved=$((ReadJson $prefs).ui.geometry)"
     }
     StartCheck
     [UI]::MoveOnly(15,15)
     "return A $([UI]::Geometry())"
     CloseCheck
     StartCheck
     "restart A $([UI]::Geometry())"
     CloseCheck
   }
   return
 }
 if($GeometryOnly){
   Write-DemoLibrary $primary
   $cfg=ReadJson $prefs
   $cfg.ui.close="exit"
   SaveJson $prefs $cfg
   "file=$prefs"
   foreach($size in @(@(1040,690),@(1136,734))){
     foreach($i in 0..10){
       $prior=(ReadJson $prefs).ui.geometry
       StartCheck
       if(!$i){[UI]::Resize($size[0],$size[1])}
       $view=[UI]::Geometry()
       if($i -eq 2){Start-Sleep -Milliseconds 600}
       if($i -eq 4){[UI]::Click(-151,20);[UI]::Button((Dialog),2)}
       if($i -eq 6){[UI]::Click(-68,20)}
       CloseCheck
       "$i read=$prior view=$view saved=$((ReadJson $prefs).ui.geometry) startup=$ms"
     }
   }
   StartCheck
   [UI]::Resize(1040,690)
   [UI]::Click(-68,20)
   CloseCheck
   "resize+minimize saved=$((ReadJson $prefs).ui.geometry)"
   $cfg=ReadJson $prefs
   $cfg.ui.geometry=@(-24000,-9000,1040,690)
   SaveJson $prefs $cfg
   StartCheck
   "removed display $([UI]::Geometry())"
   $proc.Refresh()
   $cpu=$proc.TotalProcessorTime.TotalMilliseconds
   Start-Sleep -Milliseconds 3000
   $proc.Refresh()
   "idle=$($proc.TotalProcessorTime.TotalMilliseconds-$cpu) ws=$($proc.WorkingSet64)"
   CloseCheck
   $path="$primary/config/macros/101.json"
   $event=ReadJson $path
   function Key($vk,$up=$false){
     $t=if($up){'key_up'}else{'key_down'}
     @{type=$t;vk=$vk;scan=0;extended=$false}
   }
   $event.actions=@(Key 162;@{type='wait';duration_us=23000};Key 160;Key 83;@{type='wait';duration_us=48000};Key 83 $true;Key 162 $true;Key 160 $true)*1250
   SaveJson $path $event
   StartCheck
   [UI]::Resize(1198,780)
   $measure=foreach($i in 1..6){
     $null=[UI]::ToggleTime()
     Start-Sleep -Milliseconds 90
     [Math]::Round([UI]::ToggleTime(),2)
     Start-Sleep -Milliseconds 90
   }
   "10k=$measure"
   CloseCheck
   return
 }
 Test-ClickPage
 Test-PhaseSeven
 if($ClickOnly){return}
 Test-Keyboard
 Test-Shots
 if ($ScreensOnly) { return }
 StartCheck
 Require (Test-Path $prefs) "missing settings"
 [UI]::Resize(1198,780)
 [UI]::Shot([UI]::main,"empty")
 [UI]::Click(111,59)
 [UI]::FocusKey(9)
 Require ([UI]::FocusID([UI]::main) -eq 2000 -and [UI]::Read([UI]::main,2000) -eq "设置") "Tab focus name"
 [UI]::Shot([UI]::main,"focus")
 [UI]::FocusKey(13)
 [UI]::Button((Dialog),2)
 [UI]::Click(111,59)
 foreach($i in 1..25) {
   [UI]::FocusKey(9)
   if([UI]::FocusID([UI]::main) -eq 2000 -and [UI]::Read([UI]::main,2000) -like "鼠标按键*"){break}
 }
 Require ([UI]::Read([UI]::main,2000) -eq "鼠标按键 已勾选") "Tab capture"
 [UI]::FocusKey(32)
 Require ([UI]::Read([UI]::main,2000) -eq "鼠标按键 未勾选") "Space capture"
 [UI]::FocusKey(32)
 "Keyboard focus, Enter and Space OK"
 [UI]::Click(130,404)
 $menu=[UI]::Wait("MacroTool.Options",2000)
 Require ($menu -ne [IntPtr]::Zero -and [UI]::InsideWorkArea($menu)) "mode options"
 [UI]::Shot($menu,"mode")
 $null=[UI]::PostMessage($menu,256,27,0)
 Start-Sleep -Milliseconds 220
 [UI]::Edit([UI]::main,1001,"草稿保留校验")
 Post 16
 [UI]::Button((Dialog),21)
 $save=Dialog
 [UI]::Shot($save,"unsaved")
 [UI]::Button($save,2)
 Require ([UI]::Read([UI]::main,1001) -eq "草稿保留校验") "draft lost"
 [UI]::Edit([UI]::main,1001,"")
 [UI]::Click(-55,154)
 $warning=Dialog
 [UI]::Shot($warning,"warning")
 [UI]::Button($warning,1)
 [UI]::AnimationCheck()
 Post 16
 $d=Dialog
 [UI]::Button($d,22)
 $null=[UI]::PostMessage($d,16,0,0)
 Start-Sleep -Milliseconds 200
 Require ($null -eq (ReadJson $prefs).ui.close) "cancel changed preference"
 Post 16
 $d=Dialog
 [UI]::Button($d,22)
 [UI]::Button($d,21)
 [UI]::Button((Dialog),7)
 Require ($proc.WaitForExit(3000)) "remember exit"
 Require ((ReadJson $prefs).ui.close -eq "exit") "not remembered"
 "fresh launch and remembered exit OK"
 Copy-Item examples/* $primary -Recurse -Force
 $p=ReadJson $prefs
 $p.ui | Add-Member -NotePropertyMembers @{close=$null;auto_record=$false;auto_play=$false} -Force
 SaveJson $prefs $p
 StartCheck
 [UI]::Resize(1198,780)
 [UI]::PinTest()
 "pin x20 and hit tests OK"
 [UI]::Click(-151,20)
 $d=Dialog
 Activate $primary
 Require ((Dialog) -eq $d) "duplicate dialog"
 [UI]::Button($d,15)
 [UI]::Button($d,1)
 Require ((ReadJson $prefs).ui.auto_record) "settings not saved"
 if (!$SkipMetrics) {
   Start-Sleep -Milliseconds 600
   $proc.Refresh()
   $before=$proc.TotalProcessorTime.TotalMilliseconds
   Start-Sleep -Milliseconds 3000
   $proc.Refresh()
   "3s idle CPU ms=$($proc.TotalProcessorTime.TotalMilliseconds-$before), WS=$($proc.WorkingSet64)"
   "before opening settings $([UI]::Resources($proc.Handle))"
   foreach($i in 1..12) {
     [UI]::Click(-151,20)
     [UI]::Button((Dialog),2)
     if ($i%4 -eq 0) { "after $i settings dialogs $([UI]::Resources($proc.Handle))" }
   }
 }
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
 [UI]::Click(-81,235)
 Require ([UI]::Find("MacroTool.Aim") -ne [IntPtr]::Zero) "preview not visible"
 Start-Sleep -Milliseconds 1100
 Require ([UI]::Find("MacroTool.Aim") -eq [IntPtr]::Zero) "preview failed to close"
 [UI]::Click(-250,193)
 $d=Dialog
 [UI]::Edit($d,23,"-40")
 [UI]::Edit($d,24,"88")
 [UI]::TestPicking($d)
 [UI]::Edit($d,23,"-40")
 [UI]::Edit($d,24,"88")
 "point preview, pick and cancellation OK"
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
 if ($Record) {
   SaveJson $prefs $p
   $original=[IO.File]::ReadAllText("$primary/config/macros/101.json")
   StartCheck
   [UI]::Resize(1198,780)
   Post 0x312 # Synthetic WM_HOTKEY, recording toggle
   $notice=Dialog
   Require ([UI]::Read($notice,99) -eq "隐私政策") "notice privacy link"
   [UI]::Shot($notice,"privacy")
   Require ([UI]::Title([UI]::main) -eq "MacroTool" -and !(ReadJson $prefs).keyboard_notice_v1) "recording before consent"
   [UI]::Button($notice,7)
   Require ([UI]::Title([UI]::main) -eq "MacroTool" -and !(ReadJson $prefs).keyboard_notice_v1) "cancel consent"
   Require ($original -ceq [IO.File]::ReadAllText("$primary/config/macros/101.json")) "cancel modified event"
   [UI]::Click(710,115)
   [UI]::Button((Dialog),6)
   Start-Sleep -Milliseconds 200
   Require ([UI]::Title([UI]::main) -like "*录制中" -and (ReadJson $prefs).keyboard_notice_v1) "confirm consent"
   [UI]::Click(710,115)
   CloseCheck
   $p | Add-Member -NotePropertyName keyboard_notice_v1 -NotePropertyValue $true
   "Keyboard notice: cancel, confirm, persistence OK"
 }
 Test-StopBeforePrompt
 if ($Record) {
   SaveJson $prefs $p
   StartCheck
   [UI]::Resize(1198,780)
   foreach($x in 710,710,710,710,-146,-64) {
     [UI]::Click($x,115)
     if ($x -eq -146) { [UI]::Button((Dialog),6) }
     Require ([UI]::Title([UI]::main) -like "*录制中") "record mode $x"
     [UI]::Click(710,115)
     Require ([UI]::Title([UI]::main) -eq "MacroTool") "stop record $x"
   }
   CloseCheck
   "4 recording sessions, re-record and append OK"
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
