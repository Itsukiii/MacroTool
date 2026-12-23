param([ValidateSet('before','after','extra')]$version)
$ErrorActionPreference="Stop"
$d="build/${version}5"
node tools/phase5.cjs $version
if($LASTEXITCODE){throw 'generate'}
cmake -S $d -B "$d/out" -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build "$d/out" -j 4
if($LASTEXITCODE){throw 'compile'}
if(Get-Process MacroTool -ErrorAction SilentlyContinue){throw 'Already running'}
Copy-Item "$d/fixture.json" "$d/out/fixture.json" -Force
$first=if($version -eq "extra"){5}else{1}
foreach($i in $first..5){
 if($i -lt 5){$env:ONLY_AIM='1'}else{$env:ONLY_AIM=$null}
 $p=Start-Process -FilePath (Resolve-Path "$d/out/MacroTool.exe") -WorkingDirectory "$d/out" -WindowStyle Hidden -PassThru
 if(!$p.WaitForExit(90000)){$p.Kill();throw 'timeout'}
 if($p.ExitCode){throw $p.ExitCode}
 Copy-Item "$d/out/trace.txt" "$d/$i.txt" -Force
}
