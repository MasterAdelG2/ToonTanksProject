# Makes the logo, the title image, the icon and every start screen, all from the game's own models.
# Close the editor first.
#
#   Tools\build_brand.ps1              everything, about two minutes
#   Tools\build_brand.ps1 -KeepScene   only puts logo, pictures and sizes together again
#
# What is in the pictures: Tools\Unreal\render_brand.py. The logo and the layout: Tools\Art\Brand.cs and brand.ps1.
param([switch]$KeepScene, [string]$Engine = 'C:\MYEngines\UE_5.9')
$ErrorActionPreference = 'Stop'

$project = Split-Path $PSScriptRoot -Parent
$made = "$project\Intermediate\ToonContent\Brand"

if (-not $KeepScene) {
	$log = "$project\Saved\Logs\ToonBrand.log"
	Remove-Item "$made\*.png" -ErrorAction SilentlyContinue
	$render = Start-Process "$Engine\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" -PassThru -WindowStyle Hidden -ArgumentList "`"$project\ToonTanks.uproject`" `"-ExecCmds=py $PSScriptRoot\Unreal\render_brand.py`" -RenderOffscreen -unattended -nosplash -nopause -nosound `"-abslog=$log`""
	if (-not $render.WaitForExit(300000)) { Stop-Process -Id $render.Id -Force; throw "The pictures were not finished in five minutes. See $log" }
	if (-not (Select-String -Path $log -Pattern 'ToonBrand: done' -Quiet)) { throw "The pictures could not be rendered. See $log" }
}

# Drawing needs the Windows PowerShell that comes with Windows, not PowerShell 7.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot\Art\brand.ps1" -Project $project -Engine $Engine
if ($LASTEXITCODE -ne 0) { throw 'The pictures could not be put together.' }
& "$PSScriptRoot\build_content.ps1" -Steps brand -Engine $Engine
