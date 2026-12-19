// graw2 - PC SETTINGS in the campaign's pause menu, drawn by the game: its own General options page (owner,
// 2026-12-18 ~22:40: "native, just like Forza Motorsport 3, just like Knights Contract"; no overlay).
//
// The pause menu (AI DLL, a state machine; found 2026-12-18, NOTES 29):
//   menu object `this` (r3 of every handler); its data d = *(this + 4).
//   Pages: sub_88276A20(this, page, -1) opens one (5 Options, 15 General options: builder sub_88281360),
//   sub_88276F00(this, -1) closes the top one. States: host = 0x885B3190, mgr = *(host + 0x15C);
//   mgr->vt[0x38](mgr, state) (3 pause list, 8 Options, 32 General options), then when
//   *(host + 0x154) <= 0, sub_88587620(host + 0x10, 1). Options > General options = sound 4, page 15, state 32.
//   General options' handler sub_882904D0 (state 32) reads the menu events itself: count API+0x16F8(),
//   kind API+0x16FC(i) (12 = button), button API+0x24F8(i): 0x25/0x27 left/right (sub_882827F0 changes the
//   focused row), 0x26/0x28 up/down (the list moves; help line sub_882823D8), 0x2F A (keep, back to
//   Options), 0x30 B (cancel, back), 0x31 X (Default settings, at once: no question), 0x33 Start (resume).
//   The list (grid, key 0xD04D19B2 in page *(d + 0x64)): API+0x24D8 clear, +0x24D4(grid, name) add a row
//   ("ITEM<n>"), +0x24E8(grid, column) the 4 columns ("M1", "M2", "Option", "Choice"), +0x24FC(grid, row,
//   column, text) a cell (2 label, 3 value), +0x24DC focused row, +0x24E0(grid, row, 1, 0) focus a row.
//   Texts are handles: mgr->vt[0x54](mgr, UTF-16BE, flag) (released by vt[0x4C]), mgr->vt[0x58](mgr,
//   ASCII, flag) (vt[0x50]); +0x24CC(widget, text) sets a widget's text; +0x16E0(page, key) / +0x16DC(page,
//   key) find a widget. Title: 0x9BFB088A in +0x16E0(*(d + 0x0C), 0x058EDEDA); help box: 0x252EA2B1 in
//   +0x16E0(*(d + 8), 0xBFE9F63E). Sounds: API+0xB1C(id, *(0x885CFD28 + 0x218), -1, 1) (2 back, 3 move,
//   4 select). API table: *(0x885B9DAC).
//
// The pause menu's Yes/No popup (found 2026-12-19): sub_8827EE08(this, type) shows it (page *(d + 0xE4); the
//   type is kept at byte d + 0xEC; sub_8827AB28 fills it, type 1 = Quit game: title 3220 WARNING, message 3203,
//   Yes 3241 / No 3240), then state 12, whose handler sub_8828B200 reads the popup's input:
//   sub_8827EEF8(this, d + 0x368, &key); event 0x2F = picked (sound 4): the answer is the focused row of the
//   popup's list, API+0x24DC(API+0x16DC(*(d + 0xE4), key)), 0 = Yes; sub_88285A48(this) closes the popup;
//   up/down sound 3, anything else sound 5 (B does nothing, as on the console). Then a switch on the type.
//
// graw2_pc_menu_rows (on): the pause menu's PC settings row opens General options in PC mode: the title
// reads PC SETTINGS and its rows are the PC pages (graw2_pc_settings.h): first the pages (Display, Graphics,
// ...), A opens one, its rows change with Left/Right or A (held until Apply), X asks "Apply these settings?"
// (with what the game restarts for, and why: Yes then restarts it), Default settings asks its own question, B goes back up, then to
// the pause menu: with changes, the Apply question first (No puts the old settings back). Start with changes
// asks the same, then goes back to the pause menu. The questions are the Quit popup (type 1) with our title and
// message (graw2_popup_title / graw2_popup_message, written over its texts in graw2_campaign_hooks.cpp); while
// one is up, sub_8828B200 is ours (the type 1 switch would quit the mission). Off: the console's pause menu.

#include "../generated/ai/graw2_campaign_init.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/xmemory.h>

#include "../../src/graw2_pc_settings.h"

namespace {

constexpr uint32_t kApiPtr = 0x885B9DAC;
constexpr uint32_t kHost = 0x885B3190;
constexpr uint32_t kSoundBank = 0x885CFD28;
constexpr uint32_t kPageGeneralOptions = 15;
constexpr uint32_t kStatePause = 3, kStateGeneralOptions = 32;
constexpr uint32_t kGrid = 0xD04D19B2;
constexpr uint32_t kTitleArea = 0x058EDEDA, kTitle = 0x9BFB088A;
constexpr uint32_t kHelpArea = 0xBFE9F63E, kHelp = 0x252EA2B1;
constexpr uint32_t kButtonEvent = 12;
constexpr uint32_t kLeft = 0x25, kUp = 0x26, kRight = 0x27, kDown = 0x28, kA = 0x2F, kB = 0x30, kX = 0x31,
                   kStart = 0x33;
constexpr int kColLabel = 2, kColValue = 3;
constexpr uint32_t kStatePopup = 12, kPopupQuit = 1;
constexpr uint32_t kEventPicked = 0x2F, kEventNone = 0x63;
constexpr size_t kPopupMessageMax = 105;  // the Quit message's length: ours is written over it

enum class Question { kNone, kApply, kLeave, kDefaults };

struct PcPage {
  bool active = false;
  int category = -1;  // -1: the list of pages
  int rows = 0;
  unsigned generation = 0;
  bool help_pending = false;  // the grid applies a new focus a frame later: the help line again next frame
  Question question = Question::kNone;  // up in the Yes/No popup
  bool refresh = false;                 // a question's answer changed the rows: redraw next frame
};
PcPage g_pc;  // the game's menu thread only

// --- Calling the game ----------------------------------------------------------------------------------

// Calls a guest function in a frame of its own below the current one; returns its r3. The caller's
// registers are kept.
uint32_t Call(PPCContext& ctx, uint8_t* base, PPCFunc* fn, std::initializer_list<uint32_t> regs) {
  PPCContext saved = ctx;
  const uint32_t sp = (ctx.r1.u32 - 0x200) & ~15u;
  REX_STORE_U32(sp, ctx.r1.u32);  // back chain
  PPCRegister* r[] = {&ctx.r3, &ctx.r4, &ctx.r5, &ctx.r6, &ctx.r7, &ctx.r8};
  uint32_t i = 0;
  for (uint32_t v : regs) r[i++]->u64 = v;
  ctx.r1.u64 = sp;
  fn(ctx, base);
  const uint32_t result = ctx.r3.u32;
  ctx = saved;
  return result;
}

PPCFunc* Api(uint8_t* base, uint32_t offset) {
  return rex::runtime::ResolveIndirectFunction(REX_LOAD_U32(REX_LOAD_U32(kApiPtr) + offset));
}
uint32_t CallApi(PPCContext& ctx, uint8_t* base, uint32_t offset, std::initializer_list<uint32_t> regs) {
  return Call(ctx, base, Api(base, offset), regs);
}

uint32_t Mgr(uint8_t* base) { return REX_LOAD_U32(kHost + 0x15C); }
// mgr->vt[slot](mgr, a, b, c).
uint32_t CallMgr(PPCContext& ctx, uint8_t* base, uint32_t slot, uint32_t a, uint32_t b = 0, uint32_t c = 0) {
  const uint32_t mgr = Mgr(base);
  PPCFunc* fn = rex::runtime::ResolveIndirectFunction(REX_LOAD_U32(REX_LOAD_U32(mgr) + slot));
  return Call(ctx, base, fn, {mgr, a, b, c});
}

// The flag the game passes with a new text: as its own code computes it, (*(host + 0xA4) - 1000000) below
// the address of a local of the calling frame.
uint32_t TextFlag(PPCContext& ctx, uint8_t* base) {
  const uint32_t local = ((ctx.r1.u32 - 0x200) & ~15u) + 0x74;
  return (REX_LOAD_U32(kHost + 0xA4) - 1000000u) < local ? 1u : 0u;
}

// Guest copies of the texts, made once each and kept (the game may keep pointing at them).
std::map<std::u16string, uint32_t> g_utf16;
std::map<std::string, uint32_t> g_ascii;
uint32_t Utf16(uint8_t* base, const std::string& s) {
  std::u16string w;
  for (size_t i = 0; i < s.size();) {
    unsigned char c = s[i];
    char32_t cp = c;
    int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    if (extra) cp = c & (0x3F >> extra);
    for (int k = 1; k <= extra && i + k < s.size(); ++k) cp = (cp << 6) | (s[i + k] & 0x3F);
    i += 1 + extra;
    w.push_back(cp > 0xFFFF ? u'?' : char16_t(cp));
  }
  auto [it, fresh] = g_utf16.emplace(w, 0);
  if (fresh) {
    it->second = rex::Runtime::instance()->memory()->SystemHeapAlloc(uint32_t(w.size() * 2 + 2));
    for (size_t i = 0; i <= w.size(); ++i) REX_STORE_U16(it->second + uint32_t(i * 2), i < w.size() ? w[i] : 0);
  }
  return it->second;
}
uint32_t Ascii(uint8_t* base, const std::string& s) {
  auto [it, fresh] = g_ascii.emplace(s, 0);
  if (fresh) {
    it->second = rex::Runtime::instance()->memory()->SystemHeapAlloc(uint32_t(s.size() + 1));
    std::memcpy(base + it->second, s.c_str(), s.size() + 1);
  }
  return it->second;
}

// A text of the menu's own for `s`, made as the game makes its cells' and help line's texts (builder 0x88281A34,
// help sub_882823D8): mgr->vt[0x3C](mgr, &out, UTF-16BE, flag), the flag computed from &out as the game does;
// released with sub_880303C0(&out). (mgr->vt[0x54] / vt[0x4C] only track / free a raw language copy.)
uint32_t g_text_slot = 0;
uint32_t NewText(PPCContext& ctx, uint8_t* base, const std::string& s) {
  if (!g_text_slot) g_text_slot = rex::Runtime::instance()->memory()->SystemHeapAlloc(16);
  REX_STORE_U32(g_text_slot, 0);
  const uint32_t flag = (REX_LOAD_U32(kHost + 0xA4) - 1000000u) < g_text_slot ? 1u : 0u;
  CallMgr(ctx, base, 0x3C, g_text_slot, Utf16(base, s), flag);
  return REX_LOAD_U32(g_text_slot);
}
void ReleaseText(PPCContext& ctx, uint8_t* base, uint32_t h) {
  if (h && REX_LOAD_U32(g_text_slot) == h) Call(ctx, base, sub_880303C0, {g_text_slot});
}

void Sound(PPCContext& ctx, uint8_t* base, uint32_t id) {
  CallApi(ctx, base, 0xB1C, {id, REX_LOAD_U32(kSoundBank + 0x218), 0xFFFFFFFFu, 1});
}

void SetState(PPCContext& ctx, uint8_t* base, uint32_t state) {
  CallMgr(ctx, base, 0x38, state);
  if (int32_t(REX_LOAD_U32(kHost + 0x154)) <= 0) Call(ctx, base, sub_88587620, {kHost + 0x10, 1});
}

uint32_t Data(uint8_t* base, uint32_t menu) { return REX_LOAD_U32(menu + 4); }
uint32_t Grid(PPCContext& ctx, uint8_t* base, uint32_t menu) {
  return CallApi(ctx, base, 0x16DC, {REX_LOAD_U32(Data(base, menu) + 0x64), kGrid});
}
uint32_t Widget(PPCContext& ctx, uint8_t* base, uint32_t page, uint32_t area, uint32_t key) {
  const uint32_t a = CallApi(ctx, base, 0x16E0, {page, area});
  return CallApi(ctx, base, 0x16DC, {a, key});
}
void SetWidgetText(PPCContext& ctx, uint8_t* base, uint32_t widget, const std::string& s) {
  if (!widget) return;
  const uint32_t h = NewText(ctx, base, s);
  CallApi(ctx, base, 0x24CC, {widget, h});
  ReleaseText(ctx, base, h);
}
void SetCell(PPCContext& ctx, uint8_t* base, uint32_t grid, int row, int col, const std::string& s) {
  const uint32_t h = NewText(ctx, base, s);
  CallApi(ctx, base, 0x24FC, {grid, uint32_t(row), uint32_t(col), h});
  ReleaseText(ctx, base, h);
}
int FocusedRow(PPCContext& ctx, uint8_t* base, uint32_t grid) {
  return int(int16_t(CallApi(ctx, base, 0x24DC, {grid}) & 0xFFFF));
}

// --- The PC pages on the General options page ----------------------------------------------------------

std::vector<graw2::pc::Line> CurrentLines() {
  return g_pc.category < 0 ? graw2::pc::Categories() : graw2::pc::Lines(g_pc.category);
}

void ShowHelp(PPCContext& ctx, uint8_t* base, uint32_t menu, int row = -1) {
  const auto lines = CurrentLines();
  if (row < 0) row = FocusedRow(ctx, base, Grid(ctx, base, menu));
  const std::string help = row >= 0 && row < int(lines.size()) ? lines[size_t(row)].help : std::string();
  SetWidgetText(ctx, base, Widget(ctx, base, REX_LOAD_U32(Data(base, menu) + 8), kHelpArea, kHelp), help);
}

void FillCells(PPCContext& ctx, uint8_t* base, uint32_t grid, const std::vector<graw2::pc::Line>& lines) {
  for (size_t i = 0; i < lines.size(); ++i) {
    SetCell(ctx, base, grid, int(i), kColLabel, lines[i].label);
    SetCell(ctx, base, grid, int(i), kColValue, lines[i].value);
  }
}

// The list rebuilt as the game's builder makes it (rows "ITEM<n>", then the 4 columns), with our texts.
void Build(PPCContext& ctx, uint8_t* base, uint32_t menu, int focus) {
  const auto lines = CurrentLines();
  const uint32_t grid = Grid(ctx, base, menu);
  if (!grid) {
    REXLOG_WARN("graw2 pause pc: no list on the General options page");
    return;
  }
  CallApi(ctx, base, 0x24D8, {grid});
  for (size_t i = 0; i < lines.size(); ++i) {
    const uint32_t name = CallMgr(ctx, base, 0x58, Ascii(base, "ITEM" + std::to_string(i)), TextFlag(ctx, base));
    CallApi(ctx, base, 0x24D4, {grid, name});
    if (name) CallMgr(ctx, base, 0x50, name);
  }
  for (const char* column : {"M1", "M2", "Option", "Choice"}) CallApi(ctx, base, 0x24E8, {grid, Ascii(base, column)});
  FillCells(ctx, base, grid, lines);
  g_pc.rows = int(lines.size());
  g_pc.generation = graw2::pc::Generation();
  focus = std::max(0, std::min(focus, g_pc.rows - 1));
  CallApi(ctx, base, 0x24E0, {grid, uint32_t(focus), 1, 0});
  const std::string title = g_pc.category < 0 ? std::string("PC SETTINGS")
                                              : graw2::pc::Categories()[size_t(g_pc.category)].label;
  SetWidgetText(ctx, base, Widget(ctx, base, REX_LOAD_U32(Data(base, menu) + 0x0C), kTitleArea, kTitle), title);
  ShowHelp(ctx, base, menu, focus);
  g_pc.help_pending = true;
}

void Refresh(PPCContext& ctx, uint8_t* base, uint32_t menu) {
  const auto lines = CurrentLines();
  if (int(lines.size()) != g_pc.rows) {
    Build(ctx, base, menu, FocusedRow(ctx, base, Grid(ctx, base, menu)));
    return;
  }
  FillCells(ctx, base, Grid(ctx, base, menu), lines);
  g_pc.generation = graw2::pc::Generation();
  ShowHelp(ctx, base, menu);
}

void Leave(PPCContext& ctx, uint8_t* base, uint32_t menu) {
  REXLOG_INFO("graw2 pause pc: PC SETTINGS closed");
  graw2::pc::CancelPending();
  graw2::pc::Close();
  rex::cvar::SetFlagByName("graw2_pc_x_label", "");
  g_pc = PcPage{};
  Sound(ctx, base, 2);
  Call(ctx, base, sub_88276F00, {menu, 0xFFFFFFFFu});
  SetState(ctx, base, kStatePause);
}

// A question in the game's Yes/No popup (the Quit popup with our texts).
void Ask(PPCContext& ctx, uint8_t* base, uint32_t menu, Question q) {
  std::string title = "APPLY", message;
  if (q == Question::kDefaults) {
    title = "DEFAULT";
    message = "Put this page's settings back to the defaults?";
  } else {
    message = graw2::pc::ApplyQuestion(kPopupMessageMax);
  }
  REXLOG_INFO("graw2 pause pc: question {}: {}", int(q), message);
  rex::cvar::SetFlagByName("graw2_popup_title", title);
  rex::cvar::SetFlagByName("graw2_popup_message", message);
  g_pc.question = q;
  Sound(ctx, base, 4);
  Call(ctx, base, sub_8827EE08, {menu, kPopupQuit});
  SetState(ctx, base, kStatePopup);
}

void Answer(PPCContext& ctx, uint8_t* base, uint32_t menu, bool yes) {
  const Question q = g_pc.question;
  g_pc.question = Question::kNone;
  rex::cvar::SetFlagByName("graw2_popup_title", "");
  rex::cvar::SetFlagByName("graw2_popup_message", "");
  REXLOG_INFO("graw2 pause pc: question {} > {}", int(q), yes ? "yes" : "no");
  switch (q) {
    case Question::kApply:
      // A setting that the running game can't take (render scale): the question said the game restarts for it.
      if (yes && graw2::pc::ApplyChanges()) rex::cvar::SetFlagByName("graw2_restart_now", "true");
      break;
    case Question::kDefaults:
      if (yes) graw2::pc::RestoreDefaults(g_pc.category);
      break;
    case Question::kLeave:
      if (yes) {
        if (graw2::pc::ApplyChanges()) rex::cvar::SetFlagByName("graw2_restart_now", "true");
      } else {
        graw2::pc::RevertChanges();
      }
      Leave(ctx, base, menu);
      return;
    default:
      break;
  }
  g_pc.refresh = true;
  SetState(ctx, base, kStateGeneralOptions);
}

// One frame of the page in PC mode, in place of the game's handler.
void Handle(PPCContext& ctx, uint8_t* base, uint32_t menu) {
  uint32_t id = 0x63;  // none
  const uint32_t n = CallApi(ctx, base, 0x16F8, {});
  for (uint32_t i = 0; i < n; ++i) {
    if (CallApi(ctx, base, 0x16FC, {i}) == kButtonEvent) {
      id = CallApi(ctx, base, 0x24F8, {i}) & 0xFFFF;
      break;
    }
  }
  if (g_pc.refresh || graw2::pc::Generation() != g_pc.generation) {  // an answer, or a captured key came
    g_pc.refresh = false;
    Refresh(ctx, base, menu);
  }
  if (g_pc.help_pending && id == 0x63) {
    g_pc.help_pending = false;
    ShowHelp(ctx, base, menu);
  }
  if (graw2::pc::KeyCapturePending()) {
    if (id == kB) {
      graw2::pc::CancelPending();
      Sound(ctx, base, 2);
      Refresh(ctx, base, menu);
    }
    return;  // the next key goes to the capture, not the page
  }
  const uint32_t grid = Grid(ctx, base, menu);
  const int row = FocusedRow(ctx, base, grid);
  const auto lines = CurrentLines();
  const bool on_row = row >= 0 && row < int(lines.size());
  using Kind = graw2::pc::Line::Kind;
  switch (id) {
    case kUp:
    case kDown:
      ShowHelp(ctx, base, menu);
      g_pc.help_pending = true;
      Sound(ctx, base, 3);
      break;
    case kLeft:
    case kRight:
      if (g_pc.category >= 0 && on_row && graw2::pc::Step(g_pc.category, row, id == kLeft ? -1 : 1)) {
        Refresh(ctx, base, menu);
        Sound(ctx, base, 3);
      }
      break;
    case kA:
      if (!on_row) break;
      if (g_pc.category < 0) {
        g_pc.category = row;
        Sound(ctx, base, 4);
        Build(ctx, base, menu, 0);
      } else if (lines[size_t(row)].kind == Kind::kKey) {
        graw2::pc::BeginKeyCapture(g_pc.category, row);
        Sound(ctx, base, 4);
        Refresh(ctx, base, menu);
      } else if (lines[size_t(row)].kind == Kind::kDefaults) {
        Ask(ctx, base, menu, Question::kDefaults);
      } else if (graw2::pc::Step(g_pc.category, row, 1)) {
        Refresh(ctx, base, menu);
        Sound(ctx, base, 3);
      }
      break;
    case kX:
      if (graw2::pc::HasPendingChanges()) {
        Ask(ctx, base, menu, Question::kApply);
      } else {
        Sound(ctx, base, 5);  // nothing to apply
      }
      break;
    case kB:
      if (g_pc.category >= 0) {
        const int was = g_pc.category;
        g_pc.category = -1;
        Sound(ctx, base, 2);
        Build(ctx, base, menu, was);
      } else if (graw2::pc::HasPendingChanges()) {
        Ask(ctx, base, menu, Question::kLeave);
      } else {
        Leave(ctx, base, menu);
      }
      break;
    case kStart:
      if (graw2::pc::HasPendingChanges()) {
        Ask(ctx, base, menu, Question::kLeave);
        break;
      }
      // Back to the game, as the page's own Start does (sub_882904D0 at 0x88290ADC).
      REXLOG_INFO("graw2 pause pc: Start: back to the game");
      graw2::pc::CancelPending();
      graw2::pc::Close();
      rex::cvar::SetFlagByName("graw2_pc_x_label", "");
      g_pc = PcPage{};
      Sound(ctx, base, 0x16);
      Call(ctx, base, sub_8827F1C8, {menu});
      Call(ctx, base, sub_88277578, {menu, 0});
      CallMgr(ctx, base, 0x38, 2);
      Call(ctx, base, sub_88289650, {menu, ctx.r4.u32});
      if (int32_t(REX_LOAD_U32(kHost + 0x154)) <= 0) Call(ctx, base, sub_88587620, {kHost + 0x10, 1});
      break;
    default:
      break;
  }
}

}  // namespace

namespace graw2 {
// The pause menu's PC settings row (graw2_ai_hooks.cpp): General options in PC mode, opened as Options
// opens it.
void OpenPausePcSettings(PPCContext& ctx, uint8_t* base, uint32_t menu) {
  REXLOG_INFO("graw2 pause pc: PC SETTINGS opened (General options page in PC mode)");
  graw2::pc::SetShippedConfig("graw2_campaign.toml");
  graw2::pc::Open();
  rex::cvar::SetFlagByName("graw2_pc_x_label", "Apply");  // the bar's X (text 2223, made when the page opens)
  g_pc = PcPage{};
  g_pc.active = true;
  Sound(ctx, base, 4);
  Call(ctx, base, sub_88276A20, {menu, kPageGeneralOptions, 0xFFFFFFFFu});
  SetState(ctx, base, kStateGeneralOptions);
}
}  // namespace graw2

// General options' builder: in PC mode the game builds the page, then its list gets the PC rows.
REX_HOOK_RAW(sub_88281360) {
  const uint32_t menu = ctx.r3.u32;
  __imp__sub_88281360(ctx, base);
  if (g_pc.active) Build(ctx, base, menu, 0);
}

// General options' help line: in PC mode, the focused PC row's.
REX_HOOK_RAW(sub_882823D8) {
  if (!g_pc.active) {
    __imp__sub_882823D8(ctx, base);
    return;
  }
  ShowHelp(ctx, base, ctx.r3.u32);
}

// General options' handler (state 32): in PC mode, ours.
REX_HOOK_RAW(sub_882904D0) {
  if (!g_pc.active) {
    __imp__sub_882904D0(ctx, base);
    return;
  }
  const uint32_t menu = ctx.r3.u32;
  // The game's handler holds this scope around its event reads (menu->vt[0x10], sub_880317A8 / sub_88031728).
  const uint32_t sp = (ctx.r1.u32 - 0x400) & ~15u;
  const uint32_t scope = sp + 0x300;
  PPCContext outer = ctx;
  ctx.r1.u64 = sp;
  REX_STORE_U32(sp, outer.r1.u32);
  const uint32_t owner = Call(ctx, base, rex::runtime::ResolveIndirectFunction(REX_LOAD_U32(REX_LOAD_U32(menu) + 0x10)), {menu});
  Call(ctx, base, sub_880317A8, {scope, menu + 8, owner});
  Handle(ctx, base, menu);
  Call(ctx, base, sub_88031728, {scope});
  ctx = outer;
}

// The pause menu's popup handler (state 12): while a PC SETTINGS question is up, ours, as the game's reads its
// popup (0x8828BA78), without the type 1 (Quit game) answer.
REX_HOOK_RAW(sub_8828B200) {
  if (g_pc.question == Question::kNone) {
    __imp__sub_8828B200(ctx, base);
    return;
  }
  const uint32_t menu = ctx.r3.u32;
  static uint32_t key_slot = 0;
  if (!key_slot) key_slot = rex::Runtime::instance()->memory()->SystemHeapAlloc(16);
  REX_STORE_U32(key_slot, 0);
  const uint32_t event_at = Data(base, menu) + 0x368;
  Call(ctx, base, sub_8827EEF8, {menu, event_at, key_slot});
  const uint32_t event = REX_LOAD_U32(event_at);
  if (event == kEventPicked) {
    Sound(ctx, base, 4);
    const uint32_t list = CallApi(ctx, base, 0x16DC, {REX_LOAD_U32(Data(base, menu) + 0xE4), REX_LOAD_U32(key_slot)});
    const bool yes = (CallApi(ctx, base, 0x24DC, {list}) & 0xFF) == 0;
    Call(ctx, base, sub_88285A48, {menu});
    Answer(ctx, base, menu, yes);
  } else if (event == kUp || event == kDown) {
    Sound(ctx, base, 3);
  } else if (event != kEventNone) {
    Sound(ctx, base, 5);
  }
}
