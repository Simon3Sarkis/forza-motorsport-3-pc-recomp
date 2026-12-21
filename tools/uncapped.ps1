# Uncapped race runs (tests/input/uncapped.txt): FPS, frame cost and the race clock at one setting.
# Run through the shared runner only:
#   game_run.ps1 -Timing -Label "Forza3: uncapped" -Command "powershell -NoProfile -ExecutionPolicy Bypass -File tools\uncapped.ps1 -Name u720 -Scale 1 -Rate unlocked"
# -Cores 8 pins the game to its first 8 logical processors (4 cores / 8 threads: a low-end PC's stand-in).
param([Parameter(Mandatory)][string]$Name, [int]$Scale = 1, [string]$Rate = 'unlocked', [int]$Cores = 0,
      [string]$Extra = '')
$root = Split-Path $PSScriptRoot -Parent
Set-Location $root
$gameArgs = @("--frame_rate=$Rate", "--draw_resolution_scale_x=$Scale", "--draw_resolution_scale_y=$Scale",
              '--debug_log_frame_timing=100000', '--forza3_log_frame_time=true')
if ($Extra) { $gameArgs += $Extra -split ' ' }
if ($Cores -gt 0) {
  # The game inherits this process's affinity.
  (Get-Process -Id $PID).ProcessorAffinity = [IntPtr]([int64]([math]::Pow(2, $Cores) - 1))
}
& .\tools\run_script.ps1 -Script tests\input\uncapped.txt -Name $Name -Save work\saves\after_intro1 -Timeout 260 -GameArgs $gameArgs
