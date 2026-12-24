// graw2 - the hooks under a pause menu of our own, exe side (the other half: graw2_ai_pause.cpp).
//
// graw2_pause_own: the campaign's stock pause page is not drawn; graw2_pause_rows has its rows, "id:widget handle";
// graw2_pause_rows_on those that can be picked now (the game shows the others in grey); graw2_pause_pick picks one.
// graw2_pause_yes: the question the game asks after that pick is answered Yes, unseen. graw2_pause_menu.cpp, the menu
// drawn in its place, turns graw2_pause_own on; without a menu there would be nothing on the screen.

#include <cstdint>
#include <cstdlib>
#include <sstream>
#include <string>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>

#include "generated/default/graw2_campaign_init.h"

REXCVAR_DEFINE_BOOL(graw2_pause_own, false, "GRAW2/Debug",
                    "Campaign: the game's own pause list is not drawn and takes its picks from graw2_pause_pick");
REXCVAR_DEFINE_UINT32(graw2_pause_page, 0, "GRAW2/Debug", "Internal: the pause list's page, while the game is paused");
REXCVAR_DEFINE_UINT32(graw2_pause_list_tick, 0, "GRAW2/Debug",
                      "Internal: bumped each frame while the pause list is what the player sees (no popup, no Options)");
REXCVAR_DEFINE_STRING(graw2_pause_rows, "", "GRAW2/Debug", "Internal: the pause list's rows, id:widget handle");
REXCVAR_DEFINE_STRING(graw2_pause_rows_on, "", "GRAW2/Debug", "Internal: the rows that can be picked now, by id");
REXCVAR_DEFINE_STRING(graw2_pause_pick, "", "GRAW2/Debug",
                      "The row to pick in the pause list: play restart savepoint skip hq options pcsettings quit exit");

REXCVAR_DEFINE_BOOL(graw2_pause_yes, false, "GRAW2/Debug",
                    "Internal: the game's question after this pick is answered Yes without being shown");

namespace graw2 {

bool PauseMenuCovers();                       // graw2_pause_menu.cpp
bool GamePagesShow();                         // graw2_pause_menu.cpp
void NotePageDraw(uint32_t page, bool list);  // graw2_pause_menu.cpp
uint32_t CallWidget(PPCContext& ctx, uint8_t* base, uint32_t widget, uint32_t slot);  // graw2_menu_point.cpp

namespace {

// A widget handle is 0x00WWPPSS: screen, page in it, widget in that. As `sub_823E1E20` looks one up: the menu manager's
// screens (+ 200: 16 bytes each, screen, _, number, _; count at + 206), a screen's pages (+ 12), a page's widgets (+ 32).
uint32_t PageOf(uint8_t* base, uint32_t handle) {
  constexpr uint32_t kManager = 0x8287EF00;
  const uint32_t manager = REX_LOAD_U32(kManager);
  if (!manager) return 0;
  const uint32_t list = REX_LOAD_U32(manager + 200), count = REX_LOAD_U16(manager + 206);
  for (uint32_t i = 0; i < count; ++i) {
    if (REX_LOAD_U32(list + i * 16 + 8) != (handle & 0xFF)) continue;
    const uint32_t screen = REX_LOAD_U32(list + i * 16), index = (handle >> 8) & 0xFF;
    const uint32_t begin = screen ? REX_LOAD_U32(screen + 12) : 0, end = begin ? REX_LOAD_U32(screen + 16) : 0;
    return begin + index * 4 < end ? REX_LOAD_U32(begin + index * 4) : 0;
  }
  return 0;
}

uint32_t WidgetOf(uint8_t* base, uint32_t handle) {
  const uint32_t page = PageOf(base, handle), index = (handle >> 16) & 0xFF;
  const uint32_t begin = page ? REX_LOAD_U32(page + 32) : 0, end = begin ? REX_LOAD_U32(page + 36) : 0;
  return begin + index * 4 < end ? REX_LOAD_U32(begin + index * 4) : 0;
}

}  // namespace

// Which rows take a pick now, by the test of the game's own D-pad (`sub_826D9EF0`): shown, and switched on. The game's
// thread, each frame of a pause.
void NotePauseRows(PPCContext& ctx, uint8_t* base) {
  std::istringstream rows(REXCVAR_GET(graw2_pause_rows));
  std::string row, on;
  while (rows >> row) {
    const size_t colon = row.find(':');
    if (colon == std::string::npos) continue;
    // A row the mission's list doesn't have is 0 (no last save in mission 1): that would name another screen's widget.
    const uint32_t handle = uint32_t(std::strtoul(row.c_str() + colon + 1, nullptr, 10));
    if (!handle || (handle & 0xFFFF) != (REXCVAR_GET(graw2_pause_page) & 0xFFFF)) continue;
    const uint32_t widget = WidgetOf(base, handle);
    if (!widget || !(REX_LOAD_U8(widget + 24) & 0x80) || !(CallWidget(ctx, base, widget, 32) & 0xFF)) continue;
    on += (on.empty() ? "" : " ") + row.substr(0, colon);
  }
  if (on == REXCVAR_GET(graw2_pause_rows_on)) return;
  REXLOG_INFO("graw2 pause: rows on: {}", on);
  REXCVAR_SET(graw2_pause_rows_on, on);
}

// The page draw's question (graw2_menu_point.cpp). A page draws all its sub-pages, so nothing of it is left.
bool HidePage(PPCContext&, uint8_t* base, uint32_t page) {
  if (!REXCVAR_GET(graw2_pause_own)) return false;
  const uint32_t handle = REXCVAR_GET(graw2_pause_page);
  const bool list = handle && PageOf(base, handle) == page;
  NotePageDraw(page, list);
  if (GamePagesShow()) return false;  // even the list: its first frames are the dimmed game that ours needs behind it
  return list || PauseMenuCovers();
}

}  // namespace graw2
