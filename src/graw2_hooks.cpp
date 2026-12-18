// graw2.exe (default.xex, Red Storm front end): hooks on recompiled functions.
//
// Rule (Stage A, 1:1): a hook may log or change how the host spends time, never what the game computes,
// unless it is a written-down fix that makes the PC match the console (with its switch and evidence).

#include <cstdint>
#include <string>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>

#include "generated/default/graw2_init.h"

REXCVAR_DEFINE_BOOL(graw2_log_magma_front, false, "GRAW2/Debug",
                    "Front end: log each MAGMA menu package the game opens (loader sub_827AC0E8) with the "
                    "method tables of its reader and stream (research for new menu rows)");

// sub_827AC0E8(loader r3, source r4): the front end's copy of the MAGMA package open (campaign:
// sub_826C4A80): checks "MAGMA" + byte order + version, sets loader+28 (stream) and +32 (reader).
REX_HOOK_RAW(sub_827AC0E8) {
  const uint32_t loader = ctx.r3.u32, source = ctx.r4.u32;
  __imp__sub_827AC0E8(ctx, base);
  if (!REXCVAR_GET(graw2_log_magma_front)) return;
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
