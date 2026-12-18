// graw2_campaign.exe (Yeti_Final_Xenon.xex): hooks on recompiled functions.
//
// Rule (Stage A, 1:1): a hook may log or change how the host spends time, never what the game computes,
// unless it is a written-down fix that makes the PC match the console (with its switch and evidence).

#include <chrono>
#include <cstdint>
#include <algorithm>
#include <map>
#include <mutex>
#include <string>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>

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

namespace {
struct MagmaStream {
  uint32_t pos = 0;
  std::string head;  // first bytes: "MAGMA", byte order, version, u32 length + page name
  bool target = false;
};
std::mutex g_magma_mutex;
std::map<uint32_t, MagmaStream> g_magma_streams;
}  // namespace

// sub_826C1D50(loader): header check, the first reads of a package's stream (loader+28).
REX_HOOK_RAW(sub_826C1D50) {
  if (!REXCVAR_GET(graw2_log_magma_page).empty()) {
    std::lock_guard<std::mutex> lock(g_magma_mutex);
    g_magma_streams[REX_LOAD_U32(ctx.r3.u32 + 28)] = MagmaStream{};
  }
  __imp__sub_826C1D50(ctx, base);
}

// sub_82181430(stream r3, dst r4, n r5): the MAGMA stream read every reader method ends in.
REX_HOOK_RAW(sub_82181430) {
  const uint32_t stream = ctx.r3.u32, dst = ctx.r4.u32, n = ctx.r5.u32;
  const uint32_t lr = uint32_t(ctx.lr), sp = ctx.r1.u32;
  __imp__sub_82181430(ctx, base);
  const std::string& want = REXCVAR_GET(graw2_log_magma_page);
  if (want.empty()) return;
  std::lock_guard<std::mutex> lock(g_magma_mutex);
  auto it = g_magma_streams.find(stream);
  if (it == g_magma_streams.end()) return;
  MagmaStream& s = it->second;
  const uint8_t* p = base + dst;
  if (s.head.size() < 64) s.head.append(reinterpret_cast<const char*>(p), std::min<uint32_t>(n, 64));
  if (!s.target && s.head.size() >= 18 && s.head.find(want) != std::string::npos) {
    s.target = true;
    REXLOG_INFO("[graw2] magma page {} found in stream {:08X} at {}", want, stream, s.pos);
  }
  if (s.target) {
    std::string hex;
    for (uint32_t i = 0; i < std::min<uint32_t>(n, 48); ++i) hex += fmt::format("{:02x}", p[i]);
    const uint32_t caller = REX_LOAD_U32(REX_LOAD_U32(sp) - 8);
    REXLOG_INFO("[mg] {:6} {:4} {} lr {:08X} caller {:08X}", s.pos, n, hex, lr, caller);
  }
  s.pos += n;
}
