# Runs the mission tours one after another into one shader store (records every pipeline they show).
# usage: tools\run_tours.ps1 -Prefix tA -Cache work\cache_tour [-Missions 0..12] [-GameArgs @(...)]
param([string]$Prefix = 'tour', [string]$Cache = 'work\cache_tour', [int[]]$Missions = (0..12),
      [string[]]$GameArgs = @())
$root = Split-Path $PSScriptRoot -Parent
Set-Location $root
foreach ($m in $Missions) {
  for ($i = 0; $i -lt 60 -and (Get-Process graw2, graw2_campaign -ErrorAction SilentlyContinue); $i++) { Start-Sleep 1 }
  $name = '{0}_m{1:D2}' -f $Prefix, $m
  $script = 'tests\input\tour_m{0:D2}.txt' -f $m
  "$(Get-Date -Format HH:mm:ss) $name"
  & .\tools\run_script.ps1 -Script $script -Name $name -Program campaign -Cache $Cache -Timeout 330 `
      -GameArgs (@('--graw2_test_all_missions=true') + $GameArgs) *> "work\runs\$name.out"
  # The game may still be closing: the next run refuses to start while one is up.
  for ($i = 0; $i -lt 60 -and (Get-Process graw2, graw2_campaign -ErrorAction SilentlyContinue); $i++) { Start-Sleep 1 }
}
"$(Get-Date -Format HH:mm:ss) done"
