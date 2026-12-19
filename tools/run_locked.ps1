# Runs a game test under the shared run lock (F:\Xbox 360 Recomps\_shared\ORDER.md: one game process at a time on
# the whole PC). Fair queue (_shared\locks\queue.txt): while waiting it keeps wait\forza3.txt; it takes the lock only
# when the lock is free and no other wait file is older than its own; it deletes its wait file when it takes the
# lock, and always releases the lock. Keep one call (a batch included) to ~15 min.
# Usage: & .\tools\run_locked.ps1 -What 'pc settings test' -Run { & .\tools\run_script.ps1 -Script ... -Name ... }
param([Parameter(Mandatory = $true)][string]$What, [Parameter(Mandatory = $true)][scriptblock]$Run,
      [int]$MaxWaitMinutes = 120)

$locks = 'F:\Xbox 360 Recomps\_shared\locks'
$lock = Join-Path $locks 'run.lock'
$waitDir = Join-Path $locks 'wait'
$mine = Join-Path $waitDir 'forza3.txt'
$deadline = (Get-Date).AddMinutes($MaxWaitMinutes)
New-Item -ItemType Directory -Force $waitDir | Out-Null
# A new wait file each call: anyone already waiting goes first (rule 4).
"Forza3 $What $(Get-Date -Format s)" | Set-Content $mine -Encoding utf8
$since = (Get-Item $mine).LastWriteTime
"waiting since $(Get-Date -Format HH:mm:ss)"
try {
  while ($true) {
    if ((Get-Date) -gt $deadline) {
      throw "run lock not ours after $MaxWaitMinutes min: $(Get-Content $lock -ErrorAction SilentlyContinue)"
    }
    # Older waiters go first (a wait file more than 3 h old counts as left behind).
    $older = Get-ChildItem $waitDir -Filter *.txt -ErrorAction SilentlyContinue |
      Where-Object { $_.FullName -ne $mine -and $_.LastWriteTime -lt $since -and
                     $_.LastWriteTime -gt (Get-Date).AddHours(-3) }
    if (-not $older -and -not (Test-Path $lock)) {
      try {
        # Taken in one step: CreateNew fails if another session took it first.
        $f = [System.IO.File]::Open($lock, [System.IO.FileMode]::CreateNew, [System.IO.FileAccess]::Write)
        $bytes = [System.Text.Encoding]::UTF8.GetBytes("Forza3 $What $(Get-Date -Format s)`r`n")
        $f.Write($bytes, 0, $bytes.Length); $f.Close(); break
      } catch { }
    }
    Start-Sleep -Seconds 2
  }
} finally {
  Remove-Item $mine -Force -ErrorAction SilentlyContinue
}
"lock taken $(Get-Date -Format HH:mm:ss): $(Get-Content $lock)"
try {
  & $Run
} finally {
  Remove-Item $lock -Force -ErrorAction SilentlyContinue
  "lock released $(Get-Date -Format HH:mm:ss)"
}
