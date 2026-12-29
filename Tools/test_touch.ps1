# Turns the tank in the lobby and plays a practice round with simulated fingers on the real screen, off-screen so no window opens.
# The other tests hand their input to the player directly and would not notice when something covers the controls.
#
#   Tools\test_touch.ps1
#   Tools\test_touch.ps1 -Buttons                   with the gun buttons instead of the aim stick
#   Tools\test_touch.ps1 -LeftHanded                with everything mirrored
#   Tools\test_touch.ps1 -Bar                       in the FPS view with the turn bar
#   Tools\test_touch.ps1 -Pictures C:\Temp\Shots     also saves a screenshot every two seconds
param([int]$Seconds = 24, [string]$Pictures = '', [switch]$Buttons, [switch]$LeftHanded, [switch]$Bar, [string]$Engine = 'C:\MYEngines\UE_5.9')
$ErrorActionPreference = 'Stop'

$project = Split-Path $PSScriptRoot -Parent
$log = "$project\Saved\Logs\ToonTouch$(if ($Buttons) { 'Buttons' })$(if ($LeftHanded) { 'Left' })$(if ($Bar) { 'Bar' }).log"
$arguments = "`"$project\Tankyard.uproject`" /Game/Tankyard/Maps/MainMenu -game -RenderOffscreen -windowed -ForceRes -ResX=1600 -ResY=720 -nosound -unattended -nosplash -ToonNoSave -ToonAuto=practice -ToonTouch $(if ($Buttons) { '-ToonButtons' }) $(if ($LeftHanded) { '-ToonLeftHanded' }) $(if ($Bar) { '-ToonFps -ToonBar' }) -ToonTank=0 -ToonBots=4 -ToonRounds=1 -ToonQuitAfter=$Seconds `"-abslog=$log`""
if ($Pictures) { New-Item -ItemType Directory -Force $Pictures | Out-Null; $arguments += " -ToonShots=$($Pictures -replace '\\', '/')" }

$process = Start-Process "$Engine\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" -ArgumentList $arguments -PassThru -WindowStyle Hidden
if (-not $process.WaitForExit(($Seconds + 120) * 1000)) { Stop-Process -Id $process.Id -Force; throw "Did not finish. See $log" }

$drove = Select-String -Path $log -Pattern '\[Auto\].*drove (\d+) m' | Select-Object -Last 1
$metres = if ($drove) { [int]$drove.Matches[0].Groups[1].Value } else { 0 }
$fired = Select-String -Path $log -Pattern '\[Auto\].*fired (\d+) shells' | Select-Object -Last 1
$shells = if ($fired) { [int]$fired.Matches[0].Groups[1].Value } else { 0 }
$turned = Select-String -Path $log -Pattern '\[Auto\] a finger turned the tank by (\d+)' | Select-Object -Last 1
$degrees = if ($turned) { [int]$turned.Matches[0].Groups[1].Value } else { 0 }
$map = Select-String -Path $log -Pattern 'a finger tapped MAP while driving, the map is open' -Quiet

$zoom = Select-String -Path $log -Pattern 'a finger tapped ZOOM while driving, now it is step [12]' -Quiet

if ($degrees -lt 60) { "FAILED: a finger in the lobby turned the tank by $degrees degrees. See $log"; exit 1 }
if (-not $map) { "FAILED: a finger on MAP did not open the map. See $log"; exit 1 }
if (-not $zoom) { "FAILED: a finger on ZOOM did not change the zoom. See $log"; exit 1 }
if ($shells -lt 2) { "FAILED: only $shells shells were fired. Is something lying over the aim stick or FIRE? See $log"; exit 1 }
if ($metres -lt 10) { "FAILED: the tank only moved $metres m. Is something lying over the touch controls? See $log"; exit 1 }
"PASSED: a finger turned the tank in the lobby by $degrees degrees, the joystick drove it $metres m, $(if ($Buttons) { 'FIRE and the gun buttons' } elseif ($Bar) { 'the turn bar' } else { 'the aim stick' }) fired $shells shells, and MAP and ZOOM worked in between"
