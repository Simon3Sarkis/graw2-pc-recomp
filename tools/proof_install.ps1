# Installer proof (owner's installer items, RECOMP_BRIEF "Owner's installer and native-feel changes").
#   -Step install : the setup window in test mode (setup_test_choices) installs the owner's ISO into
#                   work\<Name>\install (shortcuts into work\<Name>\shortcuts, pages saved as PNGs into
#                   work\<Name>\pages), cold: an empty NVIDIA driver cache of its own (work\<Name>\nvcache).
#   -Step refuse  : the same with another game's disc (GRAW 1): must be refused before anything is copied.
#   -Step later   : starts the installed graw2.exe as a player would (no script): no window first, the game's
#                   name as the title, borderless at the desktop size; pictures through the presenter; stopped
#                   by its process id after -Seconds.
#   -Step gpu     : writes another driver into gpu.txt, then starts the installed graw2.exe with an input script
#                   (front_snaps_timed.txt): the "Updating shaders" window first, then the game.
#   -Step play    : the installed graw2_campaign.exe with res_m00.txt (mission 0): counts shader/pipeline builds.
# Takes _shared\locks\run.lock for each step (one game process on the PC at a time) and deletes it after.
param([Parameter(Mandatory = $true)][ValidateSet('install', 'refuse', 'later', 'gpu', 'play')][string]$Step,
      [string]$Name = 'inst1', [int]$Seconds = 60, [string]$Disc = '')

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'gpu_guard.ps1')  # RTX 4090 only (owner's rule)
$root = Split-Path $PSScriptRoot -Parent
$shared = Join-Path (Split-Path $root -Parent) '_shared'
$lock = Join-Path $shared 'locks\run.lock'
$work = Join-Path $root "work\$Name"
$install = Join-Path $work 'install'
$bin = Join-Path $root 'out\build\win-amd64-relwithdebinfo'
New-Item -ItemType Directory -Force $work | Out-Null

# Also wait while a GRAW (1) program runs (its session may run without the lock): by path, F:\...\GRAW\ only.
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
    # Create the lock only if nobody made it in the meantime (New-Item fails on an existing file).
    try {
      New-Item -ItemType File $lock -Value "GRAW2 installer proof ($Step) $(Get-Date -Format s)`r`n" -ErrorAction Stop | Out-Null
      break
    } catch { "$(Get-Date -Format HH:mm:ss) lost the race for run.lock" }
  }
  Start-Sleep 5
}

# The driver cache of this install (cold at install, then kept for the later steps).
$env:__GL_SHADER_DISK_CACHE = '1'
$env:__GL_SHADER_DISK_CACHE_PATH = Join-Path $work 'nvcache'
$env:__GL_SHADER_DISK_CACHE_SIZE = '10737418240'
New-Item -ItemType Directory -Force $env:__GL_SHADER_DISK_CACHE_PATH | Out-Null

function Wait-Game($p, $limit) {
  if (-not $p.WaitForExit($limit * 1000)) {
    "timeout after $limit s: stopping pid $($p.Id)"
    Stop-Process -Id $p.Id -Force
  }
  # Children of the installed copy (graw2_campaign.exe started by a relaunch): only ours, by path.
  Get-CimInstance Win32_Process -Filter "Name like 'graw2%'" | Where-Object { $_.ExecutablePath -like "$install*" } |
    ForEach-Object { "stopping child pid $($_.ProcessId) $($_.Name)"; Stop-Process -Id $_.ProcessId -Force }
}

try {
  $t0 = Get-Date
  switch ($Step) {
    'install' {
      $iso = if ($Disc) { $Disc } else { Join-Path (Split-Path $root -Parent) "Tom Clancy's Ghost Recon - Advanced Warfighter 2.iso" }
      $argList = @("--setup_test_choices=`"$iso|$install`"", "--setup_shortcut_folder=`"$(Join-Path $work 'shortcuts')`"",
                "--setup_test_snap_dir=`"$(Join-Path $work 'pages')`"") + $Rtx4090Args
      $p = Start-Process (Join-Path $bin 'graw2.exe') -WorkingDirectory $bin -ArgumentList $argList -PassThru
      Wait-Game $p 900
    }
    'refuse' {
      $iso = Join-Path (Split-Path $root -Parent) "Tom Clancy's Ghost Recon - Advanced Warfighter.iso"
      $argList = @("--setup_test_choices=`"$iso|$install`"", "--setup_shortcut_folder=`"$(Join-Path $work 'shortcuts')`"",
                "--setup_test_snap_dir=`"$(Join-Path $work 'pages')`"") + $Rtx4090Args
      $p = Start-Process (Join-Path $bin 'graw2.exe') -WorkingDirectory $bin -ArgumentList $argList -PassThru
      Wait-Game $p 120
    }
    'later' {
      $snaps = Join-Path $work 'later'
      $p = Start-Process (Join-Path $install 'graw2.exe') -WorkingDirectory $install -PassThru -ArgumentList @(
        "--present_capture_interval_ms=10000", "--input_script_snap_dir=`"$snaps`"", $Rtx4090Args[0])
      Start-Sleep $Seconds
      Wait-Game $p 1
    }
    'gpu' {
      $gpu = Join-Path $install 'gpu.txt'
      "saved: $((Get-Content $gpu -Raw).Trim())"
      'VEN_10DE DEV_2684 driver 0.0.0.0 (faked by tools\proof_install.ps1) uuid 00000000000000000000000000000000' |
        Set-Content $gpu
      $p = Start-Process (Join-Path $install 'graw2.exe') -WorkingDirectory $install -PassThru -ArgumentList @(
        "--input_script=`"$(Join-Path $root 'tests\input\front_snaps_timed.txt')`"",
        "--input_script_snap_dir=`"$(Join-Path $work 'gpu')`"", "--setup_test_snap_dir=`"$(Join-Path $work 'gpu_pages')`"", $Rtx4090Args[0])
      Wait-Game $p 600
      "now: $((Get-Content $gpu -Raw).Trim())"
    }
    'play' {
      $p = Start-Process (Join-Path $install 'graw2_campaign.exe') -WorkingDirectory $install -PassThru -ArgumentList @(
        "--input_script=`"$(Join-Path $root 'tests\input\res_m00.txt')`"", '--graw2_test_all_missions=true',
        "--input_script_snap_dir=`"$(Join-Path $work 'play')`"", $Rtx4090Args[0])
      Wait-Game $p 300
    }
  }
  # The setup's own start of the installed copy passes no arguments (auto pick): check every log of this step.
  Test-Rtx4090Logs -Files @(foreach ($d in @((Join-Path $bin 'logs'), (Join-Path $install 'logs'))) {
    Get-ChildItem $d -Filter *.log -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -ge $t0 } | ForEach-Object FullName })
  "step ${Step}: $([math]::Round(((Get-Date) - $t0).TotalSeconds, 1)) s, exit code $($p.ExitCode)"
} finally {
  Remove-Item $lock -Force -ErrorAction SilentlyContinue
}
