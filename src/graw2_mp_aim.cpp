// Multiplayer: direct mouse aim. The mouse turns the player by an exact angle per count instead of moving an imitated
// right stick. After GRAW's graw_mp_hooks.cpp (its NOTES 58): the same engine, the same functions.
//
// sub_82552DD0 is a local player's update, once per game frame. It takes the turn rates the stick's events left
// (player + 0x3C0 yaw, + 0x3C8 pitch, rad/s), slows them near a target (sub_8254E798, the only aim assist) and calls
//   sub_824E2CF0(player, yaw rate)     + 0x50C = the last rate; a faster one may only grow by the zoom's limit * dt;
//   sub_824DF1B0(player, pitch rate)   + 0x510 the same;
// each adds rate * dt to the angle (+ 0x254 yaw, + 0x258 pitch) and keeps it inside the stance's limits. The mouse's
// angle / dt is added to the stick's rate after that limit, and the last rate is set to the sum for the call, so the limit,
// made for a stick, doesn't hold the mouse back; the stick's own last rate is put back after. A growing yaw turns left, a growing pitch looks down:
// the stick's curve (sub_821C1530) answers a push to the right with a negative rate, as GRAW's, whose pictures show it.
//
// The computer's soldiers that this machine runs go through the same update, with an angle instead of a rate; the game's own
// "is this a person" (vtable + 0x98, sub_824E7920: + 0x6A4, bit 1; its aim assist asks it too) keeps the mouse out of them.
// The stick doesn't turn a player whose screen shows another camera (full-screen cross-com): sub_824E9310 asks sub_821F4B00
// and drops its turn events; the mouse's counts are dropped there too.
//
// The switches are in campaign/src/graw2_menu_mouse.cpp; the campaign's half is campaign/src/graw2_ai_aim.cpp.
#include <chrono>
#include <cmath>
#include <cstring>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/input/mnk/mnk_input_driver.h>
#include <rex/logging.h>

#include "generated/default/graw2_init.h"

REXCVAR_DECLARE(bool, graw2_mouse_aim);
REXCVAR_DECLARE(double, graw2_mouse_aim_ratio);
REXCVAR_DECLARE(double, graw2_mouse_degrees);
REXCVAR_DECLARE(bool, graw2_log_mouse_aim);
REXCVAR_DECLARE(double, mnk_sensitivity);

namespace {

constexpr uint32_t kGameTime = 0x82AB3718;  // -> the clock: + 0xB8 this frame's time in seconds
constexpr uint32_t kYaw = 0x254, kPitch = 0x258, kLastYawRate = 0x50C, kLastPitchRate = 0x510;
constexpr uint32_t kZoom = 0x508;  // the magnification (sub_821ABBE0): 1 = none
constexpr uint32_t kFlags = 0x6A4, kPerson = 2;
constexpr uint32_t kHuds = 0x82A8E768, kPad = 0x3FC, kStickOff = 0xC4A;  // sub_821F4B00
double g_pitch = 0.0;  // down, for the pitch call that follows the yaw call
uint32_t g_player = 0;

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

double FrameSeconds(uint8_t* base) {
  const uint32_t clock = REX_LOAD_U32(kGameTime);
  return clock ? double(LoadF(base, clock + 0xB8)) : 0.0;
}

// Two local players (split screen): the mouse stays with the pad emulation, which knows whose it is.
bool OnlyLocalPlayer(uint32_t player) {
  using Clock = std::chrono::steady_clock;
  static uint32_t last = 0;
  static Clock::time_point last_time{}, two_until{};
  const auto now = Clock::now();
  if (last && player != last && now - last_time < std::chrono::milliseconds(250)) {
    two_until = now + std::chrono::seconds(2);
  }
  last = player;
  last_time = now;
  return now >= two_until;
}

bool StickOff(uint8_t* base, uint32_t player) {
  const uint32_t huds = REX_LOAD_U32(kHuds), pad = REX_LOAD_U8(player + kPad);
  const uint32_t hud = huds && pad < 4 ? REX_LOAD_U32(huds + (pad + 5) * 4) : 0;
  return hud && REX_LOAD_U8(hud + kStickOff);
}

// The game's own limit on a growing stick rate (both turn functions, the same table): so much a second, by the magnification.
float LimitStick(uint8_t* base, float stick, float before, double dt, float zoom) {
  constexpr uint32_t kLimits = 0x8292DF0C;  // seven, each up to one of these magnifications, the last above them
  constexpr float kUpTo[] = {0.0f, 1.0f, 2.0f, 3.0f, 4.0f, 8.0f};
  uint32_t i = 0;
  while (i < 6 && zoom > kUpTo[i]) ++i;
  const double limit = LoadF(base, kLimits + i * 4), change = (double(stick) - before) / dt;
  if (std::fabs(stick) <= std::fabs(before) || std::fabs(change) <= limit) return stick;
  return float(before + (change < 0.0 ? -limit : limit) * dt);
}

// Runs one of the two turn functions with the mouse's angle on top of the stick's rate.
template <typename Call>
void Turn(PPCContext& ctx, uint8_t* base, uint32_t last_rate, double angle, double dt, Call call) {
  if (angle == 0.0) {
    call();
    return;
  }
  const uint32_t player = ctx.r3.u32;
  const float stick = LimitStick(base, float(ctx.f1.f64), LoadF(base, player + last_rate), dt, LoadF(base, player + kZoom));
  const float rate = float(double(stick) + angle / dt);
  StoreF(base, player + last_rate, rate);
  ctx.f1.f64 = double(rate);
  call();
  StoreF(base, player + last_rate, stick);
}

}  // namespace

REX_HOOK_RAW(sub_824E2CF0) {
  const uint32_t player = ctx.r3.u32;
  g_pitch = 0.0;
  g_player = 0;
  double yaw = 0.0;
  const double dt = FrameSeconds(base);
  const bool person = (REX_LOAD_U8(player + kFlags) & kPerson) != 0;
  if (REXCVAR_GET(graw2_mouse_aim) && person && dt > 1e-6 && OnlyLocalPlayer(player)) {
    float dx = 0.0f, dy = 0.0f;
    rex::input::mnk::TakeMouseLookDirect(&dx, &dy);
    if ((dx != 0.0f || dy != 0.0f) && !StickOff(base, player)) {
      const float zoom = LoadF(base, player + kZoom);
      const double per_count = REXCVAR_GET(graw2_mouse_degrees) * REXCVAR_GET(mnk_sensitivity) *
                               (3.14159265358979323846 / 180.0) *
                               (zoom > 1.01f ? REXCVAR_GET(graw2_mouse_aim_ratio) : 1.0);
      yaw = -double(dx) * per_count;
      g_pitch = double(dy) * per_count;
      g_player = player;
      if (REXCVAR_GET(graw2_log_mouse_aim)) {
        REXLOG_INFO("[graw2] mouse aim: right {:.5f} up {:.5f} rad, dt {:.5f}, zoom {:.1f}, was yaw {:.5f} pitch {:.5f}",
                    -yaw, -g_pitch, dt, zoom, LoadF(base, player + kYaw), LoadF(base, player + kPitch));
      }
    }
  }
  Turn(ctx, base, kLastYawRate, yaw, dt, [&] { __imp__sub_824E2CF0(ctx, base); });
}

REX_HOOK_RAW(sub_824DF1B0) {
  const double pitch = g_player && g_player == ctx.r3.u32 ? g_pitch : 0.0;
  g_player = 0;
  Turn(ctx, base, kLastPitchRate, pitch, FrameSeconds(base), [&] { __imp__sub_824DF1B0(ctx, base); });
}
