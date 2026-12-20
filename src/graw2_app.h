// graw2 - ReXGlue Recompiled Project (Tom Clancy's Ghost Recon Advanced Warfighter 2, Xbox 360)
//
// The front-end app (default.xex): the setup window on the first start (graw2_install.cpp), shader preparation,
// PC SETTINGS, the relaunch into the campaign program.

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

#include "graw2_install.h"
#include "graw2_launcher.h"
#include "graw2_relaunch.h"
#include "graw2_shader_prep.h"

REXCVAR_DECLARE(bool, graw2_build_boot_capture);
REXCVAR_DECLARE(bool, graw2_front_end_own_store);
REXCVAR_DECLARE(bool, graw2_exit_now);
REXCVAR_DECLARE(bool, graw2_open_pc_settings_now);
REXCVAR_DECLARE(bool, graw2_capture_boot_shaders);
REXCVAR_DECLARE(bool, graw2_prepare);
REXCVAR_DECLARE(std::string, graw2_front_end_centroid_patterns);

namespace graw2 {
void AttachMenuMouse(rex::ui::Window* window);  // campaign/src/graw2_menu_mouse.cpp (GRAW2_FRONT_END)
}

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
    graw2::WaitForRestartingProcess();  // a restart from PC SETTINGS: the old process first ends
    graw2::ApplyPortablePaths(paths);
    if (!graw2::IsScriptedRun() && !REXCVAR_GET(graw2_capture_boot_shaders)) {
      paths.config_path = graw2::UserSettingsPath();
      rex::cvar::LoadConfig(paths.config_path);
      graw2::ApplyDisplayDefaults(paths.config_path);
      graw2::ApplyRecompLauncherMode();
    } else if (graw2::IsRestart() && !paths.user_data_root.empty()) {
      // A scripted run restarted by PC SETTINGS: the settings it saved (its own user-data folder).
      paths.config_path = paths.user_data_root / "graw2.user.toml";
      rex::cvar::LoadConfig(paths.config_path);
    }
    // game_data_root (command line or settings), else game\ or a .iso next to the exe.
    if (const auto found = graw2::FindGame(exe_dir); !found.empty()) paths.game_data_root = found;
    // RecompLauncher's setup step (packaging/recomplauncher.json "prepare"): the shaders, no window, then exit.
    if (REXCVAR_GET(graw2_prepare)) std::exit(graw2::RunPrepare(exe_dir, paths.game_data_root));
    // No playable game (the first start), an update that redoes part of the install, or a new graphics
    // driver: the setup window (graw2_install.cpp) before the game's window. Closed, or the installed copy
    // started in this one's place: this process ends here.
    if (!graw2::RunSetup(exe_dir, graw2::IsScriptedRun(), &paths.game_data_root)) {
      std::exit(0);
    }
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
    if (REXCVAR_GET(graw2_front_end_own_store) && !paths.cache_root.empty()) {
      paths.cache_root = paths.cache_root / "front_end";
    }
  }

  // Just the game's name: no version, build or other numbers.
  std::string GetWindowTitle() const override { return graw2::kGameName; }

  // Shaders and pipelines from the recipe, before the SDK builds the stored ones (no first-use
  // stutter). A shader build (setup) runs the campaign program's build first, into the same store.
  void OnPreLaunchModule() override {
    if (rex::cvar::Query<bool>("build_shaders")) {
      graw2::BuildOtherProgramShaders("graw2_campaign");
      if (REXCVAR_GET(graw2_front_end_own_store) && REXCVAR_GET(graw2_build_boot_capture)) {
        graw2::CaptureFrontEndBootShaders();
      }
    }
    graw2::PrepareShaders(runtime(), graw2::Program::kFrontEnd);
  }

  void OnPostSetup() override {
    graw2::LogDisplayDefaults();
    if (auto* w = window()) graw2::ApplyWindowIcon(w->GetNativeWindowHandle());
    graw2::AttachMenuMouse(window());  // the mouse in the front end's menus (campaign/src/graw2_menu_mouse.cpp)
    if (REXCVAR_GET(graw2_capture_boot_shaders)) {
      StartBootCapture();
      return;
    }
    // Main menu > PC Settings / Exit Game > yes (src/graw2_pc_menu.cpp sets the flags): the PC SETTINGS pages
    // over the menu, or close the game the way the window's close does. Checked 10 times a second.
    exit_watch_ = std::thread([this]() {
      while (!exit_watch_stop_.load()) {
        if (REXCVAR_GET(graw2_open_pc_settings_now)) {
          rex::cvar::SetFlagByName("graw2_open_pc_settings_now", "false");
          app_context().CallInUIThreadDeferred([this]() { OpenPcSettings(); });
        }
        if (REXCVAR_QUERY(bool, graw2_restart_now)) {
          rex::cvar::SetFlagByName("graw2_restart_now", "false");
          if (graw2::RestartSelf()) {
            app_context().CallInUIThreadDeferred([this]() {
              if (auto* w = window()) w->RequestClose();
            });
            return;
          }
        }
        if (REXCVAR_GET(graw2_exit_now)) {
          REXLOG_INFO("graw2: Exit game: closing");
          app_context().CallInUIThreadDeferred([this]() {
            if (auto* w = window()) w->RequestClose();  // as the SDK's own quit dialog does
          });
          return;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
      }
    });
  }

  // PC SETTINGS: the SDK's settings pages in their in-game form over the paused menu (game input held back while
  // they are open). Choices go to graw2.user.toml; those the running game can't take apply at the next start.
  void OpenPcSettings() {
    if (settings_ || !imgui_drawer() || !REXCVAR_QUERY(bool, graw2_test_overlay_settings)) return;
    REXLOG_INFO("graw2: PC SETTINGS opened");
    settings_ = graw2::MakePcSettings(
        imgui_drawer(), window(), user_data_root_, "graw2.toml",
        [this]() {
          app_context().CallInUIThreadDeferred([this]() {
            settings_.reset();
            SetGuestInputBlocked(false);
          });
        },
        [this]() {
          app_context().CallInUIThreadDeferred([this]() {
            settings_.reset();
            if (auto* w = window()) w->RequestClose();
          });
        });
    SetGuestInputBlocked(true);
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
  std::thread exit_watch_;
  std::atomic<bool> exit_watch_stop_{false};
  std::unique_ptr<rex::ui::LauncherDialog> settings_;  // PC SETTINGS
};
