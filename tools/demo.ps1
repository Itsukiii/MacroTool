# Generate a disposable screenshot fixture only. Never play these actions.
function Write-DemoLibrary([string]$target) {
    $data=Join-Path $target "config"
    $config=Get-Content examples/settings.json -Raw -Encoding UTF8|ConvertFrom-Json
    $config.ui|Add-Member -NotePropertyName close -NotePropertyValue $null
    $meta=Get-Content examples/config/library.json -Raw -Encoding UTF8|ConvertFrom-Json
    $event=Get-Content examples/config/macros/101.json -Raw -Encoding UTF8|ConvertFrom-Json
    $group=Get-Content examples/config/chains/1.json -Raw -Encoding UTF8|ConvertFrom-Json
    $names=@('导出本周报表','切换工作表','刷新数据透视表','打开收件箱','归档项目文件','保存到共享文件夹并通知项目组成员')
    $groups=@('周报整理与归档','同步项目数据','批量导出工作表')
    $meta.events_order=101..(100+$names.Count)
    $meta.next_event_id=101+$names.Count
    $meta.chains_order=1..$groups.Count
    $meta.next_chain_id=$groups.Count+1
    function WaitRow($us) { @{type='wait';duration_us=$us} }
    function ClickRows($x,$y,$us) {
        @{type='down';button='left';x=$x;y=$y}
        WaitRow $us
        @{type='up';button='left';x=$x;y=$y}
    }
    function TapRows($vk,$scan,$us) {
        @{type='key_down';vk=$vk;scan=$scan;extended=$false}
        WaitRow $us
        @{type='key_up';vk=$vk;scan=$scan;extended=$false}
    }
    $actions=@(
        ClickRows 384 212 82000
        WaitRow 250000
        TapRows 9 15 54000
        WaitRow 120000
        @{type='wheel';x=728;y=496;delta=-360;horizontal=$false}
        WaitRow 280000
        @{type='down';button='left';x=432;y=360}
        WaitRow 420000
        @{type='up';button='left';x=864;y=520}
        WaitRow 180000
        ClickRows 956 644 67000
        WaitRow 115000
        ClickRows 956 644 75000
        WaitRow 300000
        TapRows 13 28 88000
        WaitRow 500000
        @{type='move';x=830;y=334}
        WaitRow 24000
        @{type='move';x=886;y=356}
        WaitRow 150000
        ClickRows 886 356 91000
        WaitRow 750000
        TapRows 13 28 65000
    )
    if ($actions.Count -lt 30) {throw "Insufficient fixture actions"}
    New-Item -ItemType Directory -Force "$data/macros","$data/chains"|Out-Null
    foreach ($id in $meta.events_order) {
        $event.id=$id
        $event.name=$names[$id-101]
        $event.actions=switch($id) {
            101 {$actions}
            102 {ClickRows 340 918 69000;WaitRow 450000;TapRows 9 15 83000}
            103 {TapRows 116 63 80000;WaitRow 1200000}
            104 {ClickRows 148 238 96000;WaitRow 670000;ClickRows 166 334 76000}
            105 {ClickRows 459 345 112000;WaitRow 310000;TapRows 13 28 71000;WaitRow 650000}
            106 {ClickRows 739 422 107000;WaitRow 420000;TapRows 13 28 88000}
        }
        SaveJson "$data/macros/$id.json" $event
    }
    foreach ($id in $meta.chains_order) {
        $group.id=$id
        $group.name=$groups[$id-1]
        $items=switch ($id) {1 {103,0,101,102,0,103,0,101,105,106} 2 {104,0,103,106} 3 {101,102,0,101}}
        $group.steps=foreach ($n in $items) {
            if ($n) { @{type="event";event_id=$n} } else { @{type="pause";duration_ms=1000} }
        }
        SaveJson "$data/chains/$id.json" $group
    }
    SaveJson "$data/library.json" $meta
    SaveJson "$target/settings.json" $config
}
