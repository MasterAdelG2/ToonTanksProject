# Rebuilds the textures, materials, models, icons, sounds, tables and maps under Content/ToonTanks.
# Close the editor first.
#
#   Tools\build_content.ps1                      everything
#   Tools\build_content.ps1 -Steps meshes        only the models
#   Tools\build_content.ps1 -Steps tables,maps
param(
	[string[]]$Steps = @('textures', 'materials', 'meshes', 'icons', 'sounds', 'tables', 'maps'),
	[string]$Engine = 'C:\MYEngines\UE_5.9'
)
$ErrorActionPreference = 'Stop'
$Steps = $Steps -split ',' | ForEach-Object Trim # started from another program, a list arrives as one text

$project = Split-Path $PSScriptRoot -Parent
$python = Get-ChildItem "$Engine\Engine\Binaries\ThirdParty\Python3" -Recurse -Filter python.exe | Select-Object -First 1 -ExpandProperty FullName
$generated = "$project\Intermediate\ToonContent"
$env:PYTHONDONTWRITEBYTECODE = '1'

if ($Steps -contains 'textures') { & $python "$PSScriptRoot\Art\textures.py" "$generated\Textures" }
if ($Steps -contains 'icons') {
	& $python "$PSScriptRoot\Art\icons.py" "$generated\Icons"
	& $python "$PSScriptRoot\Art\tank_icons.py" "$generated\Icons"
}
if ($Steps -contains 'sounds') { & $python "$PSScriptRoot\Audio\sounds.py" "$generated\Sounds" }

function Invoke-Unreal([string[]]$These, [string[]]$How) {
	$env:TOON_STEPS = $These -join ','
	$log = "$project\Saved\Logs\ToonContent.log"
	& "$Engine\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "$project\ToonTanks.uproject" @How -unattended -nosplash -nopause "-abslog=$log" | Out-Null

	$lines = Select-String -Path $log -Pattern 'ToonContent:|LogPython: Error' | ForEach-Object { $_.Line -replace '^\[[^\]]*\]\[[^\]]*\]', '' }
	$lines | Select-Object -Unique
	if (-not ($lines -match 'ToonContent: done')) { throw "Content build failed. See $log" }
}

$script = "$PSScriptRoot\Unreal\build_content.py"
$assets = @($Steps | Where-Object { $_ -ne 'maps' })
if ($assets) { Invoke-Unreal $assets @('-run=pythonscript', "-script=$script", '-AllowCommandletRendering') }
# Placing actors needs the real editor. It works without showing a window and closes by itself.
if ($Steps -contains 'maps') { Invoke-Unreal @('maps') @("-ExecutePythonScript=$script", '-RenderOffscreen') }
