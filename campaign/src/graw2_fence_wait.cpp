// The game thread's wait for the GPU, both programs: a short sleep in place of a spin (as Forza 3, SDK-FIXES
// 2026-12-21 17:55).
//
// D3D's wait for a fence (campaign sub_825A6420, front end sub_822CA8C8, and five more callers) compares the fence with
// the GPU's write-back and calls this check until it has passed: 32 db16cyc yields (nothing on a PC), the 5 s time-out,
// 1 = keep waiting. The thread runs flat out meanwhile: half of the game thread's time in mission 4 (NOTES 37).
#include <chrono>
#include <cstdint>
#include <thread>

#include <rex/cvar.h>
#include <rex/hook.h>

#if defined(GRAW2_FRONT_END)
#include "generated/default/graw2_init.h"
#else
#include "generated/default/graw2_campaign_init.h"
#endif

namespace {
#if defined(_WIN32)
constexpr int32_t kWaitDefault = 0;  // Windows can end a short sleep a millisecond late: not measured yet
#else
constexpr int32_t kWaitDefault = 100;  // Steam Deck, mission 1: 15.0 W -> 12.2 W at the same 34 FPS, twice (NOTES 47)
#endif
}  // namespace

REXCVAR_DEFINE_INT32(graw2_fence_wait_us, kWaitDefault, "GRAW 2",
                     "Microseconds the game thread sleeps each time the GPU hasn't reached the point it waits for "
                     "(0 = it spins, as on the console). Saves power; the sleep can end late, so measure frame times")
    .range(0, 1000);

namespace {
void AfterCheck(uint32_t keep_waiting) {
  const int32_t us = REXCVAR_GET(graw2_fence_wait_us);
  if (us > 0 && keep_waiting) std::this_thread::sleep_for(std::chrono::microseconds(us));
}
}  // namespace

#if defined(GRAW2_FRONT_END)
REX_HOOK_RAW(sub_822B8160) {
  __imp__sub_822B8160(ctx, base);
  AfterCheck(ctx.r3.u32);
}
#else
REX_HOOK_RAW(sub_8258FF50) {
  __imp__sub_8258FF50(ctx, base);
  AfterCheck(ctx.r3.u32);
}
#endif
