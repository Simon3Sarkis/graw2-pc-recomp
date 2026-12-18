# GRAW 2 PC port (ReXGlue recompilation): notes

Plan and rules: [PLAN.md](PLAN.md). Disc facts: [docs/ANALYSIS.md](docs/ANALYSIS.md). Stage A (1:1) in progress.

## SDK changes (local branch `graw2` in third_party/rexglue-sdk, from `fifastreet3` b529aec1; nothing pushed)

1. `2e6f6bbd` ppc: an FPSCR never set up (`fpu_csr`/`vmx_csr` 0) no longer unmasks host FP exceptions. The flush-mode
   switches loaded those words into MXCSR as they were; 0 unmasks every exception. Front end died 3 s after boot with
   0xC000008F (STATUS_FLOAT_INEXACT_RESULT). Shared in `_shared/SDK-FIXES.md`.
2. `badf0042` merge of the local `forza3` branch (Forza 3's debug tools, `readback_resolve_force_size`,
   `--input_record`, 16-bit formats, NVIDIA texture-view sampling fix, exp_adjust fix). **This fixed the green
   movies** (boot log 4).
3. Title relaunch: `ReXApp::OnTitleLaunchRequest` hook called when the title ends with a launch path in XAM;
   `--launch_data_file` loads the launch data at start. Tested (boot log 7).
4. `XamEnumerate` item count zeroed when the handle is bad (was left uninitialized; boot log 8).
5. Codegen template: a guest DLL module's `<project>_register.cpp` is in its `sources.cmake` (the DLL had no
   `ReXModule_Register` export; boot log 9).
6. `XamShowKeyboardUI` headless / no-UI path copies the default text without byte-swapping it (boot log 11).
7. Diagnostics, all off unless asked: unhandled guest access violations log the host pc (module + rva) and the guest
   registers / back chain; `--debug_log_wait_reg_mem` (GPU waits by target every 5 s); a one-time warning for a
   WAIT_REG_MEM stalled over 3 s; `--log_kernel_calls=<prefixes>` (every matching export call with r3-r6, caller,
   result).

## Codegen

Front end (`graw2_manifest.toml`, ~10 s): `config/graw2_functions.toml` (setjmp/longjmp, 11 leaf functions, 32
funclet parents pinned to their .pdata size), `config/graw2_scanned.toml` (196 pointer-only functions).
Campaign (`campaign/graw2_campaign_manifest.toml`, ~8 s per image): `campaign/config/*_functions.toml`.
Tools: `tools/codegen.sh <manifest> <log>`, `tools/codegen_campaign.sh <log>`, `tools/fix_unresolved.py <log>`
(proposes entries; `GRAW2_IMAGE=front|yeti|ai|rel|auth` picks the image for every tool that imports `tools/image.py`).

- Funclets: Red Storm's C++ catch funclets (`addi r31,r12,-0xE0` at their start, own .pdata) end in a rethrow call that
  never returns. The analyzer ran on from the parent function into the funclet. Pinning the parent to its .pdata size
  fixes it.
- Pointer scan: `scan_code_ptrs.py` now skips byte-offset jump-table labels (`lis/addi r12`, `add r12,r12,r0`,
  `mtctr r12`): 28 such labels had been picked as functions and would have split real ones.
- Campaign (YETI) pointer scans, 4 passes (`campaign/config/yeti_scanned.toml`, `ai_scanned.toml`): YETI's engine
  hands the AI DLL a table of ~hundreds of small tail-call wrappers with no .pdata. They are built in huge functions
  (0x822D3xxx-0x822D6xxx) that hoist the `lis` of r14-r31 far ahead of the `addi`, across calls. `scan_code_ptrs.py`
  now tracks lis values over each whole .pdata function (callee-saved registers survive `bl`).
  `tools/scan_gap_targets.py` lists `b`/`bl` targets outside every .pdata function (more wrappers).
- `GRAW's check_switches.py`: front end 256 switches, Yeti 440, AI 820: 0 wrong (one AI "bound" warning at
  0x8805A994 is the checker reading the previous function's cmplwi; all 8 cases are right).

## Boot log

1. 2026-12-17, front end (`graw2.exe`): links, starts, D3DX compiles the Red Storm HLSL in guest code. **Exits after
   ~3 s with 0xC000008F** (no log line). Cause: FPSCR / MXCSR (SDK change 1).
2. After SDK change 1: runs 60 s with no crash. 53 failed opens of bare names (`HDRToneMap.h`, `PSEffect.h`, ...):
   **normal probes**, the game's include handler retries with `game:\data\` and succeeds (`--filesystem_log_opens`,
   run boot4). One `game:\mods\origmiss\` probe (a mods folder that doesn't exist).
3. Movies (`data\ubilogo.bik`, then `data\graw_attract.bik`, Bink 1, 1280x720 at 25 fps) showed **solid green**
   (0,123,0). Planes checked with `--debug_log_texture_loads_size`: Y 1280x720 and both 640x360 chroma planes non-zero
   and changing every frame (runs mtex1/2), so the decoder was fine. RenderDoc (rdm1): the game's YUV->RGB draw (event
   135) and the presenter's input were correct, and under RenderDoc the snaps were right too.
4. **Movies fixed by the forza3 merge** (SDK change 2): same script before the merge green (boot3), after it correct
   (mtex1, mtex2, mv_fresh, mv_sync, boot5). Most likely the NVIDIA texture-view workaround (80c45906).
5. **2026-12-17: boot to the main menu.** Run boot5: Ubisoft logo movie (b05, b10), ESRB notice (b15), title screen
   with Press START (b20-b40), attract movie (b50, b60). Run menu1: START at 19.5 s -> **MAIN MENU** (Campaign,
   Multiplayer, Xbox Live logo, A Accept / Y Marketplace) at 23 s. Sheets: `work/snaps/boot5_snaps.png`,
   `menu1_snaps.png`.
6. Campaign (A on the main menu, run camp1): the front end ends its title ("Execution complete") = the relaunch into
   `Yeti_Final_Xenon.xex`. The SDK did nothing more, so the program just closed. -> SDK change 3 and
   `src/graw2_relaunch.h`.

7. **Relaunch works** (run camp3): front end -> Campaign -> `XamLoaderLaunchTitle('Yeti_Final_Xenon.xex', 14 bytes
   "-ActiveCtrl:0")` -> `graw2_campaign.exe` starts with the launch data. The campaign program alone:
   `-Program campaign` (gets `tests/input/launch_campaign.bin`).
8. Campaign program: unregistered pointer-only functions (scans, see Codegen), then an access violation reading
   0x70490008 (just above a thread stack). The Massive in-game-ads lookup ("X360 LSP", looks for "MASSIVE") calls
   XTitleServerCreateEnumerator, which fails in the SDK, but tests the result as an HRESULT (0x57 >= 0), then
   XamEnumerate(bad handle): the SDK left the item count uninitialized, the game walked that many 208-byte entries
   off its stack buffer. SDK change 4.
9. AI DLL loaded but "ReXModule_Register not found": the DLL had no exports (codegen template, SDK change 5).
10. **Campaign boots to its menus** (run cmp11): Single player menu (Campaign mode, Quick mission mode, Statistics &
    scores, Ghosts' Headquarters, Bonuses, Options, Credits) at 5 s, Campaign menu (New / Load Campaign). Pictures
    look right.
11. New Campaign -> the system keyboard ("Game name selection", default "GRAW2"). The SDK's imgui dialog waits for
    the player, so scripted runs use `--headless=true`. Headless returned a byte-swapped name and the game went back
    to the Campaign menu (SDK change 6; found with `--log_kernel_calls`).
12. **First mission starts** (run cmp22): Difficulty setting (Low / Guarded / Elevated risk), "Saving content"
    warning, loading, then the in-engine intro of mission 1 (Humvee ride, cross-com news video feed) from ~37 s,
    rendering correctly at first sight. Sheet `work/snaps/cmp22_sheet.png`.
13. **Mission 1 gameplay** (runs cmp23, cmp24): briefing video, "Simulation settings completed", then live play in
    the training area with the full HUD at ~180 s from campaign start. Left stick walks, right trigger fires (ammo
    30 -> 27). **60.0 fps steady, worst frame 18 ms** on the 4090 (`log_frame_stats`, perf lock held). Front end:
    30.0 fps steady (run ffps1). Script `tests/input/campaign_play.txt`.
14. First Deck estimate from the PC (run cmp25, mission 1 training area, `tools/sample_threads.py`, 4090 PC):
    main game thread 94% of a core, but ~60% of it is D3D's spin-wait for the GPU (`sub_8258FF50`/`sub_825A6420`),
    so ~35% real work; a second thread 81% walking an allocator free list (`sub_82742DD0`: first block >= size with
    a tag); GPU command processor thread 61%. A Deck core is ~2.5-3x slower: main thread ~1 core (borderline for 60),
    the command processor ~1.5-1.8 cores' worth on one thread (would hold the Deck near 35-40 fps unless the SDK's
    CP cost drops). Not measured on the Deck yet.
15. **Console comparison (owner, 2026-12-17: no title update, match public Xbox 360 footage, PC first).**
    References: "GRAW 2 (Xbox 360) part 1" (YouTube NGXzM08jxxk, 720p60 capture, mission 1 from the gunship),
    "GRAW 2 Xbox One X Walkthrough Part 1: Battle Simulator" (M8rePe5v_Og, backward-compatible 360 code: the
    New Campaign opening), "GRAW 2 Intro - Xbox 360" (4XWNq6IDoSg). Frames grabbed in the browser pane by seeking.
    - **Console frame rate:** counting changed pictures per 1/60 s in the 360 capture (2 s windows at 5 points):
      39-55 fps. The campaign runs vsync'd, uncapped up to 60, and drops under load. Our steady 60 is the same
      target; no 30 cap is right.
    - Humvee ride: same route, the same news/map insets in the same order. (The driver shots in the One X video
      are the player looking left; the view is free.) Simulator fly-in: same texts and sunset fly-over.
    - **Found: streamed audio bug, which also made the simulator load ~22 s (console ~4 s).** Every campaign run
      had 50-80k FFmpeg errors from mission load on. `debug_log_xma_errors` (new SDK cvar) named 4 mono contexts,
      1 packet per input buffer, loop 32..~4.6M bits, count 255 (the level's streamed ambience/music). The old
      decoder looped at every buffer end, replaying the same packet. SDK 0792b2db (`xma_loop_end_in_buffer_only`,
      default on): errors 47k -> 0 over the intro, the load now 4 s (run load1). Stack samples had blamed the
      game's heap free (loop 0x824CCED8 walking the size-sorted list at heap+0x180); a hook
      (`graw2_log_heap_free`, campaign/src/graw2_campaign_hooks.cpp) showed that list stays under 200 entries
      after the fix. `tools/hot_blocks.py` maps sampler hits to guest blocks.
    - The SDK's new XMA decoder (`--xma_use_old_decoder=false`) outputs no audio at all in GRAW 2: not used.
    - The framed soldier picture at the start of the 4XWNq6IDoSg video is the front end's title screen (the video
      cuts from it to the campaign). Ours matches.
    - Left open (no footage found / needs a person): front-end and campaign menus, mission 1 past the training,
      audio by ear. Moved to the owner's play list.
16. **Shader inventory (owner's priority 1, 2026-12-18).** `tools/shader_inventory.py --big` scans every game file
    and the 4 decrypted program images (`rexgluerd dump-xex` -> `work/xexdump`) for shader containers:
    `newYetiShadersX360.sdf` 2,812 (2,774 distinct), program images 57 (39 distinct), `Yeti.big` / `.glb` / `.xpr`
    none. Against the shader store after all runs so far (301 shaders): every pixel shader but one is byte for byte
    in a file; every vertex shader (99) is a file's shader with a few words rewritten (the D3D runtime fills the
    vertex fetch words from the mesh's vertex declaration); 7 small ones (one ps, six vs, 15-30 dwords) are found
    nowhere: made at run time. The front end has a run-time HLSL fragment linker with its own
    `game:\shader_cache\` (`shaderCacheEnable`).
17. **Shader preparation, setup window, mission tours (2026-12-18).**
    - `tools/make_shader_prep.py` (from Forza 3's) writes `src/graw2_shader_prep.inc`: for each stored shader, where
      it is in the player's files (program image or the .sdf, offset, the vertex fetch words to rewrite). At start
      each program rebuilds its own shaders from the player's disc and appends them and their pipelines to the
      store before the SDK builds the store's pipelines (`graw2_prepare_shaders`, default on). Run qm1, empty
      store: "291 shaders and 320 pipelines added ... 3 ms", then "Created 320 graphics pipelines from Vulkan
      storage in 305 ms".
    - Setup window (`src/graw2_launcher.*`, the SDK launcher): game check (SHA-1 of the 3 program files against
      `config/supported-discs.json`), Build shaders (both programs), icon from the disc's XContentThumbnail.png +
      a desktop shortcut, settings in `graw2.user.toml` (shared by both programs). Later starts skip it
      (`launcher=true` shows it again). Not tested end to end yet.
    - Quick missions are locked on a new profile. GRAW 1's map code (LT+RT+BACK, Y RB Y RB X) does nothing here.
      `graw2_test_all_missions` (testing only) hooks the AI DLL's "QM unlocked" test `sub_880950B8`.
      `tools/make_tours.py` + `tools/run_tours.ps1`: one scripted tour per mission (intro, loadout, look around,
      walk, aim, fire, switch, reload, d-pad, map, pause) into one store.
    - **Cold proof (2026-12-18, `tools/proof_cold.ps1`, perf lock held):** every tour from an empty store, NVIDIA
      driver cache off (`__GL_SHADER_DISK_CACHE=0`), recipe from the 13 recorded tours (1080 shaders, 2175
      pipelines). At start: "Created 2143 graphics pipelines from Vulkan storage in 450-900 ms" (front end 2132
      in 474 ms). Over front end + 13 mission tours (~38 min of play): **15 pipelines built during play** (was 988
      with the store the tours started from) and **147 held frames** (was 394). Per mission 8-17 held frames:
      3 in the first second of the menu (pipelines of the 2 shaders the game makes at run time), the rest at
      mission load and in play (1-15 pipeline combinations per mission the recording runs never met, and 9 new
      shaders in missions 6 and 12).
      Next round: recipe now takes every store incl. the cold runs and the 2 run-time shaders (rebuilt from the
      player's files with up to half their words rewritten): **1091 of 1091 shaders, 2232 of 2232 pipelines**.
      SDK: every background build is now logged with its pipeline/VS/PS hashes.
      Round 2 (pc3, 02:18) was stopped after the front end and mission 0 and is not counted: its leftover
      builds were recipe pipelines whose shaders live in the other program's image (each program rebuilds only
      its own), which the setup's shader step covers; and Top Spin 3 and Forza 3 ran during it (from 02:15 and
      02:25). Round 3 runs `proof_cold.ps1 -Setup`.
    - **Cold proof round 3 (pc4, 03:31-04:10, `proof_cold.ps1 -Setup`):** each empty store first gets the
      setup's shader step (5-6 s, both programs), NVIDIA driver cache off, recipe 1122 shaders / 2391 pipelines
      (missions 1 and 11 recorded in play now). At start every run creates all 2391 pipelines in 43-58 ms (front
      end 460 ms). Over the front end + 13 missions: **37 held frames, 72 builds during play** (71 background,
      1 on the GPU thread; round 1: 147 / 15). All 72 were pipelines no recording had met: 64 new pairings of
      known shaders, 7 with 3 new shaders. Per mission 0-9 held (m00, m03, m06, m07, m11 and the front end: 0).
      **Other games running** (owner's rule, 2026-12-18: games side by side; only the final proof runs alone):
      Top Spin 3 in every run, Knights Contract from m01 (most runs), GRAW 1 (campaign, MP or front end) in 9
      runs. Not counted as clean: worst frames and >33 ms counts include those games and loading screens.
      Mission 11 ended after 40 s with "Failed to await submission completion Vulkan fences" (never seen in
      the 3 earlier mission 11 runs; four games were on the GPU); the front-end tour's title check matched a
      passing frame, START came early and the run never reached the campaign (fixed: the title is checked twice).
      Round 4: recipe with round 3's stores, 1125 shaders / 2453 pipelines.
    - **Cold proof round 4 (pc5, 04:11-04:52):** **19 held frames, 42 builds during play** (all background);
      9 of 14 runs at 0 (front end, m00, m02-m05, m09-m11; mission 11 ran through). m12 24 builds / 9 held,
      m06 8 / 7. Other games: Top Spin 3 in all, Knights Contract in 13, GRAW 1 in 7. The front-end tour
      again never matched the title (2 checks, 120 s); a rerun with setup and 3 other games matched at 19 s
      (pf1: front end + campaign start 0 held, 0 builds). The SDK now logs probe count, failures and the last
      colour read when a wait times out.
    - **Why each round finds new pipelines:** none of round 4's 42 were met in round 3; play differs per run.
      Against recipe pipelines with the same shaders, 25 differ only in stencil ops (word 44 bits 19-31 and
      word 48 bits 0-11), 3 in cull mode, 5 in shader modification, 7 use a shader pair never recorded.
      The recipe holds 4 stencil settings (off, and 3 with the test on). Adding every other stencil-on set
      to each stencil-on pipeline: +2879 pipelines, would have covered 26 of round 4's 42. Narrower rules
      (only pairs already seen with 2+ sets) covered 5-6; cull variants +4147 for 2. So the recipe now
      carries the stencil variants as a second list (`graw2_prep_stencil_variants`, on; off = recorded
      pipelines only): 1130 shaders, 2495 recorded + 2871 variants. Round 5 (pc6) measures them.
    - **Cold proof round 5 (pc6, 05:10-05:50, stencil variants on):** **4 held frames, 6 builds during play**
      over the front end (through to the campaign start) + 13 missions; 12 of 15 runs at 0 held (m08 1, m10 1,
      m12 2). Of the 6 builds, 3 use shaders not yet recorded and 3 are new pairings. Start: all 5366
      pipelines created in 53-84 ms (front end 683 ms); setup shader step 6.1 s (was 5-6 s without variants).
      Front-end title check matched at 19 s. Other games: Knights Contract in 14 runs, Top Spin 3 in 13,
      GRAW 1 in 6. Recipe after round 5: 1132 shaders, 2501 recorded + 2879 variants (`make_shader_prep.py`
      keeps store records that match the current variant list as variants, so the switch still means
      "recorded only").
    - **Paused 2026-12-18 ~06:01 (owner: one game at a time, `_shared/ORDER.md`; GRAW 2 is 3rd).** Where it
      stopped: the console renders the scene at 1280x720 with 4x MSAA in 3 tiles (256+256+208 lines; run rz1,
      resolve log), so 2x = 1440p, 3x = 4K, 4x = 5120x2880. Mission 0 tour at 2x/3x/4x (rs2/rs3/rs4_m00,
      7 other game processes, GPU at 99%): each lost its Vulkan device 24-40 s after loading, matching
      nvlddmkm event 153 at the same second (also 04:07:07, round 3's m11 at 1x); no other game lost its
      device. Not yet separated from load. Picture: at 2x the last host row of each tile is ~10% dark; at 3x
      and 4x those rows, the bottom row and the right column are black/dark. Cause: with
      `draw_resolution_scaled_half_pixel_offset` (SDK default) the offset is half a host pixel, so this game's
      D3D9-style full-screen quads ([-0.5, W-0.5]) leave the last host row/column of each region uncovered.
      Next: 3x with that switch off (full half guest pixel), fill on and off, then rerun 2x/3x alone to see
      whether the device loss is load. Tools: `tools/res_compare.py` (same-spot sheets), `tests/input/boot_snaps.txt`.
      The 2x reruns rs2b/rs2f_m00 (stock and FSI path) ran just before the pause and are not checked yet.
    - Tour scripts wait for their first menu (`waitpixel`): a cold start builds pipelines for 0.5-5 s before the
      first frame and script time counts from process start (round 1's first attempt pressed buttons too early).
18. **Menus (owner's priority 3), research only.** Both programs use MAGMA pages. Campaign pause menu: builder
    `sub_88277188`, pick handler `sub_88289A48`, Yes/No popup `sub_8827EE08` / `sub_8827AB28` (AI DLL); rows are
    fixed widgets in `Menus_SP_InGame` inside Yeti.big, found by key. Front-end pages are packed `.mgb` files in
    `data\magma*.glb` (packer unknown). Details in `_shared/GRAW-ENGINE.md` ("Menu systems").
19. **Campaign pause menu: PC settings + Exit game (2026-12-18, owner's priority 3).** `graw2_pc_menu_rows`
    (on). The pause page `Menus_SP_InGame` (Yeti.big, the player's file) is read field by field through
    `sub_82181430`; a read log (`graw2_log_magma_page`) mapped every field and its reader. While the game reads
    it, the hook raises both pause pages' object counts (+2), moves the rows (8 rows from y 156, 56 apart; 9
    from y 140, 52 apart: 60 apart the 8th row ran into the bottom bar), relinks Options/Quit, and serves two
    new rows cloned from Options (keys 0x50435345, 0x45584954; text in the page). Pool sizes: the 58 numbers at
    the package start are exact (raising all of them by 4 crashed a walk after the parse; not raising them ran
    out at the end of the package). Measured with `graw2_log_magma_pools`: per row +1 in pools 6, 27, 38, +2 in
    36, +3 in 11. Exit game = the game's Quit popup (type 1) with its own message (text 3203 rewritten while
    armed); Yes (button 0, `sub_88288DA8`) closes the game through the window (as the SDK's quit dialog does),
    30 ms, exit code 0. Checked in mission 4 (`tests/input/pause_rows.txt`, `pause_exit.txt`,
    `pause_exit_no.txt`): rows and focus, popup text, Yes closes, No keeps the menu, then Quit game > Yes
    still shows the stock message and reaches the Single player menu. PC settings: row only (no page yet).
    Also found: the tours of missions 1, 7 and 11 never left the loadout (more loadout pages), so their
    gameplay was never recorded; the tour now presses A 3 more times.

## Test loop

- `tools/run_script.ps1 -Script tests\input\<x>.txt [-Name n] [-Timeout s] [-Program front|campaign] [-GameArgs @(...)]`
  as in FIFA Street 3 / Forza 3: own user-data folder per run (`work/userdata/<n>`), shared shader cache
  (`work/cache`), `snap <name>` frames in `work/snaps/<n>/`, log in `work/runs/<n>.log`, exit code printed.
  Front-end runs stage the campaign exe and its AI DLL next to `graw2.exe`, as a release would have them.
- `python tools/snapsheet.py <run>` makes a contact sheet.
- Scripts: `boot_watch.txt` (60 s, no input), `to_main_menu.txt` (START at 19.5 s), `campaign_launch.txt`,
  `movie_tex.txt`, `rd_movie.txt` (RenderDoc). Campaign program (`-Program campaign -GameArgs '--headless=true'`):
  `campaign_watch.txt` (menu, 90 s), `campaign_new.txt` (New Campaign -> mission intro, 150 s),
  `campaign_mission.txt` (same, snaps to 360 s), `campaign_hang.txt`.
- A run that seems hung: `python tools/host_stack.py [--all]` (host call stack = guest call chain, via dbghelp) and
  `python tools/sample_threads.py` (hot functions). `--present_capture_interval_ms=3000` takes pictures from the
  presenter even when the game's own thread is stuck (input-script snaps can't).
- RenderDoc: `-RenderDoc` + `set renderdoc_capture_guest_frame true`; scripts in `tools/rd/` (from Forza 3). Their
  `RD_OUT` is a file for inputs/drawio and a folder for stages; a folder given to drawio hangs qrenderdoc.
- Timing: the title screen accepts START from ~19 s.

## Tried and wrong
- 2026-12-17: "the simulator fly-in renders black" (one snap of a black screen behind the radio inset): that
  moment is black on the console too ("boot sequence" text). Snap every 2 s before calling a scene missing.
- 2026-12-17: "the slow load is the game's heap": the heap was busy because of the audio loop bug above.

- Reading the New Campaign stall as a GPU deadlock (CPU in D3D's block-on-fence, GPU in WAIT_REG_MEM loops): it was
  the SDK's keyboard dialog waiting for the player (seen with `--present_capture_interval_ms`).

- Treating the green movies as a Bink/VMX codegen bug: the decoded planes were right all along (boot log 3).
- `tools/rd/drawio.py` with `RD_OUT` set to a folder: qrenderdoc waits forever (stopped by task id).
