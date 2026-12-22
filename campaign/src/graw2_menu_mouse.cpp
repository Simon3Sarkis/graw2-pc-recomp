// graw2 - the mouse and Esc in the campaign's own menus (night list item 4; Knights Contract's kc_mouse.cpp design).
//
// Keyboard and mouse play comes from the SDK's keyboard / mouse pad (mnk_mode, keys in the config). In the YETI
// menus (pause menu and its pages, PC settings, Team mates / Weapons / Missions, popups) those binds would be
// wrong, so while a menu is up:
// - the cursor is free (the SDK's mouse look is off);
// - moving the mouse over a row selects it (graw2_menu_point.cpp);
// - LMB confirms (A), RMB goes back (B), the wheel moves up / down (the D-pad), Esc goes back (B);
// - LMB / RMB / Esc / the wheel don't also give their play buttons (RT fire, LT aim, START pause, B weapon);
// - the X key gives X (PC settings: Apply, Default settings), not its play bind Y (Action).
// "A menu is up" = in the last 200 ms a YETI menu read its input: `sub_8827EEF8` in the AI DLL
// (graw2_ai_hooks.cpp), which bumps `graw2_menu_input_tick`; or the camera hasn't updated in play for 300 ms
// (`sub_88222070`, `graw2_play_tick`): the Missions list and Team mates / Weapons pages, which read their input
// another way, and loading screens. The presses go into the pad state the game reads
// (its XInputGetState wrapper `sub_824CD8F8(user, state)`), so every menu sees them as its own buttons.
// Switch: graw2_menu_mouse (off = the keys and mouse of mnk_mode only, as before).
//
// The front end (graw2.exe, Red Storm MAGMA menus; built with GRAW2_FRONT_END) uses the same code on its own pad read
// `sub_8260CF98(user, state)`. There it is menu mode unless the engine's own state says a match runs
// (graw2::InMatch, found in the code; no match was reached in the port yet: NOTES 23 / 37 / 44). Esc stays
// START there (the title's "press START"), as in GRAW's front end.

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <mutex>
#include <string>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/input/mnk/mnk_input_driver.h>
#include <rex/logging.h>
#include <rex/ui/ui_event.h>
#include <rex/ui/virtual_key.h>
#include <rex/ui/window.h>
#include <rex/ui/window_listener.h>

#include "../../src/graw2_cursor.h"

#if defined(GRAW2_FRONT_END)
#include "generated/default/graw2_init.h"
#define GRAW2_PAD_READ sub_8260CF98
#define GRAW2_PAD_READ_IMP __imp__sub_8260CF98
#define GRAW2_ESC_IS_B false
#else
#include "generated/default/graw2_campaign_init.h"
#define GRAW2_PAD_READ sub_824CD8F8
#define GRAW2_PAD_READ_IMP __imp__sub_824CD8F8
#define GRAW2_ESC_IS_B true
#endif

REXCVAR_DEFINE_BOOL(graw2_menu_mouse, true, "GRAW 2",
                    "Keyboard / mouse play: in the campaign's menus the cursor is free, LMB confirms, RMB and Esc "
                    "go back, the wheel moves up / down, X is X (off = the keys and mouse of mnk_mode only)");
REXCVAR_DEFINE_INT32(graw2_menu_input_tick, 0, "GRAW2/Debug",
                     "Internal: bumped by the AI DLL each time a campaign menu reads its input (menu mouse)");
REXCVAR_DEFINE_INT32(graw2_play_tick, 0, "GRAW2/Debug",
                     "Internal: bumped by the AI DLL each time the camera updates in play (menu mouse: no play "
                     "for a while = a menu, for the menus that don't read their input through sub_8827EEF8)");
REXCVAR_DEFINE_BOOL(graw2_log_menu_input, false, "GRAW2/Debug",
                    "Log menu / play changes and the presses the mouse and Esc give in the campaign's menus");
REXCVAR_DEFINE_STRING(graw2_test_mouse, "", "GRAW2/Debug",
                      "Test runs (input script `set graw2_test_mouse lmb`): acts as if lmb / rmb / esc / key_x / "
                      "wheel_up / wheel_down / `move:X:Y` (1280x720 points) happened in the window, then clears "
                      "itself");
// Direct mouse aim: campaign/src/graw2_ai_aim.cpp. Here because both programs' settings pages show them.
REXCVAR_DEFINE_BOOL(graw2_mouse_aim, true, "GRAW 2",
                    "The mouse turns the camera itself, by the same angle for every count (graw2_mouse_degrees times "
                    "mnk_sensitivity). Off: the mouse moves an imitated right stick, as before");
REXCVAR_DEFINE_DOUBLE(graw2_mouse_degrees, 0.022, "GRAW 2",
                      "Direct mouse aim: degrees per mouse count at sensitivity 1");
REXCVAR_DEFINE_DOUBLE(graw2_mouse_aim_ratio, 1.0, "GRAW 2",
                      "Direct mouse aim: the sensitivity while aiming, against the plain view's");
REXCVAR_DEFINE_BOOL(graw2_mouse_aim_assist, false, "GRAW 2",
                    "Direct mouse aim: the game's pull towards targets also works with the mouse");
REXCVAR_DEFINE_BOOL(graw2_high_fps_slow_turns, true, "GRAW 2",
                    "Above 60 FPS the campaign's camera also makes the right stick's slowest turns, which it would "
                    "skip as too small for one frame (as fast as at 60)");
REXCVAR_DEFINE_BOOL(graw2_log_mouse_aim, false, "GRAW2/Debug",
                    "Log each turn by the mouse and the camera's matrix (tools/aim_check.py)");
REXCVAR_DECLARE(bool, mnk_mode);

namespace graw2 {
#if defined(GRAW2_FRONT_END)
bool InMatch(uint8_t* base);  // graw2_frame_rate.cpp
#endif
// graw2_menu_point.cpp: the row under the mouse gets the focus.
void PointMouseMoved(rex::ui::Window* window, int32_t x, int32_t y);
void PointMouseAt(float x, float y);
namespace {

constexpr uint16_t kDpadUp = 0x0001, kDpadDown = 0x0002, kStart = 0x0010;
constexpr uint16_t kA = 0x1000, kB = 0x2000, kX = 0x4000, kY = 0x8000;
// After a wheel notch, B is not taken from the pad for this long: the config binds WheelDown to B (select weapon
// in play), which in a menu would go back.
constexpr int64_t kWheelMs = 150;
// A press lasts this long (two frames at 30 FPS and a little), and the same button rests as long before its next
// press, so the game sees each one.
constexpr int64_t kPressMs = 80;

int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

struct Input {
  std::mutex mutex;
  bool lmb = false, rmb = false, esc = false, x = false;  // held now
  int64_t wheel_ms = -1000000;                             // the last wheel notch
  std::deque<uint16_t> queue;                   // presses still to give
  uint16_t current = 0;                         // the press being given
  int64_t current_until = 0, rest_until = 0;
  bool menu = false;
  uint32_t packet_bump = 0;
} g_in;

std::atomic<bool> g_menu_on{false};       // g_in.menu, for the other threads
rex::ui::Window* g_window = nullptr;       // UI thread

class Listener : public rex::ui::WindowInputListener {
 public:
  void OnMouseMove(rex::ui::MouseEvent& e) override {
    if (g_menu_on.load()) PointMouseMoved(g_window, e.x(), e.y());
  }
  void OnMouseDown(rex::ui::MouseEvent& e) override {
    std::lock_guard lock(g_in.mutex);
    if (e.button() == rex::ui::MouseEvent::Button::kLeft) {
      g_in.lmb = true;
      if (g_in.menu) g_in.queue.push_back(kA);
    } else if (e.button() == rex::ui::MouseEvent::Button::kRight) {
      g_in.rmb = true;
      if (g_in.menu) g_in.queue.push_back(kB);
    }
  }
  void OnMouseUp(rex::ui::MouseEvent& e) override {
    std::lock_guard lock(g_in.mutex);
    if (e.button() == rex::ui::MouseEvent::Button::kLeft) g_in.lmb = false;
    if (e.button() == rex::ui::MouseEvent::Button::kRight) g_in.rmb = false;
  }
  void OnMouseWheel(rex::ui::MouseEvent& e) override {
    std::lock_guard lock(g_in.mutex);
    g_in.wheel_ms = NowMs();
    if (!g_in.menu || e.scroll_y() == 0) return;
    g_in.queue.push_back(e.scroll_y() > 0 ? kDpadUp : kDpadDown);
  }
  void OnKeyDown(rex::ui::KeyEvent& e) override {
    const bool repeat = e.prev_state();
    if (e.virtual_key() == rex::ui::VirtualKey::kX) {
      std::lock_guard lock(g_in.mutex);
      if (!repeat && g_in.menu) g_in.queue.push_back(kX);
      g_in.x = true;
      return;
    }
    if (e.virtual_key() != rex::ui::VirtualKey::kEscape || !GRAW2_ESC_IS_B) return;
    std::lock_guard lock(g_in.mutex);
    if (!g_in.esc && g_in.menu) g_in.queue.push_back(kB);
    g_in.esc = true;
  }
  void OnKeyUp(rex::ui::KeyEvent& e) override {
    std::lock_guard lock(g_in.mutex);
    if (e.virtual_key() == rex::ui::VirtualKey::kX) g_in.x = false;
    if (e.virtual_key() != rex::ui::VirtualKey::kEscape) return;
    g_in.esc = false;
  }
};

Listener g_listener;

// graw2_test_mouse: one event, given to the listener as the window would.
void TakeTestEvent() {
  const std::string what = REXCVAR_GET(graw2_test_mouse);
  if (what.empty()) return;
  rex::cvar::SetFlagByName("graw2_test_mouse", "");
  using B = rex::ui::MouseEvent::Button;
  REXLOG_INFO("graw2 mouse: test event {}", what);
  if (what == "lmb" || what == "rmb") {
    rex::ui::MouseEvent e(nullptr, what == "lmb" ? B::kLeft : B::kRight, 0, 0);
    g_listener.OnMouseDown(e);
    g_listener.OnMouseUp(e);
  } else if (what == "wheel_up" || what == "wheel_down") {
    rex::ui::MouseEvent e(nullptr, B::kNone, 0, 0, 0,
                          what == "wheel_up" ? int32_t(rex::ui::MouseEvent::kScrollPerDetent)
                                             : -int32_t(rex::ui::MouseEvent::kScrollPerDetent));
    g_listener.OnMouseWheel(e);
  } else if (what == "esc" || what == "key_x") {
    rex::ui::KeyEvent e(nullptr, what == "esc" ? rex::ui::VirtualKey::kEscape : rex::ui::VirtualKey::kX, 1, false,
                        false, false, false, false);
    g_listener.OnKeyDown(e);
    g_listener.OnKeyUp(e);
  } else if (float x, y; std::sscanf(what.c_str(), "move:%f:%f", &x, &y) == 2) {
    PointMouseAt(x, y);  // 1280x720 points
  }
}

// The menu signals: graw2_menu_input_tick changed in the last 200 ms, or graw2_play_tick not in the last 300 ms.
int32_t g_last_tick = 0, g_last_play = 0;
int64_t g_tick_ms = -1000000, g_play_ms = -1000000;

}  // namespace

void AttachMenuMouse(rex::ui::Window* window) {
  g_window = window;
  if (!window) return;
  window->AddInputListener(&g_listener, 0);
  // The cursor in the menus' style (cvars menu_cursor, menu_cursor_scale). It shows only in menus with the mouse in
  // use: in play the mouse is captured, and a pad press hides it (SDK, input_hide_cursor_with_pad).
  window->SetMenuCursor(MakeMenuCursor());
}

bool MenuMouseOn() { return g_menu_on.load(); }

}  // namespace graw2

// The game's XInputGetState(user, state): the mouse's and Esc's menu presses go into the pad it reads.
REX_HOOK_RAW(GRAW2_PAD_READ) {
  const uint32_t state = ctx.r4.u32;
  GRAW2_PAD_READ_IMP(ctx, base);
  if (!REXCVAR_GET(graw2_menu_mouse) || !REXCVAR_GET(mnk_mode)) {
    graw2::g_menu_on.store(false);
    return;
  }
  const int64_t now = graw2::NowMs();
  const int32_t tick = REXCVAR_GET(graw2_menu_input_tick);
  if (tick != graw2::g_last_tick) graw2::g_last_tick = tick, graw2::g_tick_ms = now;
  const int32_t play = REXCVAR_GET(graw2_play_tick);
  if (play != graw2::g_last_play) graw2::g_last_play = play, graw2::g_play_ms = now;
#if defined(GRAW2_FRONT_END)
  const bool menu = !graw2::InMatch(base);  // the front end's own game state (graw2_frame_rate.cpp)
#else
  const bool menu = now - graw2::g_tick_ms < 200 || now - graw2::g_play_ms > 300;
#endif
  rex::input::mnk::SetMouseLookActive(!menu);
  graw2::g_menu_on.store(menu);
  graw2::TakeTestEvent();
  std::lock_guard lock(graw2::g_in.mutex);
  if (menu != graw2::g_in.menu) {
    graw2::g_in.menu = menu;
    graw2::g_in.queue.clear();
    if (REXCVAR_GET(graw2_log_menu_input)) REXLOG_INFO("graw2 mouse: {}", menu ? "menu (cursor free)" : "play");
  }
  if (!menu || ctx.r3.u32 != 0) return;  // play, or no pad state this call
  if (graw2::g_in.current && now >= graw2::g_in.current_until) {
    graw2::g_in.current = 0;
    graw2::g_in.rest_until = now + graw2::kPressMs;
  }
  if (!graw2::g_in.current && now >= graw2::g_in.rest_until && !graw2::g_in.queue.empty()) {
    graw2::g_in.current = graw2::g_in.queue.front();
    graw2::g_in.queue.pop_front();
    graw2::g_in.current_until = now + graw2::kPressMs;
    ++graw2::g_in.packet_bump;
    if (REXCVAR_GET(graw2_log_menu_input)) REXLOG_INFO("graw2 mouse: menu press {:04X}", graw2::g_in.current);
  }
  uint16_t buttons = REX_LOAD_U16(state + 4);
  const uint16_t before = buttons;
  // The mouse buttons and Esc are menu buttons here, not their play ones (triggers fire / aim, START pause).
  // The wheel is the D-pad here, not B; the X key is X, not Y (Action).
  if (graw2::g_in.esc) buttons &= ~graw2::kStart;
  if (now - graw2::g_in.wheel_ms < graw2::kWheelMs && !(graw2::g_in.current & graw2::kB)) buttons &= ~graw2::kB;
  if (graw2::g_in.x) buttons &= ~graw2::kY;
  buttons |= graw2::g_in.current;
  if (buttons != before) {
    REX_STORE_U16(state + 4, buttons);
    REX_STORE_U32(state, REX_LOAD_U32(state) + (graw2::g_in.packet_bump << 20));  // a new packet number
  }
  if (graw2::g_in.lmb || graw2::g_in.rmb) {
    // LMB / RMB are bound to the triggers (state+6 / +7): none in menus.
    if (graw2::g_in.lmb) REX_STORE_U8(state + 7, 0);
    if (graw2::g_in.rmb) REX_STORE_U8(state + 6, 0);
  }
}
