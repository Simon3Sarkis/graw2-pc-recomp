// graw2 - setup: a small install window on the first start, as a PC game's setup (Windows).
//
// The owner's ask (2026-12-18): no configuration window before the game; the settings live in PC SETTINGS inside
// the game. The first start shows a small window (SDK rex/ui/native_setup.h, from Forza 3's port) that asks for
// the GRAW 2 disc image and where to install, checks the disc's three programs (default.xex, Yeti_Final_Xenon.xex,
// AI_X360_F.xex) against the release this port was recompiled from (another game or version is refused before
// anything is copied), then: copies the port's files there (both programs), extracts the disc into game\, prepares
// every shader (the installed graw2.exe --build_shaders: the campaign's, the front end's hidden boot that captures
// the ~770 shaders it compiles at every start, then the front end's), makes the icon from the disc's own title
// thumbnail and the Start menu and desktop shortcuts, and ends with Play. setup.txt in the install folder marks it
// done; later starts go straight into the game. The window comes back when a port update needs part of the
// install redone (kSetupVersion), when no playable game is found, and, as a small "Updating shaders" window, when
// the graphics card or driver changed since the shaders were prepared (gpu.txt).
//
// Switches: graw2_setup (false: never show it), graw2_setup_force (tests: show it even with a game),
// graw2_gpu_check, and the SDK's setup_* test switches (setup_test_choices, setup_shortcut_folder,
// setup_test_snap_dir, setup_test_play).

#include "graw2_install.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#include <fmt/format.h>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/logging.h>
#include <rex/platform.h>
#include <rex/ui/native_setup.h>

#include "graw2_launcher.h"

#if REX_PLATFORM_WIN32
#include <windows.h>
#endif

REXCVAR_DEFINE_BOOL(graw2_setup, true, "GRAW 2",
                    "Show the setup window (disc, install location, shortcuts) when no playable game is found, "
                    "and after an update that has to redo part of the install");
REXCVAR_DEFINE_BOOL(graw2_setup_force, false, "GRAW 2/Debug",
                    "Tests: show the setup window even when a playable game is found");
REXCVAR_DEFINE_BOOL(graw2_prepare, false, "GRAW 2",
                    "RecompLauncher's setup step: check the game given by game_data_root, compile every shader with "
                    "progress lines on the console, then exit (no window)");
REXCVAR_DEFINE_BOOL(graw2_gpu_check, true, "GRAW 2",
                    "Installed copies: when the graphics card or driver changed since the shaders were prepared "
                    "(gpu.txt), prepare them again in a small window before the game starts");

namespace graw2 {

namespace fs = std::filesystem;
namespace setup = rex::ui::setup;

#if !REX_PLATFORM_WIN32

bool RunSetup(const fs::path&, bool, fs::path*) { return true; }
int RunPrepare(const fs::path&, const fs::path&) { return 0; }

#else

namespace {

// Raised when a port update needs part of the install done again (setup.txt holds the last one done).
constexpr int kSetupVersion = 1;
constexpr const char* kMarker = "setup.txt";
constexpr const char* kGpuFile = "gpu.txt";
constexpr const char* kIcon = "graw2.ico";

// The dump this port was made from (config/supported-discs.json).
constexpr const char* kDiscName = "Tom Clancy's Ghost Recon - Advanced Warfighter 2.iso";
constexpr uint64_t kDiscSize = 7835492352ull;
constexpr const char* kDiscSha1 = "F2F32981988C721681E1FCA5BBDF57F34BD7C14D";

int ReadMarker(const fs::path& dir) {
  int version = 0;
  if (FILE* f = rex::filesystem::OpenFile(dir / kMarker, "rb")) {
    if (fscanf(f, "%d", &version) != 1) version = 0;
    fclose(f);
  }
  return version;
}

std::string WriteMarker(const fs::path& dir) {
  FILE* f = rex::filesystem::OpenFile(dir / kMarker, "wb");
  if (!f) return "Couldn't write setup.txt in the install folder.";
  fprintf(f, "%d\n", kSetupVersion);
  return fclose(f) == 0 ? std::string() : std::string("Couldn't write setup.txt in the install folder.");
}

std::string ReadGpuFile(const fs::path& dir) {
  std::string line;
  if (FILE* f = rex::filesystem::OpenFile(dir / kGpuFile, "rb")) {
    char buffer[512] = {};
    if (fgets(buffer, sizeof(buffer), f)) line = buffer;
    fclose(f);
  }
  while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) line.pop_back();
  return line;
}

// "<done> <total>" from the shader build's progress file (0 0 if none yet).
void ReadProgress(const fs::path& file, uint64_t* done, uint64_t* total) {
  *done = *total = 0;
  if (FILE* f = rex::filesystem::OpenFile(file, "rb")) {
    unsigned long long d = 0, t = 0;
    if (fscanf(f, "%llu %llu", &d, &t) == 2) {
      *done = d;
      *total = t;
    }
    fclose(f);
  }
}

// An installed graw2.exe (non-portable test layouts aside) keeps its data in the install folder: portable.txt.
void MakePortable(const fs::path& install) {
  std::error_code ec;
  if (!fs::exists(install / "portable.txt", ec)) {
    if (FILE* f = rex::filesystem::OpenFile(install / "portable.txt", "wb")) fclose(f);
  }
}

// Compiling shaders: the installed graw2.exe --build_shaders (headless). It runs the campaign program's build
// first, then (install only) boots the front end hidden for ~30 s to capture the shaders it compiles at every
// start, then builds the front end's. Both builds write the same progress file: the first total seen is the
// campaign's. Then the graphics card and driver the pipelines were built for go to gpu.txt.
setup::Step ShaderStep(const fs::path& install, bool boot_capture, std::vector<std::string> extra_args = {}) {
  return {"Compiling shaders", 2.0, [=](setup::StepContext& ctx) {
            const fs::path exe = install / "graw2.exe";
            const fs::path progress = install / "setup_progress.txt";
            std::error_code ec;
            fs::remove(progress, ec);
            ctx.Detail("Reading the game's shaders");
            uint64_t first_total = 0;
            bool second = false;
            std::vector<std::string> args = {"--build_shaders=true",
                                             "--shader_build_progress_file=" + rex::path_to_utf8(progress)};
            if (!boot_capture) args.push_back("--graw2_build_boot_capture=false");
            args.insert(args.end(), extra_args.begin(), extra_args.end());
            std::string error = setup::RunProgram(exe, args, install, ctx, [&]() {
              uint64_t done, total;
              ReadProgress(progress, &done, &total);
              if (!total) return;
              if (!first_total) first_total = total;
              if (total != first_total) second = true;
              // Campaign 0-70%, the front end's boot (no progress of its own), then the front end 80-100%.
              if (!second) {
                ctx.Progress(0.7 * double(done) / double(total));
                if (done >= total && boot_capture) {
                  ctx.Progress(0.75);
                  ctx.Detail("Menus: capturing the shaders they compile at start (about 30 s)");
                } else {
                  ctx.Detail(fmt::format("Campaign: {} of {} compiled", done, total));
                }
              } else {
                ctx.Progress(0.8 + 0.2 * double(done) / double(total));
                ctx.Detail(fmt::format("Menus: {} of {} compiled", done, total));
              }
            });
            fs::remove(progress, ec);
            if (!error.empty()) return error;
            const std::string gpu = setup::GpuFingerprint();
            if (FILE* f = rex::filesystem::OpenFile(install / kGpuFile, "wb")) {
              fprintf(f, "%s\n", gpu.c_str());
              fclose(f);
            }
            REXLOG_INFO("Setup: shaders compiled for {}", gpu);
            return std::string();
          }};
}

std::vector<setup::Step> MakeSteps(const setup::Choices& c, const fs::path& exe_dir, bool update_only) {
  const fs::path install = c.install_dir;
  const fs::path exe = install / "graw2.exe";
  std::vector<setup::Step> steps;
  if (!update_only) {
    // Again just before copying: the disc may have changed since it was picked.
    const fs::path disc = c.discs[0];
    steps.push_back({"Checking the disc", 0.05, [=](setup::StepContext& ctx) {
                       ctx.Detail(rex::path_to_utf8(disc.filename()));
                       const auto check = CheckGame(disc);
                       ctx.Progress(1.0);
                       return check.ok ? std::string() : check.message;
                     }});
    steps.push_back({"Installing the game", 0.3, [=](setup::StepContext& ctx) {
                       std::error_code ec;
                       if (!fs::exists(exe_dir / "graw2_campaign.exe", ec)) {
                         return std::string("The campaign program (graw2_campaign.exe) isn't next to graw2.exe.");
                       }
                       std::string error = setup::CopyFolder(
                           exe_dir, install, {"licenses", "fonts"},
                           {"graw2.user.toml", "graw2.ico", "setup.txt", "gpu.txt", "setup_progress.txt",
                            "portable.txt", "launch_data.bin", "*.iso", "*.pdb", "*.ilk", "*.exp", "*.lib",
                            "*.bin", "*.part", "*.ninja", ".ninja_deps", ".ninja_log", "*.cmake", "*.rc", "*.in",
                            "*.pc", "*.lnk", "CMakeCache.txt", "compile_commands.json"},
                           ctx);
                       if (!error.empty()) return error;
                       if (!fs::exists(exe, ec) || !fs::exists(install / "graw2_campaign.exe", ec)) {
                         return std::string("The programs (graw2.exe, graw2_campaign.exe) aren't in the install "
                                            "folder.");
                       }
                       // Saves, settings, logs and shaders stay in the install folder (one folder to keep or
                       // delete).
                       MakePortable(install);
                       return std::string();
                     }});
    steps.push_back({"Installing the game", 6.0, [=](setup::StepContext& ctx) {
                       std::error_code ec;
                       // An extracted game folder is copied as it is; a disc image is extracted.
                       if (fs::is_directory(disc, ec)) {
                         return setup::CopyFolder(disc, install / "game", {"*"}, {}, ctx);
                       }
                       return setup::ExtractDiscImage(disc, install / "game", ctx);
                     }});
  }
  steps.push_back(ShaderStep(install, !update_only));
  const bool desktop = c.desktop_shortcut, start_menu = c.start_menu_shortcut;
  steps.push_back({"Creating shortcuts", 0.2, [=](setup::StepContext& ctx) {
                     ctx.Detail("Icon");
                     const fs::path icon = install / kIcon;
                     std::string error = MakeIconFromGame(install / "game", icon);
                     if (!error.empty()) return error;
                     const std::string lnk = std::string(kGameName) + ".lnk";
                     if (start_menu) {
                       ctx.Detail("Start menu");
                       error = setup::MakeShortcut(setup::StartMenuFolder() / fs::u8path(lnk), exe, icon, kGameName);
                       if (!error.empty()) return error;
                     }
                     if (desktop) {
                       ctx.Detail("Desktop");
                       error = setup::MakeShortcut(setup::DesktopFolder() / fs::u8path(lnk), exe, icon, kGameName);
                       if (!error.empty()) return error;
                     }
                     ctx.Progress(1.0);
                     return WriteMarker(install);
                   }});
  return steps;
}

// Bytes of the game: a disc image's files, or an extracted folder's.
uint64_t GameBytes(const fs::path& game) {
  std::error_code ec;
  if (!fs::is_directory(game, ec)) return setup::DiscImageBytes(game);
  uint64_t bytes = 0;
  for (const auto& entry : fs::recursive_directory_iterator(game, ec)) {
    if (entry.is_regular_file(ec)) bytes += entry.file_size(ec);
  }
  return bytes;
}

// The disc check of the setup window: the game's three programs must be the version this port was recompiled
// from (CheckGame). The dump this port was tested with is told by its size (the owner's ISO); any other dump of
// the same version is accepted with a short note.
setup::DiscCheck CheckDisc(const fs::path& path) {
  const auto c = CheckGame(path);
  if (!c.ok) return {false, c.message, false};
  std::error_code ec;
  const bool folder = fs::is_directory(path, ec);
  const bool tested = !folder && fs::file_size(path, ec) == kDiscSize;
  if (tested) return {true, c.message, false};
  return {true,
          folder ? "A game folder: the game's programs are the version this port was made from. Its other files "
                   "weren't compared with the tested dump."
                 : "Not the dump this port was tested with, but the game's programs are the version it was made "
                   "from: it should work.",
          true};
}

bool StartInstalled(const fs::path& install) {
  const fs::path exe = install / "graw2.exe";
  std::wstring cmd = L"\"" + exe.wstring() + L"\"";
  STARTUPINFOW si{};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, install.c_str(), &si, &pi)) {
    REXLOG_ERROR("Setup: couldn't start {} ({})", rex::path_to_utf8(exe), GetLastError());
    return false;
  }
  REXLOG_INFO("Setup: started the installed game (pid {})", pi.dwProcessId);
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return true;
}

// RecompLauncher's setup step prints to the console it is given (a pipe): progress lines and the reason last.
class ConsoleContext : public setup::StepContext {
 public:
  void Progress(double fraction) override {
    fraction_ = std::clamp(fraction, 0.0, 0.99);
    Print();
  }
  void Detail(std::string text) override {
    detail_ = std::move(text);
    Print();
  }
  bool Cancelled() const override { return false; }

 private:
  void Print() {
    std::printf("progress %.3f Compiling shaders: %s\n", fraction_, detail_.c_str());
    std::fflush(stdout);
  }
  double fraction_ = 0;
  std::string detail_;
};

// What a build is for: this release (VERSION next to the exe, else the exe's size), the copy, the GPU.
std::string PrepareKey(const fs::path& exe_dir, const fs::path& game) {
  std::string version;
  if (FILE* f = rex::filesystem::OpenFile(exe_dir / "VERSION", "rb")) {
    char buffer[64] = {};
    if (fgets(buffer, sizeof(buffer), f)) version = buffer;
    fclose(f);
  }
  std::error_code ec;
  if (version.empty()) version = std::to_string(fs::file_size(exe_dir / "graw2.exe", ec));
  return fmt::format("{} {}\n{}\n{}\n", kSetupVersion, version, rex::path_to_utf8(game), setup::GpuFingerprint());
}

}  // namespace

int RunPrepare(const fs::path& exe_dir, const fs::path& game) {
  std::printf("progress 0 Checking your copy of the game\n");
  std::fflush(stdout);
  const auto check = CheckGame(game);
  if (!check.ok) {
    std::printf("wrong-input game %s\n", check.message.c_str());
    std::fflush(stdout);
    return 2;
  }
  const fs::path data = RecompLauncherData().empty() ? exe_dir / "userdata" : RecompLauncherData();
  const fs::path marker = data / "cache" / "prepared.txt";
  const std::string key = PrepareKey(exe_dir, game);
  std::string saved;
  if (FILE* f = rex::filesystem::OpenFile(marker, "rb")) {
    char buffer[4096] = {};
    saved.assign(buffer, fread(buffer, 1, sizeof(buffer) - 1, f));
    fclose(f);
  }
  if (saved == key) {
    std::printf("progress 1 Already built\n");
    std::fflush(stdout);
    return 0;
  }
  std::error_code ec;
  fs::remove(marker, ec);  // a build cut short never looks finished
  fs::create_directories(marker.parent_path(), ec);
  ConsoleContext ctx;
  const std::string error = ShaderStep(exe_dir, true, {"--game_data_root=" + rex::path_to_utf8(game)}).run(ctx);
  if (!error.empty()) {
    std::printf("The shaders couldn't be compiled: %s\n", error.c_str());
    std::fflush(stdout);
    return 1;
  }
  if (FILE* f = rex::filesystem::OpenFile(marker, "wb")) {
    fwrite(key.data(), 1, key.size(), f);
    fclose(f);
  }
  std::printf("progress 1 Shaders compiled\n");
  std::fflush(stdout);
  return 0;
}

namespace {

// Exit code for Play under RecompLauncher without a playable copy (the manifest's exit_codes explains it).
constexpr int kNoGameExitCode = 3;

}  // namespace

bool RunSetup(const fs::path& exe_dir, bool scripted, fs::path* game_path) {
  const bool test = !rex::cvar::GetFlagByName("setup_test_choices").empty();
  // Under RecompLauncher the launcher installs, checks the copy (title ID) and runs the shader step ("prepare"):
  // Play goes straight into the game, never copies the program, makes shortcuts or opens a window first.
  if (UnderRecompLauncher() && !test) {
    if (CheckGame(*game_path).ok || IsRelaunch() || rex::cvar::GetFlagByName("build_shaders") == "true" ||
        rex::cvar::GetFlagByName("graw2_capture_boot_shaders") == "true") {
      return true;
    }
    REXLOG_ERROR("Setup: RecompLauncher started the game without a playable copy ({})",
                 rex::path_to_utf8(*game_path));
    std::exit(kNoGameExitCode);
  }
  // The setup's own runs (shader build, the front end's hidden boot) and relaunches from the campaign.
  if (!REXCVAR_GET(graw2_setup) || rex::cvar::GetFlagByName("build_shaders") == "true" ||
      rex::cvar::GetFlagByName("graw2_capture_boot_shaders") == "true" || IsRelaunch()) {
    return true;
  }
  const bool playable = CheckGame(*game_path).ok;
  const int marker = ReadMarker(exe_dir);
  // An installed copy (scripted runs too): a new graphics card or driver gets its pipelines before play.
  if (playable && marker >= kSetupVersion && !test && !REXCVAR_GET(graw2_setup_force)) {
    if (!REXCVAR_GET(graw2_gpu_check)) return true;
    const std::string gpu = setup::GpuFingerprint();
    const std::string saved = ReadGpuFile(exe_dir);
    if (gpu.empty() || gpu == saved) return true;
    REXLOG_INFO("Setup: graphics card or driver changed ({} -> {}): updating the shaders",
                saved.empty() ? std::string("none saved") : saved, gpu);
    setup::Options update;
    update.game_name = kGameName;
    update.window_title = kGameName;
    update.intro = "Updating shaders for your new graphics driver.";
    update.run_at_once = true;
    update.play_when_done = true;
    update.preset.install_dir = exe_dir;
    update.window_icon = exe_dir / kIcon;
    update.make_steps = [exe_dir](const setup::Choices&) {
      return std::vector<setup::Step>{ShaderStep(exe_dir, false)};
    };
    return setup::Run(update, nullptr) != setup::Outcome::kClosed;
  }
  if (scripted && !test) return true;
  const bool update = playable && marker > 0 && marker < kSetupVersion;
  if (playable && !update && !REXCVAR_GET(graw2_setup_force) && !test) return true;

  setup::Options options;
  options.game_name = kGameName;
  options.intro = "Installs the game from your own disc image or extracted game folder. They are only read.";
  setup::DiscSlot slot{"Game disc", kDiscName, kDiscSize, kDiscSha1, false, ""};
  slot.allow_folder = true;  // a disc image, or a folder already extracted from one
  options.discs.push_back(slot);
  options.check_disc = [](size_t, const fs::path& p) { return CheckDisc(p); };
  options.disc_icon = [](size_t, const fs::path& p) -> fs::path {
    wchar_t temp[MAX_PATH] = {};
    if (!GetTempPathW(MAX_PATH, temp)) return {};
    const fs::path ico = fs::path(temp) / L"graw2_setup.ico";
    return MakeIconFromGame(p, ico).empty() ? ico : fs::path();
  };
  options.window_icon = exe_dir / kIcon;
  options.space_needed = [](const setup::Choices& c) {
    uint64_t bytes = uint64_t(1536) << 20;  // the programs, shaders, saves, logs
    if (!c.discs.empty() && !c.discs[0].empty()) bytes += GameBytes(c.discs[0]);
    return bytes;
  };
  options.make_steps = [exe_dir, update](const setup::Choices& c) { return MakeSteps(c, exe_dir, update); };
  options.done_text =
      "Start it from the Start menu or the desktop. Your disc image isn't needed any more. The options are in "
      "PC SETTINGS in the game's main menu and pause menu.";
  options.preset.discs.resize(1);
  if (update) {
    options.run_at_once = true;
    options.preset.install_dir = exe_dir;
    options.preset.desktop_shortcut = false;  // kept as they are
    options.preset.start_menu_shortcut = false;
    options.intro = "Updating the install for this version of the port.";
  } else {
    if (marker > 0) options.preset.install_dir = exe_dir;  // run again where it is installed (repair)
    // A disc image next to the program is filled in.
    if (const fs::path found = FindGame(exe_dir); found.extension() == ".iso") options.preset.discs[0] = found;
  }

  setup::Choices chosen;
  switch (setup::Run(options, &chosen)) {
    case setup::Outcome::kUnavailable:
      return playable;
    case setup::Outcome::kClosed:
      return false;
    case setup::Outcome::kPlay:
      break;
  }
  std::error_code ec;
  if (fs::equivalent(chosen.install_dir, exe_dir, ec)) {
    if (!update) *game_path = exe_dir / "game";
    return true;
  }
  StartInstalled(chosen.install_dir);
  return false;
}

#endif

}  // namespace graw2
