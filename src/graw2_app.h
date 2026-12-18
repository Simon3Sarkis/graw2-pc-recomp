// graw2 - ReXGlue Recompiled Project (Tom Clancy's Ghost Recon Advanced Warfighter 2, Xbox 360)
//
// The front-end app (default.xex): setup on the first start, shader preparation, the relaunch into the
// campaign program.

#pragma once

#include <atomic>
#include <chrono>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/logging.h>
#include <rex/rex_app.h>
#include <rex/runtime.h>
#include <rex/ui/window.h>
#include <rex/ui/windowed_app_context.h>

#include "graw2_launcher.h"
#include "graw2_relaunch.h"
#include "graw2_shader_prep.h"

REXCVAR_DECLARE(bool, launcher);
REXCVAR_DECLARE(bool, graw2_front_end_own_store);
REXCVAR_DECLARE(bool, graw2_exit_now);
REXCVAR_DECLARE(bool, graw2_open_setup_now);
REXCVAR_DECLARE(bool, graw2_capture_boot_shaders);
REXCVAR_DECLARE(std::string, graw2_front_end_centroid_patterns);

class Graw2App : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;

  static std::unique_ptr<rex::ui::WindowedApp> Create(rex::ui::WindowedAppContext& ctx) {
    return std::unique_ptr<Graw2App>(new Graw2App(ctx, "graw2", graw2_PPCImageConfig));
  }

  // The player's settings (graw2.user.toml, both programs) on top of the shipped graw2.toml; scripted
  // runs leave them out so they repeat. Loaded here, before the game location is decided (command-line
  // values still win).
  void OnConfigurePaths(rex::PathConfig& paths) override {
    const auto exe_dir = rex::filesystem::GetExecutableFolder();
    if (!graw2::IsScriptedRun() && !REXCVAR_GET(graw2_capture_boot_shaders)) {
      paths.config_path = graw2::UserSettingsPath();
      rex::cvar::LoadConfig(paths.config_path);
    }
    // game_data_root (command line or settings), else game\ or a .iso next to the exe.
    if (const auto found = graw2::FindGame(exe_dir); !found.empty()) paths.game_data_root = found;
    user_data_root_ = paths.user_data_root;
    // The campaign program gets the base folder (from the same command line, or its default); the front end
    // its own store below it (graw2_front_end_own_store).
    bool patterns_given = false;
    for (const auto& a : graw2::OwnArguments()) {
      patterns_given |= a.rfind(L"--vulkan_offline_centroid_patterns", 0) == 0;
    }
    if (const auto patterns = REXCVAR_GET(graw2_front_end_centroid_patterns);
        patterns != "same" && !patterns_given) {
      // A GPU plugin cvar, registered after this: given as a command-line value, which waits for it.
      rex::cvar::SetFlagFromCommandLine("vulkan_offline_centroid_patterns", patterns);
    }
    base_cache_root_ = paths.cache_root;
    if (REXCVAR_GET(graw2_front_end_own_store) && !paths.cache_root.empty()) {
      paths.cache_root = paths.cache_root / "front_end";
    }
  }

  // The setup window: on the first start (or after an update, or when the game check fails, or with
  // launcher = true). Never in scripted runs, shader builds or a relaunch from the campaign.
  std::optional<rex::PathConfig> OnFinalizePaths(
      const rex::PathConfig& defaults, std::function<void(rex::PathConfig)> resume) override {
    const bool game_ok = graw2::CheckGame(defaults.game_data_root).ok;
    if (graw2::IsScriptedRun() || graw2::IsRelaunch() || REXCVAR_GET(graw2_capture_boot_shaders) ||
        !imgui_drawer() ||
        (game_ok && graw2::SetupDone() && !REXCVAR_GET(launcher))) {
      return defaults;
    }
    rex::ui::LauncherDialog::Options options;
    options.title = "Ghost Recon Advanced Warfighter 2";
    options.subtitle = "PC port (work in progress)";
    options.game_path = defaults.game_data_root;
    options.settings_path = graw2::UserSettingsPath();
    options.defaults_path = rex::filesystem::GetExecutableFolder() / "graw2.toml";
    options.picker_hint =
        "Select your Ghost Recon Advanced Warfighter 2 (Xbox 360) disc image (.iso). It is read as it "
        "is, nothing is copied.";
    // Build shaders: this program again without a window; it builds the campaign program's first.
    options.build_shaders_args = [this, defaults](const std::filesystem::path& game) {
      return std::vector<std::string>{
          "--build_shaders=true", "--launcher=false",
          "--game_data_root=" + rex::path_to_utf8(game),
          "--user_data_root=" + rex::path_to_utf8(defaults.user_data_root),
          "--cache_root=" + rex::path_to_utf8(base_cache_root_)};
    };
    auto play = [this, defaults, resume](const std::filesystem::path& game) {
      rex::PathConfig paths = defaults;
      paths.game_data_root = game;
      graw2::MakeIconFromGame(game);
      graw2::MarkSetupDone();
      app_context().CallInUIThreadDeferred([this, paths, resume]() {
        launcher_.reset();
        resume(paths);
      });
    };
    auto quit = [this]() {
      app_context().CallInUIThreadDeferred([this]() {
        launcher_.reset();
        app_context().QuitFromUIThread();
      });
    };
    if (auto* w = window()) graw2::ApplyWindowIcon(w->GetNativeWindowHandle());
    launcher_ = std::make_unique<rex::ui::LauncherDialog>(imgui_drawer(), window(), std::move(options),
                                                          graw2::CheckGame, std::move(play),
                                                          std::move(quit));
    return std::nullopt;
  }

  // Shaders and pipelines from the recipe, before the SDK builds the stored ones (no first-use
  // stutter). A shader build (setup) runs the campaign program's build first, into the same store.
  void OnPreLaunchModule() override {
    if (rex::cvar::Query<bool>("build_shaders")) {
      graw2::BuildOtherProgramShaders("graw2_campaign");
      if (REXCVAR_GET(graw2_front_end_own_store)) graw2::CaptureFrontEndBootShaders();
    }
    graw2::PrepareShaders(runtime(), graw2::Program::kFrontEnd);
  }

  void OnPostSetup() override {
    if (auto* w = window()) graw2::ApplyWindowIcon(w->GetNativeWindowHandle());
    if (REXCVAR_GET(graw2_capture_boot_shaders)) {
      StartBootCapture();
      return;
    }
    // Main menu > Exit game / PC settings > yes (src/graw2_pc_menu.cpp sets the flags): close the game the way
    // the window's close does, after starting the setup window for PC settings. Checked 10 times a second.
    exit_watch_ = std::thread([this]() {
      while (!exit_watch_stop_.load()) {
        const bool setup = REXCVAR_GET(graw2_open_setup_now);
        if (setup || REXCVAR_GET(graw2_exit_now)) {
          if (setup && !graw2::OpenSetupWindow()) {
            // No setup window (graw2.exe missing): keep the game (the campaign is back at its menu).
            rex::cvar::SetFlagByName("graw2_open_setup_now", "false");
            continue;
          }
          REXLOG_INFO("graw2: {}: closing", setup ? "PC settings" : "Exit game");
          app_context().CallInUIThreadDeferred([this]() {
            if (auto* w = window()) w->RequestClose();  // as the SDK's own quit dialog does
          });
          return;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
      }
    });
  }

  // Shader build's boot run (CaptureFrontEndBootShaders): hidden window; closes once the game has made
  // shaders, 30 s have passed (title screen) and none came for 8 s, or after 4 minutes.
  void StartBootCapture() {
#if defined(_WIN32)
    if (auto* w = window()) ShowWindow(static_cast<HWND>(w->GetNativeWindowHandle()), SW_HIDE);
#endif
    exit_watch_ = std::thread([this]() {
      const auto start = std::chrono::steady_clock::now();
      while (!exit_watch_stop_.load()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
        const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        const size_t made = graw2::CreatedShaderCount();
        // At least 30 s: the title screen (~19 s in) makes 2 more after the boot's 770 (oc6).
        if ((made && s > 30 && graw2::MsSinceLastCreatedShader() > 8000) || s > 240) {
          REXLOG_INFO("graw2: boot shader capture: {} shaders made by the game in {:.1f} s, closing", made, s);
          app_context().CallInUIThreadDeferred([this]() {
            if (auto* w = window()) w->RequestClose();
          });
          return;
        }
      }
    });
  }

  void OnShutdown() override {
    exit_watch_stop_ = true;
    if (exit_watch_.joinable()) exit_watch_.join();
  }

  // The title asked for another of the disc's programs (front end <-> campaign): start its exe.
  bool OnTitleLaunchRequest(const std::string& guest_path, uint32_t flags,
                            const std::vector<uint8_t>& launch_data) override {
    return graw2::LaunchProgram(guest_path, flags, launch_data, user_data_root_);
  }

 private:
  std::filesystem::path user_data_root_;
  std::filesystem::path base_cache_root_;
  std::thread exit_watch_;
  std::atomic<bool> exit_watch_stop_{false};
  std::unique_ptr<rex::ui::LauncherDialog> launcher_;
};
