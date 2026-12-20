Ghost Recon Advanced Warfighter 2 - PC port
===========================================

A native PC port of the Xbox 360 Tom Clancy's Ghost Recon Advanced Warfighter 2, made by static recompilation
(ReXGlue SDK). It plays like the Xbox 360 version. The PC options are in PC SETTINGS in the game's main menu
and pause menu.

You need your own copy of the game. No game files are included.

Two programs: graw2.exe (the menus; the one you start) and graw2_campaign.exe (the missions), which the menus
start as the Xbox 360 does. They share the settings, saves and shader cache.

With RecompLauncher
-------------------
Add the game and pick your disc image (.iso) or game folder when asked; setup then compiles the shaders for
your graphics card. Then Play. The launcher keeps the saves and the shader cache in its own data folder for
this game, and its Settings page has the main PC SETTINGS options.

On its own
----------
Unpack this folder anywhere and start graw2.exe. The first time, a small setup window opens: pick the disc
image (.iso) or a folder with the game's files (default.xex). Another game or version is refused before
anything is copied. Install copies the programs, extracts the game, compiles every shader and makes the
shortcuts. Later starts go straight into the game. Your disc image is only read, never changed. Saves,
settings and logs stay in the install folder. To remove the game, delete that folder and its shortcuts.

Settings
--------
graw2.toml and graw2_campaign.toml hold the shipped settings; your own choices go to graw2.user.toml, which
a new version never replaces.

Licences are in the licenses folder (the port: GPL-3.0). Ghost Recon Advanced Warfighter 2 belongs to its
rights holders; this project is not affiliated with them.
