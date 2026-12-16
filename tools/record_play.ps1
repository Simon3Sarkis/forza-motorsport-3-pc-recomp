# Play Forza Motorsport 3 normally while recording your controller (player 1) as a replayable input script.
# Usage: tools\record_play.ps1 [-Profile intro1] [-Save <folder to start a new profile from>]
#   The profile lives in work\userdata\<Profile> and carries on from session to session (a new
#   profile starts empty, or as a copy of -Save). Each session's recording goes to
#   work\recordings\<Profile>_<date-time>.txt. Quit the game normally when done. Replay one with
#   tools\run_script.ps1 -Script <recording> -Name <new name> -Save <the profile as it was before>.
param([string]$Profile = 'intro1', [string]$Save)

$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$bin = Join-Path $root 'out\build\win-amd64-relwithdebinfo'
if (Get-Process forza3 -ErrorAction SilentlyContinue) { throw 'forza3 is already running' }

# Same staging as run_script.ps1: runtime DLLs, config, game junctions.
Get-ChildItem (Join-Path $root 'third_party\rexglue-sdk\out\win-amd64') -Filter *.dll | Copy-Item -Destination $bin -Force
Copy-Item (Join-Path $root 'config\forza3.runtime.toml') (Join-Path $bin 'forza3.toml') -Force
if (-not (Test-Path (Join-Path $bin 'game'))) { cmd /c mklink /J "$(Join-Path $bin 'game')" "$(Join-Path $root 'game')" | Out-Null }
if (-not (Test-Path (Join-Path $bin 'disc2')) -and (Test-Path (Join-Path $root 'disc2'))) { cmd /c mklink /J "$(Join-Path $bin 'disc2')" "$(Join-Path $root 'disc2')" | Out-Null }

$userData = Join-Path $root "work\userdata\$Profile"
if (Test-Path $userData) {
    if ($Save) { throw "profile $userData exists already; -Save only starts a new one" }
    # Keep the profile as it was at the start of this session, so the recording can be replayed from it.
    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
    $before = Join-Path $root "work\saves\$Profile`_$stamp"
    Copy-Item $userData $before -Recurse
} else {
    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
    New-Item -ItemType Directory -Force $userData | Out-Null
    if ($Save) { Copy-Item (Join-Path (Resolve-Path $Save).Path '*') $userData -Recurse -Force }
}
$Name = "$Profile`_$stamp"
$recDir = Join-Path $root 'work\recordings'
New-Item -ItemType Directory -Force $recDir | Out-Null
$rec = Join-Path $recDir "$Name.txt"

# Paths relative to the exe folder: game arguments with spaces are split.
$args = @("--user_data_root=..\..\..\work\userdata\$Profile", "--cache_root=..\..\..\work\cache",
          "--dlc_content_root=..\..\..\work\dlc", "--input_record=..\..\..\work\recordings\$Name.txt",
          "--log_max_file_size_mb=1024")
$p = Start-Process (Join-Path $bin 'forza3.exe') -WorkingDirectory $bin -ArgumentList $args -PassThru
"forza3 started (process $($p.Id)); recording to $rec"
$p.WaitForExit()
$lines = (Get-Content $rec | Measure-Object -Line).Lines
"game closed; $lines lines recorded in $rec; profile in $userData"
