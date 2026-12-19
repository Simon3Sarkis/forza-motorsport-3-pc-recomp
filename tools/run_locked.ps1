# Runs a game test under the shared run lock (F:\Xbox 360 Recomps\_shared\ORDER.md: one game process at a time on
# the whole PC). Waits while another session holds the lock, takes it, runs, and always releases it.
# Usage: & .\tools\run_locked.ps1 -What 'pc settings test' -Run { & .\tools\run_script.ps1 -Script ... -Name ... }
param([Parameter(Mandatory = $true)][string]$What, [Parameter(Mandatory = $true)][scriptblock]$Run,
      [int]$MaxWaitMinutes = 60)

$lock = 'F:\Xbox 360 Recomps\_shared\locks\run.lock'
$deadline = (Get-Date).AddMinutes($MaxWaitMinutes)
# Taken in one step (CreateNew fails while the file exists), checked 4 times a second (other sessions run back to back).
while ($true) {
  try {
    $f = [System.IO.File]::Open($lock, [System.IO.FileMode]::CreateNew, [System.IO.FileAccess]::Write)
    $bytes = [System.Text.Encoding]::UTF8.GetBytes("Forza3 $What $(Get-Date -Format s)`r`n")
    $f.Write($bytes, 0, $bytes.Length); $f.Close(); break
  } catch {
    if ((Get-Date) -gt $deadline) { throw "run lock still held after $MaxWaitMinutes min: $(Get-Content $lock)" }
    Start-Sleep -Milliseconds 250
  }
}
"lock taken $(Get-Date -Format HH:mm:ss): $(Get-Content $lock)"
try {
  & $Run
} finally {
  Remove-Item $lock -Force -ErrorAction SilentlyContinue
  "lock released $(Get-Date -Format HH:mm:ss)"
}
