# Run the game with a test input script, take screenshots, and wait for the script's quit.
# Usage: & .\tools\run_script.ps1 -Script tests\input\press_start.txt -At 10,20,30 [-Name run1] [-Timeout 180]
#        [-Save work\saves\main_menu]   start from a copy of this user-data folder (default: empty)
#        [-RenderDoc]  start under RenderDoc; `set renderdoc_capture 1` in the script captures a frame to work\rdc\<Name>\
# Every run gets its own user-data folder, work\userdata\<Name> (saves, profiles), so runs repeat;
# the shader cache is shared (work\cache). Your normal Documents\forza3 folder is not used.
# Screenshots go to work\snaps\<Name>_<t>s.png (t = seconds since the game started); the game's log
# is copied to work\runs\<Name>.log.
param([Parameter(Mandatory = $true)][string]$Script, [int[]]$At = @(), [string]$Name = '',
      [int]$Timeout = 300, [string]$Save = '', [string[]]$GameArgs = @(), [string]$Cache = '', [switch]$RenderDoc)

$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
# FORZA3_BIN: a frozen copy of the build folder (queued speed runs keep their version while new builds are made).
$bin = if ($env:FORZA3_BIN) { Join-Path $root $env:FORZA3_BIN } else { Join-Path $root 'out\build\win-amd64-relwithdebinfo' }
$scriptPath = (Resolve-Path $Script).Path
if (-not $Name) { $Name = [IO.Path]::GetFileNameWithoutExtension($scriptPath) + '_' + (Get-Date -Format 'HHmmss') }

# A game that has just quit can stay in the list for some seconds while Windows takes it down.
for ($i = 0; $i -lt 30 -and (Get-Process forza3 -ErrorAction SilentlyContinue); $i++) { Start-Sleep -Seconds 1 }
if (Get-Process forza3 -ErrorAction SilentlyContinue | Where-Object { -not $_.HasExited }) { throw 'forza3 is already running' }
# Same staging as iterate.ps1: runtime DLLs, config, game junction.
if (-not $env:FORZA3_BIN) { Get-ChildItem (Join-Path $root 'third_party\rexglue-sdk\out\win-amd64') -Filter *.dll | Copy-Item -Destination $bin -Force }
Copy-Item (Join-Path $root 'config\forza3.runtime.toml') (Join-Path $bin 'forza3.toml') -Force
if (-not (Test-Path (Join-Path $bin 'game'))) { cmd /c mklink /J "$(Join-Path $bin 'game')" "$(Join-Path $root 'game')" | Out-Null }
if (-not (Test-Path (Join-Path $bin 'disc2')) -and (Test-Path (Join-Path $root 'disc2'))) { cmd /c mklink /J "$(Join-Path $bin 'disc2')" "$(Join-Path $root 'disc2')" | Out-Null }

$userData = Join-Path $root "work\userdata\$Name"
if (Test-Path $userData) { throw "user data folder $userData exists; pick another -Name" }
New-Item -ItemType Directory -Force $userData | Out-Null
if ($Save) { Copy-Item (Join-Path (Resolve-Path $Save).Path '*') $userData -Recurse -Force; "save: $Save" }
# A relative -Cache is the project's (the game runs in the build folder: final_cold1's work\cache_final1 went there).
$cache = if (-not $Cache) { Join-Path $root 'work\cache' } elseif ([IO.Path]::IsPathRooted($Cache)) { $Cache } else { Join-Path $root $Cache }
New-Item -ItemType Directory -Force $cache | Out-Null

$before = Get-ChildItem (Join-Path $bin 'logs') -Filter *.log -ErrorAction SilentlyContinue | ForEach-Object FullName
# Start-Process joins arguments with spaces, so a path with spaces needs its own quotes.
# `snap <name>` lines in the script save the game's own frames to work\snaps\<Name>\<name>.bmp
# (converted to .png at the end). They can't be covered by other windows, unlike -At screen copies.
$snapDir = Join-Path $root "work\snaps\$Name"
$args = @("--input_script=`"$scriptPath`"", "--user_data_root=`"$userData`"", "--cache_root=`"$cache`"",
          "--input_script_snap_dir=`"$snapDir`"", "--dlc_content_root=`"$(Join-Path $root 'work\dlc')`"", "--log_max_file_size_mb=1024") + $GameArgs
# Owner's rule (2026-12-19): RTX 4090 only, never the Radeon 780M iGPU (it strains the small GPU).
if ($GameArgs | Where-Object { $_ -match 'vulkan_device=(?!0\b)' }) { throw "RTX 4090 only: don't pass --vulkan_device other than 0" }
# Only the process started here is waited for and, on a time-out, stopped (by its id).
if ($RenderDoc) {
  $rdc = Join-Path $root "work\rdc\$Name"; New-Item -ItemType Directory -Force $rdc | Out-Null
  $rdArgs = @('capture', '-w', '-d', "`"$bin`"", '-c', "`"$(Join-Path $rdc 'frame')`"", "`"$(Join-Path $bin 'forza3.exe')`"") + $args
  $game = Start-Process 'C:\Program Files\RenderDoc\renderdoccmd.exe' -WorkingDirectory $bin -ArgumentList $rdArgs -PassThru
} else {
  $game = Start-Process (Join-Path $bin 'forza3.exe') -WorkingDirectory $bin -ArgumentList $args -PassThru
}
$null = $game.Handle  # without this Windows PowerShell has no exit code later
$timedOut = $false
Start-Sleep -Seconds 1
"run $Name"
if ($At.Count -gt 0) { & (Join-Path $PSScriptRoot 'snap.ps1') -NoLaunch -At $At -Prefix $Name }

$deadline = (Get-Date).AddSeconds($Timeout)
while (-not $game.HasExited -and (Get-Date) -lt $deadline) { Start-Sleep -Milliseconds 500 }
if (-not $game.HasExited) {
  # Under RenderDoc the game is renderdoccmd's child: stop that child (by id) first.
  Get-CimInstance Win32_Process -Filter "ParentProcessId=$($game.Id)" | ForEach-Object { Stop-Process -Id $_.ProcessId -Force }
  $timedOut = $true
  Stop-Process -Id $game.Id -Force; "timed out after ${Timeout}s (script had no quit, or the game hung)"
}

$log = Get-ChildItem (Join-Path $bin 'logs') -Filter *.log | Where-Object { $before -notcontains $_.FullName } |
  Sort-Object LastWriteTime | Select-Object -Last 1
if (-not $log) { "no log: the game did not start (exit code $($game.ExitCode))"; exit 1 }
$runs = Join-Path $root 'work\runs'; New-Item -ItemType Directory -Force $runs | Out-Null
Copy-Item $log.FullName (Join-Path $runs "$Name.log") -Force
"log: work\runs\$Name.log"
$gpu = Select-String -Path (Join-Path $runs "$Name.log") -Pattern "Vulkan device '([^']+)'" | Select-Object -First 1
if ($gpu -and $gpu.Matches[0].Groups[1].Value -notmatch '4090') { Write-Warning "ran on $($gpu.Matches[0].Groups[1].Value), not the RTX 4090" }
elseif ($gpu) { "gpu: $($gpu.Matches[0].Groups[1].Value)" }
if (Test-Path $snapDir) {
  python -c "import glob,os,sys;from PIL import Image;fs=glob.glob(os.path.join(sys.argv[1],'*.bmp'));[(Image.open(f).save(f[:-4]+'.png'),os.remove(f)) for f in fs];print(f'snaps: {len(fs)} in work/snaps/{os.path.basename(sys.argv[1])}')" $snapDir
}
Select-String -Path $log.FullName -Pattern 'input_script|critical|FATAL|\[error\]' | ForEach-Object { $_.Line.Substring([Math]::Min(26, $_.Line.Length)) }
# 0 = the script's own end, 3 = not where it should be (require), 124 = timed out, 1 = no exit code or another graphics card.
$rc = if ($timedOut) { 124 } elseif ($null -eq $game.ExitCode -or ($gpu -and $gpu.Matches[0].Groups[1].Value -notmatch '4090')) { 1 } else { $game.ExitCode }
"exit code $rc"
exit $rc
