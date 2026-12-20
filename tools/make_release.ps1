# Builds the Windows release folder and zip: dist\graw2-v<version>-windows-x64.zip (RecompLauncher's name:
# name-vX-windows-x64.zip), recomplauncher.json at its top. Local only: no tag, no upload.
# Usage: & .\tools\make_release.ps1 [-Version 0.1.0]   (build both programs first: README "Build")
# Contents: both programs - graw2.exe (the front end, the one players start) and graw2_campaign.exe with its AI
# DLL (started by the front end for a mission) - the SDK's runtime and GPU DLLs, the VC++ runtime (app-local),
# graw2.toml and graw2_campaign.toml (the shipped settings), supported-discs.json (the disc check),
# recomplauncher.json, portable.txt (an unpacked zip keeps saves, shaders and logs in its folder), README.txt,
# VERSION, the project licence and every bundled library's licence. No game files, no symbols, no test tools.
# The player's choices go to graw2.user.toml (shared by both programs), which a release never contains, so
# unpacking a new version over an old one keeps them.
param([string]$Version = '0.1.0')

$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$bin = Join-Path $root 'out\build\win-amd64-relwithdebinfo'
$cbin = Join-Path $root 'campaign\out\build\win-amd64-relwithdebinfo'
# The SDK writes its DLLs to its own out folder (the copies next to the exes can be older).
$sdkBin = Join-Path $root 'third_party\rexglue-sdk\out\win-amd64'
$crt = Get-ChildItem 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Redist\MSVC\*\x64\Microsoft.VC143.CRT' -Directory |
  Sort-Object FullName | Select-Object -Last 1
if (-not $crt) { throw 'VC++ redist (Microsoft.VC143.CRT) not found' }
foreach ($f in (Join-Path $bin 'graw2.exe'), (Join-Path $cbin 'graw2_campaign.exe'), (Join-Path $cbin 'graw2_campaign_AI_X360_F.dll')) {
  if (-not (Test-Path $f)) { throw "$f is missing: build both programs first" }
}
& python -I (Join-Path $root 'tools\check_manifest.py') (Join-Path $root 'packaging\recomplauncher.json')
if ($LASTEXITCODE -ne 0) { throw 'packaging\recomplauncher.json does not pass the schema' }

$name = "graw2-v$Version-windows-x64"
$out = Join-Path $root "dist\$name"
if (Test-Path $out) { Remove-Item -Recurse -Force $out }
New-Item -ItemType Directory -Force $out | Out-Null

Copy-Item (Join-Path $bin 'graw2.exe') $out
Copy-Item (Join-Path $cbin 'graw2_campaign.exe') $out
Copy-Item (Join-Path $cbin 'graw2_campaign_AI_X360_F.dll') $out
Get-ChildItem $sdkBin -Filter *.dll | Copy-Item -Destination $out
foreach ($d in 'msvcp140.dll', 'msvcp140_atomic_wait.dll', 'vcruntime140.dll', 'vcruntime140_1.dll') {
  Copy-Item (Join-Path $crt.FullName $d) $out
}
# One shipped settings file, under each program's name (as tools\run_script.ps1 stages them).
Copy-Item (Join-Path $root 'config\graw2.runtime.toml') (Join-Path $out 'graw2.toml')
Copy-Item (Join-Path $root 'config\graw2.runtime.toml') (Join-Path $out 'graw2_campaign.toml')
Copy-Item (Join-Path $root 'config\supported-discs.json') $out
Copy-Item (Join-Path $root 'packaging\recomplauncher.json') $out
Copy-Item (Join-Path $root 'packaging\README.txt') $out
Set-Content -Path (Join-Path $out 'VERSION') -Value $Version -NoNewline
Set-Content -Path (Join-Path $out 'portable.txt') -Value '' -NoNewline

# Licences: the project's (GPL-3), the SDK's (BSD-3) and every bundled library's.
$lic = Join-Path $out 'licenses'
New-Item -ItemType Directory -Force $lic | Out-Null
Copy-Item (Join-Path $root 'LICENSE') (Join-Path $lic 'graw2-pc-port-GPL-3.0.txt')
Copy-Item (Join-Path $root 'third_party\rexglue-sdk\LICENSE') (Join-Path $lic 'rexglue-sdk.txt')
$tp = Join-Path $root 'third_party\rexglue-sdk\thirdparty'
foreach ($dir in Get-ChildItem $tp -Directory) {
  $files = @(Get-ChildItem $dir.FullName -File | Where-Object { $_.Name -match '^(license|copying|copyright|notice|unlicense)' })
  if (-not $files) {
    $files = @(Get-ChildItem $dir.FullName -File -Recurse -Depth 1 -ErrorAction SilentlyContinue |
      Where-Object { $_.Name -match '^(license|copying|copyright|unlicense)' } | Select-Object -First 3)
  }
  foreach ($f in $files) {
    Copy-Item $f.FullName (Join-Path $lic ("{0}-{1}" -f $dir.Name, $f.Name))
  }
}

# Nothing of the player's (A6, E5): no settings file, no data folder.
foreach ($f in 'graw2.user.toml', 'recompdata', 'userdata', 'game') {
  if (Test-Path (Join-Path $out $f)) { throw "$f must not ship" }
}

$zip = Join-Path $root "dist\$name.zip"
if (Test-Path $zip) { Remove-Item -Force $zip }
Compress-Archive -Path (Join-Path $out '*') -DestinationPath $zip
$size = (Get-Item $zip).Length / 1MB
"release: $zip ({0:N1} MB, VC++ runtime {1})" -f $size, $crt.Parent.Parent.Name
