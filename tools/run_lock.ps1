# The shared run lock with the fair queue (_shared\locks\queue.txt, coordinator 2026-12-19): the oldest waiter goes
# first. Dot-source it, then:
#   Enter-RunLock -Label 'GRAW2 ...'   # keeps _shared\locks\wait\graw2.txt while waiting; takes run.lock only when it
#                                      # is free, no GRAW (1) program runs and no wait file is older than ours
#   ... the run ...
#   Exit-RunLock                       # deletes run.lock (in a finally block)
# Each Enter makes a new wait file, so after a release everyone already waiting goes first (no back-to-back batches).
# Wait files older than 60 min are stale (queue.txt rule 5) and don't hold us back.
$script:RunLockShared = Join-Path (Split-Path (Split-Path $PSScriptRoot -Parent) -Parent) '_shared'
$script:RunLockPath = Join-Path $script:RunLockShared 'locks\run.lock'
$script:RunLockWaitDir = Join-Path $script:RunLockShared 'locks\wait'
$script:RunLockWaitFile = Join-Path $script:RunLockWaitDir 'graw2.txt'
$script:RunLockHeld = $false
$script:RunLockGrawDir = (Join-Path (Split-Path (Split-Path $PSScriptRoot -Parent) -Parent) 'GRAW') + '\'

function Get-GrawProcess {
  Get-CimInstance Win32_Process | Where-Object { $_.ExecutablePath -and $_.ExecutablePath.StartsWith($script:RunLockGrawDir, 'OrdinalIgnoreCase') }
}

function Enter-RunLock([string]$Label) {
  New-Item -ItemType Directory -Force $script:RunLockWaitDir | Out-Null
  $since = Get-Date
  [IO.File]::WriteAllText($script:RunLockWaitFile, "GRAW2 $Label, waiting since $($since.ToString('s'))`n")
  $mine = (Get-Item $script:RunLockWaitFile).LastWriteTimeUtc
  $last = ''
  while ($true) {
    $why = ''
    $older = @(Get-ChildItem $script:RunLockWaitDir -Filter *.txt -ErrorAction SilentlyContinue | Where-Object {
        $_.FullName -ne $script:RunLockWaitFile -and $_.LastWriteTimeUtc -lt $mine -and
        $_.LastWriteTimeUtc -gt [DateTime]::UtcNow.AddMinutes(-60) })
    if (Test-Path $script:RunLockPath) { $why = "run.lock says $((Get-Content $script:RunLockPath -Raw -ErrorAction SilentlyContinue))".Trim() }
    elseif ($older.Count) { $why = "behind $(($older | ForEach-Object BaseName) -join ', ') in the queue" }
    elseif ($g = @(Get-GrawProcess)) { $why = "GRAW is running: $(($g | ForEach-Object { "$($_.Name) pid $($_.ProcessId)" }) -join ', ')" }
    else {
      try {
        New-Item -ItemType File $script:RunLockPath -Value "GRAW2 $Label $(Get-Date -Format s)`r`n" -ErrorAction Stop | Out-Null
        $script:RunLockHeld = $true
        Remove-Item $script:RunLockWaitFile -ErrorAction SilentlyContinue
        "$(Get-Date -Format HH:mm:ss) run.lock taken (waited $([int]((Get-Date) - $since).TotalSeconds) s)"
        return
      } catch { $why = 'lost the race for run.lock' }
    }
    if ($why -ne $last) { "$(Get-Date -Format HH:mm:ss) waiting: $why"; $last = $why }
    Start-Sleep 5
  }
}

function Exit-RunLock {
  # Only a lock this script took: stopped while still waiting, it leaves run.lock (someone else's) alone.
  if ($script:RunLockHeld) { Remove-Item $script:RunLockPath -Force -ErrorAction SilentlyContinue; $script:RunLockHeld = $false; 'lock released' }
  Remove-Item $script:RunLockWaitFile -ErrorAction SilentlyContinue
}
