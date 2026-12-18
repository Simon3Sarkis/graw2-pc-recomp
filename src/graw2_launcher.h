// graw2 - setup and launcher: where the game is, the player's settings file, the disc check, the icon.

#pragma once

#include <filesystem>
#include <string>

#include <rex/ui/overlay/launcher_overlay.h>

namespace graw2 {

// The player's settings, shared by both programs: graw2.user.toml next to the exes.
std::filesystem::path UserSettingsPath();

// A test run (input_script): no launcher, no user settings.
bool IsScriptedRun();

// Started by the other program (title relaunch): never shows the setup again.
bool IsRelaunch();

// The game: game_data_root (command line or settings file), else game\ next to the exe, else the
// first .iso next to the exe.
std::filesystem::path FindGame(const std::filesystem::path& exe_dir);

// Checks a disc image or extracted folder: default.xex, Yeti_Final_Xenon.xex and AI_X360_F.xex must
// match a release in supported-discs.json (SHA-1), the one this port was recompiled from.
rex::ui::LauncherDialog::GameCheck CheckGame(const std::filesystem::path& path);

// The setup has run for this build (game checked, shaders built): later starts go straight to the
// game. Stored in the settings file.
bool SetupDone();
void MarkSetupDone();

// The game's own icon, made from the player's game (XContentThumbnail.png on the disc): writes
// graw2.ico next to the exes (window icon, shortcut) once. Empty path if it can't be made.
std::filesystem::path MakeIconFromGame(const std::filesystem::path& game_path);

// Uses graw2.ico (if made) as the window's icon.
void ApplyWindowIcon(void* native_window_handle);

}  // namespace graw2
