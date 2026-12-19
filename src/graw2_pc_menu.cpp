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
// descriptions. Exit Game's accept opens the game's own popup (dialog manager *0x82A8E764, request
// sub_8223E120(manager, id, title, message, listener, style, 0, button 1; stack: buttons 2-6), all text ids, as
// the page's own Xbox Live popup; our texts get ids of their own that the string lookup sub_82233088 serves
// (popups built from hand-made string objects through sub_8223E048 crashed in the copy); the listener's method
// N is called for button N with r4 = the dialog id). Exit game > button 0 closes the game the way the window's
// close does.
// PC Settings: the same page in a PC mode (owner, 2026-12-18 ~22:40: PC SETTINGS drawn by the game, no overlay).
// The front end is only the launcher (Multiplayer starts GRAW2Xbox 360_Release.xex), so the main menu is its one
// list page: in PC mode its title reads PC SETTINGS (sub_8224ECA8(*(page+0x94), string), as the constructor sets
// MAIN MENU from 0x76003BC), its list holds the PC pages (graw2_pc_settings.h: Display, Graphics, ...), then a
// page's rows ("Window mode: Borderless"), the description box the row's help, the button bar A Accept / B Back
// (sub_82239250(*0x82A8E75C, *(page+0x94), slot, text, ...): slot 1 A, 0 B, 3 Y, 2 X; the stock bar is
// sub_82239550). Clear the list: sub_823E8040; focus a row: sub_823E0B20(list, row, 1, 1). Keys reach the list
// listener's method 8 (sub_82239818, event id at r5[0]: 0x25-0x28 left/up/right/down). A or Right = next choice,
// Left = previous, A on a key row waits for the key, B (or the last row, Back) goes up a level, then back to the
// main menu. Changes are held until Apply (graw2_pc_settings.h): X asks "Apply these settings?" (with what the
// game restarts for, and why: ACCEPT then restarts it, graw2_restart_now) in the page's ACCEPT / CANCEL popup; leaving PC SETTINGS with changes asks the same,
// CANCEL then puts the old settings back; Default settings asks its own question. The popup's listener gets
// method 0 for ACCEPT (sub_823E9B78, li r3,0) and method 1 for CANCEL (sub_825CB908, blr), each with r4 = the
// dialog id; both hooks act only for our listener. Testing only (graw2_test_overlay_settings, off): the SDK's
// overlay pages instead.
// Switch: graw2_pc_menu_rows (on). Texts are English for now.

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <initializer_list>
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/xmemory.h>

#include "generated/default/graw2_init.h"
#include "graw2_pc_settings.h"

REXCVAR_DEFINE_BOOL(graw2_pc_menu_rows, true, "GRAW2/PC",
                    "Front end main menu: add PC settings and Exit game after Multiplayer (each asks with the "
                    "game's own popup; Exit game closes the game, PC settings shows the PC SETTINGS pages on the same page)");
REXCVAR_DEFINE_BOOL(graw2_exit_now, false, "GRAW2/PC",
                    "Set by Exit game > Yes (not a setting): the app closes");
REXCVAR_DEFINE_BOOL(graw2_open_pc_settings_now, false, "GRAW2/PC",
                    "Set by PC Settings with graw2_test_overlay_settings (testing only): the app opens the overlay pages");

namespace {
constexpr int kStockRows = 2;  // Campaign, Multiplayer
constexpr int kRowPcSettings = 2, kRowExitGame = 3;
constexpr uint32_t kDialogExitGame = 0x45584954;  // dialog id (ours)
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
  uint32_t exit_title = 0, exit_message = 0, defaults_title = 0, defaults_message = 0;
  uint32_t scratch = 0;  // a string object for the title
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
    g.pc_settings_desc = PutText(base, at, u"Display, graphics, controller and keyboard settings of the PC version.");
    g.exit_game_desc = PutText(base, at, u"Close the game and return to Windows.");
    g.exit_title = PutText(base, at, u"Exit Game");
    g.exit_message = PutText(base, at, u"Are you sure you want to exit the game?");
    g.defaults_title = PutText(base, at, u"Default settings");
    g.defaults_message = PutText(base, at, u"Put this page's settings back to the defaults?");
    g.scratch = at;
    at += 32;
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
constexpr uint32_t kIdExitTitle = 0x07600FF2, kIdExitMessage = 0x07600FF3;
constexpr uint32_t kIdDefaultsTitle = 0x07600FF4, kIdDefaultsMessage = 0x07600FF5;
constexpr uint32_t kIdApplyTitle = 0x07600FF6, kIdApplyMessage = 0x07600FF7, kIdApplyButton = 0x07600FF8;

// Texts made while the game runs ({length, characters}, as PutText; each kept, the game may still read it).
std::map<std::u16string, uint32_t> g_text_objects;
std::u16string Utf16Of(const std::string& s);
uint32_t TextObject(uint8_t* base, const std::string& s) {
  const std::u16string w = Utf16Of(s);
  auto [it, fresh] = g_text_objects.emplace(w, 0);
  if (fresh) {
    uint32_t at = rex::Runtime::instance()->memory()->SystemHeapAlloc(uint32_t(16 + w.size() * 2));
    it->second = PutText(base, at, w);
  }
  return it->second;
}
std::string g_question;  // the Apply popup's message
uint8_t* g_base = nullptr;

uint32_t TextForId(uint32_t id) {
  switch (id) {
    case kIdApplyTitle: return TextObject(g_base, "Apply settings");
    case kIdApplyMessage: return TextObject(g_base, g_question);
    case kIdApplyButton: return TextObject(g_base, "Apply");
    case kIdExitTitle: return g.exit_title;
    case kIdExitMessage: return g.exit_message;
    case kIdDefaultsTitle: return g.defaults_title;
    case kIdDefaultsMessage: return g.defaults_message;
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

// --- PC SETTINGS on the main menu page -----------------------------------------------------------------

constexpr uint32_t kDialogDefaults = 0x44454653;  // dialog ids (ours)
constexpr uint32_t kDialogApply = 0x41504C59, kDialogLeave = 0x4C454156;
constexpr uint32_t kButtonBarPtr = 0x82A8E75C;
constexpr uint32_t kStrMainMenu = 0x076003BC, kStrAccept = 0x076001DA, kStrBack = 0x076001DC;
constexpr uint32_t kKeyLeft = 0x25, kKeyRight = 0x27, kKeyA = 0x200, kKeyB = 0x201, kKeyX = 0x202, kKeyY = 0x203;

struct FrontPc {
  bool active = false;
  int category = -1;  // -1: the list of pages
  uint32_t page = 0;
  unsigned generation = 0;
  std::vector<graw2::pc::Line> lines;  // the rows shown, then Back
};
FrontPc g_fe;  // the game's menu thread only

std::u16string Utf16Of(const std::string& s) {
  std::u16string w;
  for (size_t i = 0; i < s.size();) {
    const unsigned char c = s[i];
    char32_t cp = c;
    const int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    if (extra) cp = c & (0x3F >> extra);
    for (int k = 1; k <= extra && i + k < s.size(); ++k) cp = (cp << 6) | (s[i + k] & 0x3F);
    i += 1 + extra;
    w.push_back(cp > 0xFFFF ? u'?' : char16_t(cp));
  }
  return w;
}

// Guest copies of texts (UTF-16BE, made once each and kept).
std::map<std::u16string, uint32_t> g_chars;
uint32_t Chars(uint8_t* base, const std::string& s) {
  const std::u16string w = Utf16Of(s);
  auto [it, fresh] = g_chars.emplace(w, 0);
  if (fresh) {
    it->second = rex::Runtime::instance()->memory()->SystemHeapAlloc(uint32_t(w.size() * 2 + 2));
    for (size_t i = 0; i <= w.size(); ++i) REX_STORE_U16(it->second + uint32_t(i * 2), i < w.size() ? w[i] : 0);
  }
  return it->second;
}

std::vector<graw2::pc::Line> PcLines() {
  auto lines = g_fe.category < 0 ? graw2::pc::Categories() : graw2::pc::Lines(g_fe.category);
  graw2::pc::Line back;
  back.kind = graw2::pc::Line::Kind::kCategory;
  back.label = "Back";
  back.help = g_fe.category < 0 ? "Back to the main menu." : "Back to PC SETTINGS.";
  lines.push_back(back);
  return lines;
}
bool IsBackRow(int row) { return row == int(g_fe.lines.size()) - 1; }

// "Label:  value" in the list's one column (~30 characters fit its row): a long value loses its "(...)" note
// ("60 FPS (Recommended)" -> "60 FPS"); the description box keeps the full help.
std::string RowText(const graw2::pc::Line& l) {
  if (l.value.empty()) return l.label;
  std::string value = l.value;
  constexpr size_t kFits = 30;
  while (l.label.size() + 3 + value.size() > kFits) {
    const size_t open = value.rfind(" (");
    if (open == std::string::npos || value.back() != ')') break;
    value.erase(open);
  }
  return l.label + ":  " + value;
}

void SetTitle(PPCContext& ctx, uint8_t* base, uint32_t page, const std::string* text) {
  const uint32_t s = g.scratch;
  if (text) {
    CallGuest(ctx, base, sub_8220A480, {s});
    CallGuest(ctx, base, sub_8220ADB0, {s, Chars(base, *text)});
  } else {
    CallGuest(ctx, base, sub_82233088, {s, REX_LOAD_U32(kStringTablePtr), kStrMainMenu});
  }
  CallGuest(ctx, base, sub_8224ECA8, {REX_LOAD_U32(page + 0x94), s});
  CallGuest(ctx, base, sub_8220AA08, {s});
}

// The button bar as the game's pages set it (sub_82239550): A Accept, B Back, X Apply.
void SetPcButtons(PPCContext& ctx, uint8_t* base, uint32_t page) {
  const uint32_t bar = REX_LOAD_U32(kButtonBarPtr), area = REX_LOAD_U32(page + 0x94);
  CallGuest(ctx, base, sub_82239368, {bar, area, 0, 1});
  CallGuest(ctx, base, sub_82239350, {bar, area, 0, 0, 1});
  CallGuest(ctx, base, sub_82239418, {bar, area, 0, kStrBack, 0, 1});
  CallGuest(ctx, base, sub_82239418, {bar, area, 1, kStrAccept, 1, 1});
  CallGuest(ctx, base, sub_82239418, {bar, area, 2, kIdApplyButton, 0, 1});
}

void Describe(PPCContext& ctx, uint8_t* base, uint32_t page) {
  const int row = SelectedRow(base, page);
  const std::string help = row >= 0 && row < int(g_fe.lines.size()) ? g_fe.lines[size_t(row)].help : "";
  CallGuest(ctx, base, sub_822361F8, {REX_LOAD_U32(page + 0x9C), Chars(base, help)});
}

void BuildPc(PPCContext& ctx, uint8_t* base, uint32_t page, int focus) {
  g_fe.lines = PcLines();
  g_fe.generation = graw2::pc::Generation();
  const uint32_t list = REX_LOAD_U32(page + 0xA0);
  CallGuest(ctx, base, sub_823E8040, {list});
  for (size_t i = 0; i < g_fe.lines.size(); ++i) {
    CallGuest(ctx, base, sub_823E86D8, {list, kEmptyName, 0});
    CallGuest(ctx, base, sub_823E5758, {list, uint32_t(i), 0, Chars(base, RowText(g_fe.lines[i]))});
  }
  focus = std::max(0, std::min(focus, int(g_fe.lines.size()) - 1));
  CallGuest(ctx, base, sub_823E0B20, {list, uint32_t(focus), 1, 1});
  const std::string title = g_fe.category < 0 ? std::string("PC SETTINGS")
                                              : g_fe.lines.empty() ? std::string()
                                                                   : graw2::pc::Categories()[size_t(g_fe.category)].label;
  SetTitle(ctx, base, page, &title);
  SetPcButtons(ctx, base, page);
  Describe(ctx, base, page);
}

void RefreshPc(PPCContext& ctx, uint8_t* base, uint32_t page) {
  auto lines = PcLines();
  if (lines.size() != g_fe.lines.size()) {
    BuildPc(ctx, base, page, SelectedRow(base, page));
    return;
  }
  g_fe.lines = std::move(lines);
  g_fe.generation = graw2::pc::Generation();
  const uint32_t list = REX_LOAD_U32(page + 0xA0);
  for (size_t i = 0; i < g_fe.lines.size(); ++i) {
    CallGuest(ctx, base, sub_823E5758, {list, uint32_t(i), 0, Chars(base, RowText(g_fe.lines[i]))});
  }
  Describe(ctx, base, page);
}

void EnterPc(PPCContext& ctx, uint8_t* base, uint32_t page) {
  REXLOG_INFO("[graw2] main menu: PC SETTINGS (the main menu page in PC mode)");
  graw2::pc::SetShippedConfig("graw2.toml");
  graw2::pc::Open();
  g_fe = FrontPc{};
  g_fe.active = true;
  g_fe.page = page;
  BuildPc(ctx, base, page, 0);
}

void LeavePc(PPCContext& ctx, uint8_t* base, uint32_t page) {
  REXLOG_INFO("[graw2] main menu: PC SETTINGS closed");
  graw2::pc::CancelPending();
  graw2::pc::Close();
  g_fe = FrontPc{};
  CallGuest(ctx, base, sub_823E8040, {REX_LOAD_U32(page + 0xA0)});
  CallGuest(ctx, base, sub_82239498, {page});  // the stock rows, then ours (hook below)
  CallGuest(ctx, base, sub_823E0B20, {REX_LOAD_U32(page + 0xA0), uint32_t(kRowPcSettings), 1, 1});
  SetTitle(ctx, base, page, nullptr);
  CallGuest(ctx, base, sub_82239550, {page});
  CallGuest(ctx, base, sub_8223A0F8, {page});
}

// B, or A on Back: one level up.
void AskApply(PPCContext& ctx, uint8_t* base, uint32_t dialog) {
  g_question = graw2::pc::ApplyQuestion(160);
  REXLOG_INFO("[graw2] PC SETTINGS: {} question: {}", dialog == kDialogLeave ? "leave" : "apply", g_question);
  ShowPopup(ctx, base, dialog, kIdApplyTitle, kIdApplyMessage);
}

void UpPc(PPCContext& ctx, uint8_t* base, uint32_t page) {
  if (g_fe.category < 0) {
    if (graw2::pc::HasPendingChanges()) {
      AskApply(ctx, base, kDialogLeave);
    } else {
      LeavePc(ctx, base, page);
    }
    return;
  }
  const int was = g_fe.category;
  REXLOG_INFO("[graw2] PC SETTINGS: back from page {}", was);
  g_fe.category = -1;
  BuildPc(ctx, base, page, was);
}

void AcceptPc(PPCContext& ctx, uint8_t* base, uint32_t page) {
  const int row = SelectedRow(base, page);
  if (row < 0 || row >= int(g_fe.lines.size())) return;
  if (IsBackRow(row)) {
    UpPc(ctx, base, page);
    return;
  }
  using Kind = graw2::pc::Line::Kind;
  if (g_fe.category < 0) {
    REXLOG_INFO("[graw2] PC SETTINGS: page {} ({})", row, g_fe.lines[size_t(row)].label);
    g_fe.category = row;
    BuildPc(ctx, base, page, 0);
    return;
  }
  switch (g_fe.lines[size_t(row)].kind) {
    case Kind::kKey:
      graw2::pc::BeginKeyCapture(g_fe.category, row);
      RefreshPc(ctx, base, page);
      break;
    case Kind::kDefaults:
      ShowPopup(ctx, base, kDialogDefaults, kIdDefaultsTitle, kIdDefaultsMessage);
      break;
    default:
      if (graw2::pc::Step(g_fe.category, row, 1)) RefreshPc(ctx, base, page);
      break;
  }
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
  if (g_fe.active && !empty) {
    Describe(ctx, base, page);
    return;
  }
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
  if (g_fe.active) {
    if (!graw2::pc::KeyCapturePending()) AcceptPc(ctx, base, page);
    return;
  }
  if (!REXCVAR_GET(graw2_pc_menu_rows) || row < kStockRows) {
    __imp__sub_8223A460(ctx, base);
    return;
  }
  if (row == kRowExitGame) {
    REXLOG_INFO("[graw2] main menu: Exit Game");
    ShowPopup(ctx, base, kDialogExitGame, kIdExitTitle, kIdExitMessage);
  } else if (REXCVAR_QUERY(bool, graw2_test_overlay_settings)) {
    REXLOG_INFO("[graw2] main menu: PC Settings: overlay pages (testing switch)");
    rex::cvar::SetFlagByName("graw2_open_pc_settings_now", "true");
  } else {
    EnterPc(ctx, base, page);
  }
}

// The list's key handler (listener method 8; r3 = the listener at page + 0x0C, r5 = the event, its key at
// [0]): in PC mode Left / Right change the row, B goes up, X and Y (the main menu's own) do nothing.
REX_HOOK_RAW(sub_82239818) {
  static bool caller_logged = false;  // the MAGMA key dispatch that calls the pages' listeners (menu mouse research)
  if (!caller_logged) {
    caller_logged = true;
    REXLOG_INFO("[graw2] main menu key handler called from lr {:08X}, stack {:08X}", uint32_t(ctx.lr), ctx.r1.u32);
  }
  if (!g_fe.active) {
    __imp__sub_82239818(ctx, base);
    return;
  }
  const uint32_t page = ctx.r3.u32 - 0x0C;
  const uint32_t key = REX_LOAD_U32(ctx.r5.u32);
  // A key captured since (on the input thread): the rows again first. The page has no per-frame call in this
  // state (sub_82239B10 never ran while PC SETTINGS showed: run pcapply2), so a captured key shows at the next key.
  if (graw2::pc::Generation() != g_fe.generation) RefreshPc(ctx, base, page);
  if (graw2::pc::KeyCapturePending()) {
    if (key == kKeyB) {
      graw2::pc::CancelPending();
      RefreshPc(ctx, base, page);
    }
    return;
  }
  const int row = SelectedRow(base, page);
  if ((key == kKeyLeft || key == kKeyRight) && g_fe.category >= 0 && row >= 0 && !IsBackRow(row)) {
    if (graw2::pc::Step(g_fe.category, row, key == kKeyLeft ? -1 : 1)) RefreshPc(ctx, base, page);
  } else if (key == kKeyB) {
    UpPc(ctx, base, page);
    return;
  } else if (key == kKeyX) {
    if (graw2::pc::HasPendingChanges()) {
      AskApply(ctx, base, kDialogApply);
    } else {
      REXLOG_INFO("[graw2] PC SETTINGS: X: nothing to apply");
    }
    return;
  } else if (key == kKeyY) {
    return;
  } else if (key != kKeyA && (key < 0x25 || key > 0x28)) {
    REXLOG_INFO("[graw2] PC SETTINGS: key {:X}", key);
  }
  __imp__sub_82239818(ctx, base);
}

// li r3,0; blr: a default method of many listeners, and method 0 (button 0) of our popup's listener.
REX_HOOK_RAW(sub_823E9B78) {
  if (g.listener && ctx.r3.u32 == g.listener) {
    if (ctx.r4.u32 == kDialogExitGame) {
      REXLOG_INFO("[graw2] main menu: Exit Game > yes: closing");
      rex::cvar::SetFlagByName("graw2_exit_now", "true");
    } else if (ctx.r4.u32 == kDialogDefaults && g_fe.active && g_fe.category >= 0) {
      REXLOG_INFO("[graw2] PC SETTINGS: Default settings > accept");
      graw2::pc::RestoreDefaults(g_fe.category);
      RefreshPc(ctx, base, g_fe.page);
    } else if ((ctx.r4.u32 == kDialogApply || ctx.r4.u32 == kDialogLeave) && g_fe.active) {
      const bool leave = ctx.r4.u32 == kDialogLeave;
      REXLOG_INFO("[graw2] PC SETTINGS: {} > accept: applied", leave ? "leave" : "apply");
      const bool restart = graw2::pc::ApplyChanges();
      if (leave) {
        LeavePc(ctx, base, g_fe.page);
      } else {
        RefreshPc(ctx, base, g_fe.page);
      }
      // A setting that the running game can't take (render scale): the question said the game restarts for it
      // (a second popup can't be opened from this answer: the game faults, run restart1).
      if (restart) {
        REXLOG_INFO("[graw2] PC SETTINGS: restarting for the settings that need it");
        rex::cvar::SetFlagByName("graw2_restart_now", "true");
      }
    }
  }
  ctx.r3.u64 = 0;
}

// blr: the popup listener's other methods; method 1 is CANCEL. Leaving with changes > CANCEL puts the old
// settings back; the other questions' CANCEL keeps the page as it is.
REX_HOOK_RAW(sub_825CB908) {
  if (!g.listener || ctx.r3.u32 != g.listener || !g_fe.active) return;
  const uint32_t dialog = ctx.r4.u32;
  if (dialog == kDialogLeave) {
    REXLOG_INFO("[graw2] PC SETTINGS: leave > cancel: the old settings back");
    graw2::pc::RevertChanges();
    PPCContext saved = ctx;
    LeavePc(ctx, base, g_fe.page);
    ctx = saved;
  } else if (dialog == kDialogApply || dialog == kDialogDefaults) {
    REXLOG_INFO("[graw2] PC SETTINGS: {} > cancel", dialog == kDialogApply ? "apply" : "defaults");
  }
}

// sub_82233088(out, table, id): a text of the string table as a new string {capacity, characters}. Our ids get
// our texts, made the way the game copies a text (empty string, then sub_8220ADB0 = assign from characters).
REX_HOOK_RAW(sub_82233088) {
  g_base = base;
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

