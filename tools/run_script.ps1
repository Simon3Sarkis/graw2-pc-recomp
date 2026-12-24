# Run the game with a test input script, take screenshots, and wait for the script's quit.
# HIDDEN ONLY (owner, 2026-12-23): refused unless --test_run_hidden=true is in -GameArgs and REX_TEST_RUN_HIDDEN=1 is set (the program the
# title starts next inherits it), and unless this build knows the switch. Visible, with the owner's yes for that run: $env:GRAW2_VISIBLE='yes'.
# Usage: & .\tools\run_script.ps1 -Script tests\input\press_start.txt -At 10,20,30 [-Name run1] [-Timeout 180]
#        [-AfterLaunch tests\input\x.txt]  script for the program the title relaunches into
#        [-Program front|campaign]  graw2.exe (default.xex, front end + multiplayer) or graw2_campaign.exe (YETI);
#                                   campaign alone gets the front end's launch data (tests\input\launch_campaign.bin)
#        [-Save work\saves\main_menu]   start from a copy of this user-data folder (default: empty)
#        [-RenderDoc]  start under RenderDoc; `set renderdoc_capture 1` in the script captures a frame to work\rdc\<Name>\
# Every run gets its own user-data folder, work\userdata\<Name> (saves, profiles), so runs repeat;
# the shader cache is shared (work\cache). Your normal Documents\graw2 folder is not used.
# Screenshots go to work\snaps\<Name>_<t>s.png (t = seconds since the game started); the game's log
# is copied to work\runs\<Name>.log.
param([Parameter(Mandatory = $true)][string]$Script, [int[]]$At = @(), [string]$Name = '',
      [int]$Timeout = 300, [string]$Save = '', [string[]]$GameArgs = @(), [string]$Cache = '', [switch]$RenderDoc,
      [ValidateSet('front', 'campaign')][string]$Program = 'front', [string]$AfterLaunch = '', [switch]$NoLock, [switch]$Timing)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'gpu_guard.ps1')  # RTX 4090 only (owner's rule)
$root = Split-Path $PSScriptRoot -Parent
$exeName = if ($Program -eq 'campaign') { 'graw2_campaign' } else { 'graw2' }
$bin = if ($Program -eq 'campaign') { Join-Path $root 'campaign\out\build\win-amd64-relwithdebinfo' } else { Join-Path $root 'out\build\win-amd64-relwithdebinfo' }
# A kept copy of a build folder instead, to compare two builds: $env:GRAW2_BIN. It runs with its own exe, DLLs and
# settings: nothing is staged into it (until 2026-12-22 the SDK's newest DLLs were, so "old" ran as new; NOTES 52).
$kept = [bool]$env:GRAW2_BIN
if ($kept) { $bin = (Resolve-Path $env:GRAW2_BIN).Path }
$scriptPath = (Resolve-Path $Script).Path
if (-not $Name) { $Name = [IO.Path]::GetFileNameWithoutExtension($scriptPath) + '_' + (Get-Date -Format 'HHmmss') }

if (Get-Process graw2, graw2_campaign -ErrorAction SilentlyContinue) { throw 'graw2 is already running' }
# THE 4K CRASH (NOTES 62, 78, 79): the campaign above 1x with prepared shaders loses the graphics card in mission 0's intro, which stops everything on
# this PC. Owner's rule (2026-12-23): such a run needs the owner's own yes. So the campaign above 1x starts only with a script that presses nothing (it
# stays at the menu), or with work/crash_run.sh, which asks for that yes on its command line, once.
$above = @($GameArgs | Where-Object { $_ -match 'draw_resolution_scale\w*=(.+)' -and [double]$Matches[1] -gt 1 }).Count -gt 0 -or
  (Select-String -LiteralPath (Join-Path $bin "$exeName.toml") -Pattern '^\s*draw_resolution_scale_[xy]\w*\s*=\s*("?)([2-9]|1\.\d*[1-9])' -Quiet)
$presses = Select-String -Path (@($scriptPath) + @($GameArgs | Where-Object { $_ -match 'input_script_after_launch=(.+)' } | ForEach-Object { [IO.Path]::GetFullPath((Join-Path $bin $Matches[1].Trim('"'))) }) + @($AfterLaunch | Where-Object { $_ })) `
  -Pattern '^\s*\+?\d+\s+(press|hold|pressuntil|stick|trigger|look|log post)\b|draw_resolution' -Quiet
if ($above -and $presses -and $env:GRAW2_OWNER_YES -ne $Name) { throw "refused: the campaign above 1x can lose the graphics card (NOTES 79). Only with the owner's own yes, through work/crash_run.sh" }
if ($env:GRAW2_VISIBLE -ne 'yes') {
  if ($GameArgs -notcontains '--test_run_hidden=true' -or $env:REX_TEST_RUN_HIDDEN -ne '1') { throw 'refused: only hidden runs (--test_run_hidden=true and REX_TEST_RUN_HIDDEN=1)' }
  if ($At.Count -or $RenderDoc) { throw 'refused: -At copies the screen and -RenderDoc shows a window' }
  $sdk = Join-Path $(if ($kept) { $bin } else { Join-Path $root 'third_party\rexglue-sdk\out\win-amd64' }) 'rexruntimerd.dll'
  if (-not (Select-String -LiteralPath $sdk -Pattern 'test_run_hidden' -SimpleMatch -Quiet)) { throw "refused: $sdk doesn't know test_run_hidden, its window would show" }
}
# Same staging as iterate.ps1: runtime DLLs, config, game junction.
if (-not $kept) {
Get-ChildItem (Join-Path $root 'third_party\rexglue-sdk\out\win-amd64') -Filter *.dll | Copy-Item -Destination $bin -Force
Copy-Item (Join-Path $root 'config\graw2.runtime.toml') (Join-Path $bin "$exeName.toml") -Force
# Both programs side by side, as in a release: the campaign exe, its AI DLL and settings next to the front end.
if ($Program -eq 'front') {
  $cbin = Join-Path $root 'campaign\out\build\win-amd64-relwithdebinfo'
  foreach ($f in @('graw2_campaign.exe', 'graw2_campaign.pdb', 'graw2_campaign_AI_X360_F.dll', 'graw2_campaign_AI_X360_F.pdb')) {
    if (Test-Path (Join-Path $cbin $f)) { Copy-Item (Join-Path $cbin $f) $bin -Force }
  }
  Copy-Item (Join-Path $root 'config\graw2.runtime.toml') (Join-Path $bin 'graw2_campaign.toml') -Force
}
}
elseif (-not (Test-Path (Join-Path $bin "$exeName.toml"))) { throw "no $exeName.toml in $bin" }
"build: $bin, rexgpu $((Get-FileHash (Join-Path $bin 'rexgpu-xenosrd.dll') -Algorithm MD5).Hash.Substring(0, 10))"
if (-not (Test-Path (Join-Path $bin 'game'))) { cmd /c mklink /J "$(Join-Path $bin 'game')" "$(Join-Path $root 'game')" | Out-Null }

$userData = Join-Path $root "work\userdata\$Name"
if (Test-Path $userData) { throw "user data folder $userData exists; pick another -Name" }
New-Item -ItemType Directory -Force $userData | Out-Null
if ($Save) { Copy-Item (Join-Path (Resolve-Path $Save).Path '*') $userData -Recurse -Force; "save: $Save" }
$cache = if ($Cache) { [IO.Path]::GetFullPath((Join-Path $root $Cache)) } else { Join-Path $root 'work\cache' }; New-Item -ItemType Directory -Force $cache | Out-Null

# The shared run lock with the fair queue (tools/run_lock.ps1); -NoLock when the caller holds it.
. (Join-Path $PSScriptRoot 'run_lock.ps1')
if (-not $NoLock) { Enter-RunLock -Label "run_script $Name ($Program)" -Both:$Timing }  # -Timing: frame times, hitches, speed: both slots
try {
$before = Get-ChildItem (Join-Path $bin 'logs') -Filter *.log -ErrorAction SilentlyContinue | ForEach-Object FullName
# Start-Process joins arguments with spaces, so a path with spaces needs its own quotes.
# `snap <name>` lines in the script save the game's own frames to work\snaps\<Name>\<name>.bmp
# (converted to .png at the end). They can't be covered by other windows, unlike -At screen copies.
$snapDir = Join-Path $root "work\snaps\$Name"
$args = @("--input_script=`"$scriptPath`"", "--user_data_root=`"$userData`"", "--cache_root=`"$cache`"",
          "--input_script_snap_dir=`"$snapDir`"", "--log_max_file_size_mb=1024") + $Rtx4090Args + $GameArgs
# -AfterLaunch: the script the next program runs after a title relaunch (front end -> campaign).
if ($Program -eq 'campaign' -and -not ($GameArgs -match 'launch_data_file')) {
  $args += "--launch_data_file=`"$(Join-Path $root 'tests\input\launch_campaign.bin')`""
}
if ($AfterLaunch) { $args += "--input_script_after_launch=`"$((Resolve-Path $AfterLaunch).Path)`"" }
# Only the process started here is waited for and, on a time-out, stopped (by its id).
if ($RenderDoc) {
  $rdc = Join-Path $root "work\rdc\$Name"; New-Item -ItemType Directory -Force $rdc | Out-Null
  $rdArgs = @('capture', '-w', '-d', "`"$bin`"", '-c', "`"$(Join-Path $rdc 'frame')`"", "`"$(Join-Path $bin "$exeName.exe")`"") + $args
  $game = Start-Process 'C:\Program Files\RenderDoc\renderdoccmd.exe' -WorkingDirectory $bin -ArgumentList $rdArgs -PassThru
} else {
  $game = Start-Process (Join-Path $bin "$exeName.exe") -WorkingDirectory $bin -ArgumentList $args -PassThru
}
Start-Sleep -Seconds 1
"run $Name"
if (-not $RenderDoc) { Assert-Rtx4090 -Process $game -LogFolder (Join-Path $bin 'logs') -Before $before }
if ($At.Count -gt 0) { & (Join-Path $PSScriptRoot 'snap.ps1') -NoLaunch -At $At -Prefix $Name }

$deadline = (Get-Date).AddSeconds($Timeout)
# `log post ...` lines: mouse and keys for the game's window (tools/post_events.ps1).
$posts = [bool](Select-String -Path $scriptPath -Pattern '\blog post ' -Quiet)
if ($posts) { . (Join-Path $PSScriptRoot 'post_events.ps1') }
while (-not $game.HasExited -and (Get-Date) -lt $deadline) {
  if ($posts) { Step-Posted $game (Join-Path $bin 'logs') $exeName $before; Start-Sleep -Milliseconds 100 } else { Start-Sleep -Milliseconds 500 }
}
if ($game.HasExited) { "exit code: 0x{0:X8}" -f $game.ExitCode }
if (-not $game.HasExited) {
  # Under RenderDoc the game is renderdoccmd's child: stop that child (by id) first.
  Get-CimInstance Win32_Process -Filter "ParentProcessId=$($game.Id)" | ForEach-Object { Stop-Process -Id $_.ProcessId -Force }
  Stop-Process -Id $game.Id -Force; "timed out after ${Timeout}s (script had no quit, or the game hung)"
}

# The first new log of this program is the started process's (a restart from PC SETTINGS adds a second one).
$log = Get-ChildItem (Join-Path $bin 'logs') -Filter *.log | Where-Object { $before -notcontains $_.FullName -and $_.Name -match "^${exeName}_\d+\.log$" } |
  Sort-Object CreationTime | Select-Object -First 1
if (-not $log) { $log = Get-ChildItem (Join-Path $bin 'logs') -Filter "${exeName}_*.log" | Sort-Object LastWriteTime | Select-Object -Last 1 }
$runs = Join-Path $root 'work\runs'; New-Item -ItemType Directory -Force $runs | Out-Null
Copy-Item $log.FullName (Join-Path $runs "$Name.log") -Force
"log: work\runs\$Name.log"
# A title relaunch started the next program (its pid is in this log): wait for it as well, then copy its log.
$next = Select-String -Path $log.FullName -Pattern 'started (\S+)\.exe \(pid (\d+)\)' | Select-Object -Last 1
if ($next) {
  $nextName = $next.Matches[0].Groups[1].Value; $nextPid = [int]$next.Matches[0].Groups[2].Value
  "relaunch: $nextName.exe (pid $nextPid)"
  $np = Get-Process -Id $nextPid -ErrorAction SilentlyContinue
  while ($np -and -not $np.HasExited -and (Get-Date) -lt $deadline.AddSeconds($Timeout)) { Start-Sleep -Milliseconds 500 }
  if ($np -and -not $np.HasExited) { Stop-Process -Id $nextPid -Force; "timed out waiting for $nextName" }
  elseif ($np) { "$nextName exit code: 0x{0:X8}" -f $np.ExitCode }
  $nlog = Get-ChildItem (Join-Path $bin 'logs') -Filter "${nextName}_*.log" | Where-Object { $_.Name -match "^${nextName}_\d+\.log$" } | Sort-Object LastWriteTime | Select-Object -Last 1
  if ($nlog) { Copy-Item $nlog.FullName (Join-Path $runs "${Name}_$nextName.log") -Force; "log: work\runs\${Name}_$nextName.log"
    Select-String -Path $nlog.FullName -Pattern 'input_script|critical|FATAL|\[error\]' | Select-Object -Last 12 | ForEach-Object { $_.Line.Substring([Math]::Min(26, $_.Line.Length)) } }
}
Test-Rtx4090Logs -Files @($log.FullName, $(if ($nlog) { $nlog.FullName }))
if (Test-Path $snapDir) {
  python -c "import glob,os,sys;from PIL import Image;fs=glob.glob(os.path.join(sys.argv[1],'*.bmp'));[(Image.open(f).save(f[:-4]+'.png'),os.remove(f)) for f in fs];print(f'snaps: {len(fs)} in work/snaps/{os.path.basename(sys.argv[1])}')" $snapDir
}
Select-String -Path $log.FullName -Pattern 'input_script|critical|FATAL|\[error\]' | ForEach-Object { $_.Line.Substring([Math]::Min(26, $_.Line.Length)) }
} finally { if (-not $NoLock) { Exit-RunLock } }
if ($game.HasExited) { exit $game.ExitCode }  # 3 = the script's `require` ended it
