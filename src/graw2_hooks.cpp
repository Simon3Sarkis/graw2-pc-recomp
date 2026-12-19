// graw2.exe (default.xex, Red Storm front end): hooks on recompiled functions.
//
// Rule (Stage A, 1:1): a hook may log or change how the host spends time, never what the game computes,
// unless it is a written-down fix that makes the PC match the console (with its switch and evidence).

#include <cstdint>
#include <string>
#include <vector>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>

#include "graw2_shader_prep.h"
#include "generated/default/graw2_init.h"

REXCVAR_DEFINE_BOOL(graw2_log_magma_front, false, "GRAW2/Debug",
                    "Front end: log each MAGMA menu package the game opens (loader sub_827AC0E8) with the "
                    "method tables of its reader and stream (research for new menu rows)");

namespace graw2 {
void SetPerfOverlayFrontEnd(bool front_end);  // graw2_perf_overlay.cpp
}
// The front end's screens are its MAGMA menus (the performance overlay's HUD areas).
static const bool g_perf_overlay_front_end = (graw2::SetPerfOverlayFrontEnd(true), true);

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

// --- The game's shader creation ------------------------------------------------------------------------
// Every shader container the game creates a shader from (its files' shaders and the ones it compiles from
// HLSL) passes D3D's create function, sub_822EE998 (container in r4; found by the code that tests the container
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

REX_HOOK_RAW(sub_822EE998) {
  ShaderContainerCreated(ctx.r4.u32, base);
  __imp__sub_822EE998(ctx, base);
}

// --- Menu list rows (research for PC SETTINGS / EXIT GAME rows) ------------------------------------------
// sub_823E5758(list r3, row r4, column r5, text r6): sets one row's text in a MAGMA list (same function as
// GRAW 1's sub_822D1758, matched exactly by GRAW/tools/match_funcs.py). The text is a UTF-16BE C string.
REXCVAR_DEFINE_BOOL(graw2_log_menu_rows, false, "GRAW2/Debug",
                    "Front end: log every list row text the game sets (caller, list, row, text)");

REX_HOOK_RAW(sub_823E5758) {
  if (REXCVAR_GET(graw2_log_menu_rows)) {
    const uint32_t list = ctx.r3.u32, row = ctx.r4.u32, column = ctx.r5.u32, text = ctx.r6.u32;
    std::string s;
    for (uint32_t i = 0; text && i < 80; ++i) {
      const uint16_t c = REX_LOAD_U16(text + i * 2);
      if (!c) break;
      s += c < 0x80 ? char(c) : '?';
    }
    REXLOG_INFO("[graw2] row text: caller {:08X} list {:08X} row {} col {} '{}'", uint32_t(ctx.lr), list, row,
                column, s);
  }
  __imp__sub_823E5758(ctx, base);
}
