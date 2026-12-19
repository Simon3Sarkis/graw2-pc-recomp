// graw2 - GRAW 2's look for the SDK's performance overlay (rex/ui/overlay/perf_overlay.h): the HUD's theme,
// the game's own HUD font read from the player's files, and the screen areas the HUD uses, so the overlay
// matches the game and never sits on its HUD (PLAN 7.7, NOTES). Nothing here is shipped: the font is the
// disc's media\Ike.ttf (IKE01b, the HUD's and menus' font), read through the game's file system at run time.
//
// Linked into graw2.exe (the front end: MAGMA menus) and the campaign's AI DLL (YETI play and menus; the AI
// DLL's menu input hook says when a menu is up, graw2::NotePerfOverlayMenuInput). Areas are fractions of the
// game's picture, measured on 1280 x 720 frames (NOTES 32): the HUD keeps its 16:9 layout inside the picture.
// Default corner top right: free above the HUD's top line in play and above the campaign's menu panels; in the
// front end's menus (header from 0.058) the overlay moves to the bottom right, under the footer.

#include <atomic>
#include <chrono>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include <rex/cvar.h>
#include <rex/filesystem/entry.h>
#include <rex/filesystem/file.h>
#include <rex/filesystem/vfs.h>
#include <rex/logging.h>
#include <rex/system/kernel_state.h>
#include <rex/ui/overlay/perf_overlay.h>

REXCVAR_DEFINE_INT32(graw2_overlay_screen, -1, "GRAW 2",
                     "Testing: the screen the performance overlay keeps clear of: -1 = the game's (menus while "
                     "a menu reads input, else play), 0 play, 1 campaign menus, 2 front end menus")
    .range(-1, 2)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

namespace graw2 {

void NotePerfOverlayMenuInput();
void SetPerfOverlayFrontEnd(bool front_end);

namespace {

namespace po = rex::ui::perf_overlay;
using Clock = std::chrono::steady_clock;

std::atomic<bool> g_front_end{false};
std::atomic<int64_t> g_menu_input_ms{-1000000};

int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
}

constexpr std::string_view kFontPath = "game:\\media\\Ike.ttf";

bool ReadGameFile(std::string_view path, std::vector<uint8_t>& out) {
  auto* kernel = rex::system::kernel_state();
  auto* vfs = kernel ? kernel->file_system() : nullptr;
  rex::filesystem::Entry* entry = vfs ? vfs->ResolvePath(path) : nullptr;
  rex::filesystem::File* file = nullptr;
  if (!entry || XFAILED(entry->Open(0x80000000 /* generic read */, &file)) || !file) return false;
  out.resize(entry->size());
  size_t got = 0;
  const bool ok = !XFAILED(file->ReadSync(std::span<uint8_t>(out), 0, &got)) && got == out.size();
  file->Destroy();
  return ok;
}

bool ReadFont(po::Font& font) {
  if (!ReadGameFile(kFontPath, font.ttf)) return false;  // not mounted yet: the overlay asks again
  if (font.ttf.size() < 12) return false;
  font.name = "IKE01b (media\\Ike.ttf)";
  return true;
}

struct Area {
  float x0, y0, x1, y1;
};
// Campaign play (merge1_m04 10_play0 / 18_fire; messages and weapon name from ov2camp's presented frames).
constexpr Area kPlay[] = {
    {0.030f, 0.062f, 1.000f, 0.090f},  // the HUD's top line (y 0.068-0.085 with its glow)
    {0.080f, 0.050f, 0.215f, 0.360f},  // Cross-Com: order, camera, squad state, orders
    {0.715f, 0.080f, 0.930f, 0.360f},  // Cross-Com video (briefings, Ramirez's camera)
    {0.075f, 0.815f, 0.175f, 0.925f},  // stance and medkits
    {0.660f, 0.750f, 0.925f, 0.925f},  // weapon name and icon, ammo and magazine
    {0.040f, 0.880f, 1.000f, 0.965f},  // compass and the bottom line
    {0.700f, 0.390f, 0.965f, 0.680f},  // objective messages ("Checkpoint", "NEW OBJECTIVE") and edge markers
    {0.330f, 0.170f, 0.670f, 0.270f},  // centre messages ("NEW SUPPORT GRANTED")
};
// Campaign menus: Team mates / Weapons / Missions panels (merge1_m04 00_list / 08_loadout / 27_pause).
constexpr Area kCampaignMenu[] = {
    {0.035f, 0.075f, 0.965f, 0.925f},  // the panel, its header and its footer prompts
};
// Front end (graw2.exe) menus: MAIN MENU and PC SETTINGS pages (pcpages4 f00 / f10 / f30 / f37).
constexpr Area kFrontMenu[] = {
    {0.060f, 0.055f, 1.000f, 0.170f},  // skull, page title, header bar, XBOX LIVE
    {0.070f, 0.190f, 0.760f, 0.600f},  // rows and the emblem
    {0.070f, 0.630f, 1.000f, 0.840f},  // description bar
    {0.070f, 0.860f, 1.000f, 0.926f},  // footer prompts
    {0.280f, 0.230f, 0.720f, 0.780f},  // popups (Default settings, Apply)
};

void HudAreas(const po::Screen& screen, std::vector<po::Rect>& areas) {
  int kind = REXCVAR_GET(graw2_overlay_screen);
  if (kind < 0) {
    if (g_front_end.load(std::memory_order_relaxed)) {
      kind = 2;
    } else {
      kind = NowMs() - g_menu_input_ms.load(std::memory_order_relaxed) < 500 ? 1 : 0;
    }
  }
  std::span<const Area> list = kind == 2 ? std::span<const Area>(kFrontMenu)
                               : kind == 1 ? std::span<const Area>(kCampaignMenu)
                                           : std::span<const Area>(kPlay);
  for (const Area& a : list) areas.push_back(screen.Picture(a.x0, a.y0, a.x1, a.y1));
}

struct Install {
  Install() {
    po::Theme theme;
    // The HUD's ammo box: dark teal, translucent, no border, square corners; values in the HUD's pale cream,
    // labels in its cyan (sampled from 18_fire's ammo counter and compass).
    theme.box = 0x1E3236C0;
    theme.border = 0x00000000;
    theme.text = 0xFDFDDAFF;
    theme.label = 0x7AE9E3FF;
    theme.graph_line = 0x7AE9E3FF;
    theme.graph_fill = 0x7AE9E340;
    theme.graph_target = 0xFDFDDA60;
    theme.graph_spike = 0xE0503CFF;  // the HUD's red (enemy markers)
    theme.text_size = 30.0f;         // the reserve-ammo digits' size at 1080 lines
    theme.small_text_size = 22.0f;   // Cross-Com captions
    theme.corner_radius = 0.0f;
    theme.padding_x = 12.0f;
    theme.padding_y = 6.0f;
    theme.margin = 12.0f;
    theme.corner = 0;  // top right
    po::SetTheme(theme);
    po::SetFontCallback(ReadFont);
    po::SetHudAreasCallback(HudAreas);
  }
};
Install g_install;

}  // namespace

// A campaign menu read its input this frame (the AI DLL's sub_8827EEF8 hook).
void NotePerfOverlayMenuInput() { g_menu_input_ms.store(NowMs(), std::memory_order_relaxed); }

// The front end's menus (graw2.exe) instead of the campaign's screens.
void SetPerfOverlayFrontEnd(bool front_end) { g_front_end.store(front_end, std::memory_order_relaxed); }

}  // namespace graw2
