# Mouse and keyboard for input scripts: `log post ...` lines in a script become window messages to the game started by
# run_script.ps1 (posted to its own window only, nothing reaches another program). Keys need a hidden run (test_run_hidden sends them to
# the only window) or the game in front. The mouse is a check of our menu, not of SDL: the real window events are tested on the Deck.
#   log post move X Y | click X Y [right] | wheel X Y notches | key NAME [ms]     X, Y = 0..1 of the window
# Dot-sourced by run_script.ps1 when the script has such lines; Step-Posted is called every 100 ms.
Add-Type @'
using System; using System.Runtime.InteropServices; using System.Text;
public static class PostWin {
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
  [DllImport("user32.dll")] public static extern uint MapVirtualKey(uint c, uint t);
  delegate bool Each(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] static extern bool EnumWindows(Each e, IntPtr l);
  [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetClassNameW(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetWindowTextW(IntPtr h, StringBuilder s, int n);
  // The game's window, shown or hidden (Process.MainWindowHandle knows only shown ones): SDL's class, with a title
  // (a hidden run has a second one of that class, without). Only windows of the desktop this script runs on.
  public static IntPtr WindowOf(uint wanted) {
    IntPtr found = IntPtr.Zero;
    EnumWindows((h, l) => { uint pid; GetWindowThreadProcessId(h, out pid); if (pid != wanted) return true;
      var s = new StringBuilder(64); GetClassNameW(h, s, 64); if (s.ToString() != "SDL_app") return true;
      GetWindowTextW(h, s, 64); if (s.Length == 0) return true; found = h; return false; }, IntPtr.Zero);
    return found;
  }
  // The mouse in one go. For each posted move SDL asks Windows to watch for the cursor leaving, and Windows, whose real cursor is
  // elsewhere, says so at once: a move to the real cursor's place that anything posted later would act on. Two moves, since a menu
  // takes the first one after it opens only as "the pointer is here".
  public static void Mouse(IntPtr h, int x, int y, uint down, uint up, int held, int notches) {
    POINT p; p.X = x; p.Y = y; ClientToScreen(h, ref p); IntPtr at = (IntPtr)((y << 16) | (x & 0xFFFF));
    PostMessage(h, 0x200, IntPtr.Zero, (IntPtr)((y << 16) | ((x > 40 ? x - 24 : x + 24) & 0xFFFF))); PostMessage(h, 0x200, IntPtr.Zero, at);
    if (down != 0) { PostMessage(h, down, (IntPtr)held, at); PostMessage(h, up, IntPtr.Zero, at); }
    for (int i = 0; i < Math.Abs(notches); ++i)
      PostMessage(h, 0x20A, (IntPtr)(long)(notches < 0 ? 0xFF880000L : 0x780000L), (IntPtr)(((p.Y & 0xFFFF) << 16) | (p.X & 0xFFFF)));
  }
  public struct RECT { public int L, T, R, B; }
  public struct POINT { public int X, Y; }
}
'@
$script:PostKeys = @{ UP = 0x26; DOWN = 0x28; LEFT = 0x25; RIGHT = 0x27; ENTER = 0x0D; ESC = 0x1B; TAB = 0x09; SPACE = 0x20; Q = 0x51; E = 0x45 }
$script:PostSeen = 0; $script:PostLog = $null
function Send-Posted([Diagnostics.Process]$Game, [string]$What) {
  $h = [PostWin]::WindowOf([uint32]$Game.Id)
  if ($h -eq [IntPtr]::Zero) { "POSTED NOTHING: no window for '$What'"; return }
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
    $x = [int]([double]::Parse($w[1], $inv) * $r.R); $y = [int]([double]::Parse($w[2], $inv) * $r.B)
    if ($w[0] -eq 'click') {
      $right = $w.Count -gt 3 -and $w[3] -eq 'right'
      if ($right) { [PostWin]::Mouse($h, $x, $y, 0x204, 0x205, 2, 0) } else { [PostWin]::Mouse($h, $x, $y, 0x201, 0x202, 1, 0) }
    } elseif ($w[0] -eq 'wheel') {
      [PostWin]::Mouse($h, $x, $y, 0, 0, 0, [int]$w[3])
    } else { [PostWin]::Mouse($h, $x, $y, 0, 0, 0, 0) }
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
