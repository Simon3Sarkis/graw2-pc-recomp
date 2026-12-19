# Shader proof on a cold start: every tour starts from an EMPTY shader store (only what the game's own
# shader preparation adds) and with the NVIDIA driver's disk cache off, as on a fresh install.
# Counts pipeline builds during play ([first use] lines) and slow frames per run.
# usage: tools\proof_cold.ps1 -Prefix pc1 [-Missions 0..12] [-NoFront] [-Setup] [-DriverCache]
# -Setup: each empty store first gets the setup's shader step (graw2.exe --build_shaders, which runs the
#         campaign's first), as a fresh install does before its first start. Without it a run only has what
#         its own program can rebuild from its own code image.
# -DriverCache: instead of turning the NVIDIA driver's disk cache off (which its Vulkan driver ignores), give each
#         run (setup step and game) an empty driver cache of its own (__GL_SHADER_DISK_CACHE_PATH =
#         work\nvcache\<run>): the driver compiles everything as on a fresh driver install.
# Takes _shared\locks\perf.lock for the whole run (waits while another game holds it, up to 1 hour old).
param([string]$Prefix = 'pc', [int[]]$Missions = (0..12), [switch]$NoFront, [switch]$Setup, [switch]$DriverCache)
$root = Split-Path $PSScriptRoot -Parent
. (Join-Path $PSScriptRoot 'gpu_guard.ps1')  # RTX 4090 only (owner's rule)
Set-Location $root
$lock = Join-Path (Split-Path $root -Parent) '_shared\locks\perf.lock'
# Owner 2026-12-18: games run side by side, no waiting; perf.lock is only a note of who is measuring.
# Every run records which other games were running (`<name>.others.txt`); only the final proof shown to the
# owner must run with none.
if (Test-Path $lock) { "$(Get-Date -Format HH:mm:ss) note: perf.lock says: $(Get-Content $lock -Raw)" }
# Write the note only when nobody else's is there (never overwrite another session's).
New-Item -ItemType Directory -Force (Split-Path $lock) | Out-Null
if (-not (Test-Path $lock)) { "GRAW 2 (cold shader proof) $(Get-Date -Format s)" | Set-Content $lock }
function Save-Others([string]$name) {
  # Other recomp games: any running exe under the recomps folder that is not GRAW 2's.
  $recomps = Split-Path $root -Parent
  $o = Get-Process | Where-Object { $_.Path -and $_.Path.StartsWith($recomps, 'OrdinalIgnoreCase') -and
        -not $_.Path.StartsWith($root, 'OrdinalIgnoreCase') } | ForEach-Object { "$($_.Name) $($_.Path)" } | Sort-Object -Unique
  $text = if ($o) { $o -join "`n" } else { 'none' }
  $text | Set-Content "work\runs\$name.others.txt"
  "$(Get-Date -Format HH:mm:ss) $name other games: $($text -replace "`n", '; ')"
}
$env:__GL_SHADER_DISK_CACHE = if ($DriverCache) { '1' } else { '0' }   # NVIDIA: no driver-side shader/pipeline cache
function Use-DriverCache([string]$name) {
  if (-not $DriverCache) { return }
  $dir = [IO.Path]::GetFullPath((Join-Path $root "work\nvcache\$name"))
  if (Test-Path $dir) { throw "$dir exists" }
  New-Item -ItemType Directory -Force $dir | Out-Null
  $env:__GL_SHADER_DISK_CACHE_PATH = $dir
  # A cache folder of its own is capped at 1 GiB (measured: oc2/oc4 both stopped at 1,073 MB, and the campaign's
  # libraries were pushed out by the front end's); the owner's system cache is 10 GB.
  $env:__GL_SHADER_DISK_CACHE_SIZE = '10737418240'
}
try {
  $runs = @()
  function Invoke-Setup([string]$name, [string]$cache) {
    if (-not $Setup) { return }
    $bin = Join-Path $root 'out\build\win-amd64-relwithdebinfo'
    $cbin = Join-Path $root 'campaign\out\build\win-amd64-relwithdebinfo'
    foreach ($f in @('graw2_campaign.exe', 'graw2_campaign.pdb', 'graw2_campaign_AI_X360_F.dll', 'graw2_campaign_AI_X360_F.pdb')) {
      Copy-Item (Join-Path $cbin $f) $bin -Force
    }
    # The current settings, as run_script.ps1 copies them for the game runs.
    foreach ($t in @('graw2.toml', 'graw2_campaign.toml')) {
      Copy-Item (Join-Path $root 'config\graw2.runtime.toml') (Join-Path $bin $t) -Force
    }
    $full = [IO.Path]::GetFullPath((Join-Path $root $cache)); New-Item -ItemType Directory -Force $full | Out-Null
    $ud = Join-Path $root "work\userdata\${name}_setup"; New-Item -ItemType Directory -Force $ud | Out-Null
    $before = Get-ChildItem (Join-Path $bin 'logs') -Filter *.log | ForEach-Object FullName
    $sw = [Diagnostics.Stopwatch]::StartNew()
    $p = Start-Process (Join-Path $bin 'graw2.exe') -WorkingDirectory $bin -PassThru -Wait -ArgumentList @(
      '--build_shaders=true', '--launcher=false', "--cache_root=`"$full`"", "--user_data_root=`"$ud`"", $Rtx4090Args[0])
    $new = Get-ChildItem (Join-Path $bin 'logs') -Filter *.log | Where-Object { $before -notcontains $_.FullName }
    Test-Rtx4090Logs -Files @($new | ForEach-Object FullName)
    foreach ($l in $new) { Copy-Item $l.FullName "work\runs\${name}_setup_$($l.BaseName -replace '_\d+$','').log" -Force }
    "$(Get-Date -Format HH:mm:ss) $name setup shader step: {0:N1} s, exit code {1}" -f $sw.Elapsed.TotalSeconds, $p.ExitCode
  }
  function Wait-NoGame { for ($i = 0; $i -lt 60 -and (Get-Process graw2, graw2_campaign -ErrorAction SilentlyContinue); $i++) { Start-Sleep 1 } }
  if (-not $NoFront) {
    Wait-NoGame
    $name = "${Prefix}_front"; $cache = "work\cache_cold\$name"
    if (Test-Path $cache) { throw "$cache exists" }
    Use-DriverCache $name
    Invoke-Setup $name $cache
    Save-Others $name
    "$(Get-Date -Format HH:mm:ss) $name"
    & .\tools\run_script.ps1 -Script tests\input\front_tour.txt -Name $name -Program front -Cache $cache -Timeout 330 `
        -AfterLaunch tests\input\tour_m00.txt -GameArgs @('--graw2_test_all_missions=true', '--log_frame_stats=true') *> "work\runs\$name.out"
    $runs += $name
  }
  foreach ($m in $Missions) {
    Wait-NoGame
    $name = '{0}_m{1:D2}' -f $Prefix, $m; $cache = "work\cache_cold\$name"
    if (Test-Path $cache) { throw "$cache exists" }
    Use-DriverCache $name
    Invoke-Setup $name $cache
    Save-Others $name
    "$(Get-Date -Format HH:mm:ss) $name"
    & .\tools\run_script.ps1 -Script ('tests\input\tour_m{0:D2}.txt' -f $m) -Name $name -Program campaign -Cache $cache `
        -Timeout 330 -GameArgs @('--graw2_test_all_missions=true', '--log_frame_stats=true') *> "work\runs\$name.out"
    $runs += $name
  }
  Wait-NoGame
} finally {
  if ((Test-Path $lock) -and (Get-Content $lock -Raw) -like 'GRAW 2*') { Remove-Item $lock }
  Remove-Item Env:\__GL_SHADER_DISK_CACHE -ErrorAction SilentlyContinue
  Remove-Item Env:\__GL_SHADER_DISK_CACHE_PATH -ErrorAction SilentlyContinue
  Remove-Item Env:\__GL_SHADER_DISK_CACHE_SIZE -ErrorAction SilentlyContinue
}
python tools\proof_summary.py @($runs | ForEach-Object { "work\runs\$_.log" })
