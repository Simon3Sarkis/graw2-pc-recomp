// graw2 - the hooks under a pause menu of our own, exe side (the other half: graw2_ai_pause.cpp).
//
// graw2_pause_own: the campaign's stock pause page is not drawn; graw2_pause_rows has its rows, "id:widget handle";
// graw2_pause_pick picks one. Still to find: which rows the game has switched off (it shows those in grey).
// Off until the shared pause menu draws in its place: without one there would be nothing on the screen.

#include <cstdint>
#include <string>

#include <rex/cvar.h>
#include <rex/hook.h>

#include "generated/default/graw2_campaign_init.h"

REXCVAR_DEFINE_BOOL(graw2_pause_own, false, "GRAW2/Debug",
                    "Campaign: the game's own pause list is not drawn and takes its picks from graw2_pause_pick");
REXCVAR_DEFINE_UINT32(graw2_pause_page, 0, "GRAW2/Debug", "Internal: the pause list's page, while the game is paused");
REXCVAR_DEFINE_UINT32(graw2_pause_list_tick, 0, "GRAW2/Debug",
                      "Internal: bumped each frame while the pause list is what the player sees (no popup, no Options)");
REXCVAR_DEFINE_STRING(graw2_pause_rows, "", "GRAW2/Debug", "Internal: the pause list's rows, id:widget handle");
REXCVAR_DEFINE_STRING(graw2_pause_pick, "", "GRAW2/Debug",
                      "The row to pick in the pause list: play restart savepoint skip hq options pcsettings quit exit");

namespace graw2 {

// The page draw's question (graw2_menu_point.cpp). graw2_pause_page is a widget handle, 0xPPWWpp: its low byte is the
// page's number in the menu manager's list (manager + 200: 16 bytes an entry, page, _, number, _; count at + 206), as
// `sub_823E1ED8` looks it up. A page draws all its sub-pages, so nothing of it is left.
bool HidePage(uint8_t* base, uint32_t page) {
  if (!REXCVAR_GET(graw2_pause_own)) return false;
  const uint32_t handle = REXCVAR_GET(graw2_pause_page);
  if (!handle) return false;
  constexpr uint32_t kManager = 0x8287EF00;
  const uint32_t manager = REX_LOAD_U32(kManager);
  if (!manager) return false;
  const uint32_t list = REX_LOAD_U32(manager + 200), count = REX_LOAD_U16(manager + 206);
  for (uint32_t i = 0; i < count; ++i) {
    if (REX_LOAD_U32(list + i * 16 + 8) == (handle & 0xFF)) return REX_LOAD_U32(list + i * 16) == page;
  }
  return false;
}

}  // namespace graw2
