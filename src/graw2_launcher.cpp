// graw2 - where the game is, the player's settings file, the disc check, the icon, the portable layout
// (see graw2_launcher.h). The setup window itself is graw2_install.cpp; the settings live in PC SETTINGS
// inside the game (the SDK's settings pages over the paused menu).

#include "graw2_launcher.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <regex>
#include <set>
#include <span>
#include <sstream>
#include <string_view>
#include <thread>
#include <vector>

#include <fmt/format.h>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/filesystem/devices/disc_image_device.h>
#include <rex/filesystem/entry.h>
#include <rex/filesystem/file.h>
#include <rex/input/active_device.h>
#include <rex/input/device.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/xtypes.h>
#include <chrono>
#include <rex/ui/image_decode.h>
#include <rex/ui/native_setup.h>
#include <rex/ui/window.h>

#if defined(_WIN32)
#include <windows.h>
#endif

REXCVAR_DEFINE_STRING(aspect_ratio, "16:9", "GRAW 2",
                      "Picture shape of the campaign: 16:9 (original), auto (the display's), 21:9, 32:9, or any W:H wider "
                      "than 16:9: more of the world at the sides, the HUD's corners there too, menus in the middle. The "
                      "main menu and multiplayer keep 16:9; narrower displays (16:10) show the 16:9 picture with bars")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);
REXCVAR_DECLARE(double, graw2_wide_aspect);  // a test's own shape (graw2_view.cpp)
REXCVAR_DEFINE_BOOL(graw2_live_render_scale, false, "GRAW 2",
                    "PC SETTINGS: a new render scale applies at once (the GPU's host state rebuilt; the picture "
                    "stands still ~30 s while the pipelines are made again) instead of asking to restart the game "
                    "(the owner's choice: a restart)");
REXCVAR_DEFINE_BOOL(graw2_restart_now, false, "GRAW 2",
                    "Set by PC SETTINGS > Restart the game > Yes (not a setting): this program starts again with "
                    "the same command line and the saved settings, and ends");
REXCVAR_DEFINE_INT32(graw2_restart_wait_pid, 0, "GRAW 2",
                     "Given by a restart (not a setting): wait until that process (the one restarting) has ended, "
                     "then start; its saved settings are loaded in scripted runs too");
REXCVAR_DEFINE_BOOL(graw2_front_end_own_store, true, "GRAW 2",
                    "The front end (graw2.exe: menus and multiplayer) keeps its shaders in a store of its own "
                    "(<cache_root>/front_end), so it prepares only the shaders it draws, not the campaign's "
                    "(the title's two programs otherwise share one store)")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);
REXCVAR_DEFINE_STRING(graw2_front_end_centroid_patterns, "", "GRAW 2",
                      "Front end only: its vulkan_offline_centroid_patterns (the campaign's YETI shaders "
                      "need 'F,3F,7F,3,7'; the front end's menus made no library while playing without "
                      "them, and they triple its library count). 'same' = keep the shared value")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);
REXCVAR_DEFINE_BOOL(graw2_capture_boot_shaders, false, "GRAW 2",
                    "Set by the shader build (not a setting): boot the front end hidden until its run-time "
                    "shader compile is over, so those shaders are in the store before the first real start");
REXCVAR_DEFINE_BOOL(graw2_build_boot_capture, true, "GRAW 2",
                    "Shader build: boot the front end hidden once to capture the shaders it compiles at "
                    "every start (the install's step; a new graphics driver only needs the pipelines, so "
                    "its update turns this off)");

namespace graw2 {

namespace {

// SHA-1 (FIPS 180-4), for the disc check against supported-discs.json.
std::string Sha1Hex(std::span<const uint8_t> data) {
  uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
  auto rol = [](uint32_t x, int n) { return (x << n) | (x >> (32 - n)); };
  const uint64_t bit_len = uint64_t(data.size()) * 8;
  std::vector<uint8_t> tail(data.end() - (data.size() % 64), data.end());
  tail.push_back(0x80);
  while (tail.size() % 64 != 56) tail.push_back(0);
  for (int i = 7; i >= 0; --i) tail.push_back(uint8_t(bit_len >> (i * 8)));
  auto block = [&](const uint8_t* p) {
    uint32_t w[80];
    for (int i = 0; i < 16; ++i) {
      w[i] = uint32_t(p[i * 4]) << 24 | uint32_t(p[i * 4 + 1]) << 16 | uint32_t(p[i * 4 + 2]) << 8 |
             p[i * 4 + 3];
    }
    for (int i = 16; i < 80; ++i) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
    for (int i = 0; i < 80; ++i) {
      uint32_t f, k;
      if (i < 20) {
        f = (b & c) | (~b & d), k = 0x5A827999;
      } else if (i < 40) {
        f = b ^ c ^ d, k = 0x6ED9EBA1;
      } else if (i < 60) {
        f = (b & c) | (b & d) | (c & d), k = 0x8F1BBCDC;
      } else {
        f = b ^ c ^ d, k = 0xCA62C1D6;
      }
      const uint32_t t = rol(a, 5) + f + e + k + w[i];
      e = d, d = c, c = rol(b, 30), b = a, a = t;
    }
    h[0] += a, h[1] += b, h[2] += c, h[3] += d, h[4] += e;
  };
  const size_t full = data.size() - data.size() % 64;
  for (size_t p = 0; p < full; p += 64) block(data.data() + p);
  for (size_t p = 0; p < tail.size(); p += 64) block(tail.data() + p);
  return fmt::format("{:08X}{:08X}{:08X}{:08X}{:08X}", h[0], h[1], h[2], h[3], h[4]);
}

// Every "sha1" value in supported-discs.json (shipped next to the exes): the executables of the
// releases this port was made from.
std::set<std::string> SupportedHashes() {
  std::set<std::string> out;
  std::ifstream in(rex::filesystem::GetExecutableFolder() / "supported-discs.json");
  std::stringstream ss;
  ss << in.rdbuf();
  const std::string text = ss.str();
  static const std::regex kSha1("\"sha1\"\\s*:\\s*\"([0-9A-Fa-f]{40})\"");
  for (auto it = std::sregex_iterator(text.begin(), text.end(), kSha1); it != std::sregex_iterator();
       ++it) {
    std::string h = (*it)[1];
    std::transform(h.begin(), h.end(), h.begin(), [](unsigned char c) { return char(std::toupper(c)); });
    out.insert(h);
  }
  return out;
}

// Reads a file of the game: from a folder or from inside a disc image.
class GameReader {
 public:
  explicit GameReader(const std::filesystem::path& path) : path_(path) {
    std::error_code ec;
    folder_ = std::filesystem::is_directory(path, ec);
    if (!folder_) {
      device_ = std::make_unique<rex::filesystem::DiscImageDevice>("\\Device\\Graw2Setup", path);
      if (!device_->Initialize()) device_.reset();
    }
  }
  bool ok() const { return folder_ || device_; }
  bool Read(const std::string& name, std::vector<uint8_t>& out) {
    out.clear();
    if (folder_) {
      const auto p = path_ / name;
      FILE* f = rex::filesystem::OpenFile(p, "rb");
      if (!f) return false;
      std::error_code ec;
      out.resize(size_t(std::filesystem::file_size(p, ec)));
      out.resize(fread(out.data(), 1, out.size(), f));
      fclose(f);
      return true;
    }
    if (!device_) return false;
    rex::filesystem::Entry* entry = device_->ResolvePath(name);
    rex::filesystem::File* file = nullptr;
    if (!entry || XFAILED(entry->Open(0x80000000 /* GENERIC_READ */, &file)) || !file) return false;
    out.resize(entry->size());
    size_t got = 0;
    const bool ok = !XFAILED(file->ReadSync(std::span<uint8_t>(out), 0, &got)) && got == out.size();
    file->Destroy();
    return ok;
  }

 private:
  std::filesystem::path path_;
  bool folder_ = false;
  std::unique_ptr<rex::filesystem::DiscImageDevice> device_;
};

std::filesystem::path IconPath() { return rex::filesystem::GetExecutableFolder() / "graw2.ico"; }

}  // namespace

namespace {
std::string g_display_defaults_note;  // logged by LogDisplayDefaults (the log isn't up yet here)
}

void LogDisplayDefaults() {
  REXLOG_INFO("graw2: internal resolution {}x ({})", REXCVAR_QUERY(int32_t, draw_resolution_scale_x),
              g_display_defaults_note.empty() ? std::string("chosen in PC SETTINGS or given")
                                              : g_display_defaults_note);
  if (UnderRecompLauncher()) {
    REXLOG_INFO("graw2: started by RecompLauncher (data {}, fullscreen {})", rex::path_to_utf8(RecompLauncherData()),
                rex::cvar::GetFlagByName("fullscreen"));
  }
}

namespace {
double ParseAspect(const std::string& text) {
  if (text == "auto") {
    const auto displays = rex::ui::EnumerateDisplays();
    if (displays.empty()) return 0.0;
    int index = REXCVAR_QUERY(int32_t, monitor) - 1;
    if (index < 0 || index >= int(displays.size())) index = 0;
    const auto& d = displays[size_t(index)];
    return d.width > 0 && d.height > 0 ? double(d.width) / double(d.height) : 0.0;
  }
  if (text == "21:9") return 64.0 / 27.0;  // the shape 2560 x 1080 displays are sold under
  const size_t colon = text.find(':');
  if (colon == std::string::npos) return 0.0;
  const double w = std::atof(text.c_str()), h = std::atof(text.c_str() + colon + 1);
  return w > 0.0 && h > 0.0 ? w / h : 0.0;
}
}  // namespace

double WideAspect() {
  static const double aspect = [] {
    const double test = REXCVAR_GET(graw2_wide_aspect);
    const double a = test > 0.0 ? test : ParseAspect(REXCVAR_GET(aspect_ratio));
    return a > 16.0 / 9.0 + 0.01 ? std::min(a, 32.0 / 9.0) : 0.0;
  }();
  return aspect;
}

void ApplyDisplayDefaults(const std::filesystem::path& user_settings) {
#if defined(_WIN32)
  // A scale the player chose (PC SETTINGS writes it) or one given on the command line stays.
  if (rex::cvar::HasNonDefaultValue("draw_resolution_scale_x")) return;
  if (FILE* f = rex::filesystem::OpenFile(user_settings, "rb")) {
    std::string text;
    char buffer[4096];
    for (size_t n; (n = fread(buffer, 1, sizeof(buffer), f)) > 0;) text.append(buffer, n);
    fclose(f);
    if (text.find("draw_resolution_scale_x") != std::string::npos) return;
  }
  // The primary display's mode in pixels (not DPI-scaled). The game draws 1280x720: the exact multiple, or the
  // next one above (downsampled): 1080p and 1440p -> 2x, 4K -> 3x, 5K -> 4x, 800p (Steam Deck) and 720p -> 1x.
  DEVMODEW mode{};
  mode.dmSize = sizeof(mode);
  if (!EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &mode) || !mode.dmPelsHeight) return;
  const double ratio = double(mode.dmPelsHeight) / 720.0;
  const int scale = std::clamp(int(std::ceil(ratio - 0.15)), 1, 4);
  // A GPU plugin cvar, registered after this: a plain set is lost (GRAW run inst1, SDK-FIXES "~23:00, GRAW").
  // Given as a command-line value, which waits for the plugin; a scale on the real command line wins.
  if (std::wstring_view(GetCommandLineW()).find(L"draw_resolution_scale") != std::wstring_view::npos) return;
  g_display_defaults_note = fmt::format("matches the {}x{} display; not chosen in PC SETTINGS yet",
                                        mode.dmPelsWidth, mode.dmPelsHeight);
  rex::cvar::SetFlagFromCommandLine("draw_resolution_scale_x", std::to_string(scale));
  rex::cvar::SetFlagFromCommandLine("draw_resolution_scale_y", std::to_string(scale));
#else
  (void)user_settings;
#endif
}

namespace {
std::string EnvValue(const char* name) {
#if defined(_WIN32)
  wchar_t buffer[32768];
  const DWORD n = GetEnvironmentVariableW(std::filesystem::path(name).wstring().c_str(), buffer, 32768);
  if (n == 0 || n >= 32768) return {};
  return rex::path_to_utf8(std::filesystem::path(std::wstring(buffer, n)));
#else
  const char* v = std::getenv(name);
  return v ? std::string(v) : std::string();
#endif
}
}  // namespace

bool UnderRecompLauncher() {
  const std::string v = EnvValue("RECOMPLAUNCHER");
  return !v.empty() && v != "0";
}

std::filesystem::path RecompLauncherData() {
  const std::string v = EnvValue("RECOMPLAUNCHER_DATA");
  return v.empty() ? std::filesystem::path() : std::filesystem::u8path(v);
}

void ApplyRecompLauncherMode() {
  // RECOMPLAUNCHER_PAD: Automatic prompts start with that controller's buttons instead of the keys (the device
  // used last still takes over at its first press).
  const std::string pad = EnvValue("RECOMPLAUNCHER_PAD");
  if (pad == "playstation") rex::input::NoteInputUsed(rex::input::InputFamily::kPlayStation);
  if (pad == "xbox") rex::input::NoteInputUsed(rex::input::InputFamily::kXbox);
  if (EnvValue("RECOMPLAUNCHER_MODE") != "bigpicture") return;
#if defined(_WIN32)
  if (std::wstring_view(GetCommandLineW()).find(L"--fullscreen") != std::wstring_view::npos) return;
#else
  std::ifstream in("/proc/self/cmdline", std::ios::binary);
  const std::string line((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  if (line.find("--fullscreen") != std::string::npos) return;
#endif
  rex::cvar::SetFlagByName("fullscreen", "true");
}

void ApplyPortablePaths(rex::PathConfig& paths) {
  const auto exe_dir = rex::filesystem::GetExecutableFolder();
  std::error_code ec;
  if (const auto data = RecompLauncherData(); !data.empty()) {
    if (!rex::cvar::HasNonDefaultValue("user_data_root")) paths.user_data_root = data;
    if (!rex::cvar::HasNonDefaultValue("cache_root")) paths.cache_root = paths.user_data_root / "cache";
    return;
  }
  if (!std::filesystem::exists(exe_dir / "portable.txt", ec)) return;
  if (!rex::cvar::HasNonDefaultValue("user_data_root")) paths.user_data_root = exe_dir / "userdata";
  if (!rex::cvar::HasNonDefaultValue("cache_root")) paths.cache_root = paths.user_data_root / "cache";
}

std::filesystem::path UserSettingsPath() {
  return rex::filesystem::GetExecutableFolder() / "graw2.user.toml";
}

bool IsScriptedRun() { return !rex::cvar::Query<std::string>("input_script").empty(); }

bool IsRelaunch() { return !rex::cvar::Query<std::string>("launch_data_file").empty() || IsRestart(); }

bool IsRestart() { return REXCVAR_GET(graw2_restart_wait_pid) != 0; }

void WaitForRestartingProcess() {
  const int32_t pid = REXCVAR_GET(graw2_restart_wait_pid);
  if (!pid) return;
#if defined(_WIN32)
  const auto start = std::chrono::steady_clock::now();
  if (HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, DWORD(pid))) {
    const DWORD r = WaitForSingleObject(h, 60000);
    CloseHandle(h);
    REXLOG_INFO("graw2: restart: waited {} ms for the previous process ({}){}",
                std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count(),
                pid, r == WAIT_OBJECT_0 ? "" : " (still running after 60 s: starting anyway)");
  } else {
    REXLOG_INFO("graw2: restart: the previous process ({}) had already ended", pid);
  }
#else
  // It started this one, so it can't be waited for: until its id is gone (at most a minute). A process that has
  // ended but whose parent hasn't collected it yet (state Z) counts as gone.
  const auto start = std::chrono::steady_clock::now();
  auto running = [pid]() {
    std::ifstream in("/proc/" + std::to_string(pid) + "/stat");
    std::string stat((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const size_t name_end = stat.rfind(')');
    return name_end != std::string::npos && name_end + 2 < stat.size() && stat[name_end + 2] != 'Z';
  };
  while (running() && std::chrono::steady_clock::now() - start < std::chrono::seconds(60)) {
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
  REXLOG_INFO("graw2: restart: waited {} ms for the previous process ({})",
              std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count(), pid);
#endif
}

std::filesystem::path FindGame(const std::filesystem::path& exe_dir) {
  std::filesystem::path configured = rex::cvar::Query<std::string>("game_data_root");
  if (!configured.empty()) {
    return configured.is_relative() ? exe_dir / configured : configured;
  }
  std::error_code ec;
  if (std::filesystem::is_regular_file(exe_dir / "game" / "default.xex", ec)) {
    return exe_dir / "game";
  }
  std::vector<std::filesystem::path> isos;
  for (const auto& entry : std::filesystem::directory_iterator(exe_dir, ec)) {
    auto ext = entry.path().extension().string();
    for (auto& c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
    if (ext == ".iso" && entry.is_regular_file(ec)) isos.push_back(entry.path());
  }
  std::sort(isos.begin(), isos.end());
  return isos.empty() ? std::filesystem::path() : isos.front();
}

// GRAW 2's title ID (supported-discs.json "title_id").
constexpr uint32_t kTitleId = 0x555307F0;

rex::ui::LauncherDialog::GameCheck CheckGame(const std::filesystem::path& path) {
  std::error_code ec;
  if (path.empty() || !std::filesystem::exists(path, ec)) {
    return {false,
            "Select your Ghost Recon Advanced Warfighter 2 (Xbox 360) disc image (.iso), or the "
            "folder it was extracted to."};
  }
  GameReader game(path);
  if (!game.ok()) {
    return {false, "This file isn't an Xbox 360 game disc image."};
  }
  const std::set<std::string> supported = SupportedHashes();
  if (supported.empty()) {
    return {false, "supported-discs.json is missing next to graw2.exe: reinstall the port."};
  }
  std::vector<uint8_t> data;
  // Another game first: the title ID of the disc's default.xex (XEX2 execution info, optional header 0x40006).
  if (game.Read("default.xex", data) && data.size() >= 0x18 && std::memcmp(data.data(), "XEX2", 4) == 0) {
    auto be32 = [&](size_t at) {
      return at + 4 <= data.size() ? (uint32_t(data[at]) << 24) | (uint32_t(data[at + 1]) << 16) |
                                         (uint32_t(data[at + 2]) << 8) | uint32_t(data[at + 3])
                                   : 0u;
    };
    const uint32_t count = be32(0x14);
    for (uint32_t i = 0; i < count && i < 64; ++i) {
      if (be32(0x18 + i * 8) != 0x00040006) continue;
      const uint32_t title_id = be32(be32(0x18 + i * 8 + 4) + 12);
      if (title_id && title_id != kTitleId) {
        REXLOG_WARN("Game check: default.xex has title ID {:08X}, not GRAW 2's {:08X}", title_id, kTitleId);
        return {false, fmt::format("This isn't {} for Xbox 360 (title ID {:08X} is another game). It can't be "
                                   "installed.",
                                   kGameName, title_id)};
      }
      break;
    }
  }
  // The three executables this port's code was recompiled from.
  static const char* kExecutables[] = {"default.xex", "Yeti_Final_Xenon.xex", "AI_X360_F.xex"};
  for (const char* name : kExecutables) {
    if (!game.Read(name, data) || data.size() < 4 || std::memcmp(data.data(), "XEX2", 4) != 0) {
      return {false, fmt::format("This isn't {} for Xbox 360: {} is missing. It can't be installed.", kGameName,
                                 name)};
    }
    const std::string hash = Sha1Hex(data);
    if (!supported.count(hash)) {
      REXLOG_WARN("Game check: {} has SHA-1 {}, not in supported-discs.json", name, hash);
      return {false,
              fmt::format("This isn't {} in the version this port was made from (the original disc release, "
                          "XEX version 0.0.0.1): its {} differs. It can't be installed.",
                          kGameName, name)};
    }
  }
  return {true, "Ready: Ghost Recon Advanced Warfighter 2 (Xbox 360), the release this port was "
                "made and tested with."};
}

std::string MakeIconFromGame(const std::filesystem::path& game_path, const std::filesystem::path& ico) {
  GameReader game(game_path);
  std::vector<uint8_t> png;
  // The disc's title thumbnail (what the console dashboard shows), read from the player's copy.
  if (!game.ok() || !game.Read("XContentThumbnail.png", png) || png.empty()) {
    return "The game's thumbnail (XContentThumbnail.png) can't be read.";
  }
  int w = 0, h = 0;
  const std::vector<uint8_t> rgba = rex::ui::DecodeImageRGBA(png.data(), png.size(), w, h);
  if (rgba.empty() || w <= 0 || h <= 0) {
    return "The game's thumbnail can't be decoded.";
  }
  if (!rex::ui::setup::WriteIcon(rgba, w, h, ico)) {
    return "Couldn't write the icon (graw2.ico).";
  }
  REXLOG_INFO("graw2: icon made from the game's thumbnail ({}x{}): {}", w, h, rex::path_to_utf8(ico));
  return {};
}

void ApplyWindowIcon(void* native_window_handle) {
#if defined(_WIN32)
  const auto ico = IconPath();
  std::error_code ec;
  if (!native_window_handle || !std::filesystem::exists(ico, ec)) return;
  HWND hwnd = static_cast<HWND>(native_window_handle);
  for (int big = 0; big < 2; ++big) {
    const int size = GetSystemMetrics(big ? SM_CXICON : SM_CXSMICON);
    if (HICON icon = static_cast<HICON>(
            LoadImageW(nullptr, ico.wstring().c_str(), IMAGE_ICON, size, size, LR_LOADFROMFILE))) {
      SendMessageW(hwnd, WM_SETICON, big ? ICON_BIG : ICON_SMALL, reinterpret_cast<LPARAM>(icon));
    }
  }
#else
  (void)native_window_handle;
#endif
}

}  // namespace graw2
