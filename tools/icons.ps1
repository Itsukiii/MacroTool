# Run in Windows PowerShell with -STA. No additional packages.
param([string]$StoreAssets)
$ErrorActionPreference='Stop'
Set-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)
Add-Type -AssemblyName WindowsBase,PresentationCore
Add-Type -ReferencedAssemblies WindowsBase,PresentationCore,System.Xml,System.Xaml -Path "$PSScriptRoot/icons.cs"
if($StoreAssets){ [BrandIcons]::Store((Resolve-Path assets/MacroTool.svg).Path,$StoreAssets); return }
[BrandIcons]::Generate((Resolve-Path assets/MacroTool.svg).Path, "$PWD/assets/MacroTool.ico")
