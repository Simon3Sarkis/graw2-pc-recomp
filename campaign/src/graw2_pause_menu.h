// graw2 - the campaign's pause menu, drawn by the port (graw2_pause_menu.cpp).
#pragma once

#include <memory>

namespace rex::ui {
class PauseMenu;
class PauseMenuSettings;
class SettingsModel;
struct PauseMenuTexts;
}  // namespace rex::ui

namespace graw2 {

// UI thread. The menu the pause opens; Take gives it back (to destroy on the UI thread): after that the game shows its
// own again.
void SetPauseMenu(std::unique_ptr<rex::ui::PauseMenu> menu);
std::unique_ptr<rex::ui::PauseMenu> TakePauseMenu();

// The menu's own words, in the game's language.
rex::ui::PauseMenuTexts PauseMenuWords();

// PC SETTINGS in it: the SDK's settings, the port's own rows and the keys.
std::unique_ptr<rex::ui::PauseMenuSettings> PauseMenuPcSettings(rex::ui::SettingsModel* model);

}  // namespace graw2
