# Lets ten bots fight many rounds without a picture, much faster than real time, and prints how long a round lasts
# and how well each tank does. Run it after changing numbers in DT_Tanks.
#
#   Tools\test_balance.ps1                 50 rounds, two or three minutes. Good enough to see that nothing is broken
#   Tools\test_balance.ps1 -Rounds 100     200 rounds, ten minutes. Take this one before you change numbers
#   Tools\test_balance.ps1 -Teams          five against five
#   Tools\test_balance.ps1 -Duels          one against one: every tank fights every other one, ten times each
#   Tools\test_balance.ps1 -Duels -Tank 3  only the fights of this tank, counted from 0, to try out a new number quickly
#   Tools\test_balance.ps1 -Level hard     with easy, normal or hard bots. Hard ones aim about as well as people with the aim help
#
# With ten tanks an even split is 10% wins each, an average place of 5.5, and 30% "Out early" (among the first three).
# Anything between 5% and 17% wins feels fair. The average place tells more than the wins, because every round counts for
# every tank. "Luck" is how far it can be off by chance: a smaller difference than twice that means nothing.
# In a team match every tank should win about half of its rounds.
# Bots do not play like people, so treat this as a warning light and trust real matches more.
param([int]$Rounds = 0, [int]$Copies = 2, [switch]$Teams, [switch]$Duels, [int]$Tank = -1, [string]$Level = 'normal', [string]$Engine = 'C:\MYEngines\UE_5.9')
$ErrorActionPreference = 'Stop'

$project = Split-Path $PSScriptRoot -Parent
$logs = "$project\Saved\Logs\Balance"
New-Item -ItemType Directory -Force $logs | Out-Null
Remove-Item "$logs\*.log" -ErrorAction SilentlyContinue

if ($Duels) {
	if (-not $Rounds) { $Rounds = 5 }
	$running = 1..$Copies | ForEach-Object {
		$arguments = "`"$project\ToonTanks.uproject`" `"-ExecCmds=Automation RunTests ToonBalance.Duels;Quit`" `"-testexit=Automation Test Queue Empty`" -unattended -nopause -nosplash -nullrhi -nosound -ToonBotLevel=$Level -ToonRounds=$Rounds $(if ($Tank -ge 0) { "-ToonTank=$Tank" }) `"-abslog=$logs\duels$_.log`""
		Start-Process "$Engine\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" -ArgumentList $arguments -PassThru -WindowStyle Hidden
	}
	$running | ForEach-Object { if (-not $_.WaitForExit((120 + $Rounds * 45 * 5) * 1000)) { Stop-Process -Id $_.Id -Force } }

	$wins = @{}
	$fights = @{}
	foreach ($line in Select-String -Path "$logs\duels*.log" -Pattern '\[Duel\] (\w+) (\d+) - (\d+) (\w+), draws (\d+)') {
		$one, $a, $b, $other, $draws = $line.Matches[0].Groups[1..5].Value
		foreach ($side in @($one, $other, $a), @($other, $one, $b)) {
			$key = "$($side[0]) $($side[1])"
			# Nobody won a draw, so both get half of it.
			$wins[$key] += [int]$side[2] + [int]$draws / 2
			$fights[$key] += [int]$a + [int]$b + [int]$draws
		}
	}
	if (-not $fights.Count) { throw "No duels were fought. See $logs" }
	$names = $fights.Keys | ForEach-Object { ($_ -split ' ')[0] } | Sort-Object -Unique
	"Duels won in percent. Read each line from left to right: this tank against the one at the top. 50 is even."
	$names | ForEach-Object {
		$name = $_
		$row = [ordered]@{ Tank = $name; All = 0 }
		$sum = 0; $count = 0
		foreach ($other in $names) {
			$key = "$name $other"
			$row[$other] = if ($fights[$key]) { '{0:N0}' -f (100 * $wins[$key] / $fights[$key]) } else { '' }
			$sum += $wins[$key]; $count += $fights[$key]
		}
		$row.All = if ($count) { [int](100 * $sum / $count) } else { 0 }
		[pscustomobject]$row
	} | Sort-Object All -Descending | Format-Table -Property * -AutoSize | Out-String -Width 200
	return
}
if (-not $Rounds) { $Rounds = 25 }

$running = 1..$Copies | ForEach-Object {
	$arguments = "`"$project\ToonTanks.uproject`" /Game/ToonTanks/Maps/MainMenu -game -nullrhi -nosound -unattended -nosplash -benchmark -fps=30 -ToonNoSave -ToonProfile=Auto -ToonAuto=practice -ToonBots=9 -ToonBotLevel=$Level -ToonRounds=$Rounds $(if ($Teams) { '-ToonTeams' }) `"-abslog=$logs\copy$_.log`""
	Start-Process "$Engine\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" -ArgumentList $arguments -PassThru -WindowStyle Hidden
}
$running | ForEach-Object { if (-not $_.WaitForExit((60 + $Rounds * 8) * 1000)) { Stop-Process -Id $_.Id -Force } }

$seconds = @()
$results = foreach ($line in Select-String -Path "$logs\*.log" -Pattern '\[Auto\] result after (\d+)s draw=\d:(.*)$') {
	$seconds += [int]$line.Matches[0].Groups[1].Value
	foreach ($m in [regex]::Matches($line.Matches[0].Groups[2].Value, ' (\d+)\.(.+?)\(([^()]+) kills=(\d+) damage=(\d+)\)')) {
		# The tenth tank belongs to the automatic player. It aims better than the bots, so it does not count.
		if ($m.Groups[2].Value -ne 'Auto') {
			[pscustomobject]@{ Tank = $m.Groups[3].Value; Place = [int]$m.Groups[1].Value; Kills = [int]$m.Groups[4].Value; Damage = [int]$m.Groups[5].Value }
		}
	}
}
if (-not $seconds) { throw "No rounds were played. See $logs" }

$sorted = $seconds | Sort-Object
"$($sorted.Count) rounds: shortest $($sorted[0]) s, typical $($sorted[[int]($sorted.Count / 2)]) s, longest $($sorted[-1]) s"
$causes = Select-String -Path "$logs\*.log" -Pattern '\[Auto\] (\w+): .* by ' | ForEach-Object { $_.Matches[0].Groups[1].Value } | Group-Object | Sort-Object Count -Descending
"Knocked out by: $(($causes | ForEach-Object { "$($_.Name.ToLower()) $($_.Count)" }) -join ', ')"
$results | Group-Object Tank | ForEach-Object {
	$group = $_.Group
	$place = $group | Measure-Object Place -Average -StandardDeviation
	[pscustomobject]@{
		Tank = $_.Name
		Played = $_.Count
		Wins = '{0:P0}' -f (@($group | Where-Object Place -EQ 1).Count / $_.Count)
		'Average place' = '{0:N1}' -f $place.Average
		Luck = '+-{0:N1}' -f ($place.StandardDeviation / [Math]::Sqrt($_.Count))
		'Out early' = '{0:P0}' -f (@($group | Where-Object Place -GE 8).Count / $_.Count)
		'Knock-outs' = '{0:N2}' -f ($group | Measure-Object Kills -Average).Average
		Damage = '{0:N0}' -f ($group | Measure-Object Damage -Average).Average
	}
} | Sort-Object { [double]$_.'Average place' } | Format-Table -AutoSize
