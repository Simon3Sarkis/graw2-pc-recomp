// graw2 - ReXGlue Recompiled Project (Tom Clancy's Ghost Recon Advanced Warfighter 2, Xbox 360)
//
// The front-end app (default.xex): setup on the first start, shader preparation, the relaunch into the
// campaign program.

#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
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
    if (!graw2::IsScriptedRun()) {
      paths.config_path = graw2::UserSettingsPath();
      rex::cvar::LoadConfig(paths.config_path);
    }
    // game_data_root (command line or settings), else game\ or a .iso next to the exe.
    if (const auto found = graw2::FindGame(exe_dir); !found.empty()) paths.game_data_root = found;
    user_data_root_ = paths.user_data_root;
  }

  // The setup window: on the first start (or after an update, or when the game check fails, or with
  // launcher = true). Never in scripted runs, shader builds or a relaunch from the campaign.
  std::optional<rex::PathConfig> OnFinalizePaths(
      const rex::PathConfig& defaults, std::function<void(rex::PathConfig)> resume) override {
    const bool game_ok = graw2::CheckGame(defaults.game_data_root).ok;
    if (graw2::IsScriptedRun() || graw2::IsRelaunch() || !imgui_drawer() ||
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
    options.build_shaders_args = [defaults](const std::filesystem::path& game) {
      return std::vector<std::string>{
          "--build_shaders=true", "--launcher=false",
          "--game_data_root=" + rex::path_to_utf8(game),
          "--user_data_root=" + rex::path_to_utf8(defaults.user_data_root),
          "--cache_root=" + rex::path_to_utf8(defaults.cache_root)};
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
    }
    graw2::PrepareShaders(runtime(), graw2::Program::kFrontEnd);
  }

  void OnPostSetup() override {
    if (auto* w = window()) graw2::ApplyWindowIcon(w->GetNativeWindowHandle());
  }

  // The title asked for another of the disc's programs (front end <-> campaign): start its exe.
  bool OnTitleLaunchRequest(const std::string& guest_path, uint32_t flags,
                            const std::vector<uint8_t>& launch_data) override {
    return graw2::LaunchProgram(guest_path, flags, launch_data, user_data_root_);
  }

 private:
  std::filesystem::path user_data_root_;
  std::unique_ptr<rex::ui::LauncherDialog> launcher_;
};
