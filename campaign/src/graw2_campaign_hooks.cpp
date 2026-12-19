// graw2_campaign.exe (Yeti_Final_Xenon.xex): hooks on recompiled functions.
//
// Rule (Stage A, 1:1): a hook may log or change how the host spends time, never what the game computes,
// unless it is a written-down fix that makes the PC match the console (with its switch and evidence).

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>

#include "../../src/graw2_shader_prep.h"
#include "generated/default/graw2_campaign_init.h"

REXCVAR_DEFINE_BOOL(graw2_log_heap_free, false, "GRAW2/Debug",
                    "Campaign: measure the heap free routine sub_824CCD40 (calls, time, length of the "
                    "size-sorted free list at heap+0x180) and log it every 2 s");

namespace {
struct HeapStats {
  uint64_t calls = 0, walk_sum = 0, walk_max = 0, ns = 0, list_len = 0;
};
std::map<uint32_t, HeapStats> g_heap_stats;
std::chrono::steady_clock::time_point g_heap_last;

// Length of the circular list whose head (Flink at +0) is at guest address head.
uint64_t ListLength(uint8_t* base, uint32_t head, uint64_t cap) {
  uint64_t n = 0;
  for (uint32_t node = REX_LOAD_U32(head); node && node != head && n < cap; node = REX_LOAD_U32(node)) {
    ++n;
  }
  return n;
}
}  // namespace

// sub_824CCD40: the game's heap free (r3 heap, r4 flags, r5 block). Blocks under 0xF000 units are put in
// the size-sorted free list at heap+0x180 by walking it from the smallest (loop at 0x824CCED8); during the
// simulator load this loop is 98% of the main thread (NOTES boot log 15). Logging only.
REX_HOOK_RAW(sub_824CCD40) {
  if (!REXCVAR_GET(graw2_log_heap_free)) {
    __imp__sub_824CCD40(ctx, base);
    return;
  }
  const uint32_t heap = ctx.r3.u32;
  const uint64_t len = ListLength(base, heap + 0x180, 4000000);
  const auto t0 = std::chrono::steady_clock::now();
  __imp__sub_824CCD40(ctx, base);
  const auto t1 = std::chrono::steady_clock::now();
  auto& s = g_heap_stats[heap];
  s.calls++;
  s.walk_sum += len;
  if (len > s.walk_max) s.walk_max = len;
  s.list_len = len;
  s.ns += uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count());
  if (t1 - g_heap_last >= std::chrono::seconds(2)) {
    g_heap_last = t1;
    for (auto& [h, st] : g_heap_stats) {
      if (!st.calls) continue;
      REXLOG_INFO("[graw2] heap {:08X} free: {} calls in 2 s, {:.1f} ms, free list now {} (avg {}, max {})",
                  h, st.calls, st.ns / 1e6, st.list_len, st.walk_sum / st.calls, st.walk_max);
      st = HeapStats{0, 0, 0, 0, st.list_len};
    }
  }
}

REXCVAR_DEFINE_BOOL(graw2_log_magma, false, "GRAW2/Debug",
                    "Campaign: log each MAGMA menu package the game opens (loader sub_826C4A80) with the "
                    "method tables of its reader and stream (research for new menu rows)");

// sub_826C4A80(loader r3, source r4): opens a MAGMA package, checks "MAGMA" + byte order + version and
// sets loader+28 (stream) and loader+32 (reader). Logging only.
REX_HOOK_RAW(sub_826C4A80) {
  const uint32_t loader = ctx.r3.u32, source = ctx.r4.u32;
  __imp__sub_826C4A80(ctx, base);
  if (!REXCVAR_GET(graw2_log_magma)) return;
  const uint32_t stream = REX_LOAD_U32(loader + 28), reader = REX_LOAD_U32(loader + 32);
  auto table = [&](uint32_t obj) {
    std::string s;
    if (!obj) return s;
    const uint32_t vt = REX_LOAD_U32(obj);
    s = fmt::format("vt {:08X}:", vt);
    for (uint32_t i = 0; i < 16; ++i) s += fmt::format(" {:08X}", REX_LOAD_U32(vt + i * 4));
    return s;
  };
  REXLOG_INFO("[graw2] magma open: loader {:08X} (vt {:08X}) source {:08X} result {} | stream {:08X} {} | "
              "reader {:08X} {}",
              loader, REX_LOAD_U32(loader), source, ctx.r3.s32, stream, table(stream), reader, table(reader));
}

// MAGMA read map (graw2_log_magma_page = page name): every read of that page's stream with its
// position, size, bytes and the deserializer that asked (research for adding menu rows).
REXCVAR_DEFINE_STRING(graw2_log_magma_page, "", "GRAW2/Debug",
                      "Campaign: log every read of this MAGMA page (e.g. Menus_SP_InGame): position, "
                      "size, bytes and caller");

REXCVAR_DEFINE_BOOL(graw2_pc_menu_rows, true, "GRAW2/PC",
                    "Campaign pause menu: add the rows PC settings (after Options) and Exit game (after "
                    "Quit game) to the page Menus_SP_InGame while the game reads it");

REXCVAR_DEFINE_BOOL(graw2_log_magma_pools, false, "GRAW2/Debug",
                    "Campaign: log each MAGMA pool reservation and, after the parse, the pools' use");

REXCVAR_DEFINE_INT32(graw2_pc_menu_pool_extra, 0, "GRAW2/Debug",
                     "Campaign pause-menu rows: added to each of the package's 58 pool sizes (test)");

namespace {
// Callers inside the MAGMA deserializer (Yeti_Final_Xenon, campaign), read from the logged read map.
constexpr uint32_t kRdHeaderCount = 0x826C684C;  // 58 u32 pool sizes at the start of a package
constexpr uint32_t kRdPageStart = 0x826C6DD0;    // u32 before each page (then the page key)
constexpr uint32_t kRdPageObjects = 0x826C3CFC;  // u32 number of objects in the page
constexpr uint32_t kRdObjectClass = 0x826C3D68;  // u32 class before each object (then its key)
constexpr uint32_t kRdKey = 0x826C1EE4;          // u32 key (page, object)
constexpr uint32_t kRdStateFrame = 0x826C46B4;   // u32 per state: frame of the appear animation
constexpr uint32_t kRdRectY = 0x826C2820;        // u16 y of a state's rectangle
constexpr uint32_t kRdTextLength = 0x826C52C4;   // u32 number of UTF-16 characters, then the characters
constexpr uint32_t kRdTextChar = 0x826F2928;     // u16 character
constexpr uint32_t kRdLinkFlag = 0x826C44AC;     // u8: 4 focus links (up, down, left, right), 1 = key follows
constexpr uint32_t kRdLinkKey = 0x826C44D0;      // u32 key of the linked row
constexpr uint32_t kRdRowEnd = 0x826C4514;       // last u32 of a list row

constexpr uint32_t kPagePause = 0x9318C61F;          // 6 rows
constexpr uint32_t kPagePauseSavepoint = 0x9516248B;  // 7 rows (with "Load from last savepoint")
constexpr uint32_t kRowOptions = 0x188FC220, kRowQuit = 0x8BCDF569;
}  // namespace

namespace graw2 {
// Keys of the added rows (not used by any object of the package).
constexpr uint32_t kRowPcSettings = 0x50435345, kRowExitGame = 0x45584954;
}  // namespace graw2

namespace {
struct Chunk {
  uint32_t caller;
  std::string bytes;
};

struct MagmaStream {
  uint32_t pos = 0;
  std::string head;  // first bytes: "MAGMA", byte order, version, u32 length + page name
  bool target = false;  // the logged page
  bool menu = false;    // Menus_SP_InGame, rows are added
  // Row adding state.
  bool next_key_is_page = false, next_key_is_object = false;
  uint32_t page = 0, object = 0;
  int link = -1;        // focus link slot being read in the current object
  int state = 0;        // state index in the current object
  int header_index = 0;  // pool size being read (0..57)
  bool want_exit_key = false;
  std::vector<Chunk> obj;      // reads of the current object (from its class)
  std::vector<Chunk> options;  // reads of the Options row of the current page
  uint32_t inject_after = 0;   // add a row before the next object: kRowOptions or kRowQuit
  std::string pending;         // bytes served before the stream's own
};
std::mutex g_magma_mutex;
std::map<uint32_t, MagmaStream> g_magma_streams;
std::vector<std::pair<uint32_t, uint32_t>> g_pool_reserve;  // pools reserved by the package being read

uint32_t Le32(const std::string& b) {
  return uint8_t(b[0]) | uint8_t(b[1]) << 8 | uint8_t(b[2]) << 16 | uint32_t(uint8_t(b[3])) << 24;
}
std::string Put32(uint32_t v) {
  return std::string{char(v), char(v >> 8), char(v >> 16), char(v >> 24)};
}
std::string Put16(uint16_t v) { return std::string{char(v), char(v >> 8)}; }

bool PauseHasSavepoint(uint32_t page) { return page == kPagePauseSavepoint; }

// Row slot (0 = top) and y of a row of the two pause pages, with the added rows. On screen (1280x720) a
// page y is y / 2 + 370; rows are 22 px high and the bottom bar starts near 675. Was: 6 rows from y 175
// and 7 from y 163, 60 apart (30 px). Now 8 rows from y 156, 56 apart, and 9 rows from y 140, 52 apart
// (the last row ends at about 666 px).
int RowSlot(uint32_t page, uint32_t key) {
  static const uint32_t kPlain[] = {0x0DA8F792, 0x2F431AA0, 0xE384BEBF, 0x70A57E81,
                                    kRowOptions, graw2::kRowPcSettings, kRowQuit, graw2::kRowExitGame};
  static const uint32_t kSave[] = {0x0DA8F792, 0x2F431AA0, 0xED61C6E1, 0xE384BEBF, 0x70A57E81,
                                   kRowOptions, graw2::kRowPcSettings, kRowQuit, graw2::kRowExitGame};
  const uint32_t* rows = PauseHasSavepoint(page) ? kSave : kPlain;
  const int n = PauseHasSavepoint(page) ? 9 : 8;
  for (int i = 0; i < n; ++i) {
    if (rows[i] == key) return i;
  }
  return -1;
}
uint16_t RowY(uint32_t page, int slot) {
  return PauseHasSavepoint(page) ? uint16_t(140 + slot * 52) : uint16_t(156 + slot * 56);
}

// A new list row (class u32 first) made from the reads of the Options row: other key, y, text, focus links, animation frames.
std::string MakeRow(const MagmaStream& s, uint32_t key, const std::u16string& text, uint32_t up,
                    uint32_t down) {
  std::string out;
  const int slot = RowSlot(s.page, key);
  bool key_done = false, links_done = false, in_text = false;
  int state = 0;
  for (const Chunk& c : s.options) {
    if (c.caller == kRdKey && !key_done) {
      out += Put32(key);
      key_done = true;
    } else if (c.caller == kRdStateFrame) {
      out += Put32(uint32_t(slot + 1 + 3 * state++));
    } else if (c.caller == kRdRectY) {
      out += Put16(RowY(s.page, slot));
    } else if (c.caller == kRdTextLength) {
      out += Put32(uint32_t(text.size()));
      for (char16_t ch : text) out += Put16(uint16_t(ch));
      in_text = true;
    } else if (c.caller == kRdTextChar && in_text) {
      // replaced above
    } else if (c.caller == kRdLinkFlag || c.caller == kRdLinkKey) {
      if (!links_done) {
        out += '\1' + Put32(up);
        out += down ? '\1' + Put32(down) : std::string(1, '\0');
        out += std::string(2, '\0');
        links_done = true;
      }
    } else {
      in_text = in_text && c.caller == kRdTextChar;
      out += c.bytes;
    }
  }
  return out;
}

// Called with the bytes of one read (already in guest memory at p) and the deserializer that asked.
// Changes them in place, and may queue bytes (s.pending) for the next reads.
void PatchMenuRead(MagmaStream& s, uint32_t caller, uint8_t* p, uint32_t n) {
  auto set32 = [&](uint32_t v) {
    if (n == 4) std::memcpy(p, Put32(v).data(), 4);
  };
  const uint32_t v = n == 4 ? Le32(std::string(reinterpret_cast<char*>(p), 4)) : n == 2 ? p[0] | p[1] << 8 : n ? p[0] : 0;
  const bool pause = s.page == kPagePause || s.page == kPagePauseSavepoint;
  switch (caller) {
    case kRdHeaderCount:
      // Pool sizes are exact (walks after the parse visit every reserved element). Each added list row
      // takes 1 element of pools 6 (row behaviour, 80 bytes), 27 (row, 112), 38 (16) and 2 of pool 36
      // (states, 16) and 3 of pool 11 (48); measured with graw2_log_magma_pools. 4 rows (2 per pause page).
      {
        static const std::map<int, uint32_t> kPerRow = {{6, 1}, {11, 3}, {27, 1}, {36, 2}, {38, 1}};
        const auto d = kPerRow.find(s.header_index);
        uint32_t add = d != kPerRow.end() ? d->second * 4 : 0;
        add += uint32_t(REXCVAR_GET(graw2_pc_menu_pool_extra));
        if (add) set32(v + add);
        ++s.header_index;
      }
      break;
    case kRdPageStart:
      s.next_key_is_page = true;
      break;
    case kRdObjectClass:
      s.next_key_is_object = true;
      s.link = -1;
      s.state = 0;
      break;
    case kRdKey:
      if (s.next_key_is_page) s.page = v, s.object = 0;
      if (s.next_key_is_object) s.object = v;
      s.next_key_is_page = s.next_key_is_object = false;
      break;
    case kRdPageObjects:
      if (pause) set32(v + 2);
      break;
    case kRdRectY:
      if (pause && n == 2 && RowSlot(s.page, s.object) >= 0) {
        const uint16_t y = RowY(s.page, RowSlot(s.page, s.object));
        p[0] = uint8_t(y), p[1] = uint8_t(y >> 8);
      }
      break;
    case kRdLinkFlag:
      ++s.link;
      if (pause && s.object == kRowQuit && s.link == 1 && n == 1 && p[0] == 0) {
        p[0] = 1;  // Quit game: down to Exit game
        s.pending += Put32(graw2::kRowExitGame);
      }
      break;
    case kRdLinkKey:
      if (pause && s.object == kRowOptions && s.link == 1 && v == kRowQuit) set32(graw2::kRowPcSettings);
      if (pause && s.object == kRowQuit && s.link == 0 && v == kRowOptions) set32(graw2::kRowPcSettings);
      break;
    case kRdRowEnd:
      if (pause && (s.object == kRowOptions || s.object == kRowQuit)) s.inject_after = s.object;
      break;
  }
}
}  // namespace

REXCVAR_DEFINE_BOOL(graw2_exit_armed, false, "GRAW2/PC",
                    "Set by the pause menu's Exit game while its popup is up (not a setting): the Quit "
                    "popup shows the exit message, and its Yes closes the game");
REXCVAR_DEFINE_DOUBLE(graw2_wide_aspect, 0.0, "GRAW 2",
                      "Test (PLAN 7.6): the campaign drawn Hor+ at this picture shape (e.g. 2.3704 for 21:9): wider "
                      "field of view, a wider render target (draw_resolution_scale_x_factor) and the picture shown at "
                      "that shape (present_display_aspect). 0 = the console's 16:9 picture")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);
REXCVAR_DEFINE_BOOL(graw2_wide_hud, true, "GRAW 2",
                    "With graw2_wide_aspect: the HUD and text at their own shape, the HUD's corners at the picture's "
                    "sides (false = stretched with the picture)")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);
REXCVAR_DEFINE_BOOL(graw2_exit_now, false, "GRAW2/PC",
                    "Set by Exit game > Yes (not a setting): the app closes");
REXCVAR_DEFINE_BOOL(graw2_open_pc_settings_now, false, "GRAW2/PC",
                    "Set by the pause menu's PC settings (not a setting): the app opens the PC SETTINGS pages "
                    "over the paused game");

REXCVAR_DEFINE_STRING(graw2_popup_title, "", "GRAW2/PC",
                      "Set by PC SETTINGS while its question is up (not a setting): the Quit popup's title (7 "
                      "characters at most, as WARNING)");
REXCVAR_DEFINE_STRING(graw2_popup_message, "", "GRAW2/PC",
                      "Set by PC SETTINGS while its question is up (not a setting): the Quit popup's message (105 "
                      "characters at most)");

REXCVAR_DEFINE_STRING(graw2_pc_x_label, "", "GRAW2/PC",
                      "Set while PC SETTINGS shows on the General options page (not a setting): the button bar's X "
                      "text (2223, Default settings) becomes this");

// sub_822F3F40(id): a text of the language file, as a new big-endian UTF-16 copy. While Exit game's popup is
// up, the Quit popup's message (3203) is ours (shorter, written over the copy); while a PC SETTINGS question
// is up (graw2_ai_pc_page.cpp), its title (3220, WARNING) and message are; while PC SETTINGS shows, the bar's X
// (2223) reads Apply.
REX_HOOK_RAW(sub_822F3F40) {
  const uint32_t id = ctx.r3.u32;
  __imp__sub_822F3F40(ctx, base);
  if (!ctx.r3.u32) return;
  const std::string& title = REXCVAR_GET(graw2_popup_title);
  const std::string& message = REXCVAR_GET(graw2_popup_message);
  const std::string& x_label = REXCVAR_GET(graw2_pc_x_label);
  std::u16string ours;
  if (id == 2223 && !x_label.empty()) ours.assign(x_label.begin(), x_label.end());  // the bar's X: Default settings
  if (id == 3220 && !title.empty()) ours.assign(title.begin(), title.end());
  if (id == 3203 && !message.empty()) ours.assign(message.begin(), message.end());  // ASCII texts
  if (!ours.empty()) {
    const uint32_t buf = ctx.r3.u32;
    uint32_t len = 0;
    while (REX_LOAD_U16(buf + len * 2) && len < 4096) ++len;
    if (ours.size() > len) ours.resize(len);
    for (uint32_t i = 0; i < ours.size(); ++i) REX_STORE_U16(buf + i * 2, uint16_t(ours[i]));
    REX_STORE_U16(buf + uint32_t(ours.size()) * 2, 0);
    return;
  }
  if (id != 3203 || !REXCVAR_GET(graw2_exit_armed)) return;
  static const char16_t kExit[] =
      u"You are about to exit to Windows. If you exit, you will lose your current progress.\nExit the game?";
  const char16_t* kText = kExit;
  const uint32_t buf = ctx.r3.u32;
  uint32_t len = 0;
  while (REX_LOAD_U16(buf + len * 2) && len < 4096) ++len;
  const uint32_t n = uint32_t(std::char_traits<char16_t>::length(kText));
  if (n > len) return;
  for (uint32_t i = 0; i <= n; ++i) REX_STORE_U16(buf + i * 2, uint16_t(kText[i]));
}

// sub_826C1D50(loader): header check, the first reads of a package's stream (loader+28).
REX_HOOK_RAW(sub_826C1D50) {
  if (!REXCVAR_GET(graw2_log_magma_page).empty() || REXCVAR_GET(graw2_pc_menu_rows)) {
    std::lock_guard<std::mutex> lock(g_magma_mutex);
    g_magma_streams[REX_LOAD_U32(ctx.r3.u32 + 28)] = MagmaStream{};
  }
  if (REXCVAR_GET(graw2_log_magma_pools)) {
    std::lock_guard<std::mutex> lock(g_magma_mutex);
    g_pool_reserve.clear();
  }
  __imp__sub_826C1D50(ctx, base);
}

// sub_82181430(stream r3, dst r4, n r5): the MAGMA stream read every reader method ends in. The readers
// ignore its result.
REX_HOOK_RAW(sub_82181430) {
  const uint32_t stream = ctx.r3.u32, dst = ctx.r4.u32, n = ctx.r5.u32;
  const uint32_t lr = uint32_t(ctx.lr), sp = ctx.r1.u32;
  const std::string& want = REXCVAR_GET(graw2_log_magma_page);
  const bool rows = REXCVAR_GET(graw2_pc_menu_rows);
  if (want.empty() && !rows) {
    __imp__sub_82181430(ctx, base);
    return;
  }
  std::unique_lock<std::mutex> lock(g_magma_mutex);
  auto it = g_magma_streams.find(stream);
  if (it == g_magma_streams.end()) {
    lock.unlock();
    __imp__sub_82181430(ctx, base);
    return;
  }
  MagmaStream& s = it->second;
  // The deserializer that asked: the reader method's caller (saved LR in the reader's caller frame).
  const uint32_t caller = REX_LOAD_U32(REX_LOAD_U32(sp) - 8);
  if (s.menu && caller == kRdObjectClass && s.inject_after && s.pending.empty()) {
    // The row just read was Options or Quit game: the next object is a new row (class 3).
    if (s.inject_after == kRowOptions) {
      s.pending = MakeRow(s, graw2::kRowPcSettings, u"PC settings", kRowOptions, kRowQuit);
    } else {
      s.pending = MakeRow(s, graw2::kRowExitGame, u"Exit game", kRowQuit, 0);
    }
    s.inject_after = 0;
  }
  uint8_t* p = base + dst;
  uint32_t served = 0;
  if (s.menu && !s.pending.empty()) {
    served = std::min<uint32_t>(n, uint32_t(s.pending.size()));
    std::memcpy(p, s.pending.data(), served);
    s.pending.erase(0, served);
  }
  if (served < n) {
    ctx.r4.u64 = dst + served;
    ctx.r5.u64 = n - served;
    lock.unlock();  // the stream may block on the file
    __imp__sub_82181430(ctx, base);
    lock.lock();
  }
  ctx.r3.u64 = n;
  if (s.head.size() < 64) s.head.append(reinterpret_cast<const char*>(p), std::min<uint32_t>(n, 64));
  if (!s.target && !want.empty() && s.head.size() >= 18 && s.head.find(want) != std::string::npos) {
    s.target = true;
    REXLOG_INFO("[graw2] magma page {} found in stream {:08X} at {}", want, stream, s.pos);
  }
  if (!s.menu && rows && s.head.size() >= 33 && s.head.find("Menus_SP_InGame") != std::string::npos) {
    s.menu = true;
    REXLOG_INFO("[graw2] pause menu package: adding PC settings and Exit game");
  }
  if (s.menu) {
    PatchMenuRead(s, caller, p, n);
    if (caller == kRdObjectClass) s.obj.clear();
    s.obj.push_back(Chunk{caller, std::string(reinterpret_cast<char*>(p), n)});
    if (caller == kRdRowEnd && s.object == kRowOptions) s.options = s.obj;  // the template of new rows
  }
  if (s.target) {
    std::string hex;
    for (uint32_t i = 0; i < std::min<uint32_t>(n, 48); ++i) hex += fmt::format("{:02x}", p[i]);
    REXLOG_INFO("[mg] {:6} {:4} {}{} lr {:08X} caller {:08X}", s.pos, n, hex, served ? " (added)" : "", lr,
                caller);
  }
  s.pos += n;
}

// Pool research for the added rows (graw2_log_magma_pools): the 58 pool sizes at the start of a package go
// to sub_826D1BF0(pool r3, count r4), which adds a chunk {start, cur, used, count} (16 bytes) to the pool's
// chunk list (pool+4 .. pool+8); element size at pool+20. sub_826F75D8 walks the loaded objects after the
// parse: there each pool's last chunk shows how much the package used.
REX_HOOK_RAW(sub_826D1BF0) {
  if (REXCVAR_GET(graw2_log_magma_pools)) {
    std::lock_guard<std::mutex> lock(g_magma_mutex);
    g_pool_reserve.emplace_back(ctx.r3.u32, ctx.r4.u32);
  }
  __imp__sub_826D1BF0(ctx, base);
}
REX_HOOK_RAW(sub_826F75D8) {
  if (REXCVAR_GET(graw2_log_magma_pools)) {
    std::lock_guard<std::mutex> lock(g_magma_mutex);
    std::string line;
    for (size_t i = 0; i < g_pool_reserve.size(); ++i) {
      const uint32_t pool = g_pool_reserve[i].first;
      const uint32_t b = REX_LOAD_U32(pool + 4), e = REX_LOAD_U32(pool + 8), size = REX_LOAD_U32(pool + 20);
      if (b == 0 || e <= b) continue;
      const uint32_t c = e - 16;
      line += fmt::format(" [{} {:08X} n{} sz{} chunk {:08X} {:08X} {:08X} {}]", i, pool, g_pool_reserve[i].second,
                          size, REX_LOAD_U32(c), REX_LOAD_U32(c + 4), REX_LOAD_U32(c + 8), REX_LOAD_U32(c + 12));
    }
    REXLOG_INFO("[graw2] magma pools after parse:{}", line);
  }
  __imp__sub_826F75D8(ctx, base);
}

// --- The game's shader creation ------------------------------------------------------------------------
// Every shader container the game creates a shader from (its files' shaders and the ones it compiles from
// HLSL) passes D3D's create function, sub_824F0030 (container in r4; found by the code that tests the container
// magic 0x102A1100/0x102A1101, same function in both programs). The hook hands the microcode to
// graw2::OnShaderCreated (graw2_prepare_created_shaders). The original always runs unchanged.
namespace {
void ShaderContainerCreated(uint32_t c, uint8_t* base) {
  if (c < 0x10000 || c >= 0xE0000000u) return;
  const uint32_t magic = REX_LOAD_U32(c);
  if ((magic & 0xFFFFFFFEu) != 0x102A1100u) return;
  const uint32_t vsize = REX_LOAD_U32(c + 4), so = REX_LOAD_U32(c + 24);
  if (so < 0x24 || so >= vsize || vsize > 0x100000) return;
  const uint32_t po = REX_LOAD_U32(c + so), size = REX_LOAD_U32(c + so + 4);
  if (!size || size % 4 || size > 0x100000) return;
  std::vector<uint8_t> ucode(size);
  for (uint32_t k = 0; k < size; ++k) ucode[k] = REX_LOAD_U8(c + vsize + po + k);
  graw2::OnShaderCreated((magic & 1) ? 0u : 1u, ucode.data(), ucode.size());  // store bit: 0 vertex
}
}  // namespace

REX_HOOK_RAW(sub_824F0030) {
  ShaderContainerCreated(ctx.r4.u32, base);
  __imp__sub_824F0030(ctx, base);
}

// Debug (PLAN 7.3, the raw mouse camera): sub_8233D4F0(control, f1 = stick value) sets a stick control (its value
// after the dead zone at +16). With graw2_debug_stick_watch_file set, the first control that gets |value| > 0.3
// has its +16 written to that file as "ADDR:4:rw"; the SDK's debug_watch_guest_file (the same file) then logs every
// read and write of it, which leads to what turns the camera. Off by default; changes nothing else.
REXCVAR_DEFINE_STRING(graw2_debug_stick_watch_file, "", "GRAW2/Debug",
                      "Testing: file for the first moved stick control's value address (see debug_watch_guest_file)");
REX_HOOK_RAW(sub_8233D4F0) {
  const uint32_t control = ctx.r3.u32;
  const float v = float(ctx.f1.f64);
  __imp__sub_8233D4F0(ctx, base);
  static bool done = false;
  std::string file = REXCVAR_GET(graw2_debug_stick_watch_file);
  file.erase(std::remove(file.begin(), file.end(), '"'), file.end());  // a quoted command-line path
  if (done || file.empty() || std::fabs(v) < 0.3f || std::fabs(v) > 0.95f) return;  // a half-moved stick, not a button
  done = true;
  if (FILE* f = std::fopen(file.c_str(), "w")) {
    std::fprintf(f, "%08X:4:rw\n", control + 16);
    std::fclose(f);
  }
  REXLOG_INFO("graw2 debug: stick control {:08X} value {} -> watch {:08X}", control, v, control + 16);
}
