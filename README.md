# Ghost Recon Advanced Warfighter 2 PC port (Xbox 360 static recompilation)

Work in progress. This is a static recompilation of the Xbox 360 game Tom Clancy's Ghost Recon Advanced Warfighter 2
(Red Storm / Ubisoft Paris, 2007) into native Windows programs, built with a fork of the ReXGlue SDK. It is not
finished and may never be. There are no releases and no promises.

No game files are included. Bring your own disc image: `config/supported-discs.json` lists the one this is built and
tested against.

The game is two programs on the 360, and the port builds both:
- the front end (Red Storm engine, `default.xex`) becomes `graw2.exe`, built from the repository root;
- the campaign (YETI engine, `Yeti_Final_Xenon.xex` with the DLL `AI_X360_F.xex`) becomes `graw2_campaign.exe`,
  built from `campaign/`.

See [PLAN.md](PLAN.md), [NOTES.md](NOTES.md), [docs/ANALYSIS.md](docs/ANALYSIS.md) and [docs/PARITY.md](docs/PARITY.md).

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

License: GPL-3.0 (see [LICENSE](LICENSE)). Ghost Recon Advanced Warfighter 2 belongs to Ubisoft; this project is not
affiliated with Ubisoft.
