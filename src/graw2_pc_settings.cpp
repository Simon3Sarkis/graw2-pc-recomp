// graw2 - PC SETTINGS rows for the game-drawn pages (see graw2_pc_settings.h).

#include "graw2_pc_settings.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>

#include <fmt/format.h>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/input/active_device.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/ui/overlay/launcher_overlay.h>

namespace graw2::pc {

namespace {

using Row = rex::ui::SettingsModel::Row;

// The SDK model's pages, in the order the game shows them, then the port's own.
const char* const kModelPages[] = {"Display", "Graphics", "Performance", "Audio", "Controller"};
constexpr const char* kKeyboardPage = "Keyboard and mouse";

// A row of the port's own: a cvar and the values its choices stand for.
struct CvarRow {
  const char* page;
  const char* cvar;
  const char* label;
  const char* help;
  std::vector<std::pair<const char*, const char*>> choices;  // {shown, cvar value}
};

const std::vector<CvarRow>& CvarRows() {
  static const std::vector<CvarRow> rows = [] {
    std::vector<CvarRow> r;
    r.push_back({"Controller", "input_prompts", "Button prompts",
                 "Automatic: the buttons of the controller used last, or the keys after a key press. "
                 "Touching a controller also hides the mouse cursor.",
                 {{"Automatic", "auto"}, {"Keyboard", "keyboard"}, {"Xbox", "xbox"},
                  {"PlayStation", "playstation"}, {"Nintendo", "nintendo"}}});
    r.push_back({"Graphics", "graw2_field_of_view", "Field of view",
                 "How much you see from side to side in play. 74 is the console's.",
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
constexpr KeyRow kKeyRows[] = {{"Move forward", "keybind_lstick_up"},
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

std::mutex g_mutex;
std::unique_ptr<rex::ui::SettingsModel> g_model;
std::string g_shipped = "graw2.toml";
std::map<std::string, int> g_first;  // each model row's choice when PC SETTINGS first showed it
std::string g_capture_cvar;          // the key row waiting for its key
std::atomic<unsigned> g_generation{1};
// Pending changes while PC SETTINGS is open: the model holds its own (HoldChanges); the port's cvar and key
// rows are held here, as cvar -> value, until ApplyChanges.
bool g_open = false;
std::map<std::string, std::string> g_pending;
rex::ui::SettingsModel::Snapshot g_applied;  // the model's choices at Open / the last apply

std::filesystem::path SettingsPath() {
  // As graw2::UserSettingsPath (graw2_launcher.cpp): next to the exes; a scripted run keeps its own in its
  // user data folder, so tests never touch the player's file.
  const bool scripted = !rex::cvar::Query<std::string>("input_script").empty();
  auto* runtime = rex::Runtime::instance();
  if (scripted && runtime && !runtime->user_data_root().empty()) {
    return runtime->user_data_root() / "graw2.user.toml";
  }
  return rex::filesystem::GetExecutableFolder() / "graw2.user.toml";
}

// The model, made on first use (the window is up by then).
rex::ui::SettingsModel* Model() {
  if (!g_model) {
    rex::ui::SettingsModel::Config config;
    config.settings_path = SettingsPath();
    config.defaults_path = rex::filesystem::GetExecutableFolder() / g_shipped;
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
    auto* runtime = rex::Runtime::instance();
    g_model = std::make_unique<rex::ui::SettingsModel>(runtime ? runtime->display_window() : nullptr, config);
    REXLOG_INFO("graw2 pc: settings model ready ({})", rex::path_to_utf8(config.settings_path));
  }
  return g_model.get();
}

// A cvar row's value as the page shows it: the pending one, else the cvar's.
std::string CvarValue(const std::string& cvar) {
  const auto it = g_pending.find(cvar);
  return it != g_pending.end() ? it->second : rex::cvar::GetFlagByName(cvar);
}

// A change of a cvar row: held while PC SETTINGS is open, else set and saved now.
void SetCvar(const std::string& cvar, const std::string& value) {
  if (!g_open) {
    rex::cvar::SetFlagByName(cvar, value);
    Model()->SaveAll();
    return;
  }
  if (value == rex::cvar::GetFlagByName(cvar)) {
    g_pending.erase(cvar);
  } else {
    g_pending[cvar] = value;
  }
}

// Why a row still needs a restart in game (the SDK's Row::restart says only that it does).
std::string RestartWhy(const std::string& key) {
  if (key == "resolution") return "the game sizes its picture at start";
  if (key == "button_pictures") return "loaded at start";
  if (key == "aspect_ratio") return "set at start";
  return "read at start";
}

std::vector<std::string> RestartNotesLocked() {
  std::vector<std::string> notes;
  if (!g_open) return notes;
  for (const auto& row : Model()->Rows()) {
    if (!row.restart || row.choices.empty()) continue;
    const auto it = std::find_if(g_applied.begin(), g_applied.end(), [&](const auto& p) { return p.first == row.key; });
    if (it != g_applied.end() && it->second != row.index) notes.push_back(row.key);
  }
  return notes;
}

bool ApplyLocked() {
  const auto notes = RestartNotesLocked();

  for (const auto& [cvar, value] : g_pending) {
    rex::cvar::SetFlagByName(cvar, value);
    REXLOG_INFO("graw2 pc: {} = {}", cvar, value);
  }
  g_pending.clear();
  if (g_open) {
    Model()->ApplyChanges();  // applies what can be live and saves everything, the port's cvars too
    g_applied = Model()->TakeSnapshot();
  } else {
    Model()->SaveAll();
  }
  for (const auto& n : notes) REXLOG_INFO("graw2 pc: after a restart: {}", n);
  g_generation.fetch_add(1);
  return !notes.empty();
}

// A cvar's value in the shipped settings file (Restore defaults), "" if it isn't there.
std::string ShippedValue(const std::string& cvar) {
  std::ifstream in(rex::filesystem::GetExecutableFolder() / g_shipped);
  for (std::string line; std::getline(in, line);) {
    const size_t eq = line.find('=');
    if (eq == std::string::npos || line.rfind('#', 0) == 0) continue;
    std::string name = line.substr(0, eq), value = line.substr(eq + 1);
    auto trim = [](std::string& s) {
      while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.erase(0, 1);
      while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.pop_back();
    };
    trim(name);
    if (name != cvar) continue;
    // A TOML value: "quoted" (up to the closing quote) or bare, then an optional # comment.
    trim(value);
    if (!value.empty() && value.front() == '"') {
      const size_t close = value.find('"', 1);
      return close == std::string::npos ? value.substr(1) : value.substr(1, close - 1);
    }
    if (const size_t hash = value.find('#'); hash != std::string::npos) value.erase(hash);
    trim(value);
    return value;
  }
  return {};
}

std::string KeysText(const std::string& bind) {
  std::vector<std::string> keys;
  std::stringstream ss(bind);
  for (std::string k; std::getline(ss, k, ',');) {
    if (!k.empty()) keys.push_back(rex::input::KeyLabel(k));
  }
  if (keys.empty()) return "None";
  if (keys.size() == 1) return keys[0];
  std::string out = keys[0] + ", " + keys[1];
  if (keys.size() > 2) out += fmt::format(" +{}", keys.size() - 2);
  return out;
}

// One page's sources, in row order.
struct Source {
  enum class Type { kModel, kCvar, kKey, kDefaults } type;
  Row model;              // kModel
  const CvarRow* cvar = nullptr;  // kCvar
  const KeyRow* key = nullptr;    // kKey
};

std::vector<std::string> PageNames() {
  std::vector<std::string> pages;
  const auto rows = Model()->Rows();
  for (const char* p : kModelPages) {
    const bool has = std::any_of(rows.begin(), rows.end(), [&](const Row& r) { return r.page == p && !r.choices.empty(); }) ||
                     std::any_of(CvarRows().begin(), CvarRows().end(), [&](const CvarRow& c) { return std::string(c.page) == p; });
    if (has) pages.push_back(p);
  }
  pages.push_back(kKeyboardPage);
  return pages;
}

std::vector<Source> Sources(int category) {
  std::vector<Source> out;
  const auto pages = PageNames();
  if (category < 0 || category >= int(pages.size())) return out;
  const std::string& page = pages[size_t(category)];
  for (auto& row : Model()->Rows()) {
    if (row.page != page || row.choices.empty()) continue;
    g_first.emplace(row.key, row.index);
    out.push_back({Source::Type::kModel, std::move(row)});
  }
  for (const auto& c : CvarRows()) {
    if (page == c.page) out.push_back({Source::Type::kCvar, {}, &c});
  }
  if (page == kKeyboardPage) {
    for (const auto& k : kKeyRows) out.push_back({Source::Type::kKey, {}, nullptr, &k});
  }
  out.push_back({Source::Type::kDefaults});
  return out;
}

int CvarIndex(const CvarRow& c) {
  const std::string now = CvarValue(c.cvar);
  for (size_t i = 0; i < c.choices.size(); ++i) {
    if (now == c.choices[i].second) return int(i);
  }
  // A number written another way ("1" for "1.000000").
  try {
    const double v = std::stod(now);
    for (size_t i = 0; i < c.choices.size(); ++i) {
      if (std::abs(std::stod(c.choices[i].second) - v) < 1e-6) return int(i);
    }
  } catch (...) {
  }
  return 0;
}

Line LineOf(const Source& s) {
  Line l;
  switch (s.type) {
    case Source::Type::kModel: {
      l.label = s.model.label;
      // The page's rows show about 26 characters: "Performance overlay: Advanced" was cut (ov4front f10).
      if (s.model.key == "fps_counter") l.label = "Overlay";
      l.value = s.model.choices[size_t(std::clamp(s.model.index, 0, int(s.model.choices.size()) - 1))];
      const auto it = g_first.find(s.model.key);
      if (s.model.restart && it != g_first.end() && it->second != s.model.index) l.value += " (after restart)";
      l.help = s.model.help;
      break;
    }
    case Source::Type::kCvar:
      l.label = s.cvar->label;
      l.value = s.cvar->choices[size_t(CvarIndex(*s.cvar))].first;
      l.help = s.cvar->help;
      break;
    case Source::Type::kKey:
      l.kind = Line::Kind::kKey;
      l.label = s.key->label;
      l.value = g_capture_cvar == s.key->cvar ? std::string("Press a key")
                                             : KeysText(CvarValue(s.key->cvar));
      l.help = g_capture_cvar == s.key->cvar
                   ? "Press the new key, mouse button or wheel for this action. Esc keeps the key."
                   : "Select to change the key (its other keys stay).";
      break;
    case Source::Type::kDefaults:
      l.kind = Line::Kind::kDefaults;
      l.label = "Default settings";
      l.help = "Puts this page's settings back to the port's defaults (asks first).";
      break;
  }
  return l;
}

const char* PageHelp(const std::string& page) {
  if (page == "Display") return "Window mode, monitor, output resolution and refresh rate.";
  if (page == "Graphics") return "Internal resolution, upscaling, sharpening and texture filtering.";
  if (page == "Performance") return "Frame rate and frame pacing.";
  if (page == "Audio") return "Volume and speakers.";
  if (page == "Controller") return "Vibration, triggers, light bar, deadzone, prompts and back paddles.";
  return "Mouse sensitivity and the key of each action.";
}

}  // namespace

void SetShippedConfig(const std::string& file_name) {
  std::lock_guard lock(g_mutex);
  g_shipped = file_name;
}

std::vector<Line> Categories() {
  std::lock_guard lock(g_mutex);
  std::vector<Line> out;
  for (const auto& p : PageNames()) out.push_back({Line::Kind::kCategory, p, "", PageHelp(p)});
  return out;
}

std::vector<Line> Lines(int category) {
  std::lock_guard lock(g_mutex);
  std::vector<Line> out;
  for (const auto& s : Sources(category)) out.push_back(LineOf(s));
  return out;
}

bool Step(int category, int row, int step) {
  std::lock_guard lock(g_mutex);
  const auto sources = Sources(category);
  if (row < 0 || row >= int(sources.size()) || !step) return false;
  const Source& s = sources[size_t(row)];
  if (s.type == Source::Type::kModel) {
    const int n = int(s.model.choices.size());
    const int index = ((s.model.index + step) % n + n) % n;
    if (!Model()->Choose(s.model.key, index)) return false;
    if (!g_open) Model()->SaveAll();
    REXLOG_INFO("graw2 pc: {} = {}{}", s.model.key, s.model.choices[size_t(index)], g_open ? " (pending)" : "");
    return true;
  }
  if (s.type == Source::Type::kCvar) {
    const int n = int(s.cvar->choices.size());
    const int index = ((CvarIndex(*s.cvar) + step) % n + n) % n;
    SetCvar(s.cvar->cvar, s.cvar->choices[size_t(index)].second);
    REXLOG_INFO("graw2 pc: {} = {}{}", s.cvar->cvar, s.cvar->choices[size_t(index)].second, g_open ? " (pending)" : "");
    return true;
  }
  return false;
}

void BeginKeyCapture(int category, int row) {
  std::lock_guard lock(g_mutex);
  const auto sources = Sources(category);
  if (row < 0 || row >= int(sources.size()) || sources[size_t(row)].type != Source::Type::kKey) return;
  const std::string cvar = sources[size_t(row)].key->cvar;
  g_capture_cvar = cvar;
  REXLOG_INFO("graw2 pc: waiting for the key of {}", cvar);
  rex::input::CaptureNextKey([cvar](std::string key) {
    std::lock_guard lock(g_mutex);
    if (!key.empty()) {
      // The new key first; the action's other keys stay (menu keys such as Enter among them).
      std::vector<std::string> keys{key};
      std::stringstream ss(CvarValue(cvar));
      std::string k;
      std::getline(ss, k, ',');  // the old first key goes
      while (std::getline(ss, k, ',')) {
        if (!k.empty() && k != key) keys.push_back(k);
      }
      std::string value;
      for (const auto& x : keys) value += (value.empty() ? "" : ",") + x;
      SetCvar(cvar, value);
      REXLOG_INFO("graw2 pc: {} = {}{}", cvar, value, g_open ? " (pending)" : "");
    }
    g_capture_cvar.clear();
    g_generation.fetch_add(1);
  });
}

bool KeyCapturePending() { return rex::input::IsCapturingKey(); }

void CancelPending() {
  rex::input::CancelKeyCapture();
  std::lock_guard lock(g_mutex);
  if (!g_capture_cvar.empty()) {
    g_capture_cvar.clear();
    g_generation.fetch_add(1);
  }
}

unsigned Generation() { return g_generation.load(); }

void RestoreDefaults(int category) {
  std::lock_guard lock(g_mutex);
  const auto sources = Sources(category);
  const auto defaults = Model()->DefaultRows();
  for (const auto& s : sources) {
    if (s.type == Source::Type::kModel) {
      for (const auto& d : defaults) {
        if (d.key == s.model.key && d.index != s.model.index) Model()->Choose(d.key, d.index);
      }
    } else if (s.type == Source::Type::kCvar || s.type == Source::Type::kKey) {
      const char* cvar = s.type == Source::Type::kCvar ? s.cvar->cvar : s.key->cvar;
      std::string v = ShippedValue(cvar);
      if (v.empty()) {
        if (const auto* info = rex::cvar::GetFlagInfo(cvar)) v = info->default_value;
      }
      SetCvar(cvar, v);
    }
  }
  ApplyLocked();
  REXLOG_INFO("graw2 pc: page {} back to the defaults", category);
}

void Open() {
  std::lock_guard lock(g_mutex);
  Model()->HoldChanges(true);
  g_applied = Model()->TakeSnapshot();
  g_pending.clear();
  g_open = true;
}

void Close() {
  std::lock_guard lock(g_mutex);
  if (!g_open) return;
  g_pending.clear();
  Model()->HoldChanges(false);
  g_applied.clear();
  g_open = false;
}

bool HasPendingChanges() {
  std::lock_guard lock(g_mutex);
  return g_open && (!g_pending.empty() || Model()->HasPendingChanges());
}

bool ApplyChanges() {
  std::lock_guard lock(g_mutex);
  const bool restart = ApplyLocked();
  REXLOG_INFO("graw2 pc: changes applied{}", restart ? " (some after a restart)" : "");
  return restart;
}

void RevertChanges() {
  std::lock_guard lock(g_mutex);
  if (!g_open) return;
  Model()->RevertChanges();
  g_pending.clear();
  g_generation.fetch_add(1);
  REXLOG_INFO("graw2 pc: changes put back");
}

std::vector<std::string> RestartNotes() {
  std::lock_guard lock(g_mutex);
  return RestartNotesLocked();
}

std::string ApplyQuestion(size_t max_chars) {
  std::vector<std::pair<std::string, std::string>> notes;  // label, why
  {
    std::lock_guard lock(g_mutex);
    const auto rows = Model()->Rows();
    for (const auto& key : RestartNotesLocked()) {
      for (const auto& r : rows) {
        if (r.key == key) notes.emplace_back(r.label, RestartWhy(key));
      }
    }
  }
  const std::string q = "Apply these settings?";
  if (notes.empty()) return q;
  // With the reasons if they fit, else the names; whole notes only, the rest as "+N more".
  for (const bool why : {true, false}) {
    std::string text = q + "\nThe game restarts for: ";
    size_t shown = 0;
    for (; shown < notes.size(); ++shown) {
      std::string next = (shown ? ", " : "") + notes[shown].first + (why ? " (" + notes[shown].second + ")" : "");
      const size_t left = notes.size() - shown - 1;
      const size_t tail = left ? fmt::format(" +{} more.", left).size() : 1;
      if (text.size() + next.size() + tail > max_chars) break;
      text += next;
    }
    if (shown == notes.size()) return text + ".";
    if (!why && shown > 0) return text + fmt::format(" +{} more.", notes.size() - shown);
  }
  return q + "\nThe game restarts for some.";
}

}  // namespace graw2::pc
