# PC SETTINGS drawn by the game (no overlay): scripted runs with pictures of each page.
#   -Step front    : graw2.exe, main menu > PC Settings (tests/input/front_pc_pages.txt).
#   -Step campaign : graw2_campaign.exe, mission 4 tour to the pause menu > PC settings (tests/input/pause_pc_pages.txt).
# The settings file is the run's own (user data folder), never the player's. Takes _shared\locks\run.lock (and waits
# while a GRAW (1) program runs), deletes it after; stops only its own pids.
param([Parameter(Mandatory = $true)][ValidateSet('front', 'campaign')][string]$Step, [string]$Name = 'pcpages1', [int]$Timeout = 420,
      [string]$Script = '')  # another script in tests\input (default: front_pc_pages.txt / pause_pc_pages.txt)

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
      New-Item -ItemType File $lock -Value "GRAW2 PC SETTINGS pages proof ($Step) $(Get-Date -Format s)`r`n" -ErrorAction Stop | Out-Null
      break
    } catch { "$(Get-Date -Format HH:mm:ss) lost the race for run.lock" }
  }
  Start-Sleep 5
}

try {
  $log = Join-Path $work 'graw2.log'
  # The run's own user data folder (settings file, saves) and the shared test shader cache, as run_script.ps1.
  $userData = Join-Path $root "work\userdata\$Name-$Step"
  if (Test-Path $userData) { throw "user data folder $userData exists; pick another -Name" }
  New-Item -ItemType Directory -Force $userData | Out-Null
  $args2 = @("--log_file=`"$log`"", "--input_script_snap_dir=`"$work`"", '--mnk_mode=true',
             "--user_data_root=`"$userData`"", "--cache_root=`"$(Join-Path $root 'work\cache')`"") + $Rtx4090Args
  if ($Step -eq 'front') {
    $exe = 'graw2.exe'
    $s = if ($Script) { $Script } else { 'front_pc_pages.txt' }
    $args2 += "--input_script=`"$root\tests\input\$s`""
  } else {
    $exe = 'graw2_campaign.exe'
    $s = if ($Script) { $Script } else { 'pause_pc_pages.txt' }
    $args2 += @("--input_script=`"$root\tests\input\$s`"", '--graw2_test_all_missions=true')
  }
  $p = Start-Process -FilePath (Join-Path $bin $exe) -ArgumentList $args2 -WorkingDirectory $bin -PassThru
  "started $exe pid $($p.Id)"
  Assert-Rtx4090 -Process $p -LogPath $log
  if (-not $p.WaitForExit($Timeout * 1000)) { "timeout: stopping pid $($p.Id)"; Stop-Process -Id $p.Id -Force }
} finally {
  if ($p -and -not $p.HasExited) { "stopping pid $($p.Id)"; Stop-Process -Id $p.Id -Force }
  Get-CimInstance Win32_Process -Filter "Name='graw2_campaign.exe'" | Where-Object { $_.CommandLine -and $_.CommandLine.Contains($log) } |
    ForEach-Object { "stopping relaunched pid $($_.ProcessId)"; Stop-Process -Id $_.ProcessId -Force }
  Remove-Item $lock -ErrorAction SilentlyContinue
  "lock released"
}
if (Test-Path $log) { Test-Rtx4090Logs -Files $log }
if (Test-Path $log) { Select-String -Path $log -Pattern 'graw2 pc|PC SETTINGS|pause pc|key capture|\[graw2\] main menu|Input: |Options: |internal resolution' | ForEach-Object { $_.Line } | Select-Object -First 80 }
