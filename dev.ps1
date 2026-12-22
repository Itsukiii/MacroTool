param([switch]$SetupOnly)
$ErrorActionPreference = "Stop"
Set-Location -LiteralPath $PSScriptRoot
$python = ".\.venv\Scripts\python.exe"
if (!(Test-Path $python)) {
    $base = "$env:LOCALAPPDATA\Python\pythoncore-3.14-64\python.exe"
    if (!(Test-Path $base)) { $base = "python" }
    & $base -m venv .venv
    if ($LASTEXITCODE) { throw "venv creation failed" }
}
& $python -m pip install --disable-pip-version-check -r requirements.txt
if ($LASTEXITCODE) { throw "dependency setup failed" }
if (!$SetupOnly) {
    & $python main.py
    if ($LASTEXITCODE) { throw "MacroTool launch failed" }
}
