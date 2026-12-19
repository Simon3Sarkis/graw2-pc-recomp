// graw2 - PC SETTINGS rows for the pages the game draws itself (owner, 2026-12-18 ~22:40: no overlay; the
// pages are the game's own, as in Forza 3 and Knights Contract).
//
// Both programs draw these rows on their own menu screens: the front end on its main menu page
// (src/graw2_pc_menu.cpp), the campaign on its pause menu's General options page (campaign/src/
// graw2_ai_pc_page.cpp, in the AI DLL). The values behind them are the SDK's SettingsModel (display,
// graphics, performance, audio, controller) plus the port's own input rows (prompts, back paddles,
// mouse, key bindings).
// Changes are held until Apply (the SDK's settings model, SettingsModel::HoldChanges, from Forza 3's
// `settings-model` 53a5ff90; the port's own rows keep theirs here): Open() when PC SETTINGS opens, Step and
// key captures only change what the rows show, ApplyChanges() applies and saves them all ("Apply these
// settings?" Yes), RevertChanges() puts the applied ones back (No when leaving), Close() when PC SETTINGS
// closes. Default settings asks its own question, then applies at once.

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
// Left (-1) or Right / A (+1) on a choice row: the next choice, held until ApplyChanges. False if the row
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
// The page's choices back to the port's defaults (shipped settings file), then ApplyChanges.
void RestoreDefaults(int category);

// Pending changes (see the top of this file).
void Open();
void Close();
bool HasPendingChanges();
// True when what was applied needs a restart (the Apply question said the game restarts: the caller restarts it).
bool ApplyChanges();
void RevertChanges();
// The keys of the pending changes that still need a restart ("resolution"). Empty when all apply now.
std::vector<std::string> RestartNotes();
// The Apply question: "Apply these settings?", then what the game restarts for and why ("Resolution (the game sizes
// its picture at start)"), names only or "+N more" when that doesn't fit; at most max_chars characters.
std::string ApplyQuestion(size_t max_chars);

// Where the settings file and the shipped defaults are (each program sets its own shipped file).
void SetShippedConfig(const std::string& file_name);

}  // namespace graw2::pc
