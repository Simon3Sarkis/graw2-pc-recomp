# Ghost Recon Advanced Warfighter 2 (Xbox 360) PC port: plan

## Paused 2026-12-19: where I am (owner pauses GRAW 2 until after Dec 25)

> **Coordinator 2026-12-19 20:10:** don't turn on the SDK's three offline-shader switches on restart yet. KC's cold run made hitching worse (40 hitches against 17); the SDK session withdrew the advice (SDK-FIXES) and is finding the cause first (suspect: param_gen_variants).

Main e9cdfce+ and SDK `graw2` 438acce7 pushed; no runs, wait files or slots held. Done today: render scale by restart
(both programs), menu mouse in the front end, hitch measurements (NOTES 37). Open, with the next step:
- **Hor+ world (7.6).** The projection is a pure one in VS constants **c4-c7** of every 3D draw (rows, z-up:
  [1.33044 0 0 0 / 0 0 2.36522 0 / 0 1.00005 0 -0.1 / 0 1 0 0], fov at camera + 0 = 1.6; hud2_m00). Next: merge
  the SDK's draw-time switch (branch `wide-projection`, 5a266e60, `wide_projection_vs` / `wide_projection_x`) into
  `graw2`, set `wide_projection_vs=4`, `wide_projection_x=(16/9)/aspect` with `graw2_wide_aspect`, and run:
  `powershell -File tools\run_script.ps1 -Script tests\input\wide_m00.txt -Name wide4_m00 -Program campaign -Timeout 480 -GameArgs @('--graw2_test_all_missions=true','--fullscreen=false','--window_width=2520','--window_height=1080','--graw2_wide_aspect=2.3333','--show_fps_counter=true','--present_capture_interval_ms=5000','--debug_log_wide_projection=20')`.
  Check: more street at the sides, the objective marker on its spot, the FPS (the SDK saw 44-51 on GRAW).
- **Wide HUD (7.6):** done for the campaign (`graw2_wide_hud`, VS BC85A072 / 5E866387 mode t). Then menus centred,
  the front end and multiplayer, an `aspect_ratio` row in PC SETTINGS.
- **Mouse look (7.3):** the aim is a YETI scene-node copy (`sub_824900B0`, NOTES 37). Next: measure the turn rate
  per stick deflection (camera object from the log line "graw2: camera object at", its matrix at + 0x1F0 per frame)
  and give the mouse as the deflection that turns by its delta; prove with tests/input/camp_mouse_look.txt.
- **30 fps stretches in mission 4 (hitches):** SDK command processor ~3.3 us a draw at ~7800 draws, a 39 ms
  vkQueueSubmit (NOTES 37); the SDK session has it. Re-measure with tests/input/tour_m04.txt `-Timing` and
  `--debug_log_frame_timing=100000 --vulkan_gpu_timestamp_buckets=true` after its fix; sampling: work/samp_wait.sh.
- **SDK offline switches** (`vulkan_offline_ps_inputs_from_vs`, `vulkan_offline_param_gen_variants`,
  `vulkan_offline_vertex_fetch_baked`, SDK-FIXES "~18:10"): GRAW 2 uses the offline pipelines, so try them (an A/B
  timing pair) once the offline-shaders branch is merged.
- Front-end match signal (for the multiplayer HUD and the menu mouse in play): MAGMA dispatch `sub_823EF478`.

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
   3. **Raw mouse into yaw / pitch** (`mnk_mouse_to_stick=false` + `TakeMouseLook` in a campaign hook). Leads: the
      pad poll `sub_82345FE8` -> per pad `sub_82345BB0` turns XINPUT_STATE into control objects (buttons
      `sub_82344970`, triggers `sub_8233D328`, sticks `sub_8233D4F0(control, v/32768)`: value at +16 after the dead
      zone at +20 / +24; controls +64 LX, +68 LY, +72 RX, +76 RY of the pad's list at +12). Controls post events to
      a queue (`sub_8233BB70` singleton, `sub_8233CB90`); nothing reads +16 directly, so the camera reads the events.
      Found (NOTES 33): the camera's output direction (0x828BADE0.., the node's forward at 0x40281F80) and the
      camera object's state on the heap (`*(r3 + 4)` of the AI DLL's camera update `sub_88222070`): FOV at +0,
      view matrix +4, the pitch angle at +0xD0 (written by `sub_8821F350` from the aimed object's matrix), that
      matrix copied to +0x1F0 from (aimed object) + 0x380 each update (NOTES 33 / 37; 0x828BADE0 is the sound
      listener's copy). That matrix is a YETI scene node's, copied node to node (`sub_824900B0`, pitchwatch6), so the
      stick's state is further up. Next, either the copy chain up to a writer that isn't a copy, or (simpler) the
      game's turn rate per stick deflection measured and the mouse given as the deflection that turns by its delta
      (NOTES 37); `graw2_test_mouse_look` for scripts (tests/input/camp_mouse_look.txt).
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
