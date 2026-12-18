// graw2_campaign.exe (Yeti_Final_Xenon.xex): hooks on recompiled functions.
//
// Rule (Stage A, 1:1): a hook may log or change how the host spends time, never what the game computes,
// unless it is a written-down fix that makes the PC match the console (with its switch and evidence).

#include <chrono>
#include <cstdint>
#include <map>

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
