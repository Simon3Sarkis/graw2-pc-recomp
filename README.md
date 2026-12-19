# Tom Clancy's Ghost Recon Advanced Warfighter 2: PC port

A static recompilation of the Xbox 360 version of Ghost Recon Advanced Warfighter 2 (Red Storm / Ubisoft
Paris, 2007) into native Windows programs, built with a fork of the
[ReXGlue SDK](https://github.com/Simon3Sarkis/fifa-street-3-rexglue-sdk). It is made the same way as the
[FIFA Street 3](https://github.com/Simon3Sarkis/fifa-street-3-pc-recomp) and
[Forza Motorsport 3](https://github.com/Simon3Sarkis/forza-motorsport-3-pc-recomp) ports.

**Work in progress.** There are no releases or downloads yet.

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

## Bring your own game

**No game files are in this repository**, and nothing generated from them. You need your own copy of the
game. [config/supported-discs.json](config/supported-discs.json) lists the version the port is built
from.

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
