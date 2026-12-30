<p align="center"><img src="docs/banner.jpg" alt="Ghost Recon Advanced Warfighter 2 on PC" width="100%"></p>

<p align="center">
<a href="#where-it-stands"><img src="docs/buttons/where-it-stands.svg" alt="Where it stands" height="40"></a>
<a href="#what-it-aims-for"><img src="docs/buttons/what-it-aims-for.svg" alt="What it aims for" height="40"></a>
<a href="#recomplauncher"><img src="docs/buttons/recomplauncher.svg" alt="RecompLauncher" height="40"></a>
<a href="#building"><img src="docs/buttons/building.svg" alt="Building" height="40"></a>
<a href="docs/STATUS.md"><img src="docs/buttons/status.svg" alt="Status" height="40"></a>
<a href="https://github.com/Simon3Sarkis/graw2-pc-recomp/issues"><img src="docs/buttons/report-a-problem.svg" alt="Report a problem" height="40"></a>
</p>

<p align="center"><a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a><br><sub>This port is not listed there yet: it has no release so far.</sub></p>

<p align="center"><a href="docs/STATUS.md"><img src="docs/progress/panel.svg" alt="70% overall: Core game 72%, Platforms and input 59%, Performance 79%, Graphics options 59%, Player features 74%" width="100%"></a><br><sub>Our own estimates, not measurements. What each number stands for: <a href="docs/STATUS.md">Status</a></sub></p>

**Tom Clancy's Ghost Recon Advanced Warfighter 2: PC port** is a static recompilation of the Xbox 360 version of Ghost Recon Advanced Warfighter 2 (Red Storm / Ubisoft Paris, 2007) into native Windows programs, built with a fork of the [ReXGlue SDK](https://github.com/Simon3Sarkis/fifa-street-3-rexglue-sdk). It is made the same way as the [FIFA Street 3](https://github.com/Simon3Sarkis/fifa-street-3-pc-recomp) and [Forza Motorsport 3](https://github.com/Simon3Sarkis/forza-motorsport-3-pc-recomp) ports.

> [!IMPORTANT]
> **Bring your own game.** No game files are in this repository, and nothing generated from them. You need your own copy of the game.

> [!WARNING]
> **Work in progress.** There are no releases or downloads yet.

<img src="docs/divider.svg" alt="" width="100%">

## What it aims for

- **The Xbox 360 game, 1:1:** it plays and looks like it does on the console before anything is added.
- **A native PC install:** a small setup window checks your disc, installs the game, prepares the shaders
  and makes shortcuts. After that it starts like any PC game, under the game's own name and icon.
- **No shader stutter:** every shader is prepared at install, and again after a graphics driver update.
- **High resolutions:** the display's own resolution, up to 4K and beyond.
- **PC settings in the game's menus:** PC SETTINGS and EXIT GAME, applied without restarting.
- **Mouse, keyboard and controllers:** the PC version's keys (WASD, mouse aim, R to reload).
  Xbox, PlayStation, Switch and Steam controllers, with prompts that match the device in use.
- **60 FPS by default**, and higher frame rates at the right game speed.
- Later: ultra-wide screens and the Steam Deck.

<img src="docs/divider.svg" alt="" width="100%">

## Where it stands

- The front end and the campaign both run. They are two programs on the console: `graw2.exe` and
  `graw2_campaign.exe`.
- The installer works.
- Shaders are ready ahead of time, with no builds during play.
- 4K renders without edge lines.
- At 120 and 144 Hz the game keeps its speed.
- Keyboard defaults are in, following GRIN's PC layout. Aiming with the raw mouse is still open.

Details are in [PLAN.md](PLAN.md), [NOTES.md](NOTES.md), [docs/PARITY.md](docs/PARITY.md) and
[docs/CONTROLS.md](docs/CONTROLS.md).

<img src="docs/divider.svg" alt="" width="100%">

## Bring your own game

**No game files are in this repository**, and nothing generated from them. You need your own copy of the
game. [config/supported-discs.json](config/supported-discs.json) lists the version the port is built
from.

<img src="docs/divider.svg" alt="" width="100%">

## RecompLauncher

The port is ready for [RecompLauncher](https://recomplauncher.com): [packaging/recomplauncher.json](packaging/recomplauncher.json)
is the game's manifest (`python -I tools/check_manifest.py` checks it against the launcher's schema), and
`tools/make_release.ps1` makes the portable zip, `graw2-v<version>-windows-x64.zip`, with the manifest at its top.
Under the launcher:

- The launcher checks your copy (title ID 555307F0), writes its path and your settings to `graw2.user.toml`,
  and its setup step (`graw2.exe --graw2_prepare=true`) compiles the shaders, with progress lines.
- `RECOMPLAUNCHER_DATA` holds the saves, the profile and the shader cache (`cache\`) for both programs; the
  campaign program, started by the front end as on the console, inherits the launcher's variables.
- With `RECOMPLAUNCHER=1` the setup window never opens: nothing is copied elsewhere, no shortcuts.
- `RECOMPLAUNCHER_MODE=bigpicture` starts full screen; `RECOMPLAUNCHER_PAD` sets the first button prompts.

Without the launcher's variables nothing changes. `tools/launcher_test.ps1` imitates the launcher on the
release build and lists every file it wrote.

<img src="docs/divider.svg" alt="" width="100%">

## Building

```powershell
git clone --recurse-submodules https://github.com/Simon3Sarkis/graw2-pc-recomp
# Extract your disc (once)
python tools\extract_iso.py "<your GRAW 2 .iso>" game
# Configure, build the recompiler, generate the front end's code
.\devenv.bat cmake --preset win-amd64-relwithdebinfo
.\devenv.bat cmake --build out/build/win-amd64-relwithdebinfo --target rexglue
third_party\rexglue-sdk\out\win-amd64\rexgluerd.exe --force codegen graw2_manifest.toml
# Reconfigure with the generated sources and build the front end
.\devenv.bat cmake --preset win-amd64-relwithdebinfo
.\devenv.bat cmake --build out/build/win-amd64-relwithdebinfo
# The campaign: same steps in campaign/
cd campaign
..\third_party\rexglue-sdk\out\win-amd64\rexgluerd.exe --force codegen graw2_campaign_manifest.toml
..\devenv.bat cmake --preset win-amd64-relwithdebinfo
..\devenv.bat cmake --build out/build/win-amd64-relwithdebinfo
```

License: GPL-3.0 (see [LICENSE](LICENSE)). Ghost Recon Advanced Warfighter 2 belongs to Ubisoft. This
project is not affiliated with Ubisoft.
