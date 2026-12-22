// graw2 - the hooks under a pause menu of our own (owner; contract: _shared/PAUSE-MENU.md, map: NOTES 44), AI DLL side.
//
// The game's pause menu stays what it is: it stops the world, fills its rows, reads its pad and does what a pick does.
// Only its page 0 is not drawn (graw2_campaign_hooks' page draw, in the exe) and picks come from outside:
//   sub_88276A20(menu, 0, _)  opens page 0: its widget is *(menu data + 40)          -> graw2_pause_page = that widget
//   sub_88277188(menu)        fills the rows, switching each on or off               -> graw2_pause_rows
//   sub_88289A48(menu, _)     state 3, "the pause list is up", once per frame        -> graw2_pause_list_tick
//   sub_8827EEF8              its input: graw2_pause_pick (a row's key) is answered as event 47 with that key
//   sub_88276F00(menu, _)     closes a page; page 0's gone when sub_88277578(menu, 0) lets the world go
// The two programs' modules only share settings, so those carry it. All of it does nothing while graw2_pause_own is off.

#include "../generated/ai/graw2_campaign_init.h"

#include <cstdint>
#include <cstdlib>
#include <string>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>

namespace {

struct PauseRow {
  const char* id;
  uint32_t key;
  uint32_t widget_at;  // in the menu data, filled by sub_88277188; 0 = one of our own rows
};
constexpr PauseRow kRows[] = {
    {"play", 0x0DA8F792, 116},      {"restart", 0x2F431AA0, 120}, {"savepoint", 0xED61C6E1, 124},
    {"skip", 0xE384BEBF, 128},      {"hq", 0x70A57E81, 132},      {"options", 0x188FC220, 136},
    {"pcsettings", 0x50435345, 0},  {"quit", 0x8BCDF569, 140},    {"exit", 0x45584954, 0},
};
constexpr uint32_t kPauseWidget = 40;

bool Own() { return REXCVAR_QUERY(bool, graw2_pause_own); }

void Set(const char* name, uint32_t value) { rex::cvar::SetFlagByName(name, std::to_string(value)); }

bool g_in_pause_list = false;
bool g_answer = false;  // the pick just made is asked about: the question to come is answered Yes
bool g_yes = false;     // and now it has been

}  // namespace

namespace graw2 {

// graw2_ai_hooks.cpp, after the menu's own read of its input: the pick made in our menu, once, as the game's own event.
bool TakePausePick(uint8_t* base, uint32_t event_ptr, uint32_t key_ptr) {
  if (!g_in_pause_list || !Own()) return false;
  const std::string pick = REXCVAR_QUERY(std::string, graw2_pause_pick);
  if (pick.empty()) return false;
  rex::cvar::SetFlagByName("graw2_pause_pick", "");
  for (const PauseRow& row : kRows) {
    if (pick != row.id) continue;
    REXLOG_INFO("graw2 pause: {} picked", row.id);
    REX_STORE_U32(event_ptr, 47);
    REX_STORE_U32(key_ptr, row.key);
    g_answer = REXCVAR_QUERY(bool, graw2_pause_yes);
    return true;
  }
  REXLOG_WARN("graw2 pause: no row '{}'", pick);
  return false;
}

// The same after a question's read of its input (the popup handler `sub_8828B200`, map in graw2_ai_pc_page.cpp): the
// port's menu has asked already, so the game's Quit, Restart and last save questions hear a pick in their list. Which
// row it was, the handler reads from data + 868 after closing the popup: the hook on `sub_88285A48` puts Yes (0) there.
void AnswerPausePopup(uint8_t* base, uint32_t menu, uint32_t event_ptr, uint32_t key_ptr) {
  if (!g_answer) return;
  g_answer = false;
  const uint32_t type = REX_LOAD_U8(REX_LOAD_U32(menu + 4) + 236);
  g_yes = type == 1 || type == 2 || type == 3 || type == 10;
  REXLOG_INFO("graw2 pause: question {} {}", type, g_yes ? "answered Yes" : "is shown");
  if (g_yes) {
    REX_STORE_U32(event_ptr, 47);
    REX_STORE_U32(key_ptr, 0x34BDDAF6);  // the Yes / No list
  }
  rex::cvar::SetFlagByName("graw2_pause_yes", "false");
}

}  // namespace graw2

REX_HOOK_RAW(sub_88276A20) {
  const uint32_t menu = ctx.r3.u32, page = ctx.r4.u32 & 0xFF;
  if (page == 0 && Own()) Set("graw2_pause_page", REX_LOAD_U32(REX_LOAD_U32(menu + 4) + kPauseWidget));
  __imp__sub_88276A20(ctx, base);
}

REX_HOOK_RAW(sub_88277188) {
  const uint32_t menu = ctx.r3.u32;
  __imp__sub_88277188(ctx, base);
  if (!Own()) return;
  const uint32_t data = REX_LOAD_U32(menu + 4);
  std::string rows;
  for (const PauseRow& row : kRows) {
    if (!row.widget_at) continue;
    if (!rows.empty()) rows += ' ';
    rows += std::string(row.id) + ':' + std::to_string(REX_LOAD_U32(data + row.widget_at));
  }
  const uint32_t api = REX_LOAD_U32(0x885B9DAC);  // the engine's functions for this DLL; 9452 switches a row on or off
  REXLOG_INFO("graw2 pause: page {:08X}, rows {}, row switch {:08X}, find by key {:08X}",
              REX_LOAD_U32(data + kPauseWidget), rows, REX_LOAD_U32(api + 9452), REX_LOAD_U32(api + 5852));
  rex::cvar::SetFlagByName("graw2_pause_rows", rows);
}

REX_HOOK_RAW(sub_88289A48) {
  if (Own()) {
    static uint32_t tick = 0;
    Set("graw2_pause_list_tick", ++tick);
  }
  g_in_pause_list = true;
  __imp__sub_88289A48(ctx, base);
  g_in_pause_list = false;
}

// Closes the popup; the answer is read next.
REX_HOOK_RAW(sub_88285A48) {
  const uint32_t data = REX_LOAD_U32(ctx.r3.u32 + 4);
  __imp__sub_88285A48(ctx, base);
  if (g_yes) REX_STORE_U8(data + 868, 0);
  g_yes = false;
}

REX_HOOK_RAW(sub_88277578) {
  const bool out = !(ctx.r4.u32 & 0xFF);
  __imp__sub_88277578(ctx, base);
  if (out && Own()) {
    Set("graw2_pause_page", 0);
    REXLOG_INFO("graw2 pause: the world goes on");
  }
}
