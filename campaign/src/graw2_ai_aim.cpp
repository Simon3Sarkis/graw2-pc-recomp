// graw2_campaign's AI DLL: direct mouse aim. The mouse turns the camera by an exact angle per count instead of
// moving an imitated right stick. The same camera as GRAW's (its NOTES 58), compiled here instead of a script.
//
// sub_88241820(camera, angle, length) turns the player's camera once per game frame; its caller gives it the right
// stick as sub_8824D9C8 took it from the pad (nothing while the "stick off" flag is set):
//
//   sub_88242888          in aim mode the camera follows the crosshair the stick has moved (a spring)
//   sub_882431E8          response curve, zoom, smoothing: rad/s
//   sub_88243588(x, -y)   in aim mode the stick moves the crosshair and x, y become 0
//   yaw = (pull yaw - ...) - x * dt, a gunner's limits; under 0.001 rad it is skipped (kept at + 1316 either way)
//   pitch = pull pitch - ... + y * dt, clamped to the stance's limits
//
// The aim assist's pull is an angle, so the mouse goes in there, for this call only: no frame time is needed, and the
// limits, the clamps and everything that reads the camera stay the game's. While the mouse is the one aiming:
// - aim mode turns the camera itself, with the crosshair in the middle (the spring is a stick's way of aiming);
// - the assist's own pull is left out (graw2_mouse_aim_assist brings it back);
// - a turn the camera skipped as too small is given again with the next frame's.
// Moving the right stick gives all of it back to the stick.
//
// Above 60 FPS the 0.001 rad test also swallows the stick's slow turns (at 240 FPS everything under 0.24 rad/s):
// graw2_high_fps_slow_turns keeps them, down to what the console turned at 60.

#include "../generated/ai/graw2_campaign_init.h"

#include <cmath>
#include <cstring>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/input/mnk/mnk_input_driver.h>
#include <rex/logging.h>

namespace {

// The camera's fields (at *(camera + 4)).
constexpr uint32_t kPullYaw = 1172, kPullPitch = 1176, kLastYaw = 1316, kAimMode = 1408, kStickOff = 1409,
                   kReturning = 1556;
constexpr uint32_t kSmallestTurn = 0x88016004;  // the constant of the "next to nothing" test
constexpr double kRadians = 3.14159265358979323846 / 180.0;

struct State {
  bool in_turn = false;  // inside sub_88241820
  bool mouse = false;    // the mouse is the one aiming
  double yaw = 0.0, pitch = 0.0;  // still to turn: right / down positive
  double stick_rate = 0.0;        // the stick's turn, rad/s
};
State g;  // the camera runs on one thread

float LoadF(uint8_t* base, uint32_t a) {
  const uint32_t bits = REX_LOAD_U32(a);
  float v;
  std::memcpy(&v, &bits, 4);
  return v;
}

void StoreF(uint8_t* base, uint32_t a, float v) {
  uint32_t bits;
  std::memcpy(&bits, &v, 4);
  REX_STORE_U32(a, bits);
}

}  // namespace

static uint32_t g_turns = 0;  // calls of the player's turn, for LogCameraState

REX_HOOK_RAW(sub_88241820) {
  ++g_turns;
  const uint32_t cam = REX_LOAD_U32(ctx.r3.u32 + 4);
  const double length = ctx.f2.f64;
  // While the game takes the stick away (kStickOff) the mouse stays with the pad emulation: the tactical map's
  // cursor and the like.
  const bool free = REX_LOAD_U8(cam + kStickOff) == 0;
  if (REXCVAR_QUERY(bool, graw2_mouse_aim) && free) {
    float dx = 0.0f, dy = 0.0f;
    rex::input::mnk::TakeMouseLookDirect(&dx, &dy);
    if (dx != 0.0f || dy != 0.0f) {
      if (!g.mouse) g.yaw = g.pitch = 0.0;
      g.mouse = true;
      const double per_count = REXCVAR_QUERY(double, graw2_mouse_degrees) * REXCVAR_QUERY(double, mnk_sensitivity) *
                               kRadians *
                               (REX_LOAD_U8(cam + kAimMode) ? REXCVAR_QUERY(double, graw2_mouse_aim_ratio) : 1.0);
      g.yaw += dx * per_count;
      g.pitch += dy * per_count;
    } else if (length > 0.0) {  // the stick, already past its dead zone
      if (g.mouse) g.yaw = g.pitch = 0.0;
      g.mouse = false;
    }
  } else {
    g.mouse = false;
    g.yaw = g.pitch = 0.0;
  }

  const uint32_t pull_yaw = REX_LOAD_U32(cam + kPullYaw), pull_pitch = REX_LOAD_U32(cam + kPullPitch);
  const uint8_t aim_mode = REX_LOAD_U8(cam + kAimMode);
  const double yaw = g.yaw, pitch = g.pitch;
  if (g.mouse) {
    REX_STORE_U8(cam + kAimMode, 0);
    // The camera swinging back to a set view ends when the player looks around; the stick does it by its length.
    if (yaw != 0.0 || pitch != 0.0) REX_STORE_U8(cam + kReturning, 0);
  }
  g.stick_rate = 0.0;
  g.in_turn = true;
  __imp__sub_88241820(ctx, base);
  g.in_turn = false;
  REX_STORE_U32(cam + kPullYaw, pull_yaw);
  REX_STORE_U32(cam + kPullPitch, pull_pitch);
  if (g.mouse) REX_STORE_U8(cam + kAimMode, aim_mode);

  // Skipped as too small? Then it waits for the next frame.
  const double smallest = LoadF(base, kSmallestTurn), turned = LoadF(base, cam + kLastYaw);
  const bool skipped = std::abs(turned) <= smallest;
  const bool keep = g.mouse ? yaw != 0.0
                            : free && REXCVAR_QUERY(bool, graw2_high_fps_slow_turns) &&
                                  std::abs(g.stick_rate) >= smallest * 60.0;
  g.yaw = skipped && keep ? -turned : 0.0;
  g.pitch = 0.0;
  if (g.mouse && (yaw != 0.0 || pitch != 0.0) && REXCVAR_QUERY(bool, graw2_log_mouse_aim)) {
    REXLOG_INFO("[graw2] mouse aim: right {:.5f} down {:.5f} rad, turned {:.5f}{}, aim mode {}", yaw, pitch, -turned,
                skipped ? " (kept)" : "", aim_mode);
  }
}

// The last step before the turn is added up: what the camera still gets from the stick, and the mouse's angle.
REX_HOOK_RAW(sub_88243588) {
  const uint32_t cam = REX_LOAD_U32(ctx.r3.u32 + 4);
  __imp__sub_88243588(ctx, base);
  if (!g.in_turn) return;
  g.stick_rate = ctx.f1.f64;
  const bool own_pull = !g.mouse || REXCVAR_QUERY(bool, graw2_mouse_aim_assist);
  if (g.mouse || g.yaw != 0.0) {
    StoreF(base, cam + kPullYaw, float((own_pull ? LoadF(base, cam + kPullYaw) : 0.0f) - g.yaw));
    StoreF(base, cam + kPullPitch, float((own_pull ? LoadF(base, cam + kPullPitch) : 0.0f) - g.pitch));
  }
}

namespace graw2 {

// Tests (tools/aim_check.py): the camera's matrix after each update, for the angle really turned.
void LogAim(uint8_t* base, uint32_t camera) {
  if (!REXCVAR_QUERY(bool, graw2_log_mouse_aim)) return;
  static bool told = false;
  if (!told) {
    told = true;
    REXLOG_INFO("[graw2] the engine's next-to-nothing test: {:08X}, smallest turn {:.6f}",
                REX_LOAD_U32(REX_LOAD_U32(0x885B9DAC) + 0x88 * 4), LoadF(base, kSmallestTurn));
  }
  float m[12];
  for (uint32_t i = 0; i < 12; ++i) m[i] = LoadF(base, camera + 0x1F0 + 4 * i);
  REXLOG_INFO("[graw2] aim matrix: {:.7f} {:.7f} {:.7f} | {:.7f} {:.7f} {:.7f} | {:.7f} {:.7f} {:.7f}", m[0], m[1],
              m[2], m[4], m[5], m[6], m[8], m[9], m[10]);
}

// Which camera updates are play and which a cutscene (NOTES 50: the field of view setting widened the intro too):
// a line each time one of the signs changes. --graw2_log_views=true.
void LogCameraState(uint8_t* base, uint32_t camera) {
  static uint32_t turns = 0, updates = 0, last = ~0u;
  ++updates;
  const bool turned = g_turns != turns;
  turns = g_turns;
  if (!REXCVAR_QUERY(bool, graw2_log_views)) return;
  const uint32_t now = uint32_t(turned) | (REX_LOAD_U8(camera + kStickOff) ? 2u : 0u) |
                       (REX_LOAD_U8(camera + kAimMode) ? 4u : 0u) | (REX_LOAD_U8(camera + kReturning) ? 8u : 0u);
  if (now == last) return;
  last = now;
  REXLOG_INFO("[graw2] camera state: turn {} stick off {} aim {} returning {} fov {:.4f} (update {})",
              now & 1, now >> 1 & 1, now >> 2 & 1, now >> 3 & 1, LoadF(base, camera), updates);
}

}  // namespace graw2

// A scripted camera takes over from the player's (far 30000) and gives it back. Logged only, with graw2_log_views: whether these two
// could tell scenes from vehicles for the field of view setting (NOTES 78).
REX_HOOK_RAW(sub_88219858) {
  if (REXCVAR_QUERY(bool, graw2_log_views)) REXLOG_INFO("[graw2] scripted camera {:08X}: takes over", ctx.r3.u32);
  __imp__sub_88219858(ctx, base);
}
REX_HOOK_RAW(sub_882199D8) {
  if (REXCVAR_QUERY(bool, graw2_log_views)) REXLOG_INFO("[graw2] scripted camera {:08X}: gives back", ctx.r3.u32);
  __imp__sub_882199D8(ctx, base);
}
