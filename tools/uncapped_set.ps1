# Several uncapped.ps1 runs in one turn of the shared queue: tools/uncapped_set.ps1 -List <file>, a line per run:
#   <name>|<uncapped.ps1 arguments>
# A line bin=<folder> runs the ones after it from a frozen copy of the build folder (run_script.ps1, FORZA3_BIN).
# A run whose log already reached "phase: end" is skipped, so after a 76 the same call goes on where it stopped (an
# interrupted run gets a new name: _b, _c, ...). Keep a set under about 12 minutes (a run takes 2.5 to 3).
param([Parameter(Mandatory)][string]$List)
Set-Location (Split-Path $PSScriptRoot -Parent)
foreach ($line in Get-Content $List) {
  if (-not $line.Trim()) { continue }
  if ($line -like 'bin=*') { $env:FORZA3_BIN = $line.Substring(4).Trim(); continue }
  $name, $rest = $line -split '\|', 2
  $done = $false; $use = $null
  foreach ($suffix in '', '_b', '_c', '_d', '_e', '_f', '_g', '_h', '_i', '_j', '_k', '_l') {
    $n = "$name$suffix"
    if ((Test-Path "work\runs\$n.log") -and (Select-String -Path "work\runs\$n.log" -Pattern 'phase: end' -Quiet)) { $done = $true; break }
    if (-not (Test-Path "work\userdata\$n")) { $use = $n; break }
  }
  if ($done -or -not $use) { continue }
  Invoke-Expression "& .\tools\uncapped.ps1 -Name $use $rest" | Where-Object { $_ -notmatch '\[error\]|input_script' }
}
