// graw2 - pointing at menu rows with the mouse (both programs; the front end is built with GRAW2_FRONT_END).
//
// Both programs' menus are MAGMA pages: a page holds widgets, a widget draws one object. The rows a player picks are
// either list rows (object type 3, one widget each: the campaign's pause menu) or rows of one grid (type 10: the
// front end's lists, PC settings). While the menu draws, the renderer keeps a matrix; the row's own corners through
// that matrix are its place on the 1280x720 screen. So nothing here guesses a layout:
// 1. each row drawn is noted with its rectangle (hooks on the row's and the grid row's draw);
// 2. where the game hands out the keys, if the mouse moved, the row under it gets the focus, by the game's own
//    functions (the ones its D-pad code uses), and only if the engine calls that widget selectable, visible and enabled;
// 3. only on the page the keys go to (a popup over the pause menu: the popup's rows only).
// The click itself is graw2_menu_mouse.cpp (LMB = A). A mouse that doesn't move leaves the focus to the keys and pad.
//
// Page point to screen: campaign screen = (tx + sx * x + manager[380], ty + sy * y) (the projection in
// `sub_8237C3E0`: 2/1280, -2/720, -1, +1); front end screen = the matrix alone (`sub_824A3DF8` only rounds it to
// whole pixels), whose 0 is 80 points in. Test and results: NOTES 44, 46.
// Switch: graw2_mouse_rows. Log: graw2_log_mouse_rows.

#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <mutex>
#include <vector>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/interfaces/graphics.h>
#include <rex/ui/presenter.h>
#include <rex/ui/window.h>

#if defined(GRAW2_FRONT_END)
#include "generated/default/graw2_init.h"
#else
#include "generated/default/graw2_campaign_init.h"
#endif

REXCVAR_DEFINE_BOOL(graw2_mouse_rows, true, "GRAW 2",
                    "In the menus, moving the mouse over a row selects it (off = the wheel and keys only)");
REXCVAR_DEFINE_BOOL(graw2_log_mouse_rows, false, "GRAW2/Debug",
                    "Log the menu rows' rectangles (1280x720) once a second and each row the mouse selects");

namespace graw2 {

bool MenuMouseOn();  // graw2_menu_mouse.cpp: a menu is up and the mouse works in it
void PointMouseAt(float x, float y);
bool HidePage(PPCContext& ctx, uint8_t* base, uint32_t page);  // graw2_pause.cpp (campaign)
void PauseMenuFrame(PPCContext& ctx, uint8_t* base);           // graw2_pause_menu.cpp (campaign)

namespace {

struct Row {
  uint32_t root;    // campaign: the page the keys would reach (a sub-page's outermost page); front end: the page
  uint32_t page;    // the page that holds the widget
  uint32_t widget;  // front end: known from the draw; campaign: looked up when needed
  uint32_t object;
  int32_t index;    // the grid's row, or -1 for a list row
  float x0, y0, x1, y1;
};
thread_local std::vector<Row> g_rows;  // the rows being collected (drawing thread) or looked at (keys' thread)
#if !defined(GRAW2_FRONT_END)
std::mutex g_shown_mutex;
std::vector<Row> g_shown;  // the last picture's rows, from the drawing thread to the keys' thread
#endif

// The mouse in 1280x720 screen points (UI thread writes, menu thread reads).
std::atomic<uint64_t> g_mouse{0};  // two floats
std::atomic<uint32_t> g_moves{0};
uint32_t g_moves_seen = 0;
uint32_t g_log_frames = 0;

uint64_t Pack(float x, float y) {
  return (uint64_t(std::bit_cast<uint32_t>(x)) << 32) | std::bit_cast<uint32_t>(y);
}

// Calls a guest function in a frame of its own below the current one; returns its r3. The registers are kept.
// kScratch bytes at Scratch(ctx) are free for its arguments.
uint32_t Frame(const PPCContext& ctx) { return (ctx.r1.u32 - 0x200) & ~15u; }
uint32_t Scratch(const PPCContext& ctx) { return Frame(ctx) + 0x100; }
uint32_t Call(PPCContext& ctx, uint8_t* base, PPCFunc* fn, std::initializer_list<uint32_t> regs) {
  PPCContext saved = ctx;
  const uint32_t sp = Frame(ctx);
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
[[maybe_unused]] uint32_t CallSlot(PPCContext& ctx, uint8_t* base, uint32_t object, uint32_t offset,
                                   std::initializer_list<uint32_t> regs) {
  return Call(ctx, base, rex::runtime::ResolveIndirectFunction(REX_LOAD_U32(REX_LOAD_U32(object) + offset)), regs);
}

float LoadF32(uint8_t* base, uint32_t address) { return std::bit_cast<float>(uint32_t(REX_LOAD_U32(address))); }

struct Matrix { float sx, sy, tx, ty; };

#if defined(GRAW2_FRONT_END)
// --- The front end (Red Storm's older MAGMA) ---
constexpr uint32_t kListRowVtable = 0x8205CA60;                       // object type 3
constexpr uint32_t kSelectableWidget[] = {0x8205C9D0, 0x8205D168};    // the two widget classes that take keys
constexpr uint32_t kMatrixStack = 0x82AA320C;
constexpr uint32_t kGridFocus = 164, kWidgetFlags = 28, kWidgetPage = 32;
constexpr uint32_t kMenuManager = 0x82A8E754;
constexpr float kScreenShift = 80.0f;  // the menus are laid out 1120 wide in the middle of 1280 (measured: rows2_front)
thread_local uint32_t g_widget = 0;  // being drawn

Matrix Now(PPCContext& ctx, uint8_t* base) {
  const uint32_t out = Scratch(ctx);
  Call(ctx, base, sub_824A6AC8, {REX_LOAD_U32(kMatrixStack), out});  // the top matrix's address (4x4 floats)
  const uint32_t m = REX_LOAD_U32(out);
  return {LoadF32(base, m), LoadF32(base, m + 20), LoadF32(base, m + 48) + kScreenShift, LoadF32(base, m + 52)};
}
#else
// --- The campaign (YETI's newer MAGMA) ---
constexpr uint32_t kListRowVtable = 0x820A5370;
constexpr uint32_t kMatrixStack = 0x828A8A3C, kManager = 0x8287EF00;
constexpr uint32_t kGridFocus = 172, kWidgetFlags = 24, kPageFocus = 52;
thread_local std::vector<uint32_t> g_pages;  // being drawn, outermost first

Matrix Now(PPCContext&, uint8_t* base) {
  const uint32_t stack = REX_LOAD_U32(kMatrixStack);
  const uint32_t m = stack + 32 + REX_LOAD_U32(stack + 976) * 32;
  const float shift = float(int32_t(REX_LOAD_U32(REX_LOAD_U32(kManager) + 380)));
  return {LoadF32(base, m), LoadF32(base, m + 4), LoadF32(base, m + 8) + shift, LoadF32(base, m + 12)};
}
#endif

bool Collecting() { return REXCVAR_GET(graw2_mouse_rows) && MenuMouseOn(); }

void Note(PPCContext& ctx, uint8_t* base, uint32_t object, int32_t index, const int16_t (&x)[4],
          const int16_t (&y)[4]) {
  const Matrix m = Now(ctx, base);
  Row r{};
  r.object = object;
  r.index = index;
#if defined(GRAW2_FRONT_END)
  if (!g_widget) return;
  r.widget = g_widget;
  r.page = r.root = REX_LOAD_U32(g_widget + kWidgetPage);
#else
  if (g_pages.empty()) return;
  r.page = g_pages.back();
  r.root = g_pages.front();
#endif
  r.x0 = r.y0 = 1e9f;
  r.x1 = r.y1 = -1e9f;
  for (int i = 0; i < 4; ++i) {
    const float px = m.tx + m.sx * x[i], py = m.ty + m.sy * y[i];
    r.x0 = std::min(r.x0, px), r.x1 = std::max(r.x1, px);
    r.y0 = std::min(r.y0, py), r.y1 = std::max(r.y1, py);
  }
  if (!(r.x1 > r.x0) || !(r.y1 > r.y0) || g_rows.size() >= 512) return;
  g_rows.push_back(r);
}

int16_t LoadS16(uint8_t* base, uint32_t address) { return int16_t(REX_LOAD_U16(address)); }

// A list row, about to be drawn: its four corners in its parent's units, as the engine works them out.
void NoteListRow(PPCContext& ctx, uint8_t* base, uint32_t object, PPCFunc* corners) {
  if (REX_LOAD_U32(object) != kListRowVtable || !Collecting()) return;
  const uint32_t out = Scratch(ctx);
  Call(ctx, base, corners, {object, out});
  int16_t x[4], y[4];
  for (uint32_t i = 0; i < 4; ++i) x[i] = LoadS16(base, out + i * 4), y[i] = LoadS16(base, out + i * 4 + 2);
  Note(ctx, base, object, -1, x, y);
}

// One row of a grid, about to be drawn at `at` (two s16): the row template's bounds {x0, x1, y0, y1} moved there.
void NoteGridRow(PPCContext& ctx, uint8_t* base, uint32_t grid, int32_t index, uint32_t at, PPCFunc* bounds) {
  const uint32_t row_template = REX_LOAD_U32(grid + 40);
  if (!row_template || !Collecting()) return;
  const int16_t ax = LoadS16(base, at), ay = LoadS16(base, at + 2);
  const uint32_t out = Scratch(ctx);
  REX_STORE_U32(out, 0);
  REX_STORE_U32(out + 4, 0);
  Call(ctx, base, bounds, {row_template, out, 0});
  const int16_t x0 = LoadS16(base, out), x1 = LoadS16(base, out + 2), y0 = LoadS16(base, out + 4),
                y1 = LoadS16(base, out + 6);
  const int16_t x[4] = {int16_t(ax + x0), int16_t(ax + x1), int16_t(ax + x0), int16_t(ax + x1)};
  const int16_t y[4] = {int16_t(ay + y0), int16_t(ay + y0), int16_t(ay + y1), int16_t(ay + y1)};
  Note(ctx, base, grid, index, x, y);
}

#if defined(GRAW2_FRONT_END)

// The page the keys go to, as the game hands out a key (`sub_821F7FA0`): the menu manager's page, then down through the
// sub-pages that hold the keys (`sub_823DE188`, `sub_824001D0`). *user = the pad whose widget it is.
uint32_t ActivePage(PPCContext& ctx, uint8_t* base, uint32_t* user) {
  const uint32_t manager = REX_LOAD_U32(kMenuManager);
  const uint32_t top = manager ? Call(ctx, base, sub_824A1868, {manager, 0, 0}) : 0;
  if (!top) return 0;
  for (uint32_t u = 0; u < 4; ++u) {
    uint32_t page = top;
    for (int depth = 0; depth < 8 && page; ++depth) {
      const uint32_t widget = Call(ctx, base, sub_823D7C10, {page, u});  // the widget this pad's keys go to
      if (!widget) break;
      if (std::any_of(g_rows.begin(), g_rows.end(), [&](const Row& r) { return r.page == page; })) {
        *user = u;
        return page;
      }
      if (REX_LOAD_U32(widget) != kSelectableWidget[1]) break;
      page = Call(ctx, base, sub_823FFAD0, {REX_LOAD_U32(widget + 8)});
    }
  }
  return 0;
}

bool Select(PPCContext& ctx, uint8_t* base, const Row& r, uint32_t user) {
  const uint32_t vtable = REX_LOAD_U32(r.widget);
  if (vtable != kSelectableWidget[0] && vtable != kSelectableWidget[1]) return false;
  const bool focused = Call(ctx, base, sub_823D7C10, {r.page, user}) == r.widget;
  if (focused && (r.index < 0 || r.index == LoadS16(base, r.object + kGridFocus))) return false;
  if (!(Call(ctx, base, sub_823EE918, {r.widget, user}) & 0xFF)) return false;  // this pad may use it, now
  if (!focused) CallSlot(ctx, base, r.widget, 28, {r.widget, user, 1});         // the widget's own "take the focus"
  if (r.index >= 0) Call(ctx, base, sub_823E0B20, {r.object, uint32_t(r.index), 0, 1});
  CallSlot(ctx, base, r.widget, 80, {r.widget, user});  // the D-pad's code does this after a new row (`sub_823E21C0`)
  // Then the widget's listeners (widget + 36, their slot 36) hear that a key was handled, as at the end of
  // `sub_823DB9D8`: the menu's own (`sub_8223A188`) shows the new row's description on "down" (40). The key event is
  // {code, u16 0, u8 pad, pad, 1} (`sub_821F7FA0`).
  const uint32_t event = Scratch(ctx);
  REX_STORE_U32(event, 40);
  REX_STORE_U32(event + 4, user << 8);
  REX_STORE_U32(event + 8, user);
  REX_STORE_U32(event + 12, 1);
  Call(ctx, base, sub_823EF318, {r.widget, event});
  return true;
}

#else

uint32_t ActivePage(PPCContext& ctx, uint8_t* base, uint32_t*) {
  const uint32_t manager = REX_LOAD_U32(kManager);
  // As the game hands out a key (`sub_8237BF20`, `sub_826B5B20`): the topmost input stack that isn't empty, its
  // pages from the top until one keeps the keys to itself.
  for (int i = 2; i >= 0; --i) {
    const uint32_t stack = manager + 272 + 32 * i;
    const uint32_t begin = REX_LOAD_U32(stack + 4), end = REX_LOAD_U32(stack + 8);
    if (!begin || end < begin + 8) continue;
    for (uint32_t e = end - 8; e >= begin; e -= 8) {
      const uint32_t page = REX_LOAD_U32(e);
      for (const Row& r : g_rows) {
        if (r.root == page && REX_LOAD_U32(r.page + kPageFocus)) return page;
      }
      if (REX_LOAD_U8(e + 4) || (Call(ctx, base, sub_826B7FB0, {page}) & 0xFF)) return 0;
    }
    return 0;
  }
  return 0;
}

uint32_t WidgetOf(uint8_t* base, uint32_t page, uint32_t object) {
  const uint32_t begin = REX_LOAD_U32(page + 32), end = REX_LOAD_U32(page + 36);
  if (!begin || end < begin || end - begin > 4096) return 0;  // the page has gone since it was drawn
  for (uint32_t p = begin; p < end; p += 4) {
    const uint32_t widget = REX_LOAD_U32(p);
    if (widget && REX_LOAD_U32(widget + 8) == object) return widget;
  }
  return 0;
}

bool Select(PPCContext& ctx, uint8_t* base, const Row& r, uint32_t) {
  const uint32_t widget = WidgetOf(base, r.page, r.object), focus = REX_LOAD_U32(r.page + kPageFocus);
  if (!widget || !focus) return false;
  if (widget == focus && (r.index < 0 || r.index == LoadS16(base, r.object + kGridFocus))) return false;
  // Selectable (widget kind 1: a label is kind 0), visible, enabled: the tests of the game's own "set focus"
  // (`sub_8237AE00`) and of its D-pad (`sub_826D9EF0`).
  const uint32_t kind = Scratch(ctx);
  REX_STORE_U32(kind, 1);
  if (!(CallSlot(ctx, base, widget, 20, {widget, kind}) & 0xFF)) return false;
  if (!(REX_LOAD_U8(widget + kWidgetFlags) & 0x80)) return false;
  if (!(CallSlot(ctx, base, widget, 32, {widget}) & 0xFF)) return false;
  if (r.index < 0 && !REX_LOAD_U8(r.object + 104)) return false;  // the row takes no keys now
  if (widget != focus) Call(ctx, base, sub_826B7A10, {r.page, widget});
  if (r.index >= 0) Call(ctx, base, sub_826CC620, {r.object, uint32_t(r.index), 0, 1});
  // What the game hears after a D-pad step (`sub_8237BF20`): a key event {12, -, pad << 16 | key, 0}. Its menus answer
  // "down" (40) by the focused row's own key: the move sound, and the text and picture for that row.
  const uint32_t event = Scratch(ctx), pad = REX_LOAD_U8(0x82861C58);
  REX_STORE_U32(event, 12);
  REX_STORE_U32(event + 4, 0);
  REX_STORE_U32(event + 8, (pad << 16) | 40);
  REX_STORE_U32(event + 12, 0);
  Call(ctx, base, sub_823E4E50, {event});
  return true;
}

#endif

}  // namespace

#if !defined(GRAW2_FRONT_END)
// A widget's own function without arguments (graw2_pause.cpp).
uint32_t CallWidget(PPCContext& ctx, uint8_t* base, uint32_t widget, uint32_t slot) {
  return CallSlot(ctx, base, widget, slot, {widget});
}
uint32_t CallGuest2(PPCContext& ctx, uint8_t* base, PPCFunc* fn, uint32_t a, uint32_t b) {
  return Call(ctx, base, fn, {a, b});
}
#endif

// The row under the mouse gets the focus, if the mouse moved. On the thread that hands the menus their keys.
void PointAtRows(PPCContext& ctx, uint8_t* base) {
  if (g_rows.empty()) return;
  const bool log = REXCVAR_GET(graw2_log_mouse_rows);
  uint32_t user = 0;
  const uint32_t moves = g_moves.load();
  const uint64_t packed = g_mouse.load();
  const float mx = std::bit_cast<float>(uint32_t(packed >> 32)), my = std::bit_cast<float>(uint32_t(packed));
  const bool list = log && ++g_log_frames % 60 == 1;
  if (moves != g_moves_seen || list) {
    const uint32_t active = ActivePage(ctx, base, &user);
    if (list) {
      REXLOG_INFO("graw2 rows: {} drawn, active page {:08X}, mouse {:.0f} {:.0f}", g_rows.size(), active, mx, my);
      for (const Row& r : g_rows) {
        REXLOG_INFO("graw2 rows:   page {:08X} object {:08X} row {} x {:.0f}..{:.0f} y {:.0f}..{:.0f}", r.root,
                    r.object, r.index, r.x0, r.x1, r.y0, r.y1);
      }
    }
    if (active && moves != g_moves_seen) {
      // The bounds include the row's glow, so neighbours overlap: the row whose middle is nearest.
      const Row* hit = nullptr;
      float best = 0.0f;
      for (size_t i = g_rows.size(); i--;) {
        const Row& r = g_rows[i];
        if (r.root != active || mx < r.x0 || mx >= r.x1 || my < r.y0 || my >= r.y1) continue;
        const float away = std::abs(my - (r.y0 + r.y1) * 0.5f);
        if (!hit || away < best) hit = &r, best = away;
      }
      if (hit) {
        const Row r = *hit;
        const bool moved = Select(ctx, base, r, user);
        if (moved && log) {
          REXLOG_INFO("graw2 rows: mouse {:.0f} {:.0f} -> object {:08X} row {}", mx, my, r.object, r.index);
        }
      }
    }
    g_moves_seen = moves;
  }
  g_rows.clear();
}

// The mouse moved in the window (UI thread), in window pixels.
void PointMouseMoved(rex::ui::Window* window, int32_t x, int32_t y) {
  const auto* runtime = window ? rex::Runtime::instance() : nullptr;
  const auto* graphics = runtime ? runtime->graphics_system() : nullptr;
  const auto* presenter = graphics ? graphics->presenter() : nullptr;
  if (!presenter) return;
  const auto rect = presenter->GetLastGuestOutputPaintRect();
  if (!rect.width || !rect.height) return;
  float u = (float(x - rect.x) + 0.5f) / float(rect.width);
  const float v = (float(y - rect.y) + 0.5f) / float(rect.height);
#if !defined(GRAW2_FRONT_END)
  // A wide picture (aspect_ratio) draws the menus narrower, around the middle.
  if (const double squeeze = REXCVAR_QUERY(double, ui_squeeze_x); squeeze > 0.1 && squeeze < 1.0) {
    u = float((u - 0.5) / squeeze + 0.5);
  }
#endif
  PointMouseAt(u * 1280.0f, v * 720.0f);
}

// The same in 1280x720 points (test runs: `set graw2_test_mouse move:640:360`).
void PointMouseAt(float x, float y) {
  g_mouse.store(Pack(x, y));
  g_moves.fetch_add(1);
}

}  // namespace graw2

#if defined(GRAW2_FRONT_END)

// A widget's draw.
REX_HOOK_RAW(sub_823ECCA8) {
  const uint32_t outer = graw2::g_widget;
  graw2::g_widget = ctx.r3.u32;
  __imp__sub_823ECCA8(ctx, base);
  graw2::g_widget = outer;
}
// The game's own "set the focus" (page, pad, widget, flag) and "set the grid's row" (grid, row, ...): only logged.
REX_HOOK_RAW(sub_823DCFE8) {
  if (REXCVAR_GET(graw2_log_mouse_rows)) {
    REXLOG_INFO("graw2 rows: set focus page {:08X} pad {} widget {:08X} {} from {:08X}", ctx.r3.u32, ctx.r4.u32 & 0xFF,
                ctx.r5.u32, ctx.r6.u32, uint32_t(ctx.lr));
  }
  __imp__sub_823DCFE8(ctx, base);
}
REX_HOOK_RAW(sub_823E0B20) {
  if (REXCVAR_GET(graw2_log_mouse_rows)) {
    REXLOG_INFO("graw2 rows: set row grid {:08X} row {} {} {} from {:08X}", ctx.r3.u32, int16_t(ctx.r4.u32), ctx.r5.u32,
                ctx.r6.u32, uint32_t(ctx.lr));
  }
  __imp__sub_823E0B20(ctx, base);
}
// The draw of a list row (and the classes that share it: told apart by their vtable).
REX_HOOK_RAW(sub_823F9998) {
  graw2::NoteListRow(ctx, base, ctx.r3.u32, sub_823F9A88);
  __imp__sub_823F9998(ctx, base);
}
// A grid's draw of one row (grid, row, position).
REX_HOOK_RAW(sub_823E1AB0) {
  const int32_t rows = int32_t(REX_LOAD_U32(ctx.r3.u32 + 112) - REX_LOAD_U32(ctx.r3.u32 + 108)) / 68;
  const int32_t row = int16_t(ctx.r4.u32);
  if (row >= 0 && row < rows) graw2::NoteGridRow(ctx, base, ctx.r3.u32, row, ctx.r5.u32, sub_823EA2B8);
  __imp__sub_823E1AB0(ctx, base);
}
// PointAtRows runs from the main loop's clock step (graw2_frame_rate.cpp).

#else

// A page's draw (a sub-page draws inside its page's).
REX_HOOK_RAW(sub_826B9288) {
  if (graw2::HidePage(ctx, base, ctx.r3.u32)) return;
  graw2::g_pages.push_back(ctx.r3.u32);
  __imp__sub_826B9288(ctx, base);
  graw2::g_pages.pop_back();
}
REX_HOOK_RAW(sub_826DD988) {
  graw2::NoteListRow(ctx, base, ctx.r3.u32, sub_826DDA78);
  __imp__sub_826DD988(ctx, base);
}
REX_HOOK_RAW(sub_826CD618) {
  const int32_t rows = int32_t(REX_LOAD_U32(ctx.r3.u32 + 120) - REX_LOAD_U32(ctx.r3.u32 + 116)) / 72;
  const int32_t row = int16_t(ctx.r4.u32);
  if (row >= 0 && row < rows) graw2::NoteGridRow(ctx, base, ctx.r3.u32, row, ctx.r5.u32, sub_826B2AB8);
  __imp__sub_826CD618(ctx, base);
}
// All menus are drawn: this picture's rows replace the last one's. The draw has a thread of its own.
REX_HOOK_RAW(sub_8237C3E0) {
  graw2::g_rows.clear();
  __imp__sub_8237C3E0(ctx, base);
  std::lock_guard lock(graw2::g_shown_mutex);
  graw2::g_shown.swap(graw2::g_rows);
}
// The keys are handed out. The mouse chooses here, by the last picture's rows: the step before this one empties the
// menus' event queue, so the events a choice makes are lost anywhere else (then the row's text doesn't follow).
REX_HOOK_RAW(sub_8237C090) {
  __imp__sub_8237C090(ctx, base);
  {
    std::lock_guard lock(graw2::g_shown_mutex);
    graw2::g_rows = graw2::g_shown;
  }
  graw2::PointAtRows(ctx, base);
  graw2::PauseMenuFrame(ctx, base);
}

#endif
