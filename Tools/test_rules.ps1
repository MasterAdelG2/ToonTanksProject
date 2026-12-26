# Runs the automated rule tests (Source/ToonTanks/Tests) without opening the editor window.
param([string]$Filter = 'ToonTanks', [string]$Engine = 'C:\MYEngines\UE_5.9')
$ErrorActionPreference = 'Stop'

$project = Split-Path $PSScriptRoot -Parent
$log = "$project\Saved\Logs\ToonRules.log"
& "$Engine\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "$project\ToonTanks.uproject" "-ExecCmds=Automation RunTests $Filter;Quit" '-testexit=Automation Test Queue Empty' -unattended -nopause -nosplash -nullrhi -nosound "-abslog=$log" | Out-Null

$results = Select-String -Path $log -Pattern 'Test Completed\. Result=\{(\w+)\} Name=\{([^}]*)\}'
foreach ($r in $results) { '{0,-8} {1}' -f $r.Matches[0].Groups[1].Value, $r.Matches[0].Groups[2].Value }
Select-String -Path $log -Pattern 'LogAutomationController: Error|Error: .*ToonTests' | Select-Object -First 40 | ForEach-Object { $_.Line -replace '^\[[^\]]*\]\[[^\]]*\]', '' }

$failed = @($results | Where-Object { $_.Matches[0].Groups[1].Value -ne 'Success' }).Count
"$($results.Count) tests, $failed failed"
if ($results.Count -eq 0 -or $failed -gt 0) { exit 1 }
