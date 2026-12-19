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

}  // namespace graw2
