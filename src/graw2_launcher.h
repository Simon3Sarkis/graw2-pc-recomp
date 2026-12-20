// graw2 - where the game is, the player's settings file, the disc check, the icon, the portable layout.

#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <string>

#include <rex/rex_app.h>
#include <rex/ui/overlay/launcher_overlay.h>

namespace graw2 {

// The player's settings, shared by both programs: graw2.user.toml next to the exes.
std::filesystem::path UserSettingsPath();

// A test run (input_script): no launcher, no user settings.
bool IsScriptedRun();

// Started by the other program (title relaunch): never shows the setup again.
bool IsRelaunch();

// Started by PC SETTINGS > Restart the game (graw2_restart_wait_pid): waits for the old process to end first.
bool IsRestart();
void WaitForRestartingProcess();

// The game: game_data_root (command line or settings file), else game\ next to the exe, else the
// first .iso next to the exe.
std::filesystem::path FindGame(const std::filesystem::path& exe_dir);

// Checks a disc image or extracted folder: default.xex, Yeti_Final_Xenon.xex and AI_X360_F.xex must
// match a release in supported-discs.json (SHA-1), the one this port was recompiled from.
rex::ui::LauncherDialog::GameCheck CheckGame(const std::filesystem::path& path);

// The game's own icon, made from the player's game (XContentThumbnail.png on the disc): writes ico (16-256 px).
// Returns an error message or "".
std::string MakeIconFromGame(const std::filesystem::path& game_path, const std::filesystem::path& ico);

// First start: the internal resolution (draw_resolution_scale) that matches the primary display, until the
// player chooses one in PC SETTINGS (user_settings has it) or the command line gives one.
void ApplyDisplayDefaults(const std::filesystem::path& user_settings);
// Logs the internal resolution in use and why (call once the log is up).
void LogDisplayDefaults();

// portable.txt next to the exe (the setup writes it): saves, settings, logs and caches stay in the install
// folder (userdata\, userdata\cache\), unless user_data_root / cache_root are given. Started by RecompLauncher
// (RECOMPLAUNCHER_DATA set): that folder instead, caches in its cache\ (it wins over portable.txt).
void ApplyPortablePaths(rex::PathConfig& paths);

// RecompLauncher (README "RecompLauncher", packaging/recomplauncher.json): RECOMPLAUNCHER=1 when it started this
// program (also for the other program, which inherits the environment); its data folder, or empty.
bool UnderRecompLauncher();
std::filesystem::path RecompLauncherData();
// RECOMPLAUNCHER_MODE=bigpicture: full screen (a value on the command line still wins); RECOMPLAUNCHER_PAD
// (xbox, playstation): Automatic prompts start with that pad's buttons. Call after the player's settings are
// loaded. Desktop mode keeps the player's own window choice.
void ApplyRecompLauncherMode();

// PC SETTINGS: the SDK's settings pages in their in-game form (title, game name, B closes). Saves to
// graw2.user.toml next to the exes (scripted runs: in their user data folder, so tests never touch the player's
// file); shipped_config = this program's shipped settings file next to the exe ("Restore defaults").
// on_close: back to the game; on_quit: the pages' Quit game.
std::unique_ptr<rex::ui::LauncherDialog> MakePcSettings(rex::ui::ImGuiDrawer* drawer, rex::ui::Window* window,
                                                        const std::filesystem::path& user_data_root,
                                                        const std::string& shipped_config,
                                                        std::function<void()> on_close,
                                                        std::function<void()> on_quit);

// The window title: just the game's name (no version or build numbers).
inline constexpr const char* kGameName = "Tom Clancy's Ghost Recon Advanced Warfighter 2";

// Uses graw2.ico (if made) as the window's icon.
void ApplyWindowIcon(void* native_window_handle);

}  // namespace graw2
