# Owner's rule (2026-12-19): every game run, shader build, tour and measurement uses the RTX 4090 only,
# never the integrated Radeon 780M. Dot-source this file in a test script:
#   . (Join-Path $PSScriptRoot 'gpu_guard.ps1')
#   $args += $Rtx4090Args                       # pins Vulkan device 0 (the 4090 on this PC)
#   Assert-Rtx4090 -Process $p -LogPath $log    # waits for the device line; stops our pid if it isn't the 4090
# Players are not affected: the shipped config keeps vulkan_device = -1 (auto, prefers the discrete GPU).

$Rtx4090Args = @('--vulkan_device=0')

# After a run whose program can't be watched (Start-Process -Wait, a copy relaunched by the game): every device
# line in these logs must name the 4090.
function Test-Rtx4090Logs {
  param([string[]] $Files)
  $seen = $false
  foreach ($f in $Files) {
    if (-not $f -or -not (Test-Path $f)) { continue }
    foreach ($m in Select-String -Path $f -Pattern "Vulkan device '([^']+)'" -ErrorAction SilentlyContinue) {
      $seen = $true
      $name = $m.Matches[0].Groups[1].Value
      if ($name -notmatch 'RTX 4090') { throw "GPU guard: $f used '$name', not the RTX 4090" }
    }
  }
  if ($seen) { 'GPU: NVIDIA GeForce RTX 4090 (log checked)' } else { 'GPU guard: no Vulkan device line in the logs' }
}

function Assert-Rtx4090 {
  param(
    [Parameter(Mandatory)] [System.Diagnostics.Process] $Process,
    [string] $LogPath,
    [string] $LogFolder,      # when the log name isn't known: the newest .log in this folder not in $Before
    [string[]] $Before = @(),
    [int] $TimeoutSec = 60
  )
  $deadline = (Get-Date).AddSeconds($TimeoutSec)
  while ((Get-Date) -lt $deadline -and -not $Process.HasExited) {
    $file = $LogPath
    if (-not $file -and $LogFolder) {
      $file = Get-ChildItem $LogFolder -Filter *.log -ErrorAction SilentlyContinue |
        Where-Object { $Before -notcontains $_.FullName } | Sort-Object LastWriteTime -Descending |
        Select-Object -First 1 -ExpandProperty FullName
    }
    if ($file -and (Test-Path $file)) {
      $line = Select-String -Path $file -Pattern "Vulkan device '([^']+)'" -ErrorAction SilentlyContinue | Select-Object -Last 1
      if ($line) {
        $name = $line.Matches[0].Groups[1].Value
        if ($name -notmatch 'RTX 4090') {
          "GPU guard: the game picked '$name', not the RTX 4090: stopping pid $($Process.Id)"
          Stop-Process -Id $Process.Id -Force -ErrorAction SilentlyContinue
          throw "GPU guard: wrong GPU '$name'"
        }
        "GPU: $name"
        return
      }
    }
    Start-Sleep -Milliseconds 250
  }
  if (-not $Process.HasExited) {
    "GPU guard: no Vulkan device line after ${TimeoutSec}s: stopping pid $($Process.Id)"
    Stop-Process -Id $Process.Id -Force -ErrorAction SilentlyContinue
    throw 'GPU guard: device not confirmed'
  }
}
