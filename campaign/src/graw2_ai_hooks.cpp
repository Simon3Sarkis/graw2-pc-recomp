// graw2 - hooks in the campaign's AI DLL (AI_X360_F.xex: campaign rules, menus, saves).
//
// graw2_test_all_missions (testing only, default off): every Quick mission is unlocked, so scripted
// tours (shader recording, frame-rate and picture checks) can reach any of the 12 missions without
// playing the campaign through. sub_880950B8(mission) is the game's "is this mission unlocked" test
// (the Missions list calls it per row: "[Menu] QM is unlocked : / QM is locked :"); it reads the
// profile's progress, and a global level (1: missions 1-5, 2: 1-11, 3: all) that looks like the
// game's own map cheat ("[MENU] Map Cheat"). With the switch on it answers yes for every mission.

#include "../generated/ai/graw2_campaign_init.h"

#include <cmath>
#include <cstring>
#include <string>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>

REXCVAR_DEFINE_BOOL(graw2_test_all_missions, false, "GRAW 2",
                    "Testing: every Quick mission is unlocked (scripted tours of all missions)");

REX_HOOK_RAW(sub_880950B8) {
  if (REXCVAR_GET(graw2_test_all_missions)) {
    ctx.r3.u64 = 1;
    return;
  }
  __imp__sub_880950B8(ctx, base);
}

// PC rows of the pause menu (graw2_pc_menu_rows, page rows added in graw2_campaign_hooks.cpp).
// sub_8827EEF8(this, &event, &key) reads a menu's input: for the pause list (event in a local of the pick
// handler sub_88289A48) and for its popup (event at menu+872, read by sub_8828B200). Event 47 = picked.
// Exit game is answered like Quit game: the same Yes/No popup (type 1) with its own message
// (graw2_campaign_hooks.cpp, while graw2_exit_armed). The popup's Yes (button 0) runs sub_88288DA8 (quit
// to the Single player menu); armed, that becomes closing the game (graw2_exit_now, the app closes).
// PC settings: no popup; the pick is swallowed (event 99) and General options opens in PC mode (the game's
// own page, graw2_ai_pc_page.cpp). Testing only (graw2_test_overlay_settings, off): the SDK's overlay pages.
namespace graw2 {
void OpenPausePcSettings(PPCContext& ctx, uint8_t* base, uint32_t menu);
}
namespace {
constexpr uint32_t kEventPicked = 47, kEventNone = 99;  // 99: the pick handler returns without a sound
constexpr uint32_t kRowQuit = 0x8BCDF569;
constexpr uint32_t kRowPcSettings = 0x50435345, kRowExitGame = 0x45584954;
}  // namespace

namespace graw2 {
void NotePerfOverlayMenuInput();  // graw2_perf_overlay.cpp
}

// The camera's update in play (the caller of the pitch writer sub_8821F350, NOTES 33): bumps graw2_play_tick for
// the menu mouse, whose menus without sub_8827EEF8 (Missions list, Team mates / Weapons) are "no play for a while".
REX_HOOK_RAW(sub_88222070) {
  const uint32_t self = ctx.r3.u32;
  __imp__sub_88222070(ctx, base);
  static uint32_t logged_cam = 0;  // the camera object (pitch at + 0xD0, aim matrix at + 0x1F0), for tools/armwatch.py
  if (self) {
    const uint32_t cam = REX_LOAD_U32(self + 4);
    if (cam && cam != logged_cam) {
      logged_cam = cam;
      REXLOG_INFO("graw2: camera object at {:08X}", cam);
    }
  }
  static int32_t tick = 0;
  rex::cvar::SetFlagByName("graw2_play_tick", std::to_string(++tick & 0x3FFFFFFF));
}

// Hor+ (PLAN 7.6, test switch graw2_wide_aspect in the exe). The camera update above passes the field of view
// (camera + 0 plus the offset at + 4, clamped) in f1 to sub_88225DF8 with the view matrix (camera + 8, by value):
// the view the scene is drawn with. Widening camera + 0 after the update reached nothing (run wide1_m00); here f1
// is widened so the picture's sides move k = aspect / (16/9) further out: 2 atan(k tan(fov / 2)), the FOV being the
// horizontal one (the console's picture is 16:9 with it).
REX_HOOK_RAW(sub_88225DF8) {
  const double aspect = REXCVAR_QUERY(double, graw2_wide_aspect);  // defined in the campaign exe
  const double k = aspect / (16.0 / 9.0);
  if (k > 1.001 && ctx.f1.f64 > 0.05 && ctx.f1.f64 < 3.0) {
    const double fov = ctx.f1.f64, wide = 2.0 * std::atan(k * std::tan(0.5 * fov));
    static int logged = 0;
    static double last = 0.0;
    if (logged < 6 && std::abs(fov - last) > 0.01) {
      ++logged;
      last = fov;
      REXLOG_INFO("graw2 wide: view field of view {:.4f} -> {:.4f} (aspect {:.4f})", fov, wide, aspect);
    }
    ctx.f1.f64 = wide;
  }
  __imp__sub_88225DF8(ctx, base);
}

REX_HOOK_RAW(sub_8827EEF8) {
  const uint32_t menu = ctx.r3.u32, event_ptr = ctx.r4.u32, key_ptr = ctx.r5.u32;
  __imp__sub_8827EEF8(ctx, base);
  graw2::NotePerfOverlayMenuInput();  // a menu is up: the performance overlay keeps clear of its panel
  {
    // The menu mouse (graw2_menu_mouse.cpp, in the exe): a menu read its input.
    static int32_t tick = 0;
    rex::cvar::SetFlagByName("graw2_menu_input_tick", std::to_string(++tick & 0x3FFFFFFF));
  }
  if (!REXCVAR_QUERY(bool, graw2_pc_menu_rows)) return;
  if (REX_LOAD_U32(event_ptr) != kEventPicked) return;
  const bool popup = event_ptr == REX_LOAD_U32(menu + 4) + 872;
  if (popup) return;  // Yes / No: sub_88288DA8 below, or the popup closes
  const uint32_t key = REX_LOAD_U32(key_ptr);
  if (key == kRowExitGame) {
    REXLOG_INFO("[graw2] pause menu: Exit game picked (Quit popup with the exit message)");
    rex::cvar::SetFlagByName("graw2_exit_armed", "true");
    REX_STORE_U32(key_ptr, kRowQuit);
  } else if (key == kRowPcSettings) {
    REXLOG_INFO("[graw2] pause menu: PC settings picked");
    rex::cvar::SetFlagByName("graw2_exit_armed", "false");
    REX_STORE_U32(event_ptr, kEventNone);
    if (REXCVAR_QUERY(bool, graw2_test_overlay_settings)) {
      rex::cvar::SetFlagByName("graw2_open_pc_settings_now", "true");
    } else {
      graw2::OpenPausePcSettings(ctx, base, menu);
    }
  } else {
    rex::cvar::SetFlagByName("graw2_exit_armed", "false");
  }
}

// sub_88288DA8(menu): Quit game popup > Yes (leave the mission for the Single player menu).
REX_HOOK_RAW(sub_88288DA8) {
  if (REXCVAR_QUERY(bool, graw2_pc_menu_rows) && REXCVAR_QUERY(bool, graw2_exit_armed)) {
    REXLOG_INFO("[graw2] pause menu: Exit game > Yes: closing the game");
    rex::cvar::SetFlagByName("graw2_exit_now", "true");
  }
  __imp__sub_88288DA8(ctx, base);
}
