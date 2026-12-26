# Starts a host and some clients on this PC and lets them play complete rounds over the network:
# find the match with LAN discovery, join, choose a tank, get ready, fight, agree on the winner, return to the lobby.
#
#   Tools\test_multiplayer.ps1                       one host, one client, one bot
#   Tools\test_multiplayer.ps1 -Clients 3 -Rounds 2
#   Tools\test_multiplayer.ps1 -Teams               as two teams
#   Tools\test_multiplayer.ps1 -Lag 60 -Loss 2       with a bad connection
#   Tools\test_multiplayer.ps1 -Online              over Epic Online Services instead of LAN, needs the Client Secret and internet
#   Tools\test_multiplayer.ps1 -Tank 9               the guests drive this tank, counted from 0 (9 is the Dozer)
#   Tools\test_multiplayer.ps1 -Show                 with windows, to watch it
param(
	[int]$Clients = 1,
	[int]$Bots = 1,
	[int]$Rounds = 1,
	[int]$Seconds = 170,
	[int]$Lag = 0,
	[int]$Loss = 0,
	[int]$Tank = -1,
	[switch]$Teams,
	[switch]$Online,
	[switch]$Show,
	[string]$More = '', # further arguments for every copy
	[string]$Engine = 'C:\MYEngines\UE_5.9'
)
$ErrorActionPreference = 'Stop'

$project = Split-Path $PSScriptRoot -Parent
$exe = "$Engine\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$logs = "$project\Saved\Logs\Multiplayer"
Remove-Item "$logs\*.log" -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $logs | Out-Null

$common = @("`"$project\ToonTanks.uproject`"", '/Game/ToonTanks/Maps/MainMenu', '-game', '-unattended', '-nosplash', '-nopause', '-ToonNoSave', "-ToonRounds=$Rounds",
	'-ini:Game:[/Script/ToonTanks.ToonSettings]:ZoneDelaySeconds=15,[/Script/ToonTanks.ToonSettings]:ZoneCloseSeconds=25,[/Script/ToonTanks.ToonSettings]:ResultsSeconds=5')
if ($Show) { $common += '-windowed', '-ResX=960', '-ResY=540' } else { $common += '-nullrhi', '-nosound' }
if ($More) { $common += $More }
if ($Lag -or $Loss) { $common += "-PktLag=$Lag", "-PktLagVariance=$([int]($Lag / 4))", "-PktLoss=$Loss" }

$way = if ($Online) { 'online' } else { 'lan' }
$copies = @()
$copies += [pscustomobject]@{ Name = 'Host'; Extra = @("-ToonAuto=host$way", "-ToonPlayers=$($Clients + 1)", "-ToonBots=$Bots") + $(if ($Teams) { '-ToonTeams' }) }
for ($i = 1; $i -le $Clients; $i++) { $copies += [pscustomobject]@{ Name = "Guest$i"; Extra = @("-ToonAuto=join$way") + $(if ($Online) { '-ToonNewDevice' }) + $(if ($Tank -ge 0) { "-ToonTank=$Tank" }) } }

foreach ($copy in $copies) {
	$arguments = $common + $copy.Extra + "-ToonProfile=$($copy.Name)" + "-abslog=`"$logs\$($copy.Name).log`""
	$process = Start-Process $exe -ArgumentList $arguments -PassThru -WindowStyle Hidden
	$copy | Add-Member Process $process
	if ($Online) {
		# All copies on this PC share one place for their Epic account, so each has to be signed in before the next one makes a new account.
		$limit = (Get-Date).AddSeconds(60)
		$log = "$logs\$($copy.Name).log"
		while ((Get-Date) -lt $limit -and -not $process.HasExited -and -not ((Test-Path $log) -and (Select-String $log -Pattern 'LogToon.*EOS: (signed in|could not|sign-in failed)' -Quiet))) { Start-Sleep -Milliseconds 300 }
	}
}

$deadline = (Get-Date).AddSeconds($Seconds)
while ((Get-Date) -lt $deadline -and ($copies | Where-Object { -not $_.Process.HasExited })) { Start-Sleep -Milliseconds 500 }
$late = $copies | Where-Object { -not $_.Process.HasExited }
$late | ForEach-Object { Stop-Process -Id $_.Process.Id -Force }

$ok = -not $late
if ($late) { "NOT FINISHED in $Seconds s: $($late.Name -join ', ')" }

$results = @{}
foreach ($copy in $copies) {
	"---- $($copy.Name)"
	$file = "$logs\$($copy.Name).log"
	$lines = @(Select-String -Path $file -Pattern '\[Auto\] (.*)' | ForEach-Object { $_.Matches[0].Groups[1].Value })
	$lines
	$results[$copy.Name] = @($lines | Where-Object { $_ -match '^result' } | ForEach-Object { $_ -replace '^result after \d+s ', '' })
	if (-not ($lines -match '^finished')) { $ok = $false; 'did not finish' }
	$bad = Select-String -Path $file -Pattern 'Fatal error|Ensure condition|LogToon: Error|LogToon: Warning: EOS|Assertion failed|LogNet: Error|LogScript: (Error|Warning)|Unhandled Exception' | Select-Object -First 8
	if ($bad) { $ok = $false; $bad | ForEach-Object { '   ! ' + ($_.Line -replace '^\[[^\]]*\]\[[^\]]*\]', '') } }
}

# Everybody must have seen the same ranking.
foreach ($copy in $copies | Select-Object -Skip 1) {
	for ($r = 0; $r -lt $Rounds; $r++) {
		if ($results['Host'][$r] -ne $results[$copy.Name][$r]) { $ok = $false; "ROUND $($r + 1): Host and $($copy.Name) disagree" }
	}
}
if ($ok) { "PASSED: $($copies.Count) copies, $Rounds round(s)" } else { 'FAILED'; exit 1 }
