# Imitates RecompLauncher on the release build (README "RecompLauncher"): unpacks dist\graw2-v<version>-windows-x64.zip
# into work\rltest\install, writes the settings file as the launcher does (game_data_root), then with the launcher's
# variables (RECOMPLAUNCHER=1, _VERSION, _MODE, _PAD, _DATA = {install}\recompdata):
#   1. the setup step ("prepare"): graw2.exe --graw2_prepare=true --game_data_root=<game>, its printed lines;
#   2. again: must print "progress 1 Already built";
#   3. Play, scripted (tests\input\rl_campaign.txt; -HandoverOnly: just this, on the last test's folder): the front end -> Campaign -> the campaign program (the title relaunch), which must keep the
#      variables and the same data folder;
#   4. Play, as the launcher starts it (--graw2_setup=false, no script): settings from {install}\graw2.user.toml,
#      big picture = full screen; stopped by its pid after 40 s.
# Then lists every file written under the install folder and checks that nothing changed in the places the game
# would use without the launcher (Documents\graw2, the project's work\cache).
# Usage: & .\tools\launcher_test.ps1 [-Version 0.1.0]   (one run slot, ~3 min)
param([string]$Version = '0.1.0', [switch]$NoLock, [switch]$HandoverOnly)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
. (Join-Path $PSScriptRoot 'gpu_guard.ps1')
. (Join-Path $PSScriptRoot 'run_lock.ps1')
$zip = Join-Path $root "dist\graw2-v$Version-windows-x64.zip"
$test = Join-Path $root 'work\rltest'
$install = Join-Path $test 'install'
$data = Join-Path $install 'recompdata'
$game = Join-Path $root 'game'
$report = Join-Path $test 'report.txt'
if (-not $HandoverOnly) {
  if (Test-Path $test) { Remove-Item -Recurse -Force $test }
  New-Item -ItemType Directory -Force $install | Out-Null
  Expand-Archive $zip -DestinationPath $install
}
# The launcher writes the copy's path (config.game_path) and the player's choices into {install}\graw2.user.toml.
$gameToml = $game.Replace('\', '/')
[IO.File]::WriteAllText((Join-Path $install 'graw2.user.toml'),
  "game_data_root = '$gameToml'`nfullscreen = false`nvulkan_device = 0`n")
$shipped = Get-ChildItem $install -Recurse -File | ForEach-Object { $_.FullName.Substring($install.Length + 1) }

# Places the game writes to without the launcher: must not change.
$docs = Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'graw2'
$watch = @($docs, (Join-Path $root 'work\cache'), (Join-Path $root 'out\build\win-amd64-relwithdebinfo\logs'))
function Get-Stamp($p) { if (Test-Path $p) { (Get-ChildItem $p -Recurse -File -ErrorAction SilentlyContinue | Measure-Object LastWriteTimeUtc -Maximum).Maximum } else { 'absent' } }
$before = @{}; foreach ($p in $watch) { $before[$p] = Get-Stamp $p }

$env:RECOMPLAUNCHER = '1'
$env:RECOMPLAUNCHER_VERSION = '0.0.0-test'
$env:RECOMPLAUNCHER_MODE = 'bigpicture'
$env:RECOMPLAUNCHER_PAD = 'playstation'
$env:RECOMPLAUNCHER_DATA = $data
$exe = Join-Path $install 'graw2.exe'
$lines = @()
if (-not $NoLock) { Enter-RunLock -Label 'RecompLauncher imitation (prepare + 2 short plays, 1 slot)' }
try {
  foreach ($pass in $(if ($HandoverOnly) { @() } else { 1, 2 })) {
    $outFile = Join-Path $test "prepare$pass.txt"
    $p = Start-Process $exe -WorkingDirectory $install -PassThru -Wait -RedirectStandardOutput $outFile `
      -ArgumentList @('--graw2_prepare=true', "`"--game_data_root=$game`"", '--vulkan_device=0')
    $lines += "prepare $pass exit $($p.ExitCode):"
    $lines += Get-Content $outFile | Select-Object -Last 4 | ForEach-Object { "  $_" }
  }
  # Play, scripted: front end -> campaign.
  $p = Start-Process $exe -WorkingDirectory $install -PassThru -ArgumentList @('--graw2_setup=false',
    "`"--input_script=$(Join-Path $root 'tests\input\rl_campaign.txt')`"",
    "`"--input_script_after_launch=$(Join-Path $root 'tests\input\after_launch_watch.txt')`"",
    "`"--game_data_root=$game`"", '--vulkan_device=0', '--fullscreen=false')
  $p | Wait-Process -Timeout 120 -ErrorAction SilentlyContinue
  if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
  $deadline = (Get-Date).AddSeconds(90)
  do { Start-Sleep 2; $c = Get-Process graw2_campaign -ErrorAction SilentlyContinue | Where-Object { $_.Path -like "$install*" } }
  while ($c -and (Get-Date) -lt $deadline)
  if ($c) { $c | ForEach-Object { Stop-Process -Id $_.Id -Force } }
  # Play as the launcher starts it.
  if (-not $HandoverOnly) {
    $p = Start-Process $exe -WorkingDirectory $install -PassThru -ArgumentList @('--graw2_setup=false')
    Start-Sleep 40
    if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
  }
} finally {
  if (-not $NoLock) { Exit-RunLock }
  foreach ($v in 'RECOMPLAUNCHER', 'RECOMPLAUNCHER_VERSION', 'RECOMPLAUNCHER_MODE', 'RECOMPLAUNCHER_PAD', 'RECOMPLAUNCHER_DATA') {
    Remove-Item "env:$v" -ErrorAction SilentlyContinue
  }
}

$logs = Get-ChildItem (Join-Path $install 'logs') -Filter *.log -ErrorAction SilentlyContinue | Sort-Object LastWriteTime
$lines += "logs: $($logs.Count) in {install}\logs"
foreach ($l in $logs) {
  $lines += "  $($l.Name): " + ((Select-String -Path $l.FullName -Pattern 'started by RecompLauncher|-> started|Vulkan device|NVIDIA GeForce RTX 4090|starting' |
    Select-Object -First 4 | ForEach-Object { $_.Line.Trim() }) -join ' || ')
}
$new = Get-ChildItem $install -Recurse -File | ForEach-Object { $_.FullName.Substring($install.Length + 1) } | Where-Object { $shipped -notcontains $_ }
$lines += "written under {install} (new files, by folder):"
$lines += $new | ForEach-Object { ($_ -split '\\')[0..([Math]::Min(2, ($_ -split '\\').Count - 1))] -join '\' } | Group-Object | ForEach-Object { "  $($_.Count) x $($_.Name)" }
$changed = Get-ChildItem $install -Recurse -File | Where-Object { $shipped -contains $_.FullName.Substring($install.Length + 1) -and $_.LastWriteTime -gt (Get-Item $zip).LastWriteTime.AddSeconds(5) -and $_.Name -ne 'graw2.user.toml' }
$lines += "shipped files changed: $(@($changed).Count) $(($changed | ForEach-Object Name) -join ', ')"
$lines += "graw2.user.toml now: " + ((Get-Content (Join-Path $install 'graw2.user.toml') | Select-Object -First 3) -join ' / ')
foreach ($p in $watch) { $lines += "outside: $p $(if ((Get-Stamp $p) -eq $before[$p]) { 'unchanged' } else { 'CHANGED' })" }
$lines | Set-Content $report
$lines
