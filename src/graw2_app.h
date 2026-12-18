// graw2 - ReXGlue Recompiled Project (Tom Clancy's Ghost Recon Advanced Warfighter 2, Xbox 360)
//
// The app. Stage A (1:1): only paths. PC features come in Stage B (see PLAN.md).

#pragma once

#include <filesystem>
#include <memory>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/rex_app.h>

#include "graw2_relaunch.h"
#include "graw2_shader_prep.h"

class Graw2App : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;

  static std::unique_ptr<rex::ui::WindowedApp> Create(rex::ui::WindowedAppContext& ctx) {
    return std::unique_ptr<Graw2App>(new Graw2App(ctx, "graw2", graw2_PPCImageConfig));
  }

  // A relative game folder resolves next to the exe; with none given, the extracted disc in game\ beside it.
  void OnConfigurePaths(rex::PathConfig& paths) override {
    const auto exe_dir = rex::filesystem::GetExecutableFolder();
    if (paths.game_data_root.is_relative()) {
      paths.game_data_root = exe_dir / paths.game_data_root;
    }
    if (!std::filesystem::exists(paths.game_data_root / "default.xex") &&
        std::filesystem::exists(exe_dir / "game" / "default.xex")) {
      paths.game_data_root = exe_dir / "game";
    }
    user_data_root_ = paths.user_data_root;
  }

  // Shaders and pipelines from the recipe, before the SDK builds the stored ones (no first-use stutter).
  void OnPreLaunchModule() override { graw2::PrepareShaders(runtime(), graw2::Program::kFrontEnd); }

  // The title asked for another of the disc's programs (front end <-> campaign): start its exe.
  bool OnTitleLaunchRequest(const std::string& guest_path, uint32_t flags,
                            const std::vector<uint8_t>& launch_data) override {
    return graw2::LaunchProgram(guest_path, flags, launch_data, user_data_root_);
  }

 private:
  std::filesystem::path user_data_root_;
};
