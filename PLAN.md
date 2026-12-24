# Ghost Recon Advanced Warfighter 2 (Xbox 360) PC port: plan

## Resume here (2026-12-24, 03:05: paused on the owner's word; the PC and the Deck are Twisted Metal's)

Nothing of GRAW 2 runs or waits. Go on only when the coordinator has taken `_shared/locks/quiet-owner-pause.lock` away and says so. All work is on the local branches `wip-pause` (here and in the SDK, SDK = wip-bands 6a0d8af3);
the working tree is the same code. Nothing of it is on GitHub, and nothing of the SDK may be pushed before the owner has answered the licence question about `function.h`.

| Next | Command | Needs | Answers |
|---|---|---|---|
| 1. Part `bands` (2 runs, 9 min, hidden, 1x) | `bash work/run_part.sh bands first` starts 1 and 2 together | work/bin_53, built | Is the scene drawn once instead of three times the same to the pixel? Scenes merged, reasons, occlusion queries (NOTES 82; `tools/bands_diff.py` gives the verdict) |
| 2. Part `first` (3 runs, 8 min) | as above, or `bash work/run_part.sh first` | work/bin_50, built | Hidden mode, menu hand-over, mouse and keys, yellow square (table below) |
| 3. Linux build with merged bands | `bash work/b/chain56.sh` | the build line; WSL allowed | 876 of 1082 pieces were done without an error at 03:04; ends in dist/deck_bands |
| 4. The Deck, about 90 min | `bash work/run_deck50.sh` | Forza 3's or the coordinator's word, never a free deck.lock alone; look at the screen first if the owner uses it | First half: where the frame time goes, old package (NOTES 81). Second half, if dist/deck_bands is there: merged bands off and on, watts, goggles |
| 5. The 4K crash | ways 1 to 3 of NOTES 79, only through work/crash_run.sh | **the owner's own yes, for each run** | Whether the cure `vulkan_offline_exact_inputs` holds |

After 1: one commit of the merged bands for the SDK session, apart from everything else (it wants them for `shared`). After 3: write to the coordinator. If a script of these is killed hard on the Deck: `STOP=1 bash work/deck50.sh`.

## Before that (2026-12-23, 21:00)

**Built, not run** (NOTES 72, 75, 76, 78): everything that waited, in work/bin_50 (both programs, hidden switch); work/bin_51 is the same with the 4K crash's possible cure. The code is on the
local branches `wip-pause` (here and SDK) and SDK `wip-g3`; it goes to main only after its run. The open changes in the working tree are the same code.

**Runs, only hidden and only after the coordinator's word:** `bash work/run_part.sh <part>` (through Top Spin 3's work/pc.py).

| Part | Decides | Passed when | Time |
|---|---|---|---|
| `first` h50_handover (mission 1, 1x) | does the hidden mode work with this game; no bright game around Options; field of view 95 leaves the intro alone | exit 0, burst_check finds 0 pictures, n1 wider than pause_marks_m01's m0_play | 2.5 min |
| `first` h50_mouse | our menu with keys and mouse; which drawing step makes the yellow square | exit 0 (needs the field of view set to 80 by keys and clicks alone), pictures looked at; the square missing in exactly one snap | 3 min |
| `first` h50_front | does the switch reach the campaign started by the front end | exit 0, both logs say "the window stays hidden", pc.py saw no window (72) | 2 min |
| (the same logs) | the driver cache's limit | second campaign start reads what the first wrote, no "begun afresh" below 1 GiB | - |

**Merged bands (G8, NOTES 82):** built for Windows (work/bin_53), off by default, not run. `bash work/run_part.sh bands` (missions 1 and 4, 1x, about 9 min; after the coordinator's word): passed when `tools/bands_diff.py` says so. Linux
build: the working tree as it is (SDK wip-pause = wip-bands 6a0d8af3). Then the Deck: watts and FPS with and without, in turns.

**The 4K crash: no run without the owner's own yes** (NOTES 79 has the ways, what each proves and its risk; locks in tools/run_script.ps1 and work/crash_run.sh).

Not in the list: a multiplayer match with the mouse (no script reaches one yet), vehicles with the field of view, another language, 21:9, 4K menu. The next Linux build is the first with x86-64-v3 (NOTES 78): measure the Deck anew. The Deck, with the build that is on it: `bash work/run_deck50.sh` (NOTES 81: the limit, passes and threads in missions 1 and 4; the menu with the mouse in mission 1).

**After the runs:** passed parts to main, the cure on in config/graw2.runtime.toml, the cache limit and the menu's changes offered to the SDK session for all games; hide the yellow square; the menu on by default only when all its rows above passed.

## Update (2026-12-22, 03:00): NOTES 48 to 61

1. **G3, the 4K crash in mission 0's intro: 14 of 14 runs that reached the moment with offline pipelines lost the GPU** (NOTES 57, 59, 60), at the cut to the
   soldier. 3x is the default on a 4K display, so this comes before a release. Found: only the draws of pixel shader
   5F5A757A3BBA94EF, and only with offline pipelines (NOTES 62). Its library, link, SPIR-V inputs, layouts and formats are ruled out (NOTES 66, 71, 72). Next, after 14:30: `debug_link_only_ps` and g3f in one go (NOTES 76); then a fix that builds nothing in play.
2. **The port's pause menu** (NOTES 53, 61): opens and looks right on PC and Deck (NOTES 63, 64), off by default (`graw2_pause_menu`). Every row but Quit to Desktop
   seen with a controller (NOTES 69). Next: mouse and keyboard and the objective square (pause_mouse_m00), no bright game around the Options page (written, pause_handover_m00, NOTES 76), the squad's diamonds; then another language, 21:9, 4K.
3. **Direct texture loads above 1x** (`vulkan_storage_image_texture_loads`): mission 1 at 4K 42-44 -> 95-98 FPS, mission 4 about 36 -> 70 at the start (NOTES 54).
   To be the Windows default (NOTES 70), held back until a run has had it on from the start.
4. **60 on a variable refresh display** (`vblank_from_display_steady`, NOTES 55, 58): second version, effect not proven (the display didn't flap).
5. **Driver pipeline cache** grows without end (11 GB here): limit written (NOTES 60), cache_cap1 passed (NOTES 73), cache_cap2b not run yet.

## Update (2026-12-21, light round; code only, nothing run): NOTES 43, 44

- G1 (goggles white by day) is closed: the console looks the same (NOTES 43).
- Written, not run yet: Unlocked frame rate and late frames shown at once, the match clock's exact step, the mouse on
  menu rows. Mapped: the pause menu, for the owner's own menu (design first, from the coordinator).
- **Next runs, in this order (tests in NOTES 44):** (1) mouse rows and menus, both programs; (2) campaign mission 0 and 4
  with `-Timing` at 60 / 144 / Unlocked; (3) mission 4 with `vulkan_submit_on_primary_buffer_end` on and off; (4) a
  multiplayer match: state byte, mouse mode, clock.
- Still open: 4K cost against Top Spin 3's bar (host render targets, the Vulkan 4K cuts in this SDK), G3 3x fault,
  fragment-output libraries (recipe), mouse aim (GRAW's), ultra-wide world, keyboard pad glyphs, native Linux, Steam Deck.

## Paused 2026-12-19 23:15: where I am (owner: focus on Top Spin 3, Forza 3, Knights Contract)

Main pushed (RecompLauncher 62da7cf + the glitch sweep notes); SDK `graw2` 438acce7 untouched. No runs, wait files or
slots held. Owner's target for all five (ORDER.md "Focus 20:40" / "21:20"): no graphical glitches at defaults, **0
shader or pipeline builds in play on a player's first cold boot**, Steam Deck, and a **native Linux build** (RECOMP_BRIEF
Stage C). Next on restart, in this order:
1. **G1: closed 2026-12-21, not a bug (NOTES 43).** Was: detection goggles wash out white by day (NOTES 39). Missions 1, 2, 4, 12 (day): the goggles view
   (pad X) is near white (snap means 210-236, faint detail, bluish); night missions 5, 10 are grey with contrast. The
   console (Series X back-compat walkthrough FlLbosCt93Q, storyboard frames ~4650-4910 s) is pale grey-green, mean
   ~180, with clear detail. The effect is the YETI HDR night vision (`HDRNightVisionXenon.h`, `NightVisionHDRData`,
   `RemapNightVision`, data `nightvision.remap`; no failed opens in the logs). Guess to test: its gain doesn't adapt to
   the scene's luminance (a luminance/exposure input read wrong), or an HDR (7e3) range difference. Next:
   `run_script.ps1 -Script tests\input\rd_goggles_m02.txt -Name rdgog2 -Program campaign -RenderDoc
   -GameArgs @('--graw2_test_all_missions=true','--fullscreen=false')` (one guest frame in goggles mode, mission 2), then
   the night-vision pass's inputs and constants (tools/rd/*.py) against the console's look.
2. **G3, GPU device fault at 3x (3840 x 2160), mission 1 intro** (run sw3x_m01: "instruction pointer invalid", right
   after snap 01_intro; mission 0's intro 2 of 2 on 2026-12-21/22, NOTES 49). 3x is the default on a 4K display. Repeat first (`tour_m01.txt`, `--draw_resolution_scale_x=3
   --draw_resolution_scale_y=3`, name sw3x2_m01); other games were on the GPU then.
3. **Cold first-boot proof** (not run: cancelled in the queue): `tools/proof_cold.ps1 -Prefix cz1 -Missions 1,4,10 -Setup
   -DriverCache` (empty store and driver cache, the setup's shader step first, front-end tour + missions 1, 4, 10).
   Then close the gap: run-time shaders to `PrepareGuestShader` at creation or a `RunGuestShaderSetupJob`; the last 2
   shaders / 12 pipelines of the recipe; the 9 libraries in the campaign's first second (NOTES 23).
4. Prompts: keyboard players see the game's pad glyphs (no keycaps anywhere; nothing overlaps at 16:9 or 21:9).
5. Native Linux build of both programs, the FIFA Street 3 way (WSL, `tools/make_release_linux.sh`; Top Spin 3's scripts
   are the closest template).
Still paused behind these: mouse aim (7.3), Hor+ world (7.6, SDK branch `wide-projection`), mission 4's 30 FPS stretches
(SDK), the SDK's offline switches (wait for the SDK session's fix).

Written 2026-12-17. Shared brief for the four ports: `F:\Xbox 360 Recomps\RECOMP_BRIEF.md` (its rules and the Forza 3
brief's rules apply word for word). Disc facts: [docs/ANALYSIS.md](docs/ANALYSIS.md). Running log: [NOTES.md](NOTES.md).
Every test (game runs, shader builds, tours, measurements) uses the RTX 4090 only, never the integrated 780M
(owner's rule 2026-12-19; the scripts check it: NOTES "Test loop").

Three stages, in order, never mixed:

1. **Stage A: 1:1 on Windows.** The game runs as on an Xbox 360 at 1280x720: picture, frame rate, game speed, audio,
   menus, saves, every offline mode. Only fixes that make the PC match the console, each with evidence. The owner
   signs Stage A off.
2. **Stage B: native PC port.** Every default reproduces the console; every feature is an option.
3. **Stage C: Steam Deck, locked 60 at 1280x800/720** in every mode, after Windows is right.

Method: static recompilation of the game's PowerPC code to C++ with the owner's ReXGlue fork (submodule
`third_party/rexglue-sdk`, local branch **`graw2`** from `fifastreet3` b529aec1; nothing pushed).

---

## 1. What is different about GRAW 2

| | Effect on the port |
|---|---|
| **Two engines, separate programs.** Front end + multiplayer + co-op: Red Storm engine (`default.xex`). Campaign: Ubisoft Paris YETI engine (`Yeti_Final_Xenon.xex`) + its AI DLL (`AI_X360_F.xex`, base 0x88000000). The console relaunches between them (`XamLoaderLaunchTitle`). | Two host exes: `graw2.exe` (front end) and `graw2_campaign.exe` (`campaign/`, with the AI DLL as a host DLL). The host has to perform the relaunch: start the other exe with the launch data and the `-ActiveCtrl` controller, then exit. Later (Stage B) this could become one window that never closes. |
| The Red Storm side **compiles its HLSL at run time** (D3DX9 compiler inside the XEX; `data/*.hlsl`, `*.h`). | Slow first loads are probably original behaviour (measure on Xenia before "fixing"). For Stage B shader preparation, the compiled microcode has to be captured (every variant the game asks for), or the compiler run ahead of play. |
| The YETI side ships **precompiled shaders** (`newYetiShadersX360.sdf`, 5,566-entry `.sat` index). | Stage B: every campaign shader can be read straight from the file and translated before play. |
| Bink video, in a separate code section (`BINK`). | Codegen covers it (both executable sections). Watch for video colour bugs like Skate's `vpkuwus`. |
| Heavy for 2007: big open maps (39-105 MB each), HDR post chain. | Measure Steam Deck cost early (Stage C risk). Console frame rate to establish first (likely 30 in the campaign). |
| GRAW 1 is ported at the same time in `..\GRAW` (same engines). | Engine findings go to `..\_shared\GRAW-ENGINE.md`; read it before solving anything engine-level. |

## 2. What I need from the owner

1. ~~A title update~~: **owner, 2026-12-17: no title update.** Stage A targets the disc as it is.
2. ~~Console footage of their own~~: **owner, 2026-12-17: match public Xbox 360 footage found online.**
   Owner also said: **PC first**; Steam Deck (Stage C) waits until the PC port is right.
3. Play tests later (real controller), as with FIFA Street 3.

Nothing to install: the toolchain is complete.

## 3. Stage A phases

### Phase 0: setup (done 2026-12-17)
Project from the FIFA Street 3 / Forza 3 layout; SDK branch `graw2`; `rexglue` builds and runs.

### Phase 1: know the game (done 2026-12-17)
Disc extracted, hashes in `config/supported-discs.json`, imports audited, CRT found, data listed:
[docs/ANALYSIS.md](docs/ANALYSIS.md). Open: title update (owner), save format, what the second Red Storm build and
the authentication program are for (watch the relaunch calls at run time).

### Phase 2: clean codegen
Front end: **done** (0 unresolved, 0 seal failures, links). Campaign exe + AI DLL: **done 2026-12-17** (4 pointer-scan
passes, 0 unresolved, switch check 0 wrong, rescans find nothing new). Done when both link with zero unresolved calls and zero fatal stubs, and a second pointer scan
finds nothing new.

### Phase 3: boot
- Front end: splash, legal screens, intro movies, PRESS START, main menu. Numbered boot log in NOTES.md.
- **Relaunch between programs** (SDK change): after `XamLoaderLaunchTitle`, start the target program's exe with the
  launch data (file in the user-data folder, `--launch_data_file`) and the same settings, then quit. Map: `default.xex`
  and `GRAW2Xbox 360_Release.xex` -> `graw2.exe`/its build, `Yeti_Final_Xenon.xex` -> `graw2_campaign.exe`.
- Campaign: boots from the front end's "campaign" choice (and directly, for tests, with recorded launch data).
- Scripted loop from day one: `tools/run_script.ps1 -Program front|campaign`, `snap` in scripts, log per run.
- **Done when** the main menu shows and choosing the campaign starts `graw2_campaign.exe` into its first loading screen.
  **Done 2026-12-17**, and further: mission 1 is playable (NOTES boot log 7-13).

### Phase 4: everything works
Status 2026-12-17: front-end menus and campaign menus work; mission 1 starts and plays (walk, fire, HUD). Not yet:
audio check, the return campaign -> front end (`-returnfromgame`), the multiplayer program, saves across runs.
In order: front-end menus; campaign mission 1 start to finish; audio (music, speech, effects; XACT and the .SS4
streams); all movies; controller and rumble; profile and saves (campaign checkpoints); every offline mode (campaign,
co-op and multiplayer modes offline/split screen if the console offers it, quick missions); the return from the
campaign to the front end. Online is gone: menus must fail as on a console without Xbox Live.
**Done when** every row in `docs/PARITY.md` works and two hours of play have no crash.

### Phase 5: prove 1:1
Same-spot pictures vs the reference at 1280x720, frame rate and game speed (stopwatch vs footage), audio, input
latency. Reference: a copy of Xenia Canary in `work/xenia` set for accuracy (vsync on, scale 1, readback off), plus
real console footage. The owner signs off.

### Phase 6: package
**RecompLauncher (2026-12-19, NOTES 38): done and tested locally** (manifest, release zip, launcher variables, handover).
Parked until a release: the README badge, Redump `dumps`, the Vulkan minimum, building both programs from one SDK commit.
Portable folder (both exes, the AI DLL, runtime DLLs, settings, README, licences, `recomplauncher.json`), no game
files; tested from a clean folder.

## 4. Stage B: native PC port (after the owner's Stage A sign-off)

Same recipe as FIFA Street 3 (setting in `graw2.user.toml` with the console default, a row in PC SETTINGS, the same
row in `packaging/recomplauncher.json`, an A/B test that "off" equals the console pixel for pixel, a release-notes line).

| Feature | Plan for GRAW 2 |
|---|---|
| 4K / 8K | Render scale; if the game's memory has no room for big targets, fewer lines at a larger draw scale (FIFA Street 3). |
| Ultra-wide 16:10 / 21:9 / 32:9 | Field of view from the game's camera code (two engines: two hooks), HUD anchored to the edges, menus and movies placed sensibly, world filled. Super Odyssey is the bar. |
| Stutter-free from the first minute | Campaign: translate every shader in `newYetiShadersX360.sdf` ahead of play. Front end/MP: collect the run-time-compiled shaders (or run their compiler ahead), then the Super Odyssey seed + merge of recorded pipeline states from scripted tours. Measured as pipeline builds during play on a cold driver cache, target zero. |
| PC SETTINGS in the game's menus | Built from the game's own menu files at run time (Red Storm front end; YETI pause menu), FIFA Street 3 / Super Odyssey #292 method. |
| EXIT GAME | Main menu and pause menu, with the game's own Yes/No popup. |
| Icon | Made at first start from the player's own files. |
| Above 60 FPS | Only at real game speed, option, never default. |
| Controllers, keyboard + mouse, updater, RecompLauncher | As FIFA Street 3 / Forza 3. RecompLauncher manifest needs two programs: check the schema. |

## 4b. Owner's priorities from 2026-12-18 (before the rest of Stage B, in this order)

Full list and how each is proven: `RECOMP_BRIEF.md`, "Owner's priorities from 2026-12-18". GRAW 2 has two programs
(front end `graw2.exe`, campaign `graw2_campaign.exe`): every item covers both. They share title ID 555307F0, so
they shared one shader store; since NOTES 22 the front end has its own (`<cache>/front_end`).

1. **Every shader ahead of time.** Inventory done (`tools/shader_inventory.py`, NOTES boot log 16): the campaign's
   2,774 shaders are all in `newYetiShadersX360.sdf`; pixel shaders are used as stored, vertex shaders get a few
   vertex-fetch words rewritten per mesh layout; the front end compiles a handful at run time. Plan: a recipe of
   shader locations + rewritten words + recorded pipeline states (Forza 3's `make_shader_prep.py` method), built at
   setup from the player's own files; recorded states from scripted tours of every menu, mission, cutscene and movie
   at every resolution option. Proof: cold driver cache, fresh install, pipeline builds during play = 0, hitches = 0.
   **Status 2026-12-18 evening: proven on a fresh install** (NOTES 21-23, oc7: empty store and driver cache,
   setup step, front-end tour, mission 0: 0 libraries, pipelines or held frames while playing).
   Earlier status: recipe from 13 mission tours + menus (1080 of 1082 shaders, 2175 of 2187 pipelines; the
   2 left are made by the game while running). Cold proof: `tools/proof_cold.ps1` (empty store, NVIDIA driver
   cache off, perf lock), numbers in NOTES boot log 17. Tours are anchored with `waitpixel` (a cold start
   builds pipelines for seconds before the first frame).
2. **Installer** (owner, 2026-12-18 evening: no configuration window, a small installer as a PC game's): ISO ->
   check (another game or version refused before copying) -> install folder -> copy + extract -> shaders with one
   bar -> icon from the player's files -> Start menu + desktop shortcuts -> Play. Later starts go straight into the
   game; a new graphics card or driver gets an "Updating shaders" window before play.
   Status: done (`src/graw2_install.cpp`, Forza 3's SDK setup window cherry-picked: 9ba6c36f, 874d11de). The old
   setup/launcher window is gone. Proof: NOTES 27 (`tools/proof_install.ps1`).
3. **PC SETTINGS + EXIT GAME** in the Red Storm main menu and pause menu, and the YETI pause menu.
   Status 2026-12-18: **done in the front end's main menu and the campaign pause menu** (`graw2_pc_menu_rows`, on;
   NOTES boot log 19 and 22). Front end: rows added where the game makes them at run time (no page unpacking),
   the page's own ACCEPT / CANCEL popup. Campaign pause: rows added while the game reads its page from Yeti.big,
   the game's Quit popup with our message. Both: Exit Game closes the game. PC Settings (2026-12-18 night, owner:
   "native, just like Forza Motorsport 3, just like Knights Contract") shows the PC SETTINGS pages drawn by the game
   itself: the front end's main menu page in a PC mode, the campaign's own General options page in a PC mode
   (rows from `src/graw2_pc_settings.cpp`: the SDK's SettingsModel plus prompts, paddles, mouse and key bindings;
   the SDK overlay only behind `graw2_test_overlay_settings` (testing, off). NOTES 29. Settings part B (2026-12-19,
   SDK `settings-model` on `graw2`): changes held until Apply, the Apply question in each program's own popup with
   what still needs a restart and why, the same question on leaving (No / CANCEL puts the old settings back),
   Default settings with its own question. NOTES 30. Open: the render scale live (`reset_gpu_context` not tried in
   GRAW 2); in the front end a captured key shows at the next key (no per-frame call on that page). Left: the campaign's Single player menu, and the multiplayer pause menu (Red Storm, only reachable
   in a match).
4. **Settings**: display (window mode, output resolution, refresh rate, 16:9), internal resolution (console native,
   1080p, 1440p, 4K, artifact-free), frame rate (console default, caps 30/60/120/144/display/unlimited at true
   game speed).
   Status 2026-12-18: frame rate done: the campaign keeps its speed at any rate (time-based, NOTES 24), the
   PC SETTINGS' Frame rate row is on, a plain 60 stays the default (not Automatic's 72 on a 144 Hz display). Internal resolution: 1x-4x run; the dark line at
   the 2x-4x tile edges is fixed (pixel position at scaled resolution, SDK cd38a5e8, NOTES 26): 1440p, 4K and
   5120x2880 match 1x at the same spots. The game's 1080p mode draws 720p: hidden.
5. Owner play checks when eyes are needed.
6. **Open: 9 shader libraries at the campaign's first frames** (NOTES 27; ~0.35 s at the loading screen, before
   the mission list; shaders with host geometry-shader types 1-3 the start-up preparation doesn't cover).

7. **Input (owner's Round 3 C, 2026-12-18).** Shared SDK layer done (SDK-FIXES "shared input layer"): automatic
   controller <-> keyboard/mouse switching with the cursor hidden on a controller, prompt sets, SDL families,
   remappable back paddles, Controls tab with bindings and mouse rows. Game side, in this order:
   1. Done (NOTES 28): the console layout from the game's own pages (pause menu > Options; `tools/proof_input.ps1 -Step controls`),
      into docs/CONTROLS.md next to GRIN's PC layout.
   2. Done (NOTES 28): keyboard defaults (config): GRIN's PC keys mapped onto those pad buttons, `mnk_modifiers_exact=false` for
      Shift run / Ctrl prone, the bindings list named after the game's actions (`Options::key_bindings`).
      Owner (2026-12-19): like GRIN, X = use, E = peek right (Q / E free until a peek exists; Q dropped from RB).
   3. **Direct mouse aim: written for both programs (2026-12-21, NOTES 48)**, `graw2_mouse_aim`, on. Test
      `tests/input/camp_mouse_aim.txt` + `tools/aim_check.py`: right at 34-39 FPS (Deck), the 60 setting and 125-219 FPS (PC); multiplayer: three faults corrected by reading (NOTES 76), not built, needs a match.
   4. Mouse in the menus: done in the campaign (pause menu and pages, Missions list, Team mates / Weapons; NOTES 36 /
      37) and the front end (fmouse1; always menu mode there: no multiplayer match is reached in the port, the MAGMA
      dispatch `sub_823EF478` is where a match signal would come from). Open: keyboard prompts in the game's style.
   5. Render scale: owner's choice (2026-12-19), a restart: the Apply question says the game restarts, ACCEPT / Yes
      restarts it with the setting. Done, both programs (NOTES 37: restart2 / restart3, camprestart2).
   6. **Ultra-wide (night list item 8, day list).** Done: a window of another shape keeps the 16:9 picture with bars
      (`video_mode_follows_window = false`). Test switch `graw2_wide_aspect` (off): SDK `draw_resolution_scale_x_factor`
      / `present_display_aspect` (Top Spin 3's pieces), the HUD and text at their own shape with the corners to the
      sides (`graw2_wide_hud`, wide3_m00). Open: the world's Hor+. The projection is Vert- (y = cot(fov / 4), x from
      a fixed 16:9, NOTES 37) and has no heap copy, so its builder is found from the GPU-side constants' writer.
      Then menus in the middle, the front end and multiplayer, an `aspect_ratio` row.
8. **Performance overlay in GRAW 2's style (owner, 2026-12-19; RECOMP_BRIEF "Owner's additions (2026-12-19)").**
   Done (NOTES 35): SDK perf-overlay on `graw2`, `src/graw2_perf_overlay.cpp` (font media\Ike.ttf, theme, HUD areas),
   the Display page's Overlay row. Open: the front end's multiplayer HUD areas, a cutscene signal. Asked for: a HUD map (ammo, map, Cross-Com, squad, prompts, subtitles as rectangles in fractions of the output, per
   screen kind: play, menus, cutscenes, both programs, at 16:9, 16:10, 21:9 and a small window) with the default
   corner; a theme (box, border, colours, text size of GRAW 2's HUD); the HUD font in the player's files and how to
   load it at run time (never shipped). Pictures in work/, RTX 4090 only, under the run lock.

## 5. Stage C: Steam Deck

Measure the cost early (a campaign mission and a multiplayer map at 1280x720 on the Deck, `_shared\locks\deck.lock`)
and tell the owner honestly what a locked 60 will take. If the console ran the campaign at 30, say so and ask before
making 60 the Deck default. Decisions only by interleaved A/B (`deck-ab-method`).

## 6. Risks

- **The relaunch** is new for this SDK fork: no earlier port had two programs. Launch data and the controller index
  must survive the switch, or the campaign may refuse to start or come back to the wrong place.
- **Run-time HLSL compiler** in guest code: slow, and include files are opened by bare name (first boot: 53 failed
  opens of `data\*.h` files; to check whether the console finds them some other way).
- **SDK gaps** in an unusually heavy title (the first boot hit an SDK FPSCR bug: SDK-FIXES).
- **Deck performance** may not reach 60 in the campaign without lowering something (that would be a Stage C option).
