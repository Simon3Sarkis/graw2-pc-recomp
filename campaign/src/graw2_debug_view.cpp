// graw2 - testing only: leave out one step of the renderer's drawing of a view, to find out what draws something seen on the
// picture. The steps are the calls of sub_82360420 (a view) and sub_8235FDD0 (its world); in the order they are numbered.
// `set graw2_debug_skip_view <step>` in an input script on a paused picture, then `snap`: what is gone was drawn there.

#include <cstdint>

#include <rex/cvar.h>
#include <rex/hook.h>

#include "generated/default/graw2_campaign_init.h"

REXCVAR_DEFINE_INT32(graw2_debug_skip_view, -1, "GRAW2/Debug",
                     "Testing: leave out this step of drawing a view (graw2_debug_view.cpp); -1 = none");

namespace {
bool Skip(int32_t step) { return REXCVAR_GET(graw2_debug_skip_view) == step; }
}  // namespace

// A step, or `n` steps told apart by the list in r4.
#define GRAW2_STEP(fn, step)               \
  REX_HOOK_RAW(fn) {                       \
    if (Skip(step)) return;                \
    __imp__##fn(ctx, base);                \
  }
#define GRAW2_STEPS(fn, step)              \
  REX_HOOK_RAW(fn) {                       \
    if (Skip((step) + int32_t(ctx.r4.u32 & 7))) return; \
    __imp__##fn(ctx, base);                \
  }

GRAW2_STEPS(sub_8235CE20, 0)   // 0-7: lists 0, 1, 3, 4, 5
GRAW2_STEPS(sub_823DCB10, 8)   // 8-15: the plain 2D shapes, lists 0-7
GRAW2_STEP(sub_8235F418, 16)
GRAW2_STEP(sub_8235F640, 17)
GRAW2_STEP(sub_82352F40, 18)
GRAW2_STEP(sub_823CE978, 19)
GRAW2_STEP(sub_823CF368, 20)
GRAW2_STEP(sub_8235F860, 21)
GRAW2_STEP(sub_8235FA88, 22)
GRAW2_STEP(sub_8234F360, 23)
GRAW2_STEP(sub_823D5FA8, 24)
GRAW2_STEP(sub_8234FDC0, 25)
GRAW2_STEP(sub_823D3B40, 26)
GRAW2_STEP(sub_8234E618, 27)
GRAW2_STEP(sub_8234E588, 28)
GRAW2_STEP(sub_823480E0, 29)
