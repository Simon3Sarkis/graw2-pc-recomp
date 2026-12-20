// graw2 - ReXGlue Recompiled Project (GRAW 2 campaign, YETI engine)
//
// The campaign app (Yeti_Final_Xenon.xex + AI_X360_F.xex): paths, PC SETTINGS and Exit game from the pause menu,
// shader preparation, the relaunch back to the front end.

#pragma once

#include <atomic>
#include <chrono>
#include <filesystem>
#include <memory>
#include <thread>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/logging.h>
#include <rex/rex_app.h>
#include <rex/ui/overlay/launcher_overlay.h>

namespace rex::ui {
class Window;
}
namespace graw2 {
void AttachMenuMouse(rex::ui::Window* window);  // graw2_menu_mouse.cpp
}

#include "../../src/graw2_launcher.h"
#include "../../src/graw2_relaunch.h"
#include "../../src/graw2_shader_prep.h"

class Graw2CampaignApp : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;

  static std::unique_ptr<rex::ui::WindowedApp> Create(rex::ui::WindowedAppContext& ctx) {
    return std::unique_ptr<Graw2CampaignApp>(new Graw2CampaignApp(ctx, "graw2_campaign", graw2_campaign_PPCImageConfig));
  }

  // This program is the campaign exe on the disc; the front end (default.xex) launches it.
  void OnLoadXexImage(std::string& xex_image) override { xex_image = "game:\\Yeti_Final_Xenon.xex"; }

  // The player's settings (graw2.user.toml, shared with the front end, which ran the setup) on top of
  // the shipped settings; scripted runs leave them out. The game: as the front end found it.
  void OnConfigurePaths(rex::PathConfig& paths) override {
    const auto exe_dir = rex::filesystem::GetExecutableFolder();
    graw2::WaitForRestartingProcess();  // a restart from PC SETTINGS: the old process first ends
    graw2::ApplyPortablePaths(paths);
    if (!graw2::IsScriptedRun()) {
      paths.config_path = graw2::UserSettingsPath();
      rex::cvar::LoadConfig(paths.config_path);
      graw2::ApplyDisplayDefaults(paths.config_path);
      graw2::ApplyRecompLauncherMode();
    } else if (graw2::IsRestart() && !paths.user_data_root.empty()) {
      // A scripted run restarted by PC SETTINGS: the settings it saved (its own user-data folder).
      paths.config_path = paths.user_data_root / "graw2.user.toml";
      rex::cvar::LoadConfig(paths.config_path);
    }
    if (const auto found = graw2::FindGame(exe_dir); !found.empty()) paths.game_data_root = found;
    user_data_root_ = paths.user_data_root;
    // Hor+ test (PLAN 7.6; graw2_ai_hooks.cpp): a wider render target and the picture shown at its shape. GPU plugin
    // cvars, registered after this: given as command-line values, which wait for them.
    if (const double wide = REXCVAR_QUERY(double, graw2_wide_aspect); wide > 16.0 / 9.0 + 0.01) {
      rex::cvar::SetFlagFromCommandLine("draw_resolution_scale_x_factor", std::to_string(wide / (16.0 / 9.0)));
      rex::cvar::SetFlagFromCommandLine("present_display_aspect", std::to_string(wide));
      // The HUD at its own shape, its corners at the picture's sides (run hud2_m00, NOTES 37): the campaign's 2D
      // shaders BC85A072 (HUD, text; screen rows in c0-c3) and 5E866387 (their stencil masks), mode t. They test
      // depth (DEPTHCONTROL 00700762 / 66), so not depth-off only. The full-frame copies (0A6D1DD7) stay as drawn.
      if (REXCVAR_QUERY(bool, graw2_wide_hud)) {
        rex::cvar::SetFlagFromCommandLine("ui_squeeze_vs", "BC85A0722BC60F1F:t,5E86638787777C19:t");
        rex::cvar::SetFlagFromCommandLine("ui_squeeze_x", std::to_string((16.0 / 9.0) / wide));
        rex::cvar::SetFlagFromCommandLine("ui_squeeze_depth_off_only", "false");
        rex::cvar::SetFlagFromCommandLine("ui_wide_hud", "true");
      }
    }
  }

  // Just the game's name: no version, build or other numbers.
  std::string GetWindowTitle() const override { return graw2::kGameName; }

  void OnPostSetup() override {
    graw2::LogDisplayDefaults();
    if (auto* w = window()) graw2::ApplyWindowIcon(w->GetNativeWindowHandle());
    graw2::AttachMenuMouse(window());  // the mouse and Esc in the campaign's menus (graw2_menu_mouse.cpp)
    // Pause menu > PC settings (the AI DLL hook sets graw2_open_pc_settings_now): the PC SETTINGS pages over the
    // paused game. Exit game > Yes (graw2_exit_now): close the game the way the window's close does. Checked 10
    // times a second.
    exit_watch_ = std::thread([this]() {
      while (!exit_watch_stop_.load()) {
        if (REXCVAR_QUERY(bool, graw2_open_pc_settings_now)) {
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
        if (REXCVAR_QUERY(bool, graw2_exit_now)) {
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

  // PC SETTINGS: the SDK's settings pages in their in-game form over the paused game (game input held back).
  void OpenPcSettings() {
    if (settings_ || !imgui_drawer() || !REXCVAR_QUERY(bool, graw2_test_overlay_settings)) return;
    REXLOG_INFO("graw2: PC SETTINGS opened");
    settings_ = graw2::MakePcSettings(
        imgui_drawer(), window(), user_data_root_, "graw2_campaign.toml",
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

  void OnShutdown() override {
    exit_watch_stop_ = true;
    if (exit_watch_.joinable()) exit_watch_.join();
  }

  // Shaders and pipelines from the recipe, before the SDK builds the stored ones (no first-use stutter).
  void OnPreLaunchModule() override { graw2::PrepareShaders(runtime(), graw2::Program::kCampaign); }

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
