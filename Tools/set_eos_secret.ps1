# Puts the game's Client Secret into Config/DefaultEngine.ini without showing it anywhere.
#
# Copy it first: https://dev.epicgames.com/portal > Toon Tanks > Product Settings > SDK Download & Credentials,
# the copy button next to Client Secret. Then run this.
$ErrorActionPreference = 'Stop'

$ini = Join-Path (Split-Path $PSScriptRoot -Parent) 'Config\DefaultEngine.ini'
$text = [IO.File]::ReadAllText($ini)
$secret = "$(Get-Clipboard -Raw)".Trim()

if ($secret -notmatch '^[A-Za-z0-9+/=_-]{30,90}$') { throw 'The clipboard does not hold a Client Secret. Press the copy button next to it in the portal, then run this again.' }
if ($text -match "(?m)^(ProductId|SandboxId|DeploymentId|ClientId)=$([regex]::Escape($secret))\s*$") { throw "That is the $($Matches[1]), not the Client Secret." }
if ($text -notmatch '(?m)^ClientSecret=') { throw "No ClientSecret line in $ini." }

[IO.File]::WriteAllText($ini, ($text -replace '(?m)^ClientSecret=[^\r\n]*', "ClientSecret=$secret"))
Set-Clipboard -Value 'done' # nobody pastes it into a chat by accident
"The Client Secret is in place ($($secret.Length) characters). Online play is ready to be tested."
