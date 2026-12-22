$ErrorActionPreference = "Stop"
Set-Location -LiteralPath $PSScriptRoot
& .\dev.ps1 -SetupOnly
$python = ".\.venv\Scripts\python.exe"
& $python -m unittest discover -s tests
if ($LASTEXITCODE) { throw "test failure" }
& $python -m PyInstaller --noconfirm --distpath build/stage MacroTool.spec
if ($LASTEXITCODE) { throw "PyInstaller failure" }
New-Item -Force -ItemType Directory dist | Out-Null
Copy-Item README.md build/stage/MacroTool/
Copy-Item -Recurse -Force build/stage/MacroTool dist/
& $python -c "import shutil;shutil.make_archive('dist/MacroTool-win-x64','zip','build/stage','MacroTool')"
if ($LASTEXITCODE) { throw "ZIP packaging failed" }

