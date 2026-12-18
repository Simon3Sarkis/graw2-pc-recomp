// graw2 - hooks in the campaign's AI DLL (AI_X360_F.xex: campaign rules, menus, saves).
//
// graw2_test_all_missions (testing only, default off): every Quick mission is unlocked, so scripted
// tours (shader recording, frame-rate and picture checks) can reach any of the 12 missions without
// playing the campaign through. sub_880950B8(mission) is the game's "is this mission unlocked" test
// (the Missions list calls it per row: "[Menu] QM is unlocked : / QM is locked :"); it reads the
// profile's progress, and a global level (1: missions 1-5, 2: 1-11, 3: all) that looks like the
// game's own map cheat ("[MENU] Map Cheat"). With the switch on it answers yes for every mission.

#include "../generated/ai/graw2_campaign_init.h"

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>

REXCVAR_DEFINE_BOOL(graw2_test_all_missions, false, "GRAW 2",
                    "Testing: every Quick mission is unlocked (scripted tours of all missions)");

REX_HOOK_RAW(sub_880950B8) {
  if (REXCVAR_GET(graw2_test_all_missions)) {
    ctx.r3.u64 = 1;
    return;
  }
  __imp__sub_880950B8(ctx, base);
}
