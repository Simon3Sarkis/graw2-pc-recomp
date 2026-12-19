# Input layer proof (Round 3 C): the front end from the build folder at the title screen.
#   -Step switch   : virtual DualSense press (script) -> "now PlayStation" + cursor hidden; a posted mouse move ->
#                    "now keyboard and mouse" + cursor back; a posted key press. Log lines are the measurement.
#   -Step settings : PC SETTINGS opened at start on the Controls tab (-Focus N: row N of the tab focused, scrolled to); wheel messages scroll it; pictures through
#                    the presenter (input script snaps).
#   -Step keys     : the shipped keyboard binds drive the front end's menus (posted Esc, Down, Enter; snaps after each).
#   -Step controls : the campaign (mission 0) into pause menu > Options, to read the game's own controller layout.
# Takes _shared\locks\run.lock (and waits while a GRAW (1) program runs), deletes it after; stops only its own pid.
param([Parameter(Mandatory = $true)][ValidateSet('switch', 'settings', 'controls', 'keys')][string]$Step, [string]$Name = 'input1', [int]$Focus = -1)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'gpu_guard.ps1')  # RTX 4090 only (owner's rule)
$root = Split-Path $PSScriptRoot -Parent
$shared = Join-Path (Split-Path $root -Parent) '_shared'
$lock = Join-Path $shared 'locks\run.lock'
$work = Join-Path $root "work\$Name-$Step"
$bin = Join-Path $root 'out\build\win-amd64-relwithdebinfo'
New-Item -ItemType Directory -Force $work | Out-Null

$grawDir = (Join-Path (Split-Path $root -Parent) 'GRAW') + '\'
function Get-GrawProcess {
  Get-CimInstance Win32_Process | Where-Object { $_.ExecutablePath -and $_.ExecutablePath.StartsWith($grawDir, 'OrdinalIgnoreCase') }
}
while ($true) {
  if (Test-Path $lock) {
    if ((Get-Date).Second -lt 5) { "$(Get-Date -Format HH:mm:ss) waiting: run.lock says $((Get-Content $lock -Raw -ErrorAction SilentlyContinue))".Trim() }
  } elseif ($g = @(Get-GrawProcess)) {
    "$(Get-Date -Format HH:mm:ss) waiting: GRAW is running: $(($g | ForEach-Object { "$($_.Name) pid $($_.ProcessId)" }) -join ', ')"
  } else {
    try {
      New-Item -ItemType File $lock -Value "GRAW2 input proof ($Step) $(Get-Date -Format s)`r`n" -ErrorAction Stop | Out-Null
      break
    } catch { "$(Get-Date -Format HH:mm:ss) lost the race for run.lock" }
  }
  Start-Sleep 5
}

Add-Type @'
using System; using System.Runtime.InteropServices;
public static class Win {
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
  public struct RECT { public int L, T, R, B; }
}
'@
function Post($h, $msg, $w, $l) { [void][Win]::PostMessage($h, $msg, [IntPtr]$w, [IntPtr]$l) }
function XY($x, $y) { ($y -shl 16) -bor ($x -band 0xFFFF) }

try {
  $log = Join-Path $work 'graw2.log'
  $common = @("--log_file=`"$log`"", '--mnk_mode=true', '--input_log_device_switch=true', '--hid_virtual_pad=dualsense',
              "--input_script_snap_dir=`"$work`"")
  if ($Step -eq 'controls') {
    $p = Start-Process -FilePath (Join-Path $bin 'graw2_campaign.exe') -WorkingDirectory $bin -PassThru -ArgumentList @(
      "--log_file=`"$log`"", "--input_script=`"$root\tests\input\controls_m00.txt`"", '--graw2_test_all_missions=true',
      "--input_script_snap_dir=`"$work`"", $Rtx4090Args[0])
    Assert-Rtx4090 -Process $p -LogPath $log
    if (-not $p.WaitForExit(330 * 1000)) { "timeout: stopping pid $($p.Id)"; Stop-Process -Id $p.Id -Force }
    return
  }
  if ($Step -eq 'keys') {
    $args2 = @("--log_file=`"$log`"", "--input_script=`"$root\tests\input\input_keys.txt`"", "--input_script_snap_dir=`"$work`"")
  } elseif ($Step -eq 'switch') {
    # Mouse look off, so the cursor is visible and the controller press has one to hide.
    $args2 = $common + @("--input_script=`"$root\tests\input\input_switch.txt`"", '--mnk_mouse=false')
  } else {
    $args2 = $common + @("--input_script=`"$root\tests\input\input_settings.txt`"", '--graw2_open_pc_settings_now=true',
                         '--options_menu_tab=4', '--present_capture_interval_ms=3000', "--options_menu_focus_row=$Focus")  # the overlay is in the presented frame
  }
  $p = Start-Process -FilePath (Join-Path $bin 'graw2.exe') -ArgumentList ($args2 + $Rtx4090Args) -WorkingDirectory $bin -PassThru
  Assert-Rtx4090 -Process $p -LogPath $log
  $t0 = Get-Date
  function At($s) { while (((Get-Date) - $t0).TotalSeconds -lt $s) { Start-Sleep -Milliseconds 100 } }
  At 6; $p.Refresh(); $h = $p.MainWindowHandle
  "window $h"
  $r = New-Object Win+RECT; [void][Win]::GetClientRect($h, [ref]$r); $cx = [int]($r.R / 2); $cy = [int]($r.B / 2)
  if ($Step -eq 'keys') {
    # WM_KEYDOWN / WM_KEYUP with the scan code in lParam bits 16-23.
    foreach ($k in @(@(26, 0x1B, 0x01), @(30, 0x28, 0x50), @(34, 0x0D, 0x1C))) {
      At $k[0]
      Post $h 0x100 $k[1] (1 -bor ($k[2] -shl 16)); Start-Sleep -Milliseconds 120
      Post $h 0x101 $k[1] (1 -bor ($k[2] -shl 16) -bor 0xC0000000)
      "$(Get-Date -Format HH:mm:ss.fff) posted key $('{0:X2}' -f $k[1])"
    }
    At 40
  } elseif ($Step -eq 'switch') {
    At 16
    foreach ($i in 0..5) { Post $h 0x200 0 (XY ($cx + 20 * $i) ($cy + 10 * $i)); Start-Sleep -Milliseconds 30 }
    "$(Get-Date -Format HH:mm:ss.fff) posted mouse moves"
    At 20
    Post $h 0x100 0x57 0x00110001; Start-Sleep -Milliseconds 80; Post $h 0x101 0x57 0xC0110001  # W down / up
    "$(Get-Date -Format HH:mm:ss.fff) posted key W"
    At 26
  } else {
    # WM_MOUSEWHEEL: wParam high word = delta (-120 per notch down), lParam = screen point.
    Post $h 0x200 0 (XY $cx $cy)
    foreach ($at in 12, 15) {
      At $at
      foreach ($i in 1..4) { Post $h 0x20A ((-120 -band 0xFFFF) -shl 16) (XY $cx $cy); Start-Sleep -Milliseconds 60 }
      "$(Get-Date -Format HH:mm:ss.fff) posted 4 wheel notches down"
    }
    At 21
  }
} finally {
  if ($p -and -not $p.HasExited) { "stopping pid $($p.Id)"; Stop-Process -Id $p.Id -Force }
  # A campaign the front end relaunched into, started by this run (its log file is ours): by pid.
  Get-CimInstance Win32_Process -Filter "Name='graw2_campaign.exe'" | Where-Object { $_.CommandLine -and $_.CommandLine.Contains($log) } |
    ForEach-Object { "stopping relaunched pid $($_.ProcessId)"; Stop-Process -Id $_.ProcessId -Force }
  Remove-Item $lock -ErrorAction SilentlyContinue
  "lock released"
}
if (Test-Path $log) { Select-String -Path $log -Pattern 'Input: |input (switch|settings):|Settings: ' | ForEach-Object { $_.Line } }
