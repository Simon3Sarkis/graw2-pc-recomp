// graw2 - ReXGlue Recompiled Project (GRAW 2 campaign, YETI engine)
//
// The campaign app (Yeti_Final_Xenon.xex + AI_X360_F.xex). Stage A (1:1): only paths. PC features come in Stage B (see PLAN.md).

#pragma once

#include <atomic>
#include <chrono>
#include <filesystem>
#include <memory>
#include <thread>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/rex_app.h>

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
    if (!graw2::IsScriptedRun()) {
      paths.config_path = graw2::UserSettingsPath();
      rex::cvar::LoadConfig(paths.config_path);
    }
    if (const auto found = graw2::FindGame(exe_dir); !found.empty()) paths.game_data_root = found;
    user_data_root_ = paths.user_data_root;
  }

  void OnPostSetup() override {
    if (auto* w = window()) graw2::ApplyWindowIcon(w->GetNativeWindowHandle());
    // Pause menu > Exit game / PC settings > Yes (AI DLL hooks set graw2_exit_now / graw2_open_setup_now):
    // close the game the way the window's close does, after starting the setup window for PC settings.
    // Checked 10 times a second.
    exit_watch_ = std::thread([this]() {
      while (!exit_watch_stop_.load()) {
        const bool setup = REXCVAR_QUERY(bool, graw2_open_setup_now);
        if (setup || REXCVAR_QUERY(bool, graw2_exit_now)) {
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
};
