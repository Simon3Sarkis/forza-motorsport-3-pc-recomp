# Runs a game test under the shared run slots (F:\Xbox 360 Recomps\_shared\locks\queue.txt). Two slots, run.lock and
# run2.lock. Fair queue: while waiting it keeps wait\forza3.txt; it takes a slot only when no other wait file is older
# than its own; it deletes its wait file when it takes the slot(s), and always releases what it took.
# Picture, menu, input and function checks take one free slot (run.lock first). -Timing (frame time, stutter, hitches,
# cold shaders, stopwatch speed) waits until both are free and takes both, so no other game runs meanwhile.
# Keep one call (a batch included) to ~15 min, at most 2 runs.
# Usage: & .\tools\run_locked.ps1 -What 'pc settings test' -Run { & .\tools\run_script.ps1 -Script ... -Name ... }
#        & .\tools\run_locked.ps1 -Timing -What 'perf_race x2' -Run { ... }
param([Parameter(Mandatory = $true)][string]$What, [Parameter(Mandatory = $true)][scriptblock]$Run,
      [switch]$Timing, [int]$MaxWaitMinutes = 120)

$locks = 'F:\Xbox 360 Recomps\_shared\locks'
$slots = @((Join-Path $locks 'run.lock'), (Join-Path $locks 'run2.lock'))
$waitDir = Join-Path $locks 'wait'
$mine = Join-Path $waitDir 'forza3.txt'
$deadline = (Get-Date).AddMinutes($MaxWaitMinutes)
$label = if ($Timing) { "Forza3 [timing, both slots] $What" } else { "Forza3 $What" }
$taken = @()

function New-Slot([string]$path) {
  # Taken in one step: CreateNew fails if another session took it first.
  try {
    $f = [System.IO.File]::Open($path, [System.IO.FileMode]::CreateNew, [System.IO.FileAccess]::Write)
    $bytes = [System.Text.Encoding]::UTF8.GetBytes("$label $(Get-Date -Format s)`r`n")
    $f.Write($bytes, 0, $bytes.Length); $f.Close(); return $true
  } catch { return $false }
}

New-Item -ItemType Directory -Force $waitDir | Out-Null
# A new wait file each call: anyone already waiting goes first (rule 4).
"$label $(Get-Date -Format s)" | Set-Content $mine -Encoding utf8
$since = (Get-Item $mine).LastWriteTime
"waiting since $(Get-Date -Format HH:mm:ss)$(if ($Timing) { ' (timing: both slots)' })"
try {
  while ($true) {
    if ((Get-Date) -gt $deadline) {
      throw "run slot(s) not ours after $MaxWaitMinutes min: $($slots | ForEach-Object { Get-Content $_ -ErrorAction SilentlyContinue })"
    }
    # Older waiters go first (a wait file more than 60 min old counts as left behind, rule 5).
    $older = Get-ChildItem $waitDir -Filter *.txt -ErrorAction SilentlyContinue |
      Where-Object { $_.FullName -ne $mine -and $_.LastWriteTime -lt $since -and
                     $_.LastWriteTime -gt (Get-Date).AddMinutes(-60) }
    if (-not $older) {
      if ($Timing) {
        if (-not (Test-Path $slots[0]) -and -not (Test-Path $slots[1])) {
          if (New-Slot $slots[0]) {
            if (New-Slot $slots[1]) { $taken = $slots; break }
            Remove-Item $slots[0] -Force -ErrorAction SilentlyContinue  # someone took the second: let go, retry
          }
        }
      } else {
        foreach ($s in $slots) {
          if (-not (Test-Path $s) -and (New-Slot $s)) { $taken = @($s); break }
        }
        if ($taken.Count) { break }
      }
    }
    Start-Sleep -Seconds 2
  }
} finally {
  Remove-Item $mine -Force -ErrorAction SilentlyContinue
}
"slot(s) taken $(Get-Date -Format HH:mm:ss): $(($taken | ForEach-Object { Split-Path $_ -Leaf }) -join ', ')"
try {
  & $Run
} finally {
  foreach ($s in $taken) { Remove-Item $s -Force -ErrorAction SilentlyContinue }
  "slot(s) released $(Get-Date -Format HH:mm:ss)"
}
