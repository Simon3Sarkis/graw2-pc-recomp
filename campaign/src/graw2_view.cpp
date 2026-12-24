// The 3D view of both programs: ultra-wide (Hor+) and the field of view setting. Built into the campaign, and with
// GRAW2_FRONT_END into the front end (multiplayer).
//
// Campaign (YETI). Every render view is set up by sub_823518E8(view, matrix): its viewport (left, top, width, height: 16-bit at +614,
// +616, +618, +620) gives the aspect at +600, and sub_8232EA98(out, fov, aspect, near, far) makes the projection from
// it and the camera's FOV (+72; 1.6 in play), near (+76) and far (+80):
//   y = cot(fov / 4), x = y / aspect
// The view keeps both products of it (+280 and +344) for all its passes, so a change here reaches everything the view
// draws and whatever it culls with those matrices. sub_8232EA98 has nine more callers (shadows, lights, lists): the
// screen's views are told by their aspect, 16:9.
//
// Multiplayer (Red Storm engine, as GRAW's sub_823464B8). sub_821338D8(camera) builds the frustum and the projection
// (camera + 172) from the FOV (+56, side to side), aspect (+60), near (+84) and far (+88): right = near * tan(FOV / 2) at
// +72, top = right / aspect at +76; with camera + 4 set it is the orthographic one, right = FOV / 2.
#include <bit>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <set>
#include <tuple>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>

#if defined(GRAW2_FRONT_END)
#include "generated/default/graw2_init.h"
REXCVAR_DEFINE_DOUBLE(graw2_wide_aspect, 0.0, "GRAW 2",
                      "Test (PLAN 7.6): multiplayer's 3D view drawn Hor+ at this picture shape (e.g. 2.3704 for 21:9). "
                      "0 = the console's 16:9 picture");
namespace graw2 {
bool InMatch(uint8_t* base);  // graw2_frame_rate.cpp
}
#else
#include "generated/default/graw2_campaign_init.h"
namespace graw2 {
double WideAspect();  // src/graw2_launcher.cpp
}
#endif

REXCVAR_DEFINE_INT32(graw2_field_of_view, 0, "GRAW 2",
                     "Field of view in play, in degrees from side to side of a 16:9 picture (0 = the console's, 74). A "
                     "wider picture adds to its sides. Zoomed views widen with it; cutscenes and some views in vehicles "
                     "keep the console's. Multiplayer shows 90 on the console: less changes nothing there")
    .range(0, 120);
REXCVAR_DEFINE_BOOL(graw2_log_views, false, "GRAW2/Debug",
                    "Log each new kind of projection the campaign makes (FOV, aspect, near, far)");

namespace {

constexpr double kScreenAspect = 16.0 / 9.0;
constexpr double kPlayFov = 1.6;  // the campaign camera's FOV in play: tan(fov / 4) up and down

// What the field of view setting does to the tangent of half the view: the same factor at every zoom, so scopes keep
// their magnification against the plain view.
double FovFactor() {
  const int32_t degrees = REXCVAR_GET(graw2_field_of_view);
#if defined(GRAW2_FRONT_END)
  // Multiplayer's engine shows 90 degrees on the console (sub_821E5900, + 92): never less than that.
  return degrees > 90 ? std::tan(degrees * 3.14159265358979 / 360.0) : 1.0;
#else
  return degrees > 0 ? std::tan(degrees * 3.14159265358979 / 360.0) / (kScreenAspect * std::tan(kPlayFov / 4)) : 1.0;
#endif
}

#if !defined(GRAW2_FRONT_END)
// Is this the player's own camera? The AI DLL sets that one up with near 0.1 and far 2100 (sub_88220210), zoomed or not, and it
// stays so while the game is paused. Its other cameras get other far planes (sub_88204350's callers): 30000 for scenes (mission 0's
// and 1's intros) and 3500, 15000 or 30000 in vehicles, which keep the console's view until one was looked at (sub_8824AE68 picks
// 2100 or 30000: nobody has seen that one yet); the menus' scene has near 0.25. One pass (sub_8234C1E0) draws the same camera with near / 10 and far * 100.
bool PlayersCamera(double near_z, double far_z) {
  if (far_z > 100000.0) near_z *= 10.0, far_z /= 100.0;
  return std::abs(near_z - 0.1) < 0.01 && std::abs(far_z - 2100.0) < 1.0;
}
#endif

void LogView(double fov, double aspect, double near_z, double far_z, uint64_t caller, bool wide) {
  static std::mutex mutex;
  static std::set<std::tuple<int, int, int, int, uint64_t>> seen;
  std::lock_guard lock(mutex);
  if (seen.size() > 400 ||
      !seen.emplace(int(fov * 100), int(aspect * 100), int(near_z * 100), int(far_z), caller).second) {
    return;
  }
  REXLOG_INFO("graw2 view: fov {:.4f} aspect {:.4f} near {:.3f} far {:.1f} from {:08X}{}", fov, aspect, near_z, far_z,
              caller, wide ? " (screen)" : "");
}

}  // namespace

#if !defined(GRAW2_FRONT_END)

// The projection's maker.
REX_HOOK_RAW(sub_8232EA98) {
  const double fov = ctx.f1.f64, aspect = ctx.f2.f64;
  const bool screen = std::abs(aspect - kScreenAspect) < 0.01;
  if (REXCVAR_GET(graw2_log_views)) LogView(fov, aspect, ctx.f3.f64, ctx.f4.f64, ctx.lr, screen);
  if (screen) {
    if (const double wide = graw2::WideAspect(); wide > 0.0) ctx.f2.f64 = float(wide);
    if (const double factor = FovFactor(); factor != 1.0 && PlayersCamera(ctx.f3.f64, ctx.f4.f64)) {
      ctx.f1.f64 = float(4.0 * std::atan(factor * std::tan(fov / 4)));
    }
  }
  __imp__sub_8232EA98(ctx, base);
}

#else

// A camera's frustum and projection. The fields are the game's own again after the call.
REX_HOOK_RAW(sub_821338D8) {
  const uint32_t camera = ctx.r3.u32;
  const auto load = [&](uint32_t at) { return std::bit_cast<float>(uint32_t(REX_LOAD_U32(at))); };
  const auto store = [&](uint32_t at, float v) { REX_STORE_U32(at, std::bit_cast<uint32_t>(v)); };
  const float fov = load(camera + 56), aspect = load(camera + 60);
  const bool perspective = REX_LOAD_U32(camera + 4) == 0;
  const bool screen = perspective && std::abs(aspect - kScreenAspect) < 0.01;
  if (REXCVAR_GET(graw2_log_views)) {
    LogView(perspective ? fov : -fov, aspect, load(camera + 84), load(camera + 88), ctx.lr, screen);
  }
  double wider = 1.0, factor = 1.0;
  if (screen) {
    if (const double wide = REXCVAR_GET(graw2_wide_aspect); wide > kScreenAspect + 0.01) wider = wide / kScreenAspect;
    if (graw2::InMatch(base)) factor = FovFactor();
  }
  if (wider == 1.0 && factor == 1.0) {
    __imp__sub_821338D8(ctx, base);
    return;
  }
  store(camera + 56, float(2.0 * std::atan(wider * factor * std::tan(0.5 * fov))));
  store(camera + 60, float(aspect * wider));
  __imp__sub_821338D8(ctx, base);
  store(camera + 56, fov);
  store(camera + 60, aspect);
}

#endif
