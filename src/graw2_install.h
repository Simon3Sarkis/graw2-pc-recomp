// graw2 - setup: the small install window on the first start (Windows), as a PC game's setup. See
// graw2_install.cpp.
#pragma once

#include <filesystem>

namespace graw2 {

// Called first thing at start (OnConfigurePaths). Without a playable game (or after a port update that has to
// redo part of the install, or with a new graphics card or driver) a player's start shows the setup window.
// Returns true when this process goes on into the game (*game_path may be updated), false when it should end
// (setup closed, or the installed copy was started in its place). Scripted runs and the setup's own child runs
// never show the install window (a new graphics driver is still handled for an installed copy).
bool RunSetup(const std::filesystem::path& exe_dir, bool scripted, std::filesystem::path* game_path);

// RecompLauncher's setup step (graw2.exe --graw2_prepare=true --game_data_root=<the copy>): checks the copy
// ("wrong-input game <reason>"), then compiles every shader as the setup window's step does, printing
// "progress <0-1> <text>" lines; "progress 1 Already built" when this release already built them for this
// copy and graphics driver. Writes <data>\cache\prepared.txt last (the manifest's "done"). Returns the exit code.
int RunPrepare(const std::filesystem::path& exe_dir, const std::filesystem::path& game);

}  // namespace graw2
