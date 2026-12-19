// graw2 - PC SETTINGS rows for the pages the game draws itself (owner, 2026-12-18 ~22:40: no overlay; the
// pages are the game's own, as in Forza 3 and Knights Contract).
//
// Both programs draw these rows on their own menu screens: the front end on its main menu page
// (src/graw2_pc_menu.cpp), the campaign on its pause menu's General options page (campaign/src/
// graw2_ai_pc_page.cpp, in the AI DLL). The values behind them are the SDK's SettingsModel (display,
// graphics, performance, audio, controller) plus the port's own input rows (prompts, back paddles,
// mouse, key bindings). Every change applies at once and is saved to graw2.user.toml.
// Later (owner): one Apply / Yes-No / Restore-defaults model in the SDK; Step / RestoreDefaults are the
// two places it would slot in.

#pragma once

#include <string>
#include <vector>

namespace graw2::pc {

struct Line {
  enum class Kind { kCategory, kChoice, kKey, kDefaults };
  Kind kind = Kind::kChoice;
  std::string label;  // "Window mode"
  std::string value;  // "Borderless"; a key row's keys ("W"); "" for a category
  std::string help;   // one line for the page's help box
};

// The pages: "Display", "Graphics", "Performance", ..., "Keyboard and mouse" (only those with rows).
std::vector<Line> Categories();
// One page's rows; the last is "Default settings" (resets this page).
std::vector<Line> Lines(int category);
// Left (-1) or Right / A (+1) on a choice row: the next choice, applied now and saved. False if the row
// can't change (a key row, out of range).
bool Step(int category, int row, int step);
// A on a key row: the row waits for the next key, mouse button or wheel notch (Escape keeps the key).
// The captured key becomes the first key of that action; its other keys stay.
void BeginKeyCapture(int category, int row);
bool KeyCapturePending();
// Ends a waiting key capture (the page closed, or B on the pad); the key stays.
void CancelPending();
// Bumped when a captured key arrives (pages redraw their rows).
unsigned Generation();
// The page's choices back to the port's defaults (shipped settings file), applied and saved.
void RestoreDefaults(int category);

// Where the settings file and the shipped defaults are (each program sets its own shipped file).
void SetShippedConfig(const std::string& file_name);

}  // namespace graw2::pc
