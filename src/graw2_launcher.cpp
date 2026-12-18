// graw2 - setup and launcher (see graw2_launcher.h).
//
// First start: the setup window (the SDK's launcher) asks for the player's GRAW 2 disc image, which is
// read in place (no extraction), checks it against supported-discs.json, builds every shader with a
// progress bar (both programs: graw2.exe --build_shaders runs graw2_campaign.exe --build_shaders first),
// makes the window/shortcut icon from the disc's own thumbnail, and offers Play. The choice goes to
// graw2.user.toml next to the exes, which both programs read. Later starts go straight to the game
// unless the check fails, this build is newer than the setup, or `launcher` is on.

#include "graw2_launcher.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <regex>
#include <set>
#include <span>
#include <sstream>
#include <vector>

#include <fmt/format.h>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/filesystem/devices/disc_image_device.h>
#include <rex/filesystem/entry.h>
#include <rex/filesystem/file.h>
#include <rex/logging.h>
#include <rex/system/xtypes.h>

#if defined(_WIN32)
#include <windows.h>
#include <objbase.h>
#include <shlobj.h>
#include <shobjidl.h>
#endif

REXCVAR_DEFINE_BOOL(launcher, false, "GRAW 2",
                    "Show the setup / launcher window at every start (it shows anyway on the first "
                    "start, after an update, or when the game can't be found). Scripted runs skip it.");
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
REXCVAR_DEFINE_STRING(graw2_setup_version, "", "GRAW 2",
                      "Build the setup last ran for (written by the setup; later starts skip it)");

namespace graw2 {

namespace {

// Changes when a new build needs the setup again (new shader recipe, new checks).
constexpr char kSetupVersion[] = "2026-12-18.1";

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

std::filesystem::path UserSettingsPath() {
  return rex::filesystem::GetExecutableFolder() / "graw2.user.toml";
}

bool IsScriptedRun() { return !rex::cvar::Query<std::string>("input_script").empty(); }

bool IsRelaunch() { return !rex::cvar::Query<std::string>("launch_data_file").empty(); }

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
  // The three executables this port's code was recompiled from.
  static const char* kExecutables[] = {"default.xex", "Yeti_Final_Xenon.xex", "AI_X360_F.xex"};
  std::vector<uint8_t> data;
  for (const char* name : kExecutables) {
    if (!game.Read(name, data) || data.size() < 4 || std::memcmp(data.data(), "XEX2", 4) != 0) {
      return {false, fmt::format("This isn't GRAW 2 for Xbox 360: {} is missing.", name)};
    }
    const std::string hash = Sha1Hex(data);
    if (!supported.count(hash)) {
      REXLOG_WARN("Game check: {} has SHA-1 {}, not in supported-discs.json", name, hash);
      return {false,
              fmt::format("This version of GRAW 2 isn't supported: {} differs from the release this "
                          "port was made from (see supported-discs.json).",
                          name)};
    }
  }
  return {true, "Ready: Ghost Recon Advanced Warfighter 2 (Xbox 360), the release this port was "
                "made and tested with."};
}

bool SetupDone() { return REXCVAR_GET(graw2_setup_version) == kSetupVersion; }

void MarkSetupDone() {
  rex::cvar::SetFlagByName("graw2_setup_version", kSetupVersion);
  rex::cvar::SaveConfigValues(UserSettingsPath(), {"graw2_setup_version", "game_data_root"});
}

std::filesystem::path MakeIconFromGame(const std::filesystem::path& game_path) {
  const auto ico = IconPath();
  std::error_code ec;
  if (std::filesystem::exists(ico, ec)) return ico;
  GameReader game(game_path);
  std::vector<uint8_t> png;
  // The disc's 64x64 title thumbnail (what the console dashboard shows), read from the player's copy.
  if (!game.ok() || !game.Read("XContentThumbnail.png", png) || png.size() < 24 ||
      std::memcmp(png.data(), "\x89PNG", 4) != 0) {
    return {};
  }
  const uint32_t w = uint32_t(png[16]) << 24 | uint32_t(png[17]) << 16 | uint32_t(png[18]) << 8 | png[19];
  const uint32_t h = uint32_t(png[20]) << 24 | uint32_t(png[21]) << 16 | uint32_t(png[22]) << 8 | png[23];
  // An .ico holding the PNG as it is (Windows Vista and later read PNG icon images).
  std::vector<uint8_t> out = {0, 0, 1, 0, 1, 0};
  auto le16 = [&](uint32_t v) { out.push_back(uint8_t(v)), out.push_back(uint8_t(v >> 8)); };
  auto le32 = [&](uint32_t v) { le16(v & 0xFFFF), le16(v >> 16); };
  out.push_back(uint8_t(w >= 256 ? 0 : w));
  out.push_back(uint8_t(h >= 256 ? 0 : h));
  out.push_back(0), out.push_back(0);
  le16(1), le16(32), le32(uint32_t(png.size())), le32(22);
  out.insert(out.end(), png.begin(), png.end());
  FILE* f = rex::filesystem::OpenFile(ico, "wb");
  if (!f) return {};
  fwrite(out.data(), 1, out.size(), f);
  fclose(f);
#if defined(_WIN32)
  // A shortcut next to the exes with the game's icon, to pin or copy to the desktop.
  if (SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) {
    IShellLinkW* link = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW,
                                   reinterpret_cast<void**>(&link)))) {
      const auto dir = rex::filesystem::GetExecutableFolder();
      link->SetPath((dir / "graw2.exe").wstring().c_str());
      link->SetWorkingDirectory(dir.wstring().c_str());
      link->SetIconLocation(ico.wstring().c_str(), 0);
      link->SetDescription(L"Ghost Recon Advanced Warfighter 2");
      IPersistFile* file = nullptr;
      if (SUCCEEDED(link->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&file)))) {
        file->Save((dir / "Ghost Recon Advanced Warfighter 2.lnk").wstring().c_str(), TRUE);
        file->Release();
      }
      link->Release();
    }
    CoUninitialize();
  }
#endif
  REXLOG_INFO("graw2: icon made from the game's thumbnail ({}x{}): {}", w, h, rex::path_to_utf8(ico));
  return ico;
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
