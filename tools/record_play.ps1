# Play Forza Motorsport 3 normally while recording your controller (player 1) as a replayable input script.
# Usage: tools\record_play.ps1 -Name intro1 [-Save work\userdata\<earlier run>]
#   Saves go to work\userdata\<Name> (a fresh test folder, or a copy of -Save), the recording to
#   work\recordings\<Name>.txt. Quit the game normally when done. Replay it with
#   tools\run_script.ps1 -Script work\recordings\<Name>.txt -Name <new name> [-Save ...].
param([Parameter(Mandatory)][string]$Name, [string]$Save)

$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$bin = Join-Path $root 'out\build\win-amd64-relwithdebinfo'
if (Get-Process forza3 -ErrorAction SilentlyContinue) { throw 'forza3 is already running' }

# Same staging as run_script.ps1: runtime DLLs, config, game junctions.
Get-ChildItem (Join-Path $root 'third_party\rexglue-sdk\out\win-amd64') -Filter *.dll | Copy-Item -Destination $bin -Force
Copy-Item (Join-Path $root 'config\forza3.runtime.toml') (Join-Path $bin 'forza3.toml') -Force
if (-not (Test-Path (Join-Path $bin 'game'))) { cmd /c mklink /J "$(Join-Path $bin 'game')" "$(Join-Path $root 'game')" | Out-Null }
if (-not (Test-Path (Join-Path $bin 'disc2')) -and (Test-Path (Join-Path $root 'disc2'))) { cmd /c mklink /J "$(Join-Path $bin 'disc2')" "$(Join-Path $root 'disc2')" | Out-Null }

$userData = Join-Path $root "work\userdata\$Name"
if (Test-Path $userData) { throw "user data folder $userData exists; pick another -Name" }
New-Item -ItemType Directory -Force $userData | Out-Null
if ($Save) { Copy-Item (Join-Path (Resolve-Path $Save).Path '*') $userData -Recurse -Force }
$recDir = Join-Path $root 'work\recordings'
New-Item -ItemType Directory -Force $recDir | Out-Null
$rec = Join-Path $recDir "$Name.txt"
if (Test-Path $rec) { throw "recording $rec exists; pick another -Name" }

# Paths relative to the exe folder: game arguments with spaces are split.
$args = @("--user_data_root=..\..\..\work\userdata\$Name", "--cache_root=..\..\..\work\cache",
          "--dlc_content_root=..\..\..\work\dlc", "--input_record=..\..\..\work\recordings\$Name.txt",
          "--log_max_file_size_mb=1024")
$p = Start-Process (Join-Path $bin 'forza3.exe') -WorkingDirectory $bin -ArgumentList $args -PassThru
"forza3 started (process $($p.Id)); recording to $rec"
$p.WaitForExit()
$lines = (Get-Content $rec | Measure-Object -Line).Lines
"game closed; $lines lines recorded in $rec; saves in $userData"
