# Runs a game test under the shared run lock (F:\Xbox 360 Recomps\_shared\ORDER.md: one game process at a time on
# the whole PC). Waits while another session holds the lock, takes it, runs, and always releases it.
# Usage: & .\tools\run_locked.ps1 -What 'pc settings test' -Run { & .\tools\run_script.ps1 -Script ... -Name ... }
param([Parameter(Mandatory = $true)][string]$What, [Parameter(Mandatory = $true)][scriptblock]$Run,
      [int]$MaxWaitMinutes = 60)

$lock = 'F:\Xbox 360 Recomps\_shared\locks\run.lock'
$deadline = (Get-Date).AddMinutes($MaxWaitMinutes)
while (Test-Path $lock) {
  if ((Get-Date) -gt $deadline) { throw "run lock still held after $MaxWaitMinutes min: $(Get-Content $lock)" }
  Start-Sleep -Seconds 20
}
"Forza3 $What $(Get-Date -Format s)" | Set-Content $lock -Encoding utf8
"lock taken $(Get-Date -Format HH:mm:ss): $(Get-Content $lock)"
try {
  & $Run
} finally {
  Remove-Item $lock -Force -ErrorAction SilentlyContinue
  "lock released $(Get-Date -Format HH:mm:ss)"
}
