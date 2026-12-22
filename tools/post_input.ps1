# Window input for a test run: watches work\snaps\<Name> for snaps called do_<n>_<action>[_<arg>...] and posts that
# action to the game's window (messages to that window only: no focus needed, nothing else on the desktop sees them).
#   snap do_01_key_Escape        a key press          snap do_02_move_300_500     the pointer at 30.0 % / 50.0 %
#   snap do_03_click_300_500     a left click there   snap do_04_rclick_300_500   a right click
#   snap do_05_wheel_-1          the wheel            snap do_06_close            the window's close button
#   snap do_07_size_1280_800     the window's inside at that size
# Started by work\pause_run.ps1 -Post beside tools\run_script.ps1; ends with the game.
param([Parameter(Mandatory = $true)][string]$Name)
Add-Type @"
using System; using System.Runtime.InteropServices;
public class Post {
  [DllImport("user32.dll")] public static extern bool PostMessageW(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
  [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr a, int x, int y, int w, int hh, uint f);
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  public struct RECT { public int Left, Top, Right, Bottom; }
  public struct POINT { public int X, Y; } }
"@
[Post]::SetProcessDPIAware() | Out-Null
$vk = @{ Return = 0x0D; Space = 0x20; Up = 0x26; Down = 0x28; Left = 0x25; Right = 0x27; Tab = 0x09; Escape = 0x1B
         Backspace = 0x08; Delete = 0x2E; PageUp = 0x21; PageDown = 0x22; F11 = 0x7A; F5 = 0x74 }
$dir = Join-Path (Split-Path $PSScriptRoot -Parent) "work\snaps\$Name"
$proc = $null
for ($i = 0; $i -lt 120 -and -not $proc; $i++) {
  Start-Sleep -Milliseconds 500
  $proc = Get-CimInstance Win32_Process -Filter "Name='forza3.exe'" | Where-Object { $_.CommandLine -match [regex]::Escape("userdata\$Name`"") } | Select-Object -First 1
}
if (-not $proc) { 'no game'; exit 1 }
$game = Get-Process -Id $proc.ProcessId
$done = @{}
while (-not $game.HasExited) {
  Start-Sleep -Milliseconds 15
  foreach ($f in (Get-ChildItem $dir -Filter 'do_*.bmp' -ErrorAction SilentlyContinue)) {
    if ($done[$f.BaseName]) { continue }
    $done[$f.BaseName] = $true
    $game.Refresh(); $h = $game.MainWindowHandle
    $a = $f.BaseName.Split('_')
    $r = New-Object Post+RECT; [Post]::GetClientRect($h, [ref]$r) | Out-Null
    $at = { param($m, $w) $x = [int]($r.Right * [double]$a[3] / 1000); $y = [int]($r.Bottom * [double]$a[4] / 1000)
            [Post]::PostMessageW($h, $m, [IntPtr]$w, [IntPtr](($y -shl 16) -bor $x)) | Out-Null }
    switch ($a[2]) {
      'key' {
        $k = if ($vk.ContainsKey($a[3])) { $vk[$a[3]] } else { [int][char]$a[3] }
        [Post]::PostMessageW($h, 0x100, [IntPtr]$k, [IntPtr]1) | Out-Null; Start-Sleep -Milliseconds 90
        [Post]::PostMessageW($h, 0x101, [IntPtr]$k, [IntPtr]0xC0000001L) | Out-Null
      }
      'move' { & $at 0x200 0 }
      'click' { & $at 0x200 0; & $at 0x201 1; Start-Sleep -Milliseconds 60; & $at 0x202 0 }
      'rclick' { & $at 0x200 0; & $at 0x204 2; Start-Sleep -Milliseconds 60; & $at 0x205 0 }
      'wheel' { [Post]::PostMessageW($h, 0x20A, [IntPtr]([int64][int]$a[3] * 120 * 65536), [IntPtr]0) | Out-Null }
      'close' { [Post]::PostMessageW($h, 0x10, [IntPtr]0, [IntPtr]0) | Out-Null }
      'size' {
        $o = New-Object Post+RECT; [Post]::GetWindowRect($h, [ref]$o) | Out-Null
        $w = [int]$a[3] + ($o.Right - $o.Left) - $r.Right; $hh = [int]$a[4] + ($o.Bottom - $o.Top) - $r.Bottom
        [Post]::SetWindowPos($h, [IntPtr]0, 0, 0, $w, $hh, 0x16) | Out-Null
      }
    }
    "$((Get-Date).ToString('HH:mm:ss.fff')) $($f.BaseName)"
  }
}
