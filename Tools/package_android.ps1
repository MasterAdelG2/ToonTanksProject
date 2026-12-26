# Packages an installable APK into Saved\Android.
#
#   Tools\package_android.ps1              development build for phones (arm64)
#   Tools\package_android.ps1 -Shipping    release build for phones
#   Tools\package_android.ps1 -Emulator    development build for the Android emulator (x64)
#   -SkipCook                              reuse the last cooked content when only code changed
param(
	[switch]$Shipping,
	[switch]$Emulator,
	[switch]$SkipCook,
	[string]$Engine = 'C:\MYEngines\UE_5.9'
)
$ErrorActionPreference = 'Stop'
$project = Split-Path $PSScriptRoot -Parent

# Gradle 8.13 runs on Java 17 to 23. Recent Android Studio versions bring a newer one, so look for a suitable JDK.
function Get-JavaMajor([string]$path) {
	$exe = Join-Path $path 'bin\java.exe'
	if (-not (Test-Path $exe)) { return 0 }
	$release = Join-Path $path 'release'
	$text = if (Test-Path $release) { Get-Content $release -Raw } else { '' }
	if ($text -match 'JAVA_VERSION="(\d+)') { return [int]$Matches[1] }
	return 0
}
$candidates = @($env:JAVA_HOME) + @(Get-ChildItem "$HOME\jdk*", "$HOME\.jdks\*", "$env:ProgramFiles\Java\*", "$env:ProgramFiles\Eclipse Adoptium\*", "$env:ProgramFiles\Microsoft\jdk*" -Directory -ErrorAction SilentlyContinue | Select-Object -ExpandProperty FullName)
$java = $candidates | Where-Object { $_ } | Where-Object { $v = Get-JavaMajor $_; $v -ge 17 -and $v -le 23 } | Select-Object -First 1
if (-not $java) { throw 'No JDK between 17 and 23 found. Install JDK 21 and set JAVA_HOME to it.' }
$env:JAVA_HOME = $java
"Using Java from $java"

$config = if ($Shipping) { 'Shipping' } else { 'Development' }
$architecture = if ($Emulator) { 'x64' } else { 'arm64' }
$output = "$project\Saved\Android\$config-$architecture"

$arguments = @('BuildCookRun', "-project=$project\ToonTanks.uproject", '-noP4', '-utf8output', '-unattended', '-nocompileeditor',
	'-platform=Android', '-cookflavor=ASTC', "-clientconfig=$config", "-clientarchitecture=$architecture",
	'-build', '-cook', '-stage', '-pak', '-iostore', '-compressed', '-package', '-archive', "-archivedirectory=$output")
if ($Shipping) { $arguments += '-nodebuginfo' }
if ($SkipCook) { $arguments = $arguments -replace '^-cook$', '-skipcook' }

$log = "$project\Saved\Logs\PackageAndroid-$config-$architecture.log"
New-Item -ItemType Directory -Force (Split-Path $log) | Out-Null
& "$Engine\Engine\Build\BatchFiles\RunUAT.bat" @arguments *> $log
$code = $LASTEXITCODE

Select-String -Path $log -Pattern 'BUILD SUCCESSFUL|BUILD FAILED|AutomationTool exiting|ERROR:|error:|Error:' | Select-Object -Last 20 | ForEach-Object { $_.Line.Trim() }
Get-ChildItem $output -Recurse -Filter *.apk -ErrorAction SilentlyContinue | ForEach-Object { '{0}  {1:N0} MB' -f $_.FullName, ($_.Length / 1MB) }
if ($code -ne 0) { "FAILED, see $log"; exit $code }
