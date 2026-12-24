// graw2 - what PC SETTINGS offers beside the SDK's settings: the port's own rows and the keys. Shared by the pages the
// game draws (graw2_pc_settings.cpp) and the port's pause menu (campaign/src/graw2_pause_menu.cpp).

#pragma once

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/runtime.h>
#include <rex/system/interfaces/graphics.h>
#include <rex/ui/overlay/launcher_overlay.h>

namespace graw2::pc {

inline constexpr const char* kKeyboardPage = "Keyboard and mouse";

// A row of the port's own: a cvar and the values its choices stand for.
struct CvarRow {
  const char* page;
  const char* cvar;
  const char* label;
  const char* help;
  std::vector<std::pair<const char*, const char*>> choices;  // {shown, cvar value}
};

inline const std::vector<CvarRow>& CvarRows() {
  static const std::vector<CvarRow> rows = [] {
    std::vector<CvarRow> r;
    r.push_back({"Controller", "input_prompts", "Button prompts",
                 "Automatic: the buttons of the controller used last, or the keys after a key press. "
                 "Touching a controller also hides the mouse cursor.",
                 {{"Automatic", "auto"}, {"Keyboard", "keyboard"}, {"Xbox", "xbox"},
                  {"PlayStation", "playstation"}, {"Nintendo", "nintendo"}}});
    r.push_back({"Graphics", "graw2_field_of_view", "Field of view",
                 "How much you see from side to side in play. 74 is the console's; in multiplayer 90 is, and less changes nothing there.",
                 {{"74", "0"}, {"80", "80"}, {"85", "85"}, {"90", "90"}, {"95", "95"}, {"100", "100"}, {"105", "105"},
                  {"110", "110"}}});
    const std::vector<std::pair<const char*, const char*>> targets = {
        {"Nothing", "none"},      {"A", "a"},           {"B", "b"},
        {"X", "x"},               {"Y", "y"},           {"Left bumper", "lb"},
        {"Right bumper", "rb"},   {"Left trigger", "lt"}, {"Right trigger", "rt"},
        {"Left stick press", "ls"}, {"Right stick press", "rs"}, {"Back", "back"},
        {"Start", "start"},       {"D-pad up", "up"},   {"D-pad down", "down"},
        {"D-pad left", "left"},   {"D-pad right", "right"}};
    const char* paddle_help =
        "The button this back paddle presses (Xbox Elite P1-P4, DualSense Edge, Steam Deck and Steam "
        "Controller grips).";
    r.push_back({"Controller", "hid_paddle_right1", "Paddle upper right", paddle_help, targets});
    r.push_back({"Controller", "hid_paddle_left1", "Paddle upper left", paddle_help, targets});
    r.push_back({"Controller", "hid_paddle_right2", "Paddle lower right", paddle_help, targets});
    r.push_back({"Controller", "hid_paddle_left2", "Paddle lower left", paddle_help, targets});
    r.push_back({kKeyboardPage, "mnk_sensitivity", "Mouse sensitivity", "How far the camera turns for a mouse move.",
                 {{"0.25", "0.250000"}, {"0.5", "0.500000"}, {"0.75", "0.750000"}, {"1", "1.000000"},
                  {"1.25", "1.250000"}, {"1.5", "1.500000"}, {"2", "2.000000"}, {"3", "3.000000"}}});
    r.push_back({kKeyboardPage, "mnk_invert_y", "Invert mouse", "On: moving the mouse forward looks down.",
                 {{"Off", "false"}, {"On", "true"}}});
    r.push_back({kKeyboardPage, "graw2_mouse_aim_ratio", "Sensitivity while aiming",
                 "The mouse sensitivity while aiming. 100%: the same as when not aiming.",
                 {{"25%", "0.250000"}, {"50%", "0.500000"}, {"75%", "0.750000"}, {"100%", "1.000000"},
                  {"125%", "1.250000"}}});
    r.push_back({kKeyboardPage, "graw2_mouse_aim", "Direct mouse aim",
                 "On: every mouse move turns the camera by the same angle. Off: the mouse plays as the right stick.",
                 {{"Off", "false"}, {"On", "true"}}});
    r.push_back({kKeyboardPage, "graw2_mouse_aim_assist", "Aim assist for the mouse",
                 "The game's pull towards targets also works with the mouse.",
                 {{"Off", "false"}, {"On", "true"}}});
    r.push_back({kKeyboardPage, "menu_cursor", "Game cursor",
                 "On: the mouse cursor in the menus has the game's look. Off: the system's arrow.",
                 {{"On", "true"}, {"Off", "false"}}});
    r.push_back({kKeyboardPage, "menu_cursor_scale", "Cursor size", "The size of the game's cursor.",
                 {{"75%", "0.750000"}, {"100%", "1.000000"}, {"125%", "1.250000"}, {"150%", "1.500000"},
                  {"200%", "2.000000"}}});
    return r;
  }();
  return rows;
}

// The key rows: the game's actions (controller configuration A, docs/CONTROLS.md).
struct KeyRow {
  const char* label;
  const char* cvar;
};
inline constexpr KeyRow kKeyRows[] = {{"Move forward", "keybind_lstick_up"},
                               {"Move back", "keybind_lstick_down"},
                               {"Move left", "keybind_lstick_left"},
                               {"Move right", "keybind_lstick_right"},
                               {"Stance", "keybind_lstick_press"},
                               {"Fire", "keybind_right_trigger"},
                               {"Aim", "keybind_left_trigger"},
                               {"Reload / fire mode", "keybind_a"},
                               {"Select weapon", "keybind_b"},
                               {"Action", "keybind_y"},
                               {"Vision", "keybind_x"},
                               {"Scope", "keybind_rstick_press"},
                               {"Engagement mode", "keybind_left_shoulder"},
                               {"Camera side / Cross-Com", "keybind_right_shoulder"},
                               {"Give orders (up)", "keybind_dpad_up"},
                               {"Give orders (down)", "keybind_dpad_down"},
                               {"Cycle speaker (left)", "keybind_dpad_left"},
                               {"Cycle speaker (right)", "keybind_dpad_right"},
                               {"Tactical map", "keybind_back"},
                               {"Pause menu", "keybind_start"}};

// The player's settings file.
inline std::filesystem::path SettingsPath() {
  // As graw2::UserSettingsPath (graw2_launcher.cpp): next to the exes; a scripted run keeps its own in its
  // user data folder, so tests never touch the player's file.
  const bool scripted = !rex::cvar::Query<std::string>("input_script").empty();
  auto* runtime = rex::Runtime::instance();
  if (scripted && runtime && !runtime->user_data_root().empty()) {
    return runtime->user_data_root() / "graw2.user.toml";
  }
  return rex::filesystem::GetExecutableFolder() / "graw2.user.toml";
}

// The SDK's settings model as this game uses it, in both programs. `shipped`: the settings file next to the exe.
inline rex::ui::SettingsModel::Config ModelConfig(const std::string& shipped) {
  rex::ui::SettingsModel::Config config;
  config.settings_path = SettingsPath();
  config.defaults_path = rex::filesystem::GetExecutableFolder() / shipped;
  config.in_game = true;
  config.aspect_values = {"16:9", "auto", "21:9", "32:9"};
  config.aspect_label = "Picture shape";
  config.aspect_help = "Wider shapes show more of the campaign's world at the sides. The main menu and multiplayer "
                       "stay 16:9. Auto: your display's shape.";
  // A new render scale applies at once (the GPU's host state rebuilt, as GRAW and Forza 3) instead of at the next
  // start; graw2_live_render_scale=false keeps the restart.
  if (REXCVAR_QUERY(bool, graw2_live_render_scale)) {  // defined in graw2_launcher.cpp (the exe)
    config.reset_gpu_context = []() {
      auto* rt = rex::Runtime::instance();
      auto* gs = rt ? rt->graphics_system() : nullptr;
      return gs && gs->RequestContextReset();
    };
  }
  return config;
}

}  // namespace graw2::pc
