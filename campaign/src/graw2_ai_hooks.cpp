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
bool TakePausePick(uint8_t* base, uint32_t event_ptr, uint32_t key_ptr);  // graw2_ai_pause.cpp
void AnswerPausePopup(uint8_t* base, uint32_t menu, uint32_t event_ptr, uint32_t key_ptr);
}
namespace {
constexpr uint32_t kEventPicked = 47, kEventNone = 99;  // 99: the pick handler returns without a sound
constexpr uint32_t kRowQuit = 0x8BCDF569;
constexpr uint32_t kRowPcSettings = 0x50435345, kRowExitGame = 0x45584954;
}  // namespace

namespace graw2 {
void NotePerfOverlayMenuInput();  // graw2_perf_overlay.cpp
}

namespace graw2 {
void LogAim(uint8_t* base, uint32_t camera);  // graw2_ai_aim.cpp
void LogCameraState(uint8_t* base, uint32_t camera);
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
    if (cam) {
      graw2::LogAim(base, cam);
      graw2::LogCameraState(base, cam);
    }
  }
  static int32_t tick = 0;
  rex::cvar::SetFlagByName("graw2_play_tick", std::to_string(++tick & 0x3FFFFFFF));
}

// Hor+ and the field of view: campaign/src/graw2_view.cpp (the projection is made in the exe).

REX_HOOK_RAW(sub_8827EEF8) {
  const uint32_t menu = ctx.r3.u32, event_ptr = ctx.r4.u32, key_ptr = ctx.r5.u32;
  __imp__sub_8827EEF8(ctx, base);
  graw2::NotePerfOverlayMenuInput();  // a menu is up: the performance overlay keeps clear of its panel
  {
    // The menu mouse (graw2_menu_mouse.cpp, in the exe): a menu read its input.
    static int32_t tick = 0;
    rex::cvar::SetFlagByName("graw2_menu_input_tick", std::to_string(++tick & 0x3FFFFFFF));
  }
  const bool popup = event_ptr == REX_LOAD_U32(menu + 4) + 872;
  if (popup) {
    graw2::AnswerPausePopup(base, menu, event_ptr, key_ptr);
  } else {
    graw2::TakePausePick(base, event_ptr, key_ptr);
  }
  if (!REXCVAR_QUERY(bool, graw2_pc_menu_rows)) return;
  if (REX_LOAD_U32(event_ptr) != kEventPicked) return;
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
    graw2::OpenPausePcSettings(ctx, base, menu);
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
