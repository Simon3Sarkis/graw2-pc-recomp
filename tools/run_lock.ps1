# The shared run slots with the fair queue (_shared\locks\queue.txt, coordinator 2026-12-19): the oldest waiter goes
# first. Two slots since 08:10, run.lock and run2.lock. Dot-source it, then:
#   Enter-RunLock -Label 'GRAW2 ...'   # keeps _shared\locks\wait\graw2.txt while waiting; takes a free slot once no
#                                      # wait file is older than ours (pictures, menus, input, function checks)
#   Enter-RunLock -Label '...' -Both   # timing runs (frame times, hitches, cold shaders, speed): both slots free
#   ... the run (at most 2 runs per hold) ...
#   Exit-RunLock                       # deletes the slots it took (in a finally block)
# Each Enter makes a new wait file, so after a release everyone already waiting goes first (no back-to-back batches).
# Wait files older than 60 min are stale (queue.txt rule 5) and don't hold us back.
$script:RunLockShared = Join-Path (Split-Path (Split-Path $PSScriptRoot -Parent) -Parent) '_shared'
$script:RunLockSlots = @('run.lock', 'run2.lock') | ForEach-Object { Join-Path $script:RunLockShared "locks\$_" }
$script:RunLockTaken = @()
$script:RunLockWaitDir = Join-Path $script:RunLockShared 'locks\wait'
$script:RunLockWaitFile = Join-Path $script:RunLockWaitDir 'graw2.txt'
$script:RunLockGrawDir = (Join-Path (Split-Path (Split-Path $PSScriptRoot -Parent) -Parent) 'GRAW') + '\'

function Get-GrawProcess {
  Get-CimInstance Win32_Process | Where-Object { $_.ExecutablePath -and $_.ExecutablePath.StartsWith($script:RunLockGrawDir, 'OrdinalIgnoreCase') }
}

function Enter-RunLock([string]$Label, [switch]$Both) {
  New-Item -ItemType Directory -Force $script:RunLockWaitDir | Out-Null
  $since = Get-Date
  [IO.File]::WriteAllText($script:RunLockWaitFile, "GRAW2 $Label$(if ($Both) { ' (both slots)' }), waiting since $($since.ToString('s'))`n")
  $mine = (Get-Item $script:RunLockWaitFile).LastWriteTimeUtc
  $last = ''
  while ($true) {
    $why = ''
    $older = @(Get-ChildItem $script:RunLockWaitDir -Filter *.txt -ErrorAction SilentlyContinue | Where-Object {
        $_.FullName -ne $script:RunLockWaitFile -and $_.LastWriteTimeUtc -lt $mine -and
        $_.LastWriteTimeUtc -gt [DateTime]::UtcNow.AddMinutes(-60) })
    $free = @($script:RunLockSlots | Where-Object { -not (Test-Path $_) })
    $held = ($script:RunLockSlots | Where-Object { Test-Path $_ } | ForEach-Object { (Get-Content $_ -Raw -ErrorAction SilentlyContinue).Trim() }) -join ' | '
    if ($older.Count) { $why = "behind $(($older | ForEach-Object BaseName) -join ', ') in the queue" }
    elseif ($free.Count -eq 0 -or ($Both -and $free.Count -lt $script:RunLockSlots.Count)) { $why = "slots: $held" }
    else {
      $want = if ($Both) { $script:RunLockSlots } else { @($free[0]) }
      $got = @()
      foreach ($slot in $want) {
        try { New-Item -ItemType File $slot -Value "GRAW2 $Label $(Get-Date -Format s)`r`n" -ErrorAction Stop | Out-Null; $got += $slot }
        catch { break }
      }
      if ($got.Count -eq $want.Count) {
        $script:RunLockTaken = $got
        Remove-Item $script:RunLockWaitFile -ErrorAction SilentlyContinue
        "$(Get-Date -Format HH:mm:ss) took $(($got | ForEach-Object { Split-Path $_ -Leaf }) -join ' + ') (waited $([int]((Get-Date) - $since).TotalSeconds) s)"
        return
      }
      foreach ($slot in $got) { Remove-Item $slot -Force -ErrorAction SilentlyContinue }   # lost a race: give back
      $why = 'lost the race for a slot'
    }
    if ($why -ne $last) { "$(Get-Date -Format HH:mm:ss) waiting: $why"; $last = $why }
    Start-Sleep 5
  }
}

function Exit-RunLock {
  # Only the slots this script took: stopped while still waiting, it leaves the others' alone.
  foreach ($slot in $script:RunLockTaken) { Remove-Item $slot -Force -ErrorAction SilentlyContinue }
  if ($script:RunLockTaken.Count) { "released $(($script:RunLockTaken | ForEach-Object { Split-Path $_ -Leaf }) -join ' + ')" }
  $script:RunLockTaken = @()
  Remove-Item $script:RunLockWaitFile -ErrorAction SilentlyContinue
}
