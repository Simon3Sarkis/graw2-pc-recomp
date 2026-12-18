# Shader proof on a cold start: every tour starts from an EMPTY shader store (only what the game's own
# shader preparation adds) and with the NVIDIA driver's disk cache off, as on a fresh install.
# Counts pipeline builds during play ([first use] lines) and slow frames per run.
# usage: tools\proof_cold.ps1 -Prefix pc1 [-Missions 0..12] [-NoFront]
# Takes _shared\locks\perf.lock for the whole run (waits while another game holds it, up to 1 hour old).
param([string]$Prefix = 'pc', [int[]]$Missions = (0..12), [switch]$NoFront)
$root = Split-Path $PSScriptRoot -Parent
Set-Location $root
$lock = Join-Path (Split-Path $root -Parent) '_shared\locks\perf.lock'
while ((Test-Path $lock) -and ((Get-Date) - (Get-Item $lock).LastWriteTime).TotalMinutes -lt 60) {
  "$(Get-Date -Format HH:mm:ss) perf lock held: $(Get-Content $lock -Raw)"; Start-Sleep 30
}
New-Item -ItemType Directory -Force (Split-Path $lock) | Out-Null
"GRAW 2 (cold shader proof) $(Get-Date -Format s)" | Set-Content $lock
$env:__GL_SHADER_DISK_CACHE = '0'   # NVIDIA: no driver-side shader/pipeline cache
try {
  $runs = @()
  function Wait-NoGame { for ($i = 0; $i -lt 60 -and (Get-Process graw2, graw2_campaign -ErrorAction SilentlyContinue); $i++) { Start-Sleep 1 } }
  if (-not $NoFront) {
    Wait-NoGame
    $name = "${Prefix}_front"; $cache = "work\cache_cold\$name"
    if (Test-Path $cache) { throw "$cache exists" }
    "$(Get-Date -Format HH:mm:ss) $name"
    & .\tools\run_script.ps1 -Script tests\input\front_tour.txt -Name $name -Program front -Cache $cache -Timeout 330 `
        -AfterLaunch tests\input\tour_m00.txt -GameArgs @('--graw2_test_all_missions=true', '--log_frame_stats=true') *> "work\runs\$name.out"
    $runs += $name
  }
  foreach ($m in $Missions) {
    Wait-NoGame
    $name = '{0}_m{1:D2}' -f $Prefix, $m; $cache = "work\cache_cold\$name"
    if (Test-Path $cache) { throw "$cache exists" }
    "$(Get-Date -Format HH:mm:ss) $name"
    & .\tools\run_script.ps1 -Script ('tests\input\tour_m{0:D2}.txt' -f $m) -Name $name -Program campaign -Cache $cache `
        -Timeout 330 -GameArgs @('--graw2_test_all_missions=true', '--log_frame_stats=true') *> "work\runs\$name.out"
    $runs += $name
  }
  Wait-NoGame
} finally {
  Remove-Item $lock -ErrorAction SilentlyContinue
  Remove-Item Env:\__GL_SHADER_DISK_CACHE -ErrorAction SilentlyContinue
}
python tools\proof_summary.py @($runs | ForEach-Object { "work\runs\$_.log" })
