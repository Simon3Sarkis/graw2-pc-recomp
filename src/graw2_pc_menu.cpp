// graw2.exe (default.xex, front end + multiplayer): PC settings and Exit game rows in the game's own main menu
// (owner's item 3). The method is GRAW 1's (GRAW/src/graw_pc_menu.cpp); the addresses are GRAW 2's front end.
//
// The main menu page (constructor sub_8223A200; vtable 0x82017870; list listener at +0x0C, vtable 0x82017830;
// popup listener at +0x8C, vtable 0x82017814) keeps its list at +0xA0 (MAGMA list: rows at +0x6C..+0x70, 0x44
// bytes each; selected row int16 at +0xA4). sub_82239498 adds the 2 rows (AddRow sub_823E86D8(list, "", 0),
// text sub_823E5758(list, row, column 0, UTF-16BE text)) from strings 0x7600429/0x760042A (Campaign,
// Multiplayer). sub_8223A0F8 shows the selected row's description (string 0x7600650 + row) in the text box at
// +0x9C (sub_822361F8(box, text)). The list's accept event (listener method sub_8223A510) calls sub_8223A460,
// which arms the row action (sub_82239EF0; the per-frame update sub_82239B10 then runs sub_82239A50: row 0
// starts the campaign, rows 1-2 multiplayer). Here two rows are added after Multiplayer, with their own
// descriptions, and their accept opens the game's own popup (dialog manager *0x82A8E764, request
// sub_8223E120(manager, id, title, message, listener, style, 0, button 1; stack: buttons 2-6), all text ids, as
// the page's own Xbox Live popup; our texts get ids of their own that the string lookup sub_82233088 serves
// (popups built from hand-made string objects through sub_8223E048 crashed in the copy); the listener's method
// N is called for button N with r4 = the dialog id). Exit game > button 0 closes the game the way the window's close does; PC settings >
// button 0 closes the game and opens the setup window (where display, internal resolution and frame rate are
// set), until the settings have a page of their own in the game.
// Switch: graw2_pc_menu_rows (on). Texts are English for now.

#include <atomic>
#include <cstdint>
#include <initializer_list>
#include <mutex>
#include <string>
#include <string_view>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/xmemory.h>

#include "generated/default/graw2_init.h"

REXCVAR_DEFINE_BOOL(graw2_pc_menu_rows, true, "GRAW2/PC",
                    "Front end main menu: add PC settings and Exit game after Multiplayer (each asks with the "
                    "game's own popup; Exit game closes the game, PC settings opens the setup window)");
REXCVAR_DEFINE_BOOL(graw2_exit_now, false, "GRAW2/PC",
                    "Set by Exit game > Yes (not a setting): the app closes");
REXCVAR_DEFINE_BOOL(graw2_open_setup_now, false, "GRAW2/PC",
                    "Set by PC settings > Yes (not a setting): the app opens the setup window and closes");

namespace {
constexpr int kStockRows = 2;  // Campaign, Multiplayer
constexpr int kRowPcSettings = 2, kRowExitGame = 3;
constexpr uint32_t kDialogExitGame = 0x45584954, kDialogPcSettings = 0x50435345;  // dialog ids (ours)
constexpr uint32_t kEmptyName = 0x82013E3C;       // "" (the row template name the game passes)
constexpr uint32_t kRet0Addr = 0x823E9B78;        // li r3,0; blr (a default listener method; hooked below)
constexpr uint32_t kBlrAddr = 0x825CB908;         // blr (the popup listener's unused methods)
constexpr uint32_t kDialogManagerPtr = 0x82A8E764;
constexpr uint32_t kStringTablePtr = 0x82AA2D58;
constexpr uint32_t kStrButton0 = 0x07600514, kStrButton1 = 0x07600515, kStrNone = 0x07600000;  // as the page's

// Guest memory: our texts ({length, characters}: rows and descriptions take the characters; the popup texts are
// copied into strings of the game's own by sub_82233088 below) and the popup's listener (an object whose method
// table is ret0 for button 0, blr for the others).
struct Guest {
  uint32_t pc_settings = 0, exit_game = 0, pc_settings_desc = 0, exit_game_desc = 0;
  uint32_t exit_title = 0, exit_message = 0, pc_title = 0, pc_message = 0;
  uint32_t listener = 0;
};
Guest g;
std::once_flag g_once;

uint32_t PutText(uint8_t* base, uint32_t& at, std::u16string_view text) {
  const uint32_t object = at;
  REX_STORE_U32(object, uint32_t(text.size()));
  REX_STORE_U32(object + 4, object + 8);
  uint32_t p = object + 8;
  for (char16_t c : text) REX_STORE_U16(p, uint16_t(c)), p += 2;
  REX_STORE_U16(p, 0);
  at = (p + 2 + 7) & ~7u;
  return object;
}

void Setup(uint8_t* base) {
  std::call_once(g_once, [base]() {
    auto* memory = rex::Runtime::instance()->memory();
    uint32_t at = memory->SystemHeapAlloc(0x1000);
    const uint32_t start = at;
    g.pc_settings = PutText(base, at, u"PC Settings");
    g.exit_game = PutText(base, at, u"Exit Game");
    g.pc_settings_desc = PutText(base, at, u"Display, internal resolution and frame rate of the PC version.");
    g.exit_game_desc = PutText(base, at, u"Close the game and return to Windows.");
    g.pc_title = PutText(base, at, u"PC Settings");
    g.pc_message = PutText(base, at,
                           u"The PC settings are in the setup window. The game will close and open it. "
                           u"Continue?");
    g.exit_title = PutText(base, at, u"Exit Game");
    g.exit_message = PutText(base, at, u"Are you sure you want to exit the game?");
    const uint32_t table = at;
    REX_STORE_U32(table, kRet0Addr);
    for (uint32_t i = 1; i < 8; ++i) REX_STORE_U32(table + i * 4, kBlrAddr);
    g.listener = table + 32;
    REX_STORE_U32(g.listener, table);
    REXLOG_INFO("[graw2] main menu rows: guest texts at {:08X} ({} bytes)", start, g.listener + 8 - start);
  });
}

// Calls a guest function in a frame of its own below the current one (r3-r10, then stack arguments at sp+84,
// +92...); returns its r3. The caller's registers are kept.
uint32_t CallGuest(PPCContext& ctx, uint8_t* base, void (*fn)(PPCContext&, uint8_t*),
                   std::initializer_list<uint32_t> regs, std::initializer_list<uint32_t> stack = {}) {
  PPCContext saved = ctx;
  const uint32_t sp = (ctx.r1.u32 - 0x200) & ~15u;
  REX_STORE_U32(sp, ctx.r1.u32);  // back chain
  uint32_t i = 0;
  for (uint32_t v : stack) REX_STORE_U32(sp + 84 + 8 * i++, v);
  PPCRegister* r[] = {&ctx.r3, &ctx.r4, &ctx.r5, &ctx.r6, &ctx.r7, &ctx.r8, &ctx.r9, &ctx.r10};
  i = 0;
  for (uint32_t v : regs) r[i++]->u64 = v;
  ctx.r1.u64 = sp;
  fn(ctx, base);
  const uint32_t result = ctx.r3.u32;
  ctx = saved;
  return result;
}

// Text ids of our own (past the end of the front end's string table 0x760): sub_82233088 serves them below.
constexpr uint32_t kIdPcTitle = 0x07600FF0, kIdPcMessage = 0x07600FF1, kIdExitTitle = 0x07600FF2,
                   kIdExitMessage = 0x07600FF3;

uint32_t TextForId(uint32_t id) {
  switch (id) {
    case kIdPcTitle: return g.pc_title;
    case kIdPcMessage: return g.pc_message;
    case kIdExitTitle: return g.exit_title;
    case kIdExitMessage: return g.exit_message;
    default: return 0;
  }
}

// The page's own popup request (sub_8223E120: string ids for title, message and buttons; style 2 = two buttons,
// ACCEPT / CANCEL as the page's Xbox Live popup).
void ShowPopup(PPCContext& ctx, uint8_t* base, uint32_t id, uint32_t title_id, uint32_t message_id) {
  const uint32_t manager = REX_LOAD_U32(kDialogManagerPtr);
  if (!manager) return;
  CallGuest(ctx, base, sub_8223E120, {manager, id, title_id, message_id, g.listener, 2, 0, kStrButton0},
            {kStrButton1, kStrNone, kStrNone, kStrNone, kStrNone});
}

int16_t SelectedRow(uint8_t* base, uint32_t page) {
  return int16_t(REX_LOAD_U16(REX_LOAD_U32(page + 0xA0) + 0xA4));
}
}  // namespace

// The main menu's rows: the 2 stock rows, then PC settings and Exit game.
REX_HOOK_RAW(sub_82239498) {
  const uint32_t page = ctx.r3.u32;
  __imp__sub_82239498(ctx, base);
  if (!REXCVAR_GET(graw2_pc_menu_rows)) return;
  Setup(base);
  const uint32_t list = REX_LOAD_U32(page + 0xA0);
  int row = kStockRows;
  for (uint32_t text : {g.pc_settings, g.exit_game}) {
    CallGuest(ctx, base, sub_823E86D8, {list, kEmptyName, 0});
    CallGuest(ctx, base, sub_823E5758, {list, uint32_t(row++), 0, REX_LOAD_U32(text + 4)});
  }
}

// The selected row's description: ours for the added rows (the stock one checks the same things first).
REX_HOOK_RAW(sub_8223A0F8) {
  const uint32_t page = ctx.r3.u32;
  const uint32_t list = REX_LOAD_U32(page + 0xA0);
  const int16_t row = SelectedRow(base, page);
  const bool empty = REX_LOAD_U32(list + 0x6C) == REX_LOAD_U32(list + 0x70);
  if (!REXCVAR_GET(graw2_pc_menu_rows) || row < kStockRows || empty || REX_LOAD_U8(page + 0xBC)) {
    __imp__sub_8223A0F8(ctx, base);
    return;
  }
  const uint32_t text = row == kRowPcSettings ? g.pc_settings_desc : g.exit_game_desc;
  CallGuest(ctx, base, sub_822361F8, {REX_LOAD_U32(page + 0x9C), REX_LOAD_U32(text + 4)});
}

// The list's accept: an added row asks with the popup instead of arming the stock row action.
REX_HOOK_RAW(sub_8223A460) {
  const uint32_t page = ctx.r3.u32;
  const int16_t row = SelectedRow(base, page);
  if (!REXCVAR_GET(graw2_pc_menu_rows) || row < kStockRows) {
    __imp__sub_8223A460(ctx, base);
    return;
  }
  if (row == kRowExitGame) {
    REXLOG_INFO("[graw2] main menu: Exit Game");
    ShowPopup(ctx, base, kDialogExitGame, kIdExitTitle, kIdExitMessage);
  } else {
    REXLOG_INFO("[graw2] main menu: PC Settings");
    ShowPopup(ctx, base, kDialogPcSettings, kIdPcTitle, kIdPcMessage);
  }
}

// li r3,0; blr: a default method of many listeners, and method 0 (button 0) of our popup's listener.
REX_HOOK_RAW(sub_823E9B78) {
  if (g.listener && ctx.r3.u32 == g.listener) {
    if (ctx.r4.u32 == kDialogExitGame) {
      REXLOG_INFO("[graw2] main menu: Exit Game > yes: closing");
      rex::cvar::SetFlagByName("graw2_exit_now", "true");
    } else if (ctx.r4.u32 == kDialogPcSettings) {
      REXLOG_INFO("[graw2] main menu: PC Settings > yes: setup window");
      rex::cvar::SetFlagByName("graw2_open_setup_now", "true");
    }
  }
  ctx.r3.u64 = 0;
}

// sub_82233088(out, table, id): a text of the string table as a new string {capacity, characters}. Our ids get
// our texts, made the way the game copies a text (empty string, then sub_8220ADB0 = assign from characters).
REX_HOOK_RAW(sub_82233088) {
  const uint32_t text = g.listener ? TextForId(ctx.r5.u32) : 0;
  if (!text) {
    __imp__sub_82233088(ctx, base);
    return;
  }
  const uint32_t out = ctx.r3.u32;
  CallGuest(ctx, base, sub_8220A480, {out});
  CallGuest(ctx, base, sub_8220ADB0, {out, REX_LOAD_U32(text + 4)});
  ctx.r3.u64 = out;
}
