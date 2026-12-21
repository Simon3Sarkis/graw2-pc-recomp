// graw2 - real frames above 60: the "Unlocked" frame rate and late frames (both programs; NOTES 44).
//
// Both programs link the same D3D. Its swap interrupt (campaign sub_825A0BE0, front end sub_822C5C78) gets
// r3 = front buffer address | interval << 8 (bits 8-11) | late threshold in percent (bits 0-7). It shows the frame
// at vblank "last swap + interval"; a frame that comes later than that is shown at once only when no more than
// threshold percent of the current refresh has passed, else it waits for the next vblank. So with the game's
// threshold a frame of 7.5 ms at 144 Hz takes two refreshes (72 FPS), and one of 18 ms at 60 Hz takes 33 ms.
//
// - frame_rate_unlocked (SDK; PC SETTINGS > Frame rate > Unlocked): the interval is 0, D3D's own "immediate". The
//   vblank keeps ticking at the display's rate, so nothing that counts vblanks speeds up (vsync = false would tick
//   at 1000 Hz). The front end's menus keep one refresh per frame; only its matches run free.
// - graw2_late_frame_at_once: the threshold is 255, so a late frame doesn't wait for another vblank. No tearing: the
//   port shows whole pictures (the console would have torn, which is why the game set a threshold).
//
// Game speed: the campaign's step is the time base itself (sub_8232B960: mftb difference / frequency, no rounding,
// no lower limit). The front end's engine steps by GetTickCount (sub_825D75D8: whole milliseconds): right speed on
// average, but steps of 6 and 7 ms at 144; graw2_fine_match_clock gives it the exact step above 60 FPS.

#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>

#include <rex/chrono/clock.h>
#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ui/flags.h>

#if defined(GRAW2_FRONT_END)
#include "generated/default/graw2_init.h"
#define GRAW2_SWAP_INTERRUPT sub_822C5C78
#define GRAW2_SWAP_INTERRUPT_IMP __imp__sub_822C5C78
#else
#include "generated/default/graw2_campaign_init.h"
#define GRAW2_SWAP_INTERRUPT sub_825A0BE0
#define GRAW2_SWAP_INTERRUPT_IMP __imp__sub_825A0BE0
#endif

REXCVAR_DEFINE_BOOL(graw2_late_frame_at_once, true, "GRAW 2",
                    "A frame that misses its vblank is shown at once instead of waiting for the next one (off = as "
                    "on the console: a frame a little too slow takes two refreshes)");
REXCVAR_DEFINE_BOOL(graw2_log_swap_interval, false, "GRAW2/Debug",
                    "Log the swap interval and threshold the game asks for, each time they change");

#if defined(GRAW2_FRONT_END)
namespace graw2 {
#if defined(GRAW2_FRONT_END)
void PointAtRows(PPCContext& ctx, uint8_t* base);  // graw2_menu_point.cpp
#endif
// The front end's state manager ("IkeStateMgr", pointer at 0x82A8DD54): the top byte of +436 is the game state. 6 is
// the only state its own frame limiter (frameCapOn, off) works in (sub_821D2B70, asked by the frame function
// sub_821CF890): taken as "in a match". Not seen in a run yet.
bool InMatch(uint8_t* base) {
  const uint32_t mgr = REX_LOAD_U32(0x82A8DD54u);
  return mgr >= 0x10000u && mgr < 0xE0000000u && REX_LOAD_U8(mgr + 436) == 6;
}
}  // namespace graw2
#endif

REX_HOOK_RAW(GRAW2_SWAP_INTERRUPT) {
  const uint32_t asked = ctx.r3.u32;
  if (REXCVAR_GET(graw2_log_swap_interval)) {
    static std::atomic<uint32_t> last{~0u};
    if (last.exchange(asked & 0xFFFu) != (asked & 0xFFFu)) {
      REXLOG_INFO("graw2: the game asks for swap interval {}, late threshold {}%", (asked >> 8) & 15, asked & 255);
    }
  }
  uint32_t r3 = asked;
  if (REXCVAR_GET(frame_rate_unlocked)) {
#if defined(GRAW2_FRONT_END)
    const uint32_t interval = graw2::InMatch(base) ? 0 : 1;
#else
    const uint32_t interval = 0;
#endif
    r3 = (r3 & ~0xF00u) | (interval << 8);
  }
  if (REXCVAR_GET(graw2_late_frame_at_once)) r3 |= 0xFFu;
  ctx.r3.u64 = r3;
  GRAW2_SWAP_INTERRUPT_IMP(ctx, base);
}

#if defined(GRAW2_FRONT_END)
REXCVAR_DEFINE_BOOL(graw2_fine_match_clock, true, "GRAW 2",
                    "Above 60 FPS: the multiplayer engine's time step is the exact time since the last frame instead "
                    "of whole milliseconds (off = as the console's code). 60 FPS and below: always as the console");

// sub_825D75D8(clock): once a frame for each of the engine's three clocks (sub_8249A210). +4 step in ms, +28 step in
// seconds, +40 speed, +44 paused, +45 limit the step to 100 ms, +46 fixed step. Only +28 is made finer; the totals
// stay the game's.
REX_HOOK_RAW(sub_825D75D8) {
  const uint32_t clock = ctx.r3.u32;
  __imp__sub_825D75D8(ctx, base);
  graw2::PointAtRows(ctx, base);  // the menu's rows of the last frame and the mouse (graw2_menu_point.cpp)

  struct Last {
    uint32_t clock = 0;
    uint64_t tick = 0;
  };
  static Last lasts[4];  // the game thread only
  Last* last = nullptr;
  for (auto& l : lasts) {
    if (l.clock == clock || !l.clock) {
      last = &l;
      break;
    }
  }
  if (!last) return;
  const uint64_t now = rex::chrono::Clock::QueryGuestTickCount();
  const uint64_t before = last->clock ? last->tick : 0;
  last->clock = clock;
  last->tick = now;
  if (!before || !REXCVAR_GET(graw2_fine_match_clock)) return;
  if (!REXCVAR_GET(frame_rate_unlocked) && REXCVAR_GET(video_mode_refresh_rate) < 61.0) return;
  if (REX_LOAD_U8(clock + 44) || REX_LOAD_U8(clock + 46)) return;  // paused, fixed step
  const float speed = std::bit_cast<float>(REX_LOAD_U32(clock + 40));
  const double exact =
      double(now - before) / double(rex::chrono::Clock::guest_tick_frequency()) * double(speed);
  const double game = double(REX_LOAD_U32(clock + 4)) * 0.001;
  // The two agree to the millisecond's rounding; anything else (a limited step, a loaded clock) stays the game's.
  if (std::abs(exact - game) > 0.0021) return;
  REX_STORE_U32(clock + 28, std::bit_cast<uint32_t>(float(exact)));
}
#endif
