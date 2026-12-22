# Mouse and keyboard for input scripts: `log post ...` lines in a script become window messages to the game started by
# run_script.ps1 (posted to its own window only: no real cursor, no focus, nothing reaches another program).
#   log post move X Y | click X Y [right] | wheel X Y notches | key NAME [ms]     X, Y = 0..1 of the window
# Dot-sourced by run_script.ps1 when the script has such lines; Step-Posted is called every 100 ms.
Add-Type @'
using System; using System.Runtime.InteropServices;
public static class PostWin {
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
  [DllImport("user32.dll")] public static extern uint MapVirtualKey(uint c, uint t);
  public struct RECT { public int L, T, R, B; }
  public struct POINT { public int X, Y; }
}
'@
$script:PostKeys = @{ UP = 0x26; DOWN = 0x28; LEFT = 0x25; RIGHT = 0x27; ENTER = 0x0D; ESC = 0x1B; TAB = 0x09; SPACE = 0x20; Q = 0x51; E = 0x45 }
$script:PostSeen = 0; $script:PostLog = $null
function Send-Posted([Diagnostics.Process]$Game, [string]$What) {
  $Game.Refresh(); $h = $Game.MainWindowHandle
  if ($h -eq [IntPtr]::Zero) { "posted: no window for '$What'"; return }
  $w = $What.Trim() -split '\s+'
  if ($w[0] -eq 'key') {
    $vk = $script:PostKeys[$w[1]]; if (-not $vk) { "posted: unknown key '$($w[1])'"; return }
    $scan = [int64][PostWin]::MapVirtualKey($vk, 0); $ext = if ($vk -ge 0x25 -and $vk -le 0x28) { 0x1000000 } else { 0 }
    $l = 1 -bor ($scan -shl 16) -bor $ext; $ms = if ($w.Count -gt 2) { [int]$w[2] } else { 100 }
    [void][PostWin]::PostMessage($h, 0x100, [IntPtr]$vk, [IntPtr]$l); Start-Sleep -Milliseconds $ms
    [void][PostWin]::PostMessage($h, 0x101, [IntPtr]$vk, [IntPtr]([int64]$l -bor 0xC0000000L))
  } else {
    $r = New-Object PostWin+RECT; [void][PostWin]::GetClientRect($h, [ref]$r)
    $inv = [Globalization.CultureInfo]::InvariantCulture
    $x = [int]([double]::Parse($w[1], $inv) * $r.R); $y = [int]([double]::Parse($w[2], $inv) * $r.B); $at = [IntPtr](($y -shl 16) -bor $x)
    [void][PostWin]::PostMessage($h, 0x200, [IntPtr]0, $at); Start-Sleep -Milliseconds 60
    if ($w[0] -eq 'click') {
      $right = $w.Count -gt 3 -and $w[3] -eq 'right'
      [void][PostWin]::PostMessage($h, $(if ($right) { 0x204 } else { 0x201 }), [IntPtr]$(if ($right) { 2 } else { 1 }), $at); Start-Sleep -Milliseconds 80
      [void][PostWin]::PostMessage($h, $(if ($right) { 0x205 } else { 0x202 }), [IntPtr]0, $at)
    } elseif ($w[0] -eq 'wheel') {
      $p = New-Object PostWin+POINT; $p.X = $x; $p.Y = $y; [void][PostWin]::ClientToScreen($h, [ref]$p)
      $n = [int]$w[3]; $delta = [int64]((120 * [Math]::Sign($n)) -band 0xFFFF) -shl 16
      foreach ($i in 1..[Math]::Abs($n)) { [void][PostWin]::PostMessage($h, 0x20A, [IntPtr]$delta, [IntPtr]((($p.Y -band 0xFFFF) -shl 16) -bor ($p.X -band 0xFFFF))); Start-Sleep -Milliseconds 60 }
    }
  }
  "$(Get-Date -Format HH:mm:ss.fff) posted $What"
}
function Step-Posted([Diagnostics.Process]$Game, [string]$LogFolder, [string]$ExeName, [string[]]$Before) {
  if (-not $script:PostLog) {
    $f = Get-ChildItem $LogFolder -Filter "${ExeName}_*.log" -ErrorAction SilentlyContinue | Where-Object { $Before -notcontains $_.FullName } | Select-Object -First 1
    if (-not $f) { return }; $script:PostLog = $f.FullName
  }
  $s = [IO.File]::Open($script:PostLog, 'Open', 'Read', 'ReadWrite,Delete')
  try {
    [void]$s.Seek($script:PostSeen, 'Begin'); $b = New-Object byte[] ($s.Length - $script:PostSeen); $n = $s.Read($b, 0, $b.Length)
  } finally { $s.Dispose() }
  $text = [Text.Encoding]::ASCII.GetString($b, 0, $n); $end = $text.LastIndexOf("`n"); if ($end -lt 0) { return }
  $script:PostSeen += $end + 1
  foreach ($m in [regex]::Matches($text.Substring(0, $end), 'input_script: t=.*\): post ([^\r\n]+)')) { Send-Posted $Game $m.Groups[1].Value }
}
