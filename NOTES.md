# GRAW 2 PC port (ReXGlue recompilation): notes

Plan and rules: [PLAN.md](PLAN.md). Disc facts: [docs/ANALYSIS.md](docs/ANALYSIS.md). Stage A (1:1) in progress.

## SDK changes (branch `graw2` in third_party/rexglue-sdk, from `fifastreet3` b529aec1; pushed to the fork)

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
    still shows the stock message and reaches the Single player menu. PC settings: row only (no page yet;
    since entry 22 it opens the setup window).
    Also found: the tours of missions 1, 7 and 11 never left the loadout (more loadout pages), so their
    gameplay was never recorded; the tour now presses A 3 more times.

20. **Internal resolution 2x/3x/4x (owner's item 4 and the 4K check; 2026-12-18 afternoon, GRAW 2 ACTIVE, no other
    game running).** The console draws the scene at 1280x720 with 4x MSAA in 3 predicated tiles (256+256+208 lines,
    resolved to one texture by address; run rz1), so 2x = 2560x1440, 3x = 3840x2160 (4K), 4x = 5120x2880.
    Script `tests/input/res_m00.txt` (mission 0 to the first gameplay frames, 104 s); seams checked by row means
    around the tile ends (host rows 256*s-1 and 512*s-1), the last row and the last column.
    - **Edges: fixed with `draw_resolution_scaled_half_pixel_offset = false`** (now in the config). With the SDK's
      default half-host-pixel offset the last host row/column of each full-screen pass stays uncovered: black
      tile-end rows, black bottom row, dark right column at 3x (rs3_m00 01_intro: rows 767/1535/2159 = 0). Off (the
      console's half-guest-pixel offset), the bottom row, right column, top and left match their neighbours at 2x
      and 3x (rs3n_m00 full tour, rs3nf_m00, rs2n_m00, rs3fsi_m00). `resolve_resolution_scale_fill_half_pixel_offset`
      on or off: no difference (rs3n vs rs3nf). `half_pixel_offset = false` is worse (rows 1534/1535 black,
      rs3nohpo_m00).
    - **Still open: one faint dark host row at the end of the first two tiles** (2x rows 511/1023, 3x 767/1535; 1x
      none), in 3D scenes only (menus and briefings clean): row 1535 about 20% darker than its neighbours, row 767
      about 5%. Same on the FSI path (rs3fsi_m00). Visible as a thin line across the ground at 2/3 height when
      looked for (crop of rs3nf_m00 10_play0). RenderDoc (rdres3, `tools/rd/rowscan.py`, `savesamples.py`): the
      tile's render target already has it after the first scene draws (all 4 samples, ratio 0.83 from the first
      terrain draw on), and every scene draw samples a screen-sized texture (3840x2160, ResourceId 7630,
      resolved from the EDRAM target 7619) whose rows 767/1535 are already dark (117.5 vs 121.6, 102.8 vs 124):
      the game's screen-space shadow/light mask. The pass that writes the mask was outside the captured frame;
      its input (probably the per-tile depth) is the next thing to look at. Not fixed yet.
    - **Later the same day (rdres3, `tools/rd/usage.py`, `tools/rd/rowmeans.py`):** 7630 is not a shadow mask
      made elsewhere but a feedback texture: the end-of-frame pass at event 15190 reads last frame's 7630, the
      scene depth 7273 (R32F 3840x2160) and a 768x600 texture, draws into 7619 (3840x6144, the render target the
      EDRAM tiles live in), and the resolve (dispatch 15198) becomes next frame's 7630 (buffer copy, event 3678).
      Row means at event 15190: the scene colour 7452 has the dark tile-end rows too (767: 107 vs 117; 1535: 102
      vs 135), and in **depth, colour and 7630 the first host row of tiles 2 and 3 is a copy of the one after it**
      (768 = 769, 1536 = 1537; depth rises smoothly otherwise: 764-767 +0.00005 a row, 767 -> 768 +0.00011,
      768 -> 769 0). ~~So tiles 2 and 3 are placed one host row off~~ - wrong: the copied first row is the
      resolve's half-pixel fill (on in that capture); with it off (rdres4) depth is smooth and the line stays.
      **Fixed, NOTES 26** (the pixel position given to shaders at scaled resolution).
    - **Vulkan device lost also with no other game running**: rs3nohpo_m00 (3x) at 58 s, nvlddmkm event 153 at
      the same second (14:52:53). Every event 153 since 04:07 is a GRAW 2 run (1 at 1x, 5 at 2-4x); rs3n (full
      tour), rs3nf, rs3fsi, rs2n ran through. So load makes it likelier but isn't the cause. Earlier: rs2b_m00
      (2x, 7 other games) lost it at 104 s; rs2f_m00 was cut by the pause. Next: VK_EXT_device_fault or NVIDIA
      checkpoints to find the faulting submission.
    - **The game's 1080p mode draws 1280x720** (r1080_m00: frontbuffer 1280x720, snaps 1280x720), so
      `game_has_1080p_mode = false` (SDK launcher switch from Top Spin 3) hides 1920x1080; 1x stays the default.

21. **Shaders: the SDK's offline mode, on by default (2026-12-18, owner's item 1).** SDK `offline-shaders`
    (0e12f8d6) merged into `graw2` as d463d8be (conflicts: `RequestContextReset` and `PrepareGuestShader` both kept;
    the background-creation loop got offline's early-return block before graw2's "[first use]" log). Also picked
    from `knightscontract`: XEnumerate failure code, message box by controller, `game_has_1080p_mode`,
    `game_frame_rate_choice`, launcher hints / `game_menus_note`. Config: `vulkan_offline_pipelines`,
    `graw2_prepare_all_shaders` (adds the 1942 other shaders of the game files, `make_shader_prep.py
    --file-shaders`), `graw2_prepare_created_shaders` (hooks the D3D shader creation, front end `sub_822EE998`,
    campaign `sub_824F0030`, and hands each new shader to the SDK's `PrepareGuestShader`) = true. All three
    false = the stock pipeline cache with the recipe (NOTES 17).
    - **GRAW 2 sets centroid sampling per interpolator** (SQ_INTERPOLATOR_CNTL "centers and centroids": the
      first 4, 6 or 7 interpolators at the pixel centre, the rest at the centroid; first 2 or 3 rarely). The SDK
      predicted only "none" / "all at the centroid", so the first offline run (offl1_m00) made 83 pixel shader
      libraries while playing (5.4 s in all, up to 260 ms). New SDK option `vulkan_offline_centroid_patterns`
      (18d83cbc, list of hex centre masks; each pixel shader gets the extra libraries where a mask makes a
      centroid set of its own); config `'F,3F,7F,3,7'`. offl2_m00: 4 left (then 0x7 found in oc1, added).
      Cost: 27,572 libraries instead of 11,228 for 2,814 shaders.
    - **Run-time shaders in the recipe.** Six small vertex shaders only offline runs record (D3D's own rectangle
      list / clear shaders and their vertex-fetch templates, 24-39 words, raw in the program images with 4-9 words
      set at run time) were missing from the recipe; `tools/rebuild_recipe_store.py` rebuilds a store from the
      current recipe plus chosen shaders, so the recipe is now 1138 shaders (1132 + 6), pipelines unchanged.
    - Warm driver cache, recipe store (oA1-oA3, oB1-oB3, mission 0 to first play, 1x): 27,568 libraries in
      2.05-2.14 s at start; while playing only 8 fragment-output libraries (no shader, 0.00-0.01 ms); 0 pipelines
      built, 0 frames held.
    - **Truly cold** (`tools/proof_cold.ps1 -DriverCache`: each run gets an empty NVIDIA cache of its own through
      `__GL_SHADER_DISK_CACHE_PATH`, which the Vulkan driver honours; `__GL_SHADER_DISK_CACHE=0` it ignores):
      oc1_m00, full mission 0 tour, empty store, setup step in stock mode by mistake (the script didn't copy the
      config for it; fixed): 27,572 libraries in 131.6 s at the game's start (driver compiling), then 0
      pipelines built, 0 frames held, 9 fragment-output libraries and 2 pixel shader libraries (37 and 33 ms,
      centre mask 0x7, now predicted). Worst frame 250 ms at the mission load (not shaders).
    - **Vulkan device losses: VK_EXT_device_fault** (SDK 6de7d611, `vulkan_device_fault_report`, on): the
      driver's report after a loss. offl2_m00 (cold driver, offline): "instruction pointer invalid at
      0x22D79E410" (a shader address the GPU can't execute: code freed or never valid), 40 s after the cold
      library preparation. Since then with nothing else running: 4 of 4 stock runs at 3x (bA1/bA2 hook off,
      bB1/bB2 hook on), 6 of 6 offline runs with a warm driver (oA1-3 hook off, oB1-3 hook on) and the cold
      oc1_m00 tour ran through. The created-shader hook is not the cause. All losses since 04:07 were runs right
      after a big driver compile (new build, cold driver, or several games compiling at once). Not reproduced
      on demand; the report stays on so the next one says more.

22. **Front-end main menu: PC Settings + Exit Game; PC settings opens the setup window (2026-12-18, owner's
    item 3).** `src/graw2_pc_menu.cpp`, same switch `graw2_pc_menu_rows`. The main menu is the MAGMA page made
    by `sub_8223A200`; a row-text log (`graw2_log_menu_rows`, hook on the list's SetText `sub_823E5758`) showed
    its rows come from `sub_82239498` (AddRow `sub_823E86D8`, SetText, texts 0x7600429/0x760042A). Hooks: rows
    function (+ "PC Settings", "Exit Game"), description `sub_8223A0F8` (row >= 2: our text into the box at
    page+0x9C), accept `sub_8223A460` (row >= 2: a popup instead of the page's own start). The popup is the
    page's own request `sub_8223E120` (string ids: title, message, ACCEPT 0x7600514 / CANCEL 0x7600515, style 2)
    with ids of ours (0x7600FF0-FF3) that the string lookup `sub_82233088` serves; the listener is a guest
    object of ours whose method 0 (ACCEPT) is the game's `li r3,0; blr` (`sub_823E9B78`, hooked: for our
    listener it sets the flag) and the rest `blr`. The app's watch thread then closes the window (exit code 0)
    or first starts `graw2.exe --launcher=true` with the same folders (`OpenSetupWindow`, graw2_relaunch.h; if
    that fails the game stays). The popup ignores B, as the page's own Xbox Live popup does; CANCEL closes it.
    - Tried and wrong first: building the popup's strings by hand and calling `sub_8223E048` (string objects)
      crashed in the popup's copy (`sub_8220AD70` read 0x006F0073, UTF-16 text taken as a pointer).
    - Campaign pause menu's PC settings: now the Quit popup with its own message (`graw2_setup_armed`); Yes
      opens the setup window and closes the game (`graw2_open_setup_now`). In a release both exes share a folder;
      a campaign-only test needs graw2.exe staged beside it.
    - Checked: `tests/input/front_pc_rows.txt` (rows, descriptions, both popups, CANCEL keeps the menu, Exit Game
      > ACCEPT closes, exit 0), `front_pc_setup.txt` (setup window process started with the run's folders,
      then the game closed), `pause_pc.txt` (mission 4 pause > PC settings > Yes: same).
    - **The front end has a shader store of its own** (`graw2_front_end_own_store`, on: `<cache>/front_end`).
      With one store for both programs the front end prepared the campaign's 32,157 libraries (fe1: 151 s cold;
      fe2 with its own created shaders added, 41,777 libraries, 102 s) before its title screen. Now it adds only
      its own image's shaders (loose game files are the campaign's): first start 21 shaders, 69 libraries in
      33 ms. The setup's shader build still fills both (`--cache_root` of the base folder).

23. **Cold proof, fresh install: the front end's run-time shaders (2026-12-18, owner's item 1).** oc2 (both
    programs in one store) was clean for the campaign but the front end prepared all 32,157 campaign libraries
    at its own start. With the front end's own store (NOTES 22) the first fully cold run, oc3 (empty store,
    empty driver cache), **never reached the title screen in 330 s**. Found with `tools/sample_threads.py`: the
    game's thread spun in D3D's GPU wait (`sub_822B8160`), the GPU thread waited for offline libraries, and 4
    background threads were in the NVIDIA compiler. The front end compiles ~770 shaders from its HLSL at every
    boot (D3DX inside the game; 9.8 s), each one goes to the background queue (14 libraries, ~3 s each on a cold
    driver), and every draw waited for its shader behind all the earlier ones.
    - **SDK** (`pipeline_cache_offline.cpp`): a draw whose shader is still queued takes it out and makes its
      libraries on the GPU thread at once ("[offline] A draw needed shader ... before the background reached
      it"), instead of waiting behind the queue.
    - **Setup** (`CaptureFrontEndBootShaders`, graw2_relaunch.h; `graw2_capture_boot_shaders`): the shader step
      boots the front end once more, hidden and muted, with offline libraries off, until it has made no new
      shader for 8 s (770 shaders, 10.9 s); they land in the front end's store, and the step then prepares them.
      No recipe can hold them (they are the game's compiler output, made on the player's PC).
    - **Front end without the centroid patterns** (`graw2_front_end_centroid_patterns`, default empty; SDK
      `SetFlagFromCommandLine` now keeps a value for a cvar registered later, as the GPU plugin's are): 3,143
      libraries instead of 9,713, none made in the menus. (Multiplayer maps not toured: they need a match.)
    - **NVIDIA driver cache folder of its own is capped at 1 GiB** (oc2 and oc4 both stopped at 1,073 MB; in oc4
      the front end's 565 MB pushed the campaign's libraries out, so the campaign prepared for 146 s at start).
      `__GL_SHADER_DISK_CACHE_SIZE` is honoured; `proof_cold.ps1 -DriverCache` sets 10 GiB, the owner's system
      cache setting. Players with a small driver cache setting would see the same cold start: MORNING item.
    - oc5 (all of the above but the patterns): setup step 264.9 s (campaign 151 s, boot capture 10.9 s, front
      end ~100 s); front end 9,713 libraries in 1.9 s, campaign 32,088 in 2.4 s; while playing 0 shader
      libraries, 0 pipelines, 0 held frames in both; worst frame 317 ms at the mission load (not shaders).
    - oc6 (with the patterns): front end 3,135 libraries in 0.64 s; two shaders the title screen makes (~19 s
      in) came after the capture had stopped (it stopped at 10 s): 72 ms waits each. The capture now runs at
      least 30 s (773 shaders).
    - **oc7, the proof** (empty store, empty driver cache of 10 GiB, setup step, front-end tour, Campaign ->
      relaunch -> mission 0 tour; nothing else running): setup step 219.4 s; front end 3,143 libraries in
      626 ms at start, campaign 32,088 in 2,387 ms; while playing 0 pipelines, 0 held frames, 0 waits in both;
      **correction (NOTES 27): the campaign made 9 shader libraries (~0.35 s) in its first second, at the loading
      screen; this line said 0 (only the fragment-output ones were counted).** Worst frame 268 ms at the mission
      load (not shaders).

24. **Frame rate above 60: right game speed without engine work (2026-12-18, owner's item 4).** Campaign,
    mission 0 tour (`tests/input/tour_m00.txt`), `--video_mode_refresh_rate` 60 / 120 / 144 on the 144 Hz
    display, nothing else running. Frame rate: 60 holds 59-60; 120 runs 90-120 (avg 89.6 in fr120b, mostly
    105-120 in fr120); 144 runs mostly 70-77 with stretches up to 144 (the game doesn't keep 144 here, so vsync
    halves it). **Speed**: the same snaps at the same script times show the same thing at every rate. 2.5 s
    full-stick turns (11_look) and looks up (13_look) land on the same view in fr060, fr060b, fr120, fr120b,
    fr144; a 4 s walk ends at the El Marino gate at the same distance at 60, ~73 and ~105 FPS (a game moving a
    fixed amount per frame would have walked 1.75x as far at 105). The one difference first seen (heading while
    walking and turning, fr060 vs fr120) was run-to-run: fr060b matches fr120. The campaign takes its time from
    the clock (it imports KeQueryPerformanceFrequency / KeQuerySystemTime), not from frames. So
    `game_frame_rate_choice` stays on (the setup window's Frame rate row); the default stays 60 as on the console
    (on a 144 Hz display the SDK's "Automatic" means 72, the even rate: also at the right speed).
    - `tests/input/speed_m00.txt` + `tools/speed_compare.py` (small timed turns, phase correlation) were
      tried and are not good enough: the stick's dead zone swallows small turns, the HUD dominates the
      correlation, and the tour drifts between runs (one ended in Bonuses). Kept as a start; the snap
      comparison above is the measurement.
    - Not measured: the front end's multiplayer maps (Red Storm engine; need a match) above 60.

25. **Setup window end to end (2026-12-18, owner's item 2).** Fresh build folder (no `graw2.user.toml`, no
    icon), new cache folder, system driver cache: `graw2.exe --launcher=true --options_menu_tab=2
    --launcher_autobuild_shaders=true --launcher_autoplay_ms=330000 --present_capture_interval_ms=5000`
    (pictures through the presenter, `work/snaps/sw1`). The window found the game (`game` folder, "Ready: ...
    the release this port was made and tested with"), Performance tab: Frame rate "60 FPS (as on the console)",
    Build shaders with its progress bar ("656 of 786" during the front end's part). The build: campaign
    program, then the front end's hidden boot (31.1 s), then the front end; 70 s in all with a warm driver
    cache (219 s cold, NOTES 23). Play then started the game: 3,143 libraries in 1.3 s, title screen. It wrote
    `graw2.user.toml` (settings + `graw2_setup_version`), `graw2.ico` (64x64, the soldier from the player's
    files) and a shortcut `Ghost Recon Advanced Warfighter 2.lnk` next to the exe (test files removed after).
    The footer's "In the game: PC SETTINGS in the main menu and the pause menu." is now true (NOTES 22).

26. **4K tile-edge line fixed: pixel position at scaled resolution (2026-12-18 evening, owner's item 4).** The dark
    host row at the end of tiles 1 and 2 (2x rows 511/1023, 3x 767/1535, 4x 1023/2047) came from the pixel
    position the SDK gives pixel shaders (Xenos ps_param_gen, D3D VPOS): `floor(FragCoord) / scale`, the guest
    position of the host pixel's top-left corner. The console gives whole pixels, and the game's screen-space
    lighting pass fetches its screen textures at VPOS + 0.5; at 3x the last host row of a tile (1535 -> 511.67 +
    0.5 = guest 512.17 = host 1536.5) then reads the next tile's first row, which this frame hasn't drawn yet
    (half a row at 2x). Inside a tile it's a harmless one-row shift. SDK `cd38a5e8`: with
    `draw_resolution_scaled_pixel_position_center = true` (config/graw2.runtime.toml), VPOS = max((floor(FragCoord)
    + 0.5) / scale - 0.5, 0), the guest position whose centre is the host pixel's centre; 1x unchanged; both the
    normal and the offline-pipelines translation.
    - How it was found (RenderDoc rdres3/rdres4, `tools/rd/rowdiff.py`, `screenrows.py`, `actions.py`): ruled out
      the resolve fill (`resolve_resolution_scale_fill_half_pixel_offset = false`: same line, rs3fill0_m00; depth
      then smooth across the tile end, rdres4), the scaled texture-fetch offsets
      (`draw_resolution_scaled_texture_offsets = false`: same line, rs3to0_m00) and the tile placement. The mask
      texture 7630 is fed back frame to frame (passes at events 15064 and 15190 build it from the scene colour;
      the tiled scene draws read it), so the line grew over the first seconds (snap 01 0.95 -> 0.78) and the
      source had to be in the tiled draws. Row 1535 was darkened unevenly (5% of pixels 0.6, 5% unchanged, blue
      more than red), as from a lighting term reading the wrong data.
    - Results, mission 0 (`tests/input/res_m00.txt`, row at the tile end / mean of the rows 4 above and 3 below,
      `tools/seam_rows.py`): 3x before 0.95 / 0.78 (rs3nf_m00), after 0.99-1.00 / 0.99-1.00 (rs3pc_m00); 2x after
      0.99 / 0.98-1.00 (rs2pc_m00); 4x (5120x2880) after 0.99-1.00 / 0.99-1.00 (rs4pc_m00). Same-spot pictures
      against 1x (`tools/res_compare.py`, work/compare/pc2x, pc3x, pc4x): same scene, shadows, HUD and edges; the
      differences are the player's pose (play differs between runs); 3x mean difference to 1x down from 8-18 to
      6-11. Front end at 3x with it on: title and main menu right (fr3t_true, `tests/input/front_snaps_timed.txt`).
    - The 00_list snap (mission list, 2D) is the only one with uneven rows there: menu text lines, same before.

27. **Installer instead of the setup window (2026-12-18 evening, owner's installer and native-feel items).**
    Forza 3's SDK setup window cherry-picked onto `graw2` (31ea1399 -> 9ba6c36f, 5d4a28e7 -> 874d11de, no
    conflicts). Game side `src/graw2_install.cpp` (front end only, after `forza3_install.cpp`): one disc slot (the
    owner's dump: name, size, SHA-1 shown as the recommended one; any dump whose three XEX match is accepted), install
    folder (default `%LOCALAPPDATA%\Programs\Tom Clancy's Ghost Recon Advanced Warfighter 2`), then "Checking the
    disc", "Installing the game" (both programs, the AI DLL, settings, supported-discs.json copied from the exe's
    folder, `portable.txt`; the disc extracted to `game\`), "Compiling shaders" (the installed `graw2.exe
    --build_shaders`: campaign, the hidden front-end boot, front end; one bar), "Creating shortcuts" (`graw2.ico`
    from the disc's `XContentThumbnail.png` through `DecodeImageRGBA` + `setup::WriteIcon`, Start menu + desktop
    `.lnk` named after the game, `setup.txt`). `gpu.txt` keeps the GPU vendor/device, driver version and pipeline
    cache UUID; a different one at a later start shows "Updating shaders for your new graphics driver" (only the
    driver-side step: `--graw2_build_boot_capture=false`, the boot shaders are in the store), then the game.
    - Removed: the old launcher/setup window at start (`launcher`, `graw2_setup_version`, `OpenSetupWindow`,
      `SetupDone`), the PC Settings popups. PC Settings (front-end main menu, campaign pause menu) now opens the
      SDK's settings pages in their in-game form over the paused menu (`MakePcSettings`, input held back while
      open; campaign: the pick is swallowed, event 99). Flag renamed `graw2_open_pc_settings_now`.
    - Window title: just the game's name (`GetWindowTitle()` in both apps). First start: the SDK's defaults
      (fullscreen borderless at the desktop's size, frame rate a plain 60: `video_mode_refresh_rate` 60,
      `frame_rate_even` false), nothing in graw2.toml changes them.
    - The disc check now reads the title ID of `default.xex` first (XEX2 header 0x40006): another game is named as
      such. GRAW 1's ISO: "This is another game (title ID 555307D5), not Ghost Recon Advanced Warfighter 2 for Xbox
      360. Nothing was copied.", Install greyed (work/instref2/pages; before the title-ID check it said "This
      version of GRAW 2 isn't supported", instref). No install folder made.
    - Proof (`tools/proof_install.ps1`, run.lock per step, also waits while a GRAW 1 program runs): install from
      the ISO into work/inst1/install with an empty driver cache of its own: **229 s** in all (campaign shaders 156 s
      cold, front-end boot capture 31.2 s / 773 shaders, front end 28 s). Pages work/inst1/pages (choose, five
      installing, done with Play). Shortcuts (test folder): both `Tom Clancy's Ghost Recon Advanced Warfighter
      2.lnk`, target the installed graw2.exe, icon graw2.ico, working folder the install. Saves, settings and
      caches in `install\userdata` (front-end store 176 MB, campaign 815 MB).
    - Later start (installed graw2.exe, no arguments, as from the shortcut; stopped by its pid after 45 s): no
      window first, straight into the game; borderless swapchain 2560x1440 (the desktop: 2560x1440 at 144 Hz);
      3,143 libraries in 0.5 s; title screen (work/inst1/later, presenter pictures). Window title read from the
      running process: "Tom Clancy's Ghost Recon Advanced Warfighter 2".
    - Driver change faked (gpu.txt rewritten with driver 0.0.0.0, then the installed graw2.exe with
      `front_snaps_timed.txt`): the "Updating shaders for your new graphics driver" window (work/inst1/gpu_pages),
      campaign + front end prepared again without the boot capture (warm driver cache here: 2.5 s + 0.6 s), gpu.txt
      back to the real driver, then the game: title and main menu (work/inst1/gpu), `proof_summary.py`: 0 held
      frames, 0 translations, 0 background libraries (4 fragment-output libraries, no shader, as in oc7).
    - Then mission 0 from the installed copy (installed graw2_campaign.exe, `res_m00.txt`): 32,088 libraries in
      2.4 s at start, 0 held frames, 0 translations, 0 background libraries in play. **But 9 libraries are made on
      the GPU thread in the campaign's first second** (19:49:18, the loading screen before the mission list; 3
      pre-rasterization ones of 51-64 ms, the rest under 11 ms; ~0.35 s in all; shaders 4A44C517 / DD4DBB1B /
      60CF4DCD / C049A8C9 / 8213724E / AE541120 with host geometry-shader types 1-3). oc7 has the same 9 (its
      summary says libs 9): NOTES 23's "0 shader libraries" was wrong. Not from the installer; open item (PLAN).
    - Owner's ~19:30 additions (215f622, SDK d61f7bf0): **a folder as well as an ISO**, the window's title-bar /
      taskbar icon from the disc's thumbnail, refusals in the owner's words, "60 FPS (Recommended)", internal
      resolution from the display at first start. GRAW 1's ISO: "This isn't Tom Clancy's Ghost Recon Advanced
      Warfighter 2 for Xbox 360 (title ID 555307D5 is another game). It can't be installed.", Install greyed
      (work/instref3). Extracted folder `GRAW2\game` (6.8 GB): accepted with the amber note "A game folder: the
      game's programs are the version this port was made from. Its other files weren't compared with the tested
      dump." under the folder path (work/inst2/pages/00_choose); install **230 s** cold (campaign 160 s for 32,088
      libraries, boot capture 30.0 s / 773 shaders, front end 28.8 s / 3,143), the same as from the ISO.
      Later start of that install (no arguments, 45 s): borderless 2560x1440 swapchain, 3,143 libraries in 0.48 s,
      title screen ("Press START", work/inst2/later).
    - Not proven yet: the first-start scale on a fresh install is logged only from now on ("graw2: internal
      resolution 2x (matches the 2560x1440 display ...)" in `OnPostSetup`); the shader step runs unscripted, so it
      takes the same auto scale as play.

28. **Input layer and keyboard defaults (2026-12-18 evening, owner's Round 3 C).** SDK `graw2` 08eec254 (SDK-FIXES
    "shared input layer"); `tools/proof_input.ps1` (run.lock, GRAW-process wait, our pid only).
    - The SDK's default input driver on Windows is XInput: no SDL, so no PlayStation / Nintendo / Steam pads and no
      virtual test pad (first switch run: no "[vpad]" line, nothing logged). `input_backend = "sdl"` in the config,
      as GRAW and Top Spin 3 have.
    - Switching (front end, virtual DualSense, mouse move and key posted to the window, `--mnk_mouse=false`): "now
      playstation (was keyboard)" at the scripted press, "cursor hidden" 10 ms later, "now keyboard" and "cursor
      back" at the posted mouse move (work/input3-switch). With mouse look on the cursor is already hidden by the
      capture; the hide is skipped (work/input2-switch).
    - The console layout, read from the game (pause menu > Options > Controller setup, configuration A;
      work/input1-controls/34): docs/CONTROLS.md. The tour scripts' comments had X reload / Y switch / A stance:
      wrong; A is reload / fire mode, B select weapon, X vision, Y action, left stick click stance.
    - Keyboard defaults in the config: GRIN's PC keys onto configuration A (docs/CONTROLS.md); the bindings list in
      PC SETTINGS > Controls is named after the game's actions. Pictured through the presenter
      (`--present_capture_interval_ms`; the input script's snap is the guest frame, without the overlay):
      work/input2-settings, input4-settings, input5-settings (bindings rows: "Move forward W", "Move back S").
    - The shipped binds drive the menus (`-Step keys`, no pad, config as shipped): Esc, Down, Enter posted at 34.4 /
      38.4 / 42.3 s; the front end left its menus for the campaign 0.3 s after the Enter ("Title launch request:
      Yeti_Final_Xenon.xex", 21:26:42.647; work/input7-keys/graw2.log). The front end's snaps were overwritten by
      the relaunched campaign's (same names), so the log is the evidence; which row Enter picked isn't pictured.
    - Not proven: wheel messages posted to the window didn't scroll the settings page (a real wheel: owner check);
      the raw mouse camera (PLAN 7.3) is not done, so the mouse still moves the right stick.
29. **PC SETTINGS drawn by the game itself (2026-12-18 night, owner: "native, just like Forza Motorsport 3, just like
    Knights Contract"; no overlay).** Rows: `src/graw2_pc_settings.{h,cpp}` (both programs; the AI DLL builds it too):
    the SDK's SettingsModel (Display, Graphics, Performance, Audio, Controller) plus the overlay's Controls-tab rows
    (Button prompts, 4 back paddles, Mouse sensitivity, Invert mouse, the 20 key bindings), a Default settings row
    per page; each change applied and saved at once (SaveAll; kLiveCvars covers the input cvars). A key row waits
    for the next key / mouse button / wheel notch (SDK 19f5d606 `rex::input::CaptureNextKey`), which becomes the
    action's first key (its other keys stay); B on the pad keeps the key. SDK dc48749d = GRAW's dfbfa344
    (`mnk_invert_y` setting; without it the Invert mouse row did nothing).
    - **Front end** (`src/graw2_pc_menu.cpp`): the main menu page in a PC mode (its only list page). Title PC
      SETTINGS / the page's name, the pages then "Label:  value" rows (a long value drops its "(...)" note to fit),
      help in the description box, button bar B Back / A Accept, a Back row; Left / Right change, A steps or opens,
      B (key 0x201, measured: "back from page N" on each press) goes up, then back to the main menu (stock rows, MAIN
      MENU, stock bar). Default settings asks with the page's own popup (ACCEPT / CANCEL). The list shows 5 rows and
      scrolls, Up on row 0 does not wrap. Proof: work/pcpages4-front (24 pictures: every page, sensitivity
      1 -> 1.25 -> 1, "Move forward: Press a key" then "W" kept, scrolled to Default settings, the popup, CANCEL,
      then ACCEPT ("page 5 back to the defaults"), back to MAIN MENU). pcpages1 lost one B on Performance (pressed 300 ms after the
      page's snap); 700 ms in pcpages2, no miss.
    - **Campaign** (`campaign/src/graw2_ai_pc_page.cpp`, AI DLL): pause menu > PC settings opens the game's own
      General options page (page 15, state 32) in a PC mode; its builder runs, then the grid is rebuilt with our rows
      ("ITEM<n>", columns M1 M2 Option Choice, cells 2 label / 3 value), title and help line ours; our handler
      replaces `sub_882904D0` (Left / Right change, A opens / steps / waits for a key, X Default settings at once as
      the game's own, B up, then sound 2, close page, state 3). Texts: mgr->vt[0x3C](mgr, &out, chars, flag), freed
      by `sub_880303C0(&out)`; pcpages2 used vt[0x54] (only tracks a raw language copy): rows, focus and paging all
      worked but every text was empty. The grid applies a new focus a frame late, so the help line is written again
      on the next frame (pcpages3: a new page showed the old row's help). Proof: work/pcpages4-campaign (18
      pictures: pause menu > PC settings, every page with values and help, sensitivity 1 -> 1.25 -> 1, Press a key /
      kept, scrolled to Vision, X, back to PC SETTINGS and the pause menu).
    - Default settings: a page's cvar rows take the shipped config's value (TOML: quoted, or bare up to a `#`
      comment); pcpages3 kept the quotes and comments (`"C, Ctrl +3`), fixed in pcpages4 (`C,Control,V`). The test
      runs keep their own settings file (work/userdata/<run>); pcpages1 wrote one into Documents\graw2 (the default
      user data folder, no file there before), deleted.
    - The SDK overlay only behind `graw2_test_overlay_settings` (off; testing): `OpenPcSettings` in both apps returns
      without it, and the rows call the native pages.

30. **Settings part B: changes held until Apply, questions in the game's own popups (2026-12-19).** SDK `graw2`:
    Forza 3's `settings-model` (9f207ebd as 53c1a2ec, 53a5ff90 as 70968ba7, the `Config` conflict kept both; 645f8180
    skipped, graw2 has it from 863e18cb) and GRAW's 70b45b74 (virtual pad in the background, dc03e745).
    `src/graw2_pc_settings.cpp`: `Open()` -> `SettingsModel::HoldChanges(true)`; a step only changes what the rows
    show (the model's choices, the port's cvar / key rows in a pending map); `ApplyChanges()` sets the pending cvars,
    then `SettingsModel::ApplyChanges()` (applies what can be live, saves all); `RevertChanges()`; `ApplyQuestion(n)`
    = "Apply these settings?" plus the changed rows with `Row::restart` and why ("Resolution (the game sizes its
    picture at start)"), names only / "+N more" when it doesn't fit n characters.
    - **Front end:** X (bar: B Back, X Apply, A Accept) asks in the page's ACCEPT / CANCEL popup; B out of PC SETTINGS
      with changes asks the same, CANCEL puts the old settings back, ACCEPT applies, both then leave; Default settings
      asks its own. CANCEL is the popup listener's method 1 (`sub_825CB908`, a shared blr, hooked for our listener
      only). The page's `sub_82239B10` never runs while PC SETTINGS shows (pcapply2: no call logged; four other page
      methods neither, pcapply3), so answers act inside the popup callbacks, and a captured key shows at the next
      key event (open: a real key press, which a script can't send).
    - **Campaign:** X asks in the pause menu's own Yes/No popup (the Quit popup, type 1, title and message ours:
      `graw2_popup_title` / `_message`, written over texts 3220 / 3203, at most 7 / 105 characters); B out of PC
      SETTINGS or Start with changes asks the same (No puts the old settings back, then the pause menu); Default
      settings (A on its row) asks its own. While a question is up `sub_8828B200` (state 12) is ours: the stock one
      would run type 1's Yes = quit the mission. The popup opens on No, as the game's own Quit popup (pcapply4: A
      answered No each time). The bar's X reads Apply in PC mode (text 2223 while `graw2_pc_x_label` is set).
    - Proof (RTX 4090, run lock): work/pcapply5-front (20 pictures) and work/pcapply5-campaign (25): sensitivity
      Right = pending, X, CANCEL / No (still pending), X, ACCEPT / Yes ("Options: changes applied"), Right, leave
      question, CANCEL / No ("changes put back", main menu / pause menu), the applied 1.25 on return, Left, leave >
      ACCEPT / Yes (applied), Resolution Right > X: "After a restart: Resolution (the game sizes its picture at
      start)" > CANCEL > leave > CANCEL (put back), Default settings question > CANCEL / No. Both runs' settings files
      end with mnk_sensitivity = 1.0. pcapply1: leaving after CANCEL never happened (it waited for sub_82239B10);
      pcapply4: the restart note didn't fit the campaign popup ("+1 more"), reasons shortened.
    - Not live yet: the render scale (`reset_gpu_context` not passed: RequestContextReset untried in GRAW 2's
      renderer), so Resolution stays a restart row and its question says so.
    - First-start draw scale (`ApplyDisplayDefaults`): now `SetFlagFromCommandLine` (GRAW's fix, SDK-FIXES "~23:00,
      GRAW": a plain set is lost, the GPU plugin registers the cvar later), skipped when the real command line names
      the scale. Not run on a fresh folder here (the test runs give their own user folder, the shipped 1x stays).

31. **SDK offline-shaders merged into `graw2` (2026-12-19).** Merge of the fork's `offline-shaders` 8876a455: pixel shader
    branches (4048f909), 64 vertex fetches (432b1fac), background optimised links (c5e722c1, off by default),
    29-bit fetch addresses (6306a9e6); our 18d83cbc / 01336317 were there as c98b69de / 354d0e23, no conflicts. The
    GPU plugin is rebuilt in the SDK's out folder but not copied next to the programs when the exes don't relink:
    copy `rexgpu-xenosrd.dll` / `rexruntimerd.dll` by hand after an SDK-only change. Check: quick mission 4 tour
    (work/snaps/merge1_m04, RTX 4090, run lock): 32120 pipeline libraries for 2815 stored shaders prepared in 167 s,
    play, cover, fire, Cross-Com, pause menu as before.
32. **Keys as GRIN's PC game, and the shared run lock (2026-12-19, night list item 2).** Action (Y) is X only (was E
    and X), RB is G only (was G and Q): Q / E are GRIN's peek left / right and stay free until the port has a peek
    (config/graw2.runtime.toml, docs/CONTROLS.md). `tools/run_lock.ps1` (dot-sourced by run_script and the proof_*
    scripts): the two slots `_shared/locks/run.lock` / `run2.lock` with the fair queue of `_shared/locks/queue.txt`
    (a wait file `wait/graw2.txt` while waiting; a slot is taken only when no older wait file is there; timing runs,
    run_script `-Timing` and proof_cold, take both; a run stopped by hand leaves its wait file: delete it).
33. **Raw mouse camera, the search (2026-12-19, night list item 3; in progress).** Mission 0 (Training), right stick
    steps (tests/input/yaw_scan.txt; `tools/yawscan.py` reads the campaign's guest memory read-only at each
    `memsnap`, `tools/yawfit.py` matches the step pattern). The turn speeds up while the stick is held (half right
    0.8 s: 4 degrees, full right 0.8 s: 80), so straight-line fits fail; matching by steps works (as GRAW NOTES 49).
    - **The camera's direction is static data:** 0x828BADE0 cos(yaw), 0x828BADE4 sin(yaw), 0x828BADE8 -pitch (as a
      sine), with copies at 0x828A8980 / 0x828A89C0 (matrices) and in the camera node on the heap (forward vector at
      0x40281F80 in every mission-0 run). `sub_82730F30(src)` copies 0x30 bytes (two basis vectors and the position)
      into 0x828BADE0 and normalises them; its only caller `sub_827231D0` is a method of the renderer's interface
      (table 0x820A9740): the renderer's "set camera". The node's writer (`--debug_watch_guest_write=40281F80`,
      run yawwatch2) is `sub_823C0F88` (copies the camera's matrix into its node, `sub_823CF930` / `sub_8232E740`),
      called from `sub_82464338` < `sub_82465010` < `sub_82466A50` < `sub_82466B40` < `sub_82466BC8`.
    - The stick: `sub_8233D4F0(control, value)` sets a stick control's value (after the dead zone, at +16).
      `graw2_debug_stick_watch_file` (testing, off) writes the first moved control's value address to a file that
      `debug_watch_guest_file` watches, to find what reads it (the code that turns the camera). stickwatch3: only
      writes (the pad poll), no reads, as PLAN 7.3 said (the controls post events); a button had been picked (fixed:
      0.3 < |value| < 0.95).
    - **The camera object's state** (yawscan4): the pitch angle in radians at 0x423ABA30 (negative = up, -0.2282 after
      the 13 degree look up; the node and the matrices hold its sine), and 0x120 after it the yaw as a 2D rotation
      (+0x120 sin(yaw), +0x124 -cos(yaw); unchanged by pitch). Not at the same address in every run (pitchwatch1 on
      0x423ABA30 saw other data). `tools/armwatch.py` finds it in the run (that pattern, at memsnap I of
      tests/input/pitch_watch.txt) and moves the SDK's write watch onto it; pitchwatch2 (pitch alone, armed a GPU
      constant copy at 0xDF13339C) didn't find it, which is why the yaw pattern was added.
    - **pitchwatch3** (armed on the one match, 0x42397310): the writer is the AI DLL's `sub_8821F350`
      (graw2_campaign_recomp.58.cpp ~13430, called from `sub_88222070` < `sub_88226460` < `sub_8821EB78`, from the exe's
      `sub_822DBFB0` / `sub_822DC520`): `stfs f1, 208(*(r30 + 4))`, f1 = the math table's method +704
      (`*(*(r31 - 25172)) + 704`) of two vectors that `sub_88088168(r1 + 600, r27)` and `sub_8805E7F0(r1 + 616, r27)`
      take from r27. So the pitch angle too is worked out each frame from directions: the state that the stick turns
      is r27's (the soldier's aim, probably). **Next:** what r27 is and its direction's writer (a write watch on
      it, armed the same way), then the mouse hook there (`tests/input/camp_mouse_look.txt` is ready for its proof).
      The 0x8821xxxx functions seen earlier on the node's copies (`sub_8821BB20`, `sub_882199D8`, `sub_88219858`) are
      the same camera code.
34. **Render scale live (2026-12-19, night list item 6).** The game-drawn PC SETTINGS pages (both programs) give the
    SDK's settings model `reset_gpu_context` (`IGraphicsSystem::RequestContextReset`, as GRAW and Forza 3): a new
    render scale at the same resolution preset applies at Apply instead of at the next start; the Resolution row then
    lists only the running mode's sizes. Switch `graw2_live_render_scale` (default true; false = the restart, as
    before). Proof script tests/input/front_pc_scale.txt (Graphics > Resolution Right > X > ACCEPT, then back).
    - **Proof pcscale1** (RTX 4090, front end, 1280 x 720 window): Graphics > Resolution Right (1280 x 720 at 2x),
      X > ACCEPT at 12:44:23.7: "Rebuilding the GPU context for draw resolution scale 2x2", "rebuilt in 30530 ms",
      then the game drew 2560 x 1440 (snap s31) with no restart; `draw_resolution_scale_x / _y = 2` saved in the run's
      settings file. **The rebuild holds the picture 30.5 s** (the pipelines made again for the new scale; a start at
      a new scale costs the same compile, MORNING). The script's later presses all came at once after it, so its
      way back to 1x didn't run.
35. **Performance overlay in GRAW 2's style (2026-12-19, night list item 7).** SDK `graw2`: perf-overlay 5848bb4e /
    a9128003 / 870a7a2a (380eceed / 31800937 / 1b63411d) and Top Spin 3's 215a7f06 (ad40aec3,
    `video_mode_follows_window`, set false in config: both engines draw a fixed 1280 x 720, which a window of
    another shape would stretch). Game part `src/graw2_perf_overlay.cpp` (graw2.exe and the campaign's AI DLL):
    - **Font:** the disc's `media\Ike.ttf` (IKE01b, the HUD's and menus' font, 95 ASCII glyphs; the overlay draws
      the degree sign), read through the game's file system at run time: TrueType bytes, nothing shipped.
      (`media\IKEc.ttf` is the same family with 3535 glyphs; `magma.glb`'s ike01b .mft / .xpr are packed atlases.)
    - **Theme** (18_fire's ammo counter): box 0x1E3236 at 75 %, no border, square corners, values 0xFDFDDA (the
      ammo's cream), labels 0x7AE9E3 (the HUD's cyan), graph cyan, spikes the HUD's red; text 30 / 22 px of 1080.
    - **HUD areas** (fractions of the picture, from 1280 x 720 frames; the HUD keeps its 16:9 layout): play (top
      line 0.062-0.090 across, Cross-Com 0.08-0.215 x 0.05-0.36, its video 0.715-0.93 x 0.08-0.36, stance 0.075-0.175 x
      0.815-0.925, ammo 0.80-0.925 x 0.815-0.925, compass and bottom line 0.04-1.0 x 0.88-0.965, edge markers);
      campaign menus (the panel 0.035-0.965 x 0.075-0.925); front end menus (header 0.055-0.17, rows and emblem,
      description bar 0.63-0.84, footer 0.86-0.926, popups). Menus = a YETI menu read its input in the last 0.5 s
      (`sub_8827EEF8`); the front end is always its menus (its multiplayer HUD is not mapped: open). Cutscenes keep
      the play areas (no signal yet). Default corner top right: free above the HUD's top line in play (0.068 =
      73 px of 1080) and above the campaign panels; the front end's header starts at 0.058, so there the overlay
      moves to the bottom right, under the footer. `graw2_overlay_screen` forces a kind (testing).
    - The PC SETTINGS row comes from the settings model: Display > Performance overlay (Off / Basic / Advanced).
    - **Proofs (RTX 4090, Advanced with `perf_overlay_show_hud_areas`; presented frames with
      `--present_capture_interval_ms`, which include the overlay; input-script snaps don't).** ov4front (front end,
      960 x 540 window): "the game's font IKE01b (media\Ike.ttf) (TrueType, 24464 bytes)", NVML on the 4090; no
      presented frames in that run. ov2camp (campaign, 1920 x 1080 window, quick mission 4 to the pause menu's PC
      pages; work/snaps/ov2camp/present_*): the overlay in the IKE font and the HUD's colours, as Advanced's one-line
      strip at the top right above the HUD's top line ("50 FPS 20.0 ms [graph] CPU 15% GPU 51% 39 C 129 W RAM 17.7 GB
      VRAM 1.8 GB"), on no HUD element; the boxes sit on Cross-Com, its video, stance, ammo, the compass and both lines;
      in the pause menu and its PC pages the panel's box. Three HUD texts were outside the first map (centre messages,
      objective messages at the right, the weapon name): added from those frames. The Missions / Team mates /
      Weapons pages get the play areas (they don't call `sub_8827EEF8`); the overlay still sat at the top there, above
      their panels. ov1front (front end, 2560 x 1080 window, PC SETTINGS pages): the 16:9 picture kept with bars
      (`video_mode_follows_window = false`), the boxes on the header, rows and emblem, description bar and footer, and
      the overlay as Advanced's full column in the right-hand bar ("30 FPS 33.3 ms", the front end's console rate),
      on none of them. Not yet seen: 16:10, the campaign at 21:9, multiplayer.
    - SDK `graw2` 6336db2d (13:00): perf-overlay da0c6063 (ef4d58e8: no thousands of FPS from the frames after a
      stall, `guest_frame_rate_bounded`) and offline-shaders 05aba247 (6336db2d: the offline preparation takes the
      centroid masks of each pixel shader's stored pipelines, `vulkan_offline_stored_centroid_masks`; Top Spin 3's
      in-play libraries 39 -> 5). Built into both programs; **not measured here yet** (no slot before the night's
      end): next cold mission 4 tour should show whether item 5's four fragment shader libraries at mission start go.
36. **Mouse in the campaign's menus (2026-12-19, night list item 4, first part).** `campaign/src/graw2_menu_mouse.cpp`
    (Knights Contract's design): while a YETI menu reads its input (`sub_8827EEF8` in the AI DLL bumps
    `graw2_menu_input_tick`), the cursor is free, LMB = A, RMB = B, wheel = D-pad up / down, Esc = B, the X key = X,
    and those don't also give their play buttons (LMB / RMB the triggers, Esc START, WheelDown B, X Y). The presses
    go into the pad state the game reads (its XInputGetState wrapper `sub_824CD8F8(user, state)`). Switch
    `graw2_menu_mouse` (default on). `graw2_test_mouse` gives one event in scripts (tests/input/camp_menu_mouse.txt).
    Not done: pointing at a row with the cursor (the rows don't follow it), the front end's MAGMA menus (its
    multiplayer play runs in the same program, so it needs a menu signal of its own first), key names in prompts.
    - **Proof mmouse1** (RTX 4090, quick mission 4, tests/input/camp_menu_mouse.txt): START > the pause menu: "menu
      (cursor free)" logged; wheel down twice moved Play game > Statistics, wheel up to Restart mission (D-pad presses
      0002 / 0001), LMB (A, 1000) opened Restart mission's WARNING popup. RMB and Esc each gave B (2000, logged) but the
      popup stayed open: it may not take B at all (to check with a pad). The Missions list and Team mates / Weapons
      pages don't call `sub_8827EEF8` (no "menu" before the pause menu), so the mouse there is still the play binds:
      they need a menu signal of their own.
37. **Day list 2026-12-19 (owner awake 13:05: hitches and every open item; ORDER.md "Day").**
    - **Render scale: a restart instead of the 30 s freeze** (owner: "If render scaling causes issues, you can just
      ask to reboot the game instead"). `graw2_live_render_scale` now off by default. The Apply question says what
      the game restarts for ("The game restarts for: Resolution (the game sizes its picture at start)."); ACCEPT /
      Yes applies, saves and restarts (`graw2_restart_now`: `graw2::RestartSelf` in graw2_relaunch.h starts the same
      exe with the same command line plus `--graw2_restart_wait_pid`; the new one waits in OnConfigurePaths until
      the old has ended, skips the setup, and in a scripted run loads the run's saved settings;
      `input_script_after_launch` is its script). One question, not a second "Restart now?" popup: opening the
      front end's popup from the Apply popup's answer faulted the game (run restart1, guest read of 0x00D8143C in
      sub_822AB3E0's chain). **Proof restart2** (front end, RTX 4090; tests/input/front_pc_restart.txt and
      front_pc_restart_after.txt): Graphics > Resolution Right > X: "Apply these settings? The game restarts for:
      Resolution (the game sizes its picture at start)." (snap r12) > ACCEPT: saved, "restart: started graw2.exe
      (pid 17692); this one closes", the window closed; the new process applied the run's saved settings, "internal
      resolution 2x", booted to the main menu and drew it at 2560 x 1440 (snap r20; logs work/runs/restart2.log and
      restart2_after.log). Fixed after it: the restart kept `--input_script_snap_dir` out of the new command line
      (only the script itself is left out now), and run_script took the newer process's log (now the first new one).
      Not run yet: the campaign's pause menu > PC settings (same code path, `graw2_restart_now` in the AI DLL).
    - **Cold mission 4 with offline-shaders 05aba247** (SDK `graw2` 6336db2d, run hitch1_m04, `-Timing`, RTX 4090):
      "549 centroid masks of 549 pixel shaders from 5380 stored pipelines", 32146 libraries prepared (was 32120).
      **The 4 fragment shader libraries at mission start are gone** (merge1_m04: 69.55 / 18.32 / 74.56 / 106.32 ms
      and 10.75 ms later; hitch1_m04: none over 0.1 ms, 10 fragment-output libraries of 0.00-0.03 ms). NOTES 31.
    - **Frame times, quick mission 4 (run hitch2_m04, `-Timing`, both slots, RTX 4090, 1280 x 720 at 1x,
      `debug_log_frame_timing`, 6945 swaps; a 60 Hz display, PC SETTINGS frame rate 60).** No pipelines or shader
      libraries were made while playing (0 over 0.1 ms). In play (snaps 09-29, 55 s): 47.7 frames a second, median
      16.7 ms, 1964 frames of one vblank, **648 of two**, 5 of three, 4 over 60 ms: 83 ms (frame 5418, after the
      walk back, the command processor waited only 12 ms of it: GPU or command processor, not the game), 67 / 66 ms
      (5473 first shots, 5663 weapon switch: 12 ms without commands, 12 ms waiting for the game), 95 ms (6389, at
      the Back screen / LB: **58 ms waiting for the game** = a game-thread stall). The in-engine intro: 33.4 frames a
      second (2 vblanks, 7723 draws a frame), worst 66 ms. Mission load: one 334 ms swap (frame 1039) and a 99 ms.
      So in play the steady cost (one frame in four takes two vblanks at ~5300 draws) matters more than the four
      hitches. Next: the same with GPU timestamps (`vulkan_gpu_timestamp_buckets`) to split GPU from command
      processor, and the guest threads sampled at the game stalls.
    - **Front end (run hitch2_front, `-Timing`, front_tour.txt):** 843 swaps at 30 a second (median 33.1 ms, as the
      console's menus), 0 pipelines and 4 tiny libraries made while drawing. 18 frames of 41-104 ms, all from the boot
      logos to the main menu (15:40:55-15:41:15; title snap at 15:41:10.9), and **each one is the command processor
      waiting for the game** (wait_reg_mem 40-101 ms of the frame): the game thread is late (movies / title loading),
      not the GPU. The campaign it then started (no script after launch, its menu idle 2.5 min): 60 a second, two
      frames over 60 ms (72 ms at its first frame, 81 ms at 15:43:42, game waits). Next: sample the front end's guest
      threads during the logos (tools/sample_threads.py) to see what the game thread does in those 40-100 ms.
    - **Menu mouse on the Missions list and Team mates / Weapons pages** (NOTES 36's gap): a menu is also "no camera
      update in play for 300 ms" (AI DLL `sub_88222070`, the pitch writer's caller, bumps `graw2_play_tick`).
      **Proof mmouse2** (RTX 4090, tests/input/camp_menu_mouse2.txt, only test mouse events up to play): "menu" from the
      title on; wheel down x4 moved the Missions list to "This place is an infierno" (snap n00), LMB picked it, LMB on
      the loadout pages (Weapons n08), RMB went back to Team mates (n09), LMB x3 to play: "play" at 14:33:53, START:
      "menu". Also "play" for 21 s during the mission's intro (its camera moves; LMB is fire there, as a pad's RT).
    - **Front end restart (run restart3, RTX 4090):** Apply's question > Yes: "restarting for the settings that need
      it", "restart: started graw2.exe (pid 28788)", the new one "internal resolution 2x", main menu snap in the run's
      own folder, the run's own log. **Campaign (camprestart1):** the question reads the same in the pause menu's
      Graphics page (r12), but the test pressed A on the popup's first row, No (the game's default), so it answered no;
      camp_pc_restart.txt now presses UP first (camprestart2). **Proof camprestart2** (RTX 4090): mission 0's pause menu
      > PC settings > Graphics > Resolution 2x > X > Yes (r13): "question 1 > yes", saved, "restart: started
      graw2_campaign.exe (pid 3624); this one closes", the new one read the run's settings ("internal resolution 2x")
      and drew the Single player menu at 2560 x 1440 (r20). A restart from a mission returns to that menu (the
      mission's progress since its last checkpoint goes, as with Quit; the question says the game restarts).
    - **Mission 4, GPU spans (run hitch3_m04, `-Timing`, frame timing + `vulkan_gpu_timestamp_buckets`):** per
      stretch (frame median / GPU busy median): mission list 17.0 / 2.6 ms; the intro 33.4 / 8.7 ms (30 a second
      all through); loadout and first looks 16.6-17.4 / 6-7 ms; from the turn back towards the town (16_back) to the
      pause 33.0 / 7-8 ms. **The GPU is busy 7-9 ms of a 33 ms frame there**, and the command processor waits for the
      game only 0-24 ms (`wait_reg_mem`): the frame's span on the GPU is as long as the frame (e.g. frame 2234: 83 ms
      span, 9.4 ms busy), so the game thread hands its commands over slowly: **guest CPU time, not GPU and not
      pipelines** (0 made while drawing). The 333 ms frame (1041) is the intro's start (GPU busy 15 ms).
    - **Where the 33 ms frames go (run samp1_m04, tools/sample_threads.py 8 s at 16_back, and hitch3's counters).**
      Game thread (92% of a core): 40% in `sub_8258FF50` + 12% in its caller `sub_825A6420`, D3D's wait for a GPU
      fence: `sub_825A6420(device, fence)` compares the fence with the GPU's write-back at `*(device + 0x2A10)` and
      spins (`or r31, r31, r31` yields x 8, a 5000-tick time-out) until the command processor has passed it. So the
      game waits for the **command processor**, the SDK thread (80% of a core: driver 16%, WriteRegister 9%,
      IssueSwap 7%, ExecutePacketType0 4%, IssueCopy_ReadbackResolvePath 3%; `readback_resolve` is "none"). Its
      counters in those frames: ~7800 draws and ~50 copies a frame, `wait_reg_mem` (waiting for the game) ~7 ms,
      `submit` ~4.8 ms, swap ~3 ms: about 26 ms of the 33 at work, **~3.3 us a draw**, so 60 needs it under ~2 us
      a draw (or the draws spread). The 83 ms hitch (frame 2234) is a **39 ms `vkQueueSubmit`** (`submit_us`
      39148). Both are SDK costs, the same for every port with many draws: reported to the SDK session.
    - **hitch1_m04 and Top Spin 3's build (coordinator, 18:5x):** Top Spin 3 built 13:38:44-13:38:59 while hitch1_m04
      held both slots from 13:38:38. Its library prep (13:38:43, "32146 libraries in 2744 ms") overlapped the build,
      so **that time is disturbed** (an upper bound). The mission-4 result is not: the mission list came at 13:39:07
      and the start / intro at 13:39:23, after the build, and the 4 start libraries were gone (0 over 0.1 ms).
    - **Front end menu dispatch** (for a front-end menu signal): the main menu's key handler `sub_82239818` is called
      from 823EF584 in `sub_823EF478(manager, event)`, which walks the screen list at manager + 0x24 from the top and
      calls each active screen's method + 0x20 (screen, manager, event) until one takes it: MAGMA's input path. In a
      multiplayer match the HUD would be one of these screens; no match is reached in the port yet, so the front end's
      menu mouse is always in menu mode (campaign/src/graw2_menu_mouse.cpp built with GRAW2_FRONT_END, proof fmouse1).
      **Proof fmouse1** (RTX 4090, tests/input/front_menu_mouse.txt, only test mouse events after START): wheel down
      x2 moved Campaign > PC Settings (f01), LMB opened PC SETTINGS (f02), wheel down + LMB opened Graphics (f03), RMB
      back to PC SETTINGS on Graphics (f04), RMB back to the main menu on PC Settings (f05).
    - **pitchwatch5:** the search found no camera this time (the pitch at snap H was not near 0, which the search
      needs), so no source and no projection list. The AI hook now logs "graw2: camera object at ..." and armwatch.py
      takes the camera from it (pitchwatch6).
    - **pitchwatch6** (camera 42358C80 from the log; aim matrix at camera + 0x1F0 found again at 15 places:
      4026D640, 4234FCB0, camera + 8 (the view's matrix), 4238A614, 42394C00 / C40 / C80 and GPU-side copies). The
      watch on the first, 4026D640, hits every frame from the exe's **`sub_824900B0`** (< `sub_82490510` <
      `sub_824168C8` < `sub_8247BAD0` < `sub_8247BDA0`): it copies 0x40 bytes from a linked scene node's matrix
      (`*(*(obj) + 0x10)`) to obj + 0x1C and tidies it (`sub_8232CD18`). So the aim the camera follows is a YETI scene
      node's world matrix, passed along node to node; the state the stick turns sits further up (the soldier's aim
      node's local rotation). Two ways on (PLAN 7.4): (a) a watch on that source node's matrix, one copy at a time,
      until a writer that isn't a copy; (b) measure the game's turn rate per stick deflection (the camera's matrix
      at known frames) and give the mouse as the deflection that turns by its delta: raw mouse without finding the
      state. (b) needs no more searching and keeps the game's own aim (the soldier, the shots) in step.
    - **Ultra-wide, campaign Hor+ (first try, run wide1_m00).** SDK `graw2`: Top Spin 3's wide pieces (a0ec58c8,
      63c23da0, bd6906c5, 7f4a3c28, 646d939c, a8c33837: `draw_resolution_scale_x_factor`, `present_display_aspect`,
      `ui_squeeze_vs` / `ui_wide_hud` / `ui_wide_fill`, picture draws) and perf-overlay 40129b55. Test switch
      `graw2_wide_aspect` (campaign exe; 0 = off): x factor = aspect / (16/9), the picture shown at the aspect, and
      the AI DLL widens the camera object's +0 (1.50 rad in play, so not a constant: it moves 1.5001 -> 1.5007 in the
      log) after `sub_88222070`. 2520 x 1080 window, aspect 2.3333: the guest frame is 2560 x 720 (the x scale is
      rounded up to 2) and the presented one fills the window, but **the world is the 16:9 view stretched 1.3x**
      (10_play0 against oA1_m00's at the same spot: same top and bottom, everything wider). So writing camera + 0
      after the update reaches nothing that draws: the projection is made from it earlier or kept elsewhere.
      armwatch.py now also lists every float equal to 1 / tan(fov / 2) (with and without 16/9) at snap I
      (work/armwatch_proj.txt, run pitchwatch5): where the projection lives. The HUD is stretched too (expected
      until `ui_squeeze_vs` gets its shaders).
    - **Hor+, second try (wide2_m00):** the f1 that the camera update passes to `sub_88225DF8` with the view, widened
      1.50 -> 1.77: the same stretched picture. **Where the projection is (hud2_m00, 8000 draws logged with their
      VS constants: frames 6284-6285 whole, ~2700 draws each):** every 3D draw on the 1280 x 720 viewport has a
      clean projection in c4-c7, [1.33044 0 0 0 / 0 0 2.36522 0 / 0 1.00005 0 -0.1 / 0 1 0 0] (YETI's z-up), and
      2.36522 = cot(0.4) = cot(camera + 0 / 4) with camera + 0 = 1.6, x = y x 9/16. So the game keeps the
      **vertical** field of view and makes the horizontal one from a fixed 16:9 (Vert-), and Hor+ is the 9/16
      there (a wider picture: y x (9/16) / k), not the FOV. The exe has 16/9 only in its video-mode setup
      (`sub_8231C390`: 0x82001158 = 16/9, 0x82001160 = 4/3 by the widescreen flag, for the display scaler), so the
      9/16 is likely made at run time from the viewport. armwatch.py proj now looks for heap floats x with y within
      16 floats and watches the nearest (projwatch2). The 3D-draw search for projection-shaped matrices
      (armwatch_projshape.txt) found only 12 junk ones: that layout isn't YETI's.
    - **The campaign's HUD shaders (hud2_m00):** at the end of each frame, VS `BC85A0722BC60F1F` (HUD boxes, the
      objective text from a 1024 x 128 font texture; c0 = (2/1280, 0, 0, -1), c1 = (0, -2/720, 0, 1): screen rows,
      mode t) with PS 9567C793 / F984BE38, DEPTHCONTROL 00700762 (depth test, no write), and VS `5E86638787777C19`
      (00700766, their stencil masks). Set for wide pictures (`graw2_wide_hud`, on with `graw2_wide_aspect`):
      `ui_squeeze_vs` = both, mode t, `ui_squeeze_x` = (16/9) / aspect, `ui_wide_hud`, not depth-off only (run
      wide3_m00).
    - **wide3_m00 (HUD squeeze on, 2520 x 1080, aspect 2.3333):** "2D layer drawn at 0.762 of its width, HUD to the
      sides true"; the objective text keeps its own shape and the HUD's boxes move out towards the sides
      (present_196836). The world is still the stretched 16:9 view, so the markers drawn with the HUD's shader
      (the objective's yellow square) are squeezed while the world is not: they line up only once the world is Hor+.
      **projwatch2:** the pair x 1.33044 / y 2.36522 is in no heap block at all (only GPU-side), so the game writes
      the projection straight into the constant path (no heap copy to watch). It matches D3DX's
      PerspectiveFovLH(fovy = camera + 0 / 2, aspect 16/9, near 0.1, far ~2000). The two exe functions that make a
      projection with vector stores, `sub_82722630` / `sub_827224F0`, build angle-based ones (pi / a count:
      lights' or shadows'), not the view's. **Next for Hor+:** a write watch on the GPU-side constant copy
      (physical 0xBF0... addresses, armwatch with the image ranges included) names the code that writes c4-c7
      each frame; one step up from it is the aspect. Until then `graw2_wide_aspect` stays a test switch (off).
    - The static yaw / pitch at 0x828BADE0 (NOTES 33) is the **sound listener**, not the renderer: the vtable at
      0x820A9740 whose method 0 (`sub_827231D0`) copies it holds "Invalid reverb effect Id" and "Dynamic Pitch is too
      high or too low". The camera object of NOTES 33 (AI DLL) stands.

38. **RecompLauncher ready (2026-12-19, coordinator: _shared/RECOMPLAUNCHER-TASK.md, audit 2.5).**
    - `packaging/recomplauncher.json`: game input with `check.ids ["555307F0"]`, `start graw2.exe --graw2_setup=false`,
      `prepare` (`--graw2_prepare=true --game_data_root={input:game}`, done `{data}/cache/prepared.txt`), config
      `{install}/graw2.user.toml` (`game_data_root`), saves `{data}/B13E07DFF9AB6772` + `{data}/555307F0/profile` (seen on
      the test's data folder), logs `{install}/logs`, a shader-cache clear, exit code 3 = no playable copy, settings
      from the PC SETTINGS rows (cvars as the SDK's settings model writes them). `tools/check_manifest.py` (KC's
      checker, no packages) passes it.
    - Code, opt-in (nothing changes without the variables): `ApplyPortablePaths` takes `RECOMPLAUNCHER_DATA` (it wins
      over portable.txt; caches in its `cache\`); `RunSetup` under `RECOMPLAUNCHER=1` never opens the window, copies
      or makes shortcuts (no playable copy: exit 3); `RunPrepare` = the setup window's shader step headless, printing
      `progress` lines, `wrong-input game` for a wrong copy, `progress 1 Already built` when release + copy + GPU match;
      `RECOMPLAUNCHER_MODE=bigpicture` = full screen, `RECOMPLAUNCHER_PAD` = the first prompts.
    - `tools/make_release.ps1` (was FIFA Street 3's): both programs, the AI DLL, SDK DLLs, CRT, graw2.toml +
      graw2_campaign.toml, supported-discs.json, manifest at the top -> `dist/graw2-v0.1.0-windows-x64.zip` (39.4 MB).
    - **Test** (`tools/launcher_test.ps1`, report in work/rltest/report.txt): prepare from cold 2807 + 786 shaders,
      exit 0; again "Already built"; front end -> Campaign -> graw2_campaign.exe (pid 35572) logs "started by
      RecompLauncher" with the same data folder and reads `recompdata\launch_data.bin`; the unscripted start reads
      the game from graw2.user.toml and goes full screen under bigpicture although the file says windowed. Written:
      only `{install}\logs`, `{install}\gpu.txt`, `{install}\recompdata\...`; Documents\graw2, work\cache and the
      build's logs unchanged; no shipped file changed. All logs name the RTX 4090.
    - Seen in passing: the campaign exe's build title says SDK ad40aec3 (its own SDK build in campaign/out) while
      the shipped DLLs are 438acce7; it runs, but a release should build both from one SDK commit.
    - Left (REC items): the README badge (K5) until there is a release, `dumps` (C5) only from Redump, the Vulkan
      minimum (B6) unchecked.

39. **Glitch sweep at defaults (2026-12-19 21:05-22:41, coordinator "Focus 20:40"; RTX 4090).** Runs sw_front (front
    end > Campaign > mission 1), sw2x_m04 (2x), sw_m10, sw21_m04 / sw21_front (2520 x 1080 window, defaults = the 16:9
    picture with bars), sw3x_m01 (3x), sw_restart_front / sw_restart_camp; plus the pc2 tours of 2026-12-18 (all 13
    missions). `tools/contact_sheet.py <run>` makes one picture of a run's snaps (work/sheets/).
    - **Corrected 2026-12-21 (NOTES 43): G1 is not a bug, the console is just as white by day.** What was seen then:
    - **G1 (worst): the detection goggles wash out by day.** sw_front 20-29 (mission 1), pc2_m02 / pc2_m04 / pc2_m12
      20-26: near white, faint outlines, bluish, grain; means 210 (m04), 236 (m12). Night (pc2_m05, pc2_m10): grey with
      contrast, mean 120. Console: FlLbosCt93Q (Series X back-compat, 360 code), storyboard L1 frames 4650-4910 s:
      mean 173-188, pale grey-green, detail clear (L3 sheet M52). The effect is YETI's HDR night vision (exe strings
      `HDRNightVisionXenon.h`, `NightVisionHDRData`, `RemapNightVision`, `nightvision.remap`). Not fixed yet (PLAN).
    - **G3: GPU device fault at 3x in mission 1's intro** (sw3x_m01, 22:11:46, "instruction pointer invalid at
      0x237C87130"), right after snap 01_intro (3840 x 2160). Not repeated yet: sw3x2_m01 (2026-12-20 17:22-17:25,
      tour_m01, campaign, `--draw_resolution_scale_x=3 --draw_resolution_scale_y=3`, no other game running) ran
      the whole tour (29 snaps, 00_list .. 29_end) with no fault and 0 log errors; peak GPU memory about 6.2 GB of
      24 GB, process working set 21.5 GB. So the fault is intermittent (also rs2b_m00 at 2x, rs3nohpo_m00 at 3x).
    - Seen, not called glitches without a console frame: the Weapons page's turning gun model is near black in some
      missions (pc2_m02 02-07); the player's light ACU very bright in close-ups by day (sw2x_m04 15-19).
    - Checked fine: menus, briefings, loadout, HUD, pause menu, map at 1x / 2x and in the 21:9 window; PC SETTINGS >
      Resolution > Apply > restart in both programs (sw_restart_front r20, sw_restart_camp r20: no popup crash).
    - Key prompts: the game's own pad glyphs everywhere (no keycaps in the port or the SDK), so the wide-key overlap
      Forza 3 has can't happen; keyboard players see pad glyphs (PLAN).
    - `present_capture_interval_ms` wrote no presented frames in the 21:9 runs (swapchain format 44); the guest snaps
      are the same as at 16:9.

40. **Cold first-boot shader proof (2026-12-20 16:43-17:22, `tools/proof_cold.ps1 -Prefix cz1 -Missions 1,4,10
    -Setup -DriverCache`, RTX 4090 only, no other game running; empty shader store per tour + empty NVIDIA driver
    cache of its own + the setup's shader step first).** With the SDK's offline-pipeline fixes ported from GRAW
    (`graw2` 55267d7f, c3027ce6, d06b90c6, c7e6556e: flush prepared shaders before draws, prepare already-loaded
    shaders, fragment output libraries for stored render states at boot, prepare any shader at `LoadShader`, guard
    for already-prepared vertex fetch templates) and the game's `graw2_prepare_created_shaders = true`:

    | run | prepared at start | made while playing | GPU-thread waits | worst frame | frames >33 ms |
    |---|---|---|---|---|---|
    | front end (`cz1_front`) | 3143 libs in 29.2 s | 0 | 0 | 44.4 ms | 352 |
    | mission 1 (`cz1_m01`) | 32114 libs in 156.4 s | 3 fragment-output libs (0.00-0.01 ms each) | 0 | 267.1 ms | 36 |
    | mission 4 (`cz1_m04`) | 32114 libs in 158.1 s | 4 fragment-output libs | 1 (60CF4DCD, 4 libs, 93 ms) | 382.9 ms | 1403 |
    | mission 10 (`cz1_m10`) | 32114 libs in 157.7 s | 4 fragment-output libs | 0 | 316.4 ms | 1212 |

    - **0 shader libraries built in play on a cold start** (held frames 0, GPU-thread builds 0 except one 93 ms
      wait, shader translations 0, background builds 0, fragment-shader/pre-rasterization libraries made while
      playing 0). The 3-4 fragment-output libraries per campaign run are render states not in the stored recipe
      (no shader, 0.01 ms). The >33 ms frames in missions 4 and 10 include the game's own 30 FPS stretches
      (every 33.35 ms frame counts) and cold-driver first frames.
    - Still open: the 3-4 fragment-output libraries (recipe extension), 1 GPU-thread wait, G1 goggles, G3 3x
      fault, mouse aim, ultra-wide world, keyboard pad glyphs, native Linux build.

41. **G1 detection goggles (2026-12-20 17:25-17:55): what the night-vision pass actually does, from the RenderDoc capture.**
    **Read with NOTES 43: the console is white by day too, so the "why it is white" below is the game's own look.** The
    "console mean 173-188" used below came from gunner view frames taken for goggles.
    Analysis files in `work/rdc/rdgog1/an/` (scripts `tools/rd/summary.py`, `reslist.py`, `usage.py`, `bindings.py`,
    `inputs.py`, `drawstate.py`, `texdump.py`, `psinputs.py`, `attinfo.py`, `spv_eval.py`).
    - **The pass**: event 11687 (`vkCmdDraw`, one full-screen quad into 63908 = the 1280x720 frame buffer;
      viewport 8192, scissor 1280x736), pixel shader guest hash `D1B8605470DC75BC` (mod 0000400000000003;
      dumped with `--dump_shaders=work/shdump1 --vulkan_offline_pipelines=false`, 37-instruction Xenos ucode
      disassembly at `campaign/out/.../work/shdump1/shader_D1B8605470DC75BC.ucode.frag`, SPIR-V `an/nv.spvasm`).
      After it 11767 (ps 19726) adds two 64x64 noise textures, then the HUD/UI draws.
    - **Inputs** (guest texture swizzles from fetch-constant word 3 bits 1..12; host views A2B10G10R10 / RGBA8):
      tf0 63739 1280x720 R10G10B10A2 swizzle XY ZW = scene/night-vision HDR copy (raw R = highlights only,
      max 0.149; G = sky/mid, max 0.051; B = the whole image, max 0.251); tf1 72309 64x80 R10G10B10A2 swizzle
      ZYXW, uniform texel (0.0196, 0.3763, 0.0196, 0), sampled at (0.5, 0.5), `.y` = 0.3763 (luminance); tf3
      104457 256x16 RGBA8 swizzle ZYXW = the pale-green remap LUT, all 16 rows identical: (0.667,0.863,0.667) at
      x=0 to white at x>=0.5; tf4 104458 64x64 = noise (raw R = 1 constant, G/B speckle), swizzle ZYXW; tf5
      104454 256x160 and tf6 63842 256x200 = the dark orange-red bloom image (raw R mean 0.19, max 0.71; both
      textures the same picture), swizzle ZYXW.
    - **The shader** (all in the guest ucode; `an/spv_eval.py` interprets the SPIR-V and reproduces the captured
      target: 0.889/0.886, 0.564/0.549, 1.0/1.0, 0.918/0.890 at test pixels):
      `M = max(tf5.x, tf6.x)`, `x = sat(M - 0.1)`, `r50 = 1.1111*x`;
      `r0z = 0.01*(n.x - 4*s.x) + 4*s.x`, `r0w = 0.01*(n.y - 4*s.y) + 4*s.y`;
      `X = 0.44*(r0z - r50) + r50`; `C0 = sat(10*max(X,0))`;
      `A = 16*s.z*L` (L = 0.3763), `A1 = A*(1+0.6667A)`, `B = A1/(1+A1)`, `r2x = B + 0.01*(n.z - B)`;
      `C1 = sat(20*r0w)`, `Y = sat(C1*(b6 - r2x) + r2x)` with `b6 = tf6.z` (raw R of bloom);
      `K = 0.7*sat((1 - Y - 0.9)*2.2 + 0.9)`; `Znew = 0.55 + K*(1 - sat(r0w))`;
      `r2 = (0.55 + Lr + 0.08*(n.z - Lb), 0.55 + Lg + 0.08*(n.x - Lr), 0.55 + Lb + 0.08*(n.y - Lg))`;
      `out = sat(Znew + C0*(r2 - Znew))`.
    - **Why it is white**: `r2` carries `+0.55` (constant c18.w) on top of the LUT (>= 0.667), so any pixel with
      `C0 > 0` is >= 1.21 and clips to white; the LUT colour path can never produce the console's pale green.
      `C0` is ~0 almost everywhere (X ~ 1.76*s.R and the scene's R is 0 except the highlights), so the screen is
      `Znew = 0.55 + K*(1 - sat(r0w))`; `K` is large wherever the bloom red `b6 = tf6.z` is small (0.19 mean;
      0.5 in the sky -> the sky is the only grey part, 0.57). The captured target's mean is 244/255.
    - **What the console look would need**: mean 173-188 and `pale grey-green` matches the *LUT's own minimum*
      (0.667, 0.863, 0.667 = mean 187): i.e. on console the output is about the LUT without the +0.55 and/or with
      a much larger `Y` (brighter bloom: `K ~ 0.2` needs `Y ~ 0.39` against our 0.19 mean bloom, or the LUT/curve
      and bias differ). The guest's constants c18 = (0.9, 2.2, 0.44, 0.55) come from the exe, identical on both.
      Candidates left, in order: (1) the *bloom* texture tf6 fed to the NV pass (63842/104454, built by the passes
      11165/11402/11589 from 63750/63760/63770/63807/63819/63865) is not what the console's NV preset
      (`nightvision.remap`: lightbloom Line 1, Scale 1.6, Bias -0.16, Desat 1) should give - it is still dark
      orange-red and not desaturated; (2) the 256x16 LUT (104457, all 16 rows identical, generated in memory) or
      the 64x80 luminance (72309 = uniform 0.3763) differ from what the console's preset produces.
      **Note the LUT offset**: the captured LUT's dark end is (0.667, 0.863, 0.667) and c18.w is exactly 0.55:
      (0.667 - 0.55, 0.863 - 0.55, 0.667 - 0.55) = (0.117, 0.313, 0.117), and out = 0.55 + LUT would then be
      exactly the console's pale grey-green (170, 220, 170 = mean 187) with detail up to white. So either the PC's
      LUT is the console's LUT + 0.55 (e.g. the LUT is made in memory / by a pass with an offset), or the console
      had c18.w = 0. Next: find where the campaign sets the NV constant block c0/c16/c18/c253-c255 or makes texture
      104457 (no float-literal match in the generated code; the values come from data).
    - **Also**: the frame's scene RT is RGBA8 host (R8G8B8A8_UNORM, MSAA 4x) in the EDRAM emulation buffer;
      textures 63739 (guest k_2_10_10_10_AS_16_16_16_16), 104454/63842 (RGBA8) and the LUT are all created from
      guest memory by the texture cache. Not a 7e3 (k_2_10_10_10_FLOAT) RT here (no R16G16B16A16_SFLOAT target in
      the frame).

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
- **RTX 4090 only** (owner's rule, 2026-12-19): no game run, shader build, tour or measurement on the integrated
  Radeon 780M. `tools/gpu_guard.ps1` is dot-sourced by run_script, proof_pc_pages, proof_input, proof_cold and
  proof_install: they pass `--vulkan_device=0` (the 4090 here), wait for the log's `Vulkan device '...'` line and stop
  their own pid if it isn't the 4090, and check every log of the run at the end (the installed copy that setup starts
  gets no arguments: auto pick, checked from its log). Players keep `vulkan_device = -1` (auto, prefers the discrete GPU).

## Tried and wrong
- **"0 shader libraries while playing" in oc7 (NOTES 23).** proof_summary.py's libs column said 9 for the
  campaign; the note counted only the fragment-output libraries. The 9 are made at the campaign's first frames
  (NOTES 27).
- 2026-12-18: "tiles 2 and 3 are placed one host row off at 4K" (from a RenderDoc capture where the first row of
  tiles 2/3 equalled the next): that was the resolve's half-pixel fill. The line was the pixel position (NOTES 26).
- 2026-12-17: "the simulator fly-in renders black" (one snap of a black screen behind the radio inset): that
  moment is black on the console too ("boot sequence" text). Snap every 2 s before calling a scene missing.
- 2026-12-17: "the slow load is the game's heap": the heap was busy because of the audio loop bug above.

- Reading the New Campaign stall as a GPU deadlock (CPU in D3D's block-on-fence, GPU in WAIT_REG_MEM loops): it was
  the SDK's keyboard dialog waiting for the player (seen with `--present_capture_interval_ms`).

- Treating the green movies as a Bink/VMX codegen bug: the decoded planes were right all along (boot log 3).
- `tools/rd/drawio.py` with `RD_OUT` set to a folder: qrenderdoc waits forever (stopped by task id).

42. **2026-12-21 - GPU command optimizations, old settings overlay removed (SDK `graw2` 7eef125b, pushed):**
    - SDK (same code as GRAW / Top Spin 3 / Knights Contract): `gpu_batch_type0_writes` and `gpu_fast_state_register_writes` default on; `gpu_skip_unchanged_fetch_constant_writes` now always invalidates vertex buffer residency for the written fetch-constant range (in-place dynamic vertex updates); `texture/cache.cpp` reads the team-profile debug cvar with `REXCVAR_GET` instead of a registry lookup on every candidate binding.
    - Main: removed the old SDK ImGui `LauncherDialog` / settings overlay hooks from `graw2_app.h`, `graw2_launcher.*`, `graw2_pc_menu.cpp`, `campaign/src/graw2_campaign_app.h`, `campaign/src/graw2_ai_hooks.cpp`; `config/graw2.runtime.toml` gains `vblank_from_display = true`.
    - Smoke check `graw2_dec22_smoke` (`tests/input/to_main_menu.txt`, 38 s, PC RTX 4090, front-end `graw2.exe` + DLL built 04:40 with these edits): boots to the main menu, snaps written, exits cleanly. The `ResolvePath(HDRToneMap.h/HDRColorRemap.h)` lines in the log are the usual offline-preparation misses. Cold shader proof (cz1 was on the previous build) and 4K cost measurement vs the performance bar still to redo on this exact build.

43. **2026-12-21 - G1 (detection goggles white by day) is not a bug: the console looks the same.**
    - Footage of the 360 code on a Series X (YouTube FlLbosCt93Q), goggles on by day at 3870, 6070, 6100, 10250, 10270,
      11420, 11630, 12180, 12190, 12300, 12310, 12660 and 13060 s: mean RGB 225-248. Ours: mission 1 (227,230,238),
      2 (232,234,246), 4 (204,207,219), 12 (231,233,244); at night 5 (149,152,151), 10 (116,124,119). The "pale
      grey-green, mean 173-188" of NOTES 39 / 41 came from gunner view frames that were taken for goggles.
    - `graw2_nv_floor_zero` (a hook on `sub_8238BD80` that zeroed the pass's +0.55 floor) would have made the picture
      wrong. It was never committed or run, and is removed. What the pass does (NOTES 41) stays right: `c18.w` = 0.55
      comes from the effect's field +260 (`DirectionalIntensity`), the game's own data.

44. **2026-12-21 - light round (code only; no game run, nothing timed): Unlocked frame rate, mission 4, mouse on rows, the
    pause menu's map.** Everything here is **not run yet** unless it says otherwise; the test is with each point.
    - **What halved 144 to 72.** The game's D3D swap interrupt (campaign `sub_825A0BE0`, front end `sub_822C5C78`; r3 =
      front buffer | interval << 8 | late threshold % in bits 0-7) shows a frame at once only if it is late by less than
      the threshold of one refresh; later than that it waits for the next one. At 144 Hz a frame of 7.5 ms waits until
      13.9 ms = 72. Two switches (campaign/src/graw2_frame_rate.cpp, both programs):
      - `frame_rate_unlocked` (SDK cvar; PC SETTINGS "Unlocked", on offer with `game_unlocked_frame_rate = true`): swap
        interval 0 and no pacing hold in the presenter. Front end: only in a match, its menus stay at the display's rate.
      - `graw2_late_frame_at_once` (on): threshold 100%, so a late frame is shown when it is ready and not a refresh
        later. Also at 60: an 18 ms frame shows after 18 ms, not 33. Off = the console's.
      - **Test:** campaign mission 0 tour and mission 4 with `-Timing` at 60, 144 and Unlocked. FPS must lie between 72
        and 144 instead of on one of them, and snaps at the same script times must show the same place (as NOTES 24).
    - **Speed at any rate.** Campaign: `sub_8232B960` steps by the exact float time since the last frame, right at any
      rate. Front end and multiplayer (Red Storm engine): `sub_825D75D8` steps three clocks by GetTickCount in whole
      milliseconds: the right speed on average, but at 144 FPS the steps are 6 or 7 ms, uneven. `graw2_fine_match_clock`
      (on) writes the exact step to +28 above 60 FPS when it agrees with the game's within 2.1 ms; the totals stay the
      game's. **Test:** a multiplayer match at 60 and Unlocked: same distance walked in 10 s, even camera turns.
    - **"In a match" (front end):** the state manager's pointer [82A8DD54], byte +436 == 6 (the state its own frame
      limiter asks for). **Test:** start a match on one box, `graw2_log_menu_input`: "play" in it, "menu" outside.
    - **Mission 4's stretches (from the hitch3_m04 and samp1_m04 logs of before NOTES 42; no new run).** The command
      thread is the limit: 3.7 us a draw at every load (4500-6000 draws 20.1 ms, of which submits 3.5 and swap 1.9;
      7000-8000 draws 28.6 ms). About 20% of its samples were register writes, type-0 packets and a cvar looked up by
      name: SDK 7eef125b already removes those, so ~16 ms is **expected, not measured**. The rest of the per-draw path has
      no lock or lookup left. Next: (1) the late-frame switch above; (2) try `vulkan_submit_on_primary_buffer_end = false`
      (Top Spin 3 and Knights Contract run it off); (3) replay and submit on a second thread (4.5-5 ms of 28), an SDK job.
      **Test:** mission 4 with `-Timing`, position 16_back: 7eef125b as it is, then with (2).
    - **Mouse on rows** (`graw2_mouse_rows`, on; campaign/src/graw2_menu_point.cpp, both programs): the row under a moving
      mouse gets the focus; LMB = A as before. Each row's rectangle is the engine's own: its corners (or the grid's row
      template) through the matrix the renderer has at that draw. The focus moves by the functions the D-pad uses, only
      to widgets the engine calls selectable, visible and enabled, and only on the page the keys go to. LMB still
      presses A when the mouse is on no row, until the rectangles are checked.
      **Test:** `--graw2_log_mouse_rows=true` in the campaign's pause menu, PC settings and the Quit popup, and in the front
      end's main menu: the logged rectangles against a snap; then `set graw2_test_mouse move:X:Y` on a row (the focus
      must move there), on a popup over the pause menu (only the popup's rows), and at 2x scale and in a window.
      Mouse aim: not started here; GRAW's is taken over when it lands. The new cursor (SDK `menu-cursor`) neither needs
      nor does any of this: it draws, this points.
    - **MAGMA, for the other YETI / Red Storm ports** (campaign | front end): grid draw `826CE4E0` | `823E2A80`, one row of it
      `826CD618` | `823E1AB0` (grid, row, s16 x/y), row bounds `826B2AB8` | `823EA2B8` {x0, x1, y0, y1}, list row draw
      `826DD988` | `823F9998`, its four corners `826DDA78` | `823F9A88`; set a grid's row `826CC620` | `823E0B20` (grid, row,
      force, scroll), row number at +172 | +164; set focus `826B7A10(page, widget)` | widget vt+28 (widget, pad, 1);
      renderer matrix [828A8A3C] + 32 + 32 * depth(+976) {sx, sy, tx, ty} | [82AA320C], `824A6AC8` gives a 4x4.
      Screen: campaign x + manager[380], y in 1280x720 (projection in `8237C3E0`) | the matrix gives pixels.
      Keys go to the topmost non-empty input stack (manager [8287EF00] + 272 + 32 * i), from its top page down.
      **AI DLL's engine API:** the table is built in `822D2E18`; the entry at API + K is the table object's slot K + 72.
    - **The pause menu's map (for the owner's own menu; nothing changed yet).** AI DLL, r3 = the menu `this`, d =
      *(this + 4). Every pick is: sound 4, a page or popup, a state, then `sub_88587620(host + 0x10, 1)` if *(host +
      0x154) <= 0. State = `mgr->vt[0x38](mgr, state)`.
      - **In:** Start makes the game call `sub_88277578(this, 1)`: the pause count goes up (`sub_88037468`, world +598,
        read in the code) and d+240 = 1. State 2's handler `sub_88289650` runs every frame in play; with d+240 set, d+239
        clear and the wait d+232 over it plays sound 24, fills the rows (`sub_88277188`), opens page 0
        (`sub_88276A20(this, 0, 0)`) and goes to state 3. State 3's handler is `sub_88289A48`.
      - **Out (Play, B, Start):** sound (4; B 2 + 25; Start 22 + 25), `sub_88276F00(this, 0)` closes page 0,
        `sub_88277578(this, 0)` lets the world go, state 2, `sub_88289650(this, r4)`.
      - **Rows** (event 47 = picked, with the row's key): Play 0x0DA8F792 = out. Restart 0x2F431AA0 = popup 2, state 12.
        Last savepoint 0xED61C6E1 = popup 3 (10 when `sub_880788E0(API+4300())` is 1), state 12. Skip training 0xE384BEBF
        = page 2, state 4. Options 0x188FC220 = page 5, state 8. HQ 0x70A57E81 = `sub_88283100(this)`, page 16, state 33.
        Quit 0x8BCDF569 = popup 1, state 12. Popup = `sub_8827EE08(this, type)`; its Yes is in `sub_8828B200` (switch on
        d+236 at 0x8828BA78 onwards): 1 at 8828CF04, 2 at 8828CD7C, 3 at 8828CBFC, 10 at 8828C8D4; the first three call
        `sub_88288DA8` first.
      - **What a menu of ours has to hide:** only page 0. Skip `sub_88276A20` for page 0 and the matching
        `sub_88276F00`, draw ours while the state is 3, and hand the stock handler the pick: `sub_8827EEF8` (its only input)
        returns event 47 and the row's key. Then sounds, popups, savepoints and the world's pause stay the game's code.
        Popups, Options and HQ would still open as the game's pages on top. A row's place in the list says which rows are
        on offer now (`sub_88277188`: Skip training, HQ and last savepoint come and go).
        **Open:** whether page 0 also draws the dark background (it holds the class 0 pictures) or the scene does: look at
        one frame with page 0 skipped. Multiplayer's in-match menu (front end) is not mapped.
    - `campaign/` has no devenv.bat, which `_shared/light_build.sh` needs: a local copy, now in the repo.

45. **2026-12-21 (evening) - the world's projection found: ultra-wide and field of view at the source; native Linux code;
    the game-style cursor.** Not run yet unless it says otherwise.
    - **Campaign.** Each render view is set up by `sub_823518E8(view, matrix)`: width / height of its viewport (u16 at
      +618 / +620) = the aspect at +600; `sub_8232EA98(out, fov f1, aspect f2, near f3, far f4)` makes the projection,
      y = cot(fov / 4), x = y / aspect, from the camera's +72 FOV (1.6 in play), +76, +80. The view's +280 (world to clip)
      and +344 (projection) are uploaded by all its passes. So no 16/9 is stored anywhere, which is why the searches of
      NOTES 37 found none. `campaign/src/graw2_view.cpp` hooks `sub_8232EA98` for calls with aspect 16:9 (its nine other
      callers are shadows, lights, lists): `graw2_wide_aspect` widens the aspect (Hor+), `graw2_field_of_view` (degrees
      side to side at 16:9, 0 = the console's 74) scales the tangent, in play only.
    - **Multiplayer** (front end): `sub_821338D8(camera)` is GRAW's `sub_823464B8` (its NOTES 50) with the same fields: FOV
      +56, aspect +60, near +84, far +88, projection at +172. Same file, same two settings, in a match only. Its 2D layer
      isn't kept in shape yet, so `graw2_wide_aspect` stays a test switch there.
    - **Tests:** wide_m00.txt at 2520 x 1080 with `--graw2_wide_aspect=2.3333 --graw2_log_views=true`: the presented
      picture shows more at the sides than ov at 16:9, round things stay round, nothing disappears at the left and right
      edges (the game's own culling), the objective's square sits on its target, shadows, water and the cross-com are
      right. Then `--graw2_field_of_view=95` at 16:9: the same checks, the weapon, zoom and the intro (must not change).
    - **Cursor** (SDK d48eb132 = menu-cursor a9788050; `src/graw2_cursor.h`, set in `AttachMenuMouse`, both programs):
      `menu_cursor`, `menu_cursor_scale`; rows "Game cursor" and "Cursor size" on PC SETTINGS > Keyboard and mouse. It
      shows in menus with the mouse used last: in play the mouse is captured, a pad press hides it. **Test:** size at 1080p
      and 4K, orange when pressed, no flicker on resize, hidden after a pad press and in play.
    - **Linux:** `src/graw2_relaunch.h` starts the other program, restarts and runs the two shader-build helpers with fork +
      execv; `graw2_restart_wait_pid` watches /proc. `tools/wsl_sync.sh`, `tools/build_linux.sh`.
    - **No frame interpolation** is in this port or its SDK branch (searched), so there was no smoothed row to remove.
    - `_shared/light_build.sh` prints "rc=0" also when ninja failed: read the log for "FAILED:".
    - **Mouse aim, multiplayer: GRAW's functions found here** (its NOTES 58; read, no hook yet: the SDK half,
      `TakeMouseLookDirect`, isn't committed in GRAW's branch). Local player's update `sub_82552DD0` (GRAW sub_824C4DF0) calls
      yaw `sub_824E2CF0`(player, rate f1 = +960, f2 = +964) and pitch `sub_824DF1B0`(player, +968, +972); aim assist
      `sub_8254E798`. Player: zoom +1288, last yaw rate +1292, last pitch rate +1296, yaw +596, pitch +600. Frame time:
      [82AB3718] + 184.
    - **Game thread's fence wait** (Forza 3 saved 2.4 W on the Deck there): D3D's check is `sub_8258FF50` in the campaign,
      `sub_822B8160` in the front end (r3 = 1: keep waiting). `graw2_fence_wait_us` (0 = spins as on the console;
      campaign/src/graw2_fence_wait.cpp) sleeps that long after it. **Test on the Deck:** 0 / 100 / 0 / 100 in mission 1 and
      4, watts and frames over 18 ms. Off until measured: here the wait is for the command thread, so a late wake-up may
      cost frames, as in Knights Contract.
    - **Deck tools** (from GRAW and Forza 3): `tools/make_deck_package_linux.sh`, `tools/deck/remote_run.sh`, `run_native.sh`,
      `monitor.sh` (power read every 0.5 s); folder on the Deck ~/Projects/graw2-native. Results: NOTES 46.

46. **2026-12-21 (18:00 on) - first runs of the evening's code: pointing at rows, native Linux on the Deck.**
    - **Native Linux on the Deck works** (dk2_boot, SteamOS, RADV, docked at 1920x1080): intro, title and main menu right,
      30.0 fps there (as on the console), a clean exit, and Campaign starts `graw2_campaign`. First build error was one wide
      string in `graw2_app.h`. A cold store: 63 libraries in 0.4 s in the front end, 3087 for 772 shaders in 3.0 s at the
      next start (the Deck's 6 preparing threads).
    - **Prepared pipelines were thrown away on Linux** ("Pipeline storage filtering kept 0 ... 5479 corrupted"):
      `PipelineDescription`'s second word has 13 bits; MSVC pads it to 32, Clang on Linux to 16, so a stored description was
      58 bytes instead of 60. Now 19 filler bits and a static_assert in the SDK's vulkan/pipeline_cache.h; nothing changes
      on Windows. Every game that brings a list made on Windows had it.
    - **Pointing at rows, campaign: the menus are drawn on another thread than the one that hands them the keys** (NOTES 44
      said the same thread). The input step `sub_8237C360` first empties the menus' event queue (`sub_823E4D20`), then
      hands out the keys (`sub_8237C090`). So the first version moved the highlight (rows2_camp_3: rectangles right on the
      front page and the mission list) but its events were dropped and the text on the right stayed the old row's. Now
      the rows of the last picture go to the keys' thread, the choice happens right after the keys, and the game gets the
      key event a D-pad step sends (type 12, key 40 = down): its handlers play the move sound and pick the text by the
      focused row's own key, they don't count.
    - **Front end:** its menu matrix is 1120 wide in the middle of 1280 (+80), and a page doesn't need a focused widget: the
      page with the keys is `sub_824A1868([82A8E754], 0, 0)`, the widget `sub_823D7C10(page, pad)`, a sub-page widget
      (class 8205D168) passes them on (`sub_823DE188`, `sub_824001D0`).
    - A test that clicks the wrong row in the front end starts the campaign and leaves it running: `work/gr2.sh` stops what
      a run left behind, by the run's own data folder.
    - **Pointing, results:** front end (rows5_front): the highlight follows the mouse on the main menu, PC SETTINGS and its pages, a click
      opens the pointed row; the text below stayed the old row's, because the D-pad's code also calls the widget's slot 80
      with the pad (added; it did not help: NOTES 47). Campaign (rows5_camp): front page right, text too. Its pause
      menu's rows start at x 459 (the test pointed at 300): **not run yet**, rows6_camp.
    - **Ultra-wide world, campaign (wide4_m00, 2520x1080): works.** More at both sides, round things round, the objective's
      square at the same place as at 16:9 (0.67 picture heights left of the middle), nothing missing at the edges while
      turning, shadows and sky whole, HUD in shape. Now a setting: `aspect_ratio` (16:9, auto, 21:9, 32:9; the SDK's own
      row, "Picture shape" on Display, a restart), read once by `graw2::WideAspect()`; `graw2_wide_aspect` stays as a
      test's number. The front end and multiplayer stay 16:9. Row "Field of view" on Graphics (74 = the console's, to
      110), live. **Not run yet:** both rows, and the field of view itself (fov95_m00: weapon, zoom, intro unchanged).
    - **Second Linux fault:** the AI library didn't load (the registry's bare name; dlopen adds no lib / .so). Fixed in the
      SDK's core/dynlib_posix.cpp; dk4_m01 plays mission 1.
    - **Deck, native, 1280x720 drawn, 1920x1080 shown (one run each, dk4_m01 / dk4_m04, standing still at the start):**

      | | game thread spins (stock) | `graw2_fence_wait_us` = 100 | what holds it |
      |---|---|---|---|
      | Mission 1 | 34 FPS, 15.0 W (3 times) | 34 FPS, 12.1 / 12.3 W | the GPU: 100% busy at 1600 MHz, 29 ms a frame |
      | Mission 4 | 28.0 / 23.5 / 23.5 FPS, 15.0 W | 29.0 / 23.9 FPS, 14.3 / 15.0 W | the SDK's command thread: 101-107% of a core |

      So 60 isn't reached on the Deck in either; the sleep costs no frames. It stays off until a second run of each side.
      `vulkan_submit_on_primary_buffer_end` off: no change. Next: dk5_gpu (deck_gpu_m01.txt), the GPU's time by kind of
      work and each resolve / load switch alone.

47. **2026-12-21 (20:20 on) - where a Deck frame goes, writing textures directly, and the hooks under our own pause menu.**
    - **dk5_gpu (Deck, mission 1 at the start, 1280x720 drawn, one run):** the GPU is busy 30.1 of 30.2 ms. Six switches one at
      a time (`vulkan_direct_resolve_fast32`, `vulkan_deferred_resolve_clears`, `vulkan_scaled_resolve_write_barrier_overlap_only`,
      `vulkan_storage_image_texture_loads`, `vulkan_memexport_barrier_elision`, `gamma_render_target_as_unorm16` off): 29.1-29.4 ms
      each, stock 29.1-29.4: **none helps.** The storage image switch does nothing at 1x: the SDK used it on scaled textures only.
    - **One frame by kind (trace, 30.4 ms):** drawing 14.0 + depth 1.35; copying between the emulated video memory and textures
      **14.7**: buffer to image 3.7, render target dump 3.0, render target transfers 2.9, untiling 2.7, resolves 2.5. About 70
      copies a frame. The three largest draws are 3.1 / 2.8 / 1.8 ms (one a tile).
    - **`vulkan_storage_image_texture_loads_unscaled`** (SDK, off): the untiling shader writes the image itself at 1x too, for
      32-bit color and both 24-bit depth formats, which leaves out the buffer to image copy. dk8_texload is void: the Deck had an old library (rsync keeps the
      Windows file times, so ninja saw an edited file as older than its object; `tools/wsl_sync.sh` now touches what it
      copies). **dk11_texload (Deck, mission 1 at the start, 1280x720 drawn, one run, sides alternated):** stock 29.82 / 29.29 /
      29.32 ms (33.5 / 34.1 / 34.1 FPS, 12.4 / 12.3 / 12.2 W), direct 27.82 / 27.28 ms (36.0 / 36.6 FPS, 12.5 / 12.6 W): **2.0 ms
      less a frame**. In the trace the copies went from 3.1-3.5 to 0.85 ms, untiling from 2.2-2.6 to 3.2. Pictures with
      the world paused and no menu drawn (pause13_1, PC, 720p): stock, direct, stock again are the same in every pixel.
      Still off: a second run is needed (dk12_texload). With the switch on at start its three pipelines are now built then.
    - Same switch, mip levels: each level has its own view now; only the packed mip tail still goes through the buffer.
      Pictures: pause13_1 above. Time: **not run yet** (fps2_m01 on the PC, dk12_texload on the Deck).
    - Next if that holds: the full resolves (2x MSAA, 10-bit) and float depth resolves straight from the render target. A
      dump serves two resolves here, so about 0.4 ms for the color dumps is **expected, not measured**.
    - **`graw2_fence_wait_us` = 100 is the Linux default now.** Mission 1 again (dk6_m01): stock 15.0 / 15.0 / 15.0 W at 33.6 / 34.2 /
      34.3 FPS, sleep 12.2 / 12.2 W at 34.0 / 34.2 FPS, frames over 33 ms 12 / 1 / 3 against 4 / 2. Windows stays at 0
      (not measured).
    - **`vulkan_submit_thread`, mission 4 (dk6_submit_m04, one run):** stock 28.4 / 27.5 / 27.5 FPS at 14.6 / 14.4 / 14.5 W;
      with it 28.4 / 27.6 / 27.5 FPS at 13.1 / 14.0 / 13.9 W. The command thread is freed of 6.6 ms a frame and nothing gets
      faster: **the GPU is at 100% here too** (36.4 ms a frame), so NOTES 46's "command thread" isn't what holds mission 4 on
      the Deck. Off until a second run; `gpu_command_thread_cpu` 0 changes nothing.
    - **Pause menu hooks** (campaign/src/graw2_ai_pause.cpp + graw2_pause.cpp; `graw2_pause_own`, off): the stock page 0 isn't
      drawn, picks come from `graw2_pause_pick`, the game does the rest itself (sounds, popups, the world's pause).
      dk9_pause (Deck): PC settings, Options, Restart and Play picks work and the world stops and goes on. Two faults: a
      pick was taken while the restart question was open (fixed, seen in pause12), and the stock page is still drawn (also in
      pause12). A widget handle is 0x00WWPPSS (screen, page in it, widget in that: `sub_823E1E20`); the first fix took the
      screen for the page. Fixed again, and **pause13_1 (PC) shows it all working**: no stock page, picks for PC settings, Options, Restart
      (question, No) and Play; the game hides the HUD and the objective text itself while paused. Left on the picture: the
      yellow objective square, for our menu to hide. `graw2_pause_rows_on` = "play restart hq options quit", the rows the
      stock menu doesn't show in grey (PC settings and Exit game are ours: always on).
    - **Pointing in the campaign's pause menu** (rows6_camp_4): the row under the mouse is the one lit, on three rows.
    - **PC, mission 1 uncapped** (fps1_m01_4, `-Timing`, RTX 4090, 1280x720 drawn, one run; frames drawn): at the start 147.8 / 150.6
      FPS, with `vulkan_submit_thread` 165.7; after the walk 157.0 / 160.5, with it 179.1. The command thread's 1.5 ms a frame in
      submits goes to 0.01. No game speed check in this run.
    - **PC, mission 1 uncapped at 4K** (fps1_m01_4k, 3x = 3840x2160 drawn, one run): **40.2 / 41.5 FPS at the start, 45.7 / 47.0 after
      the walk**, 60 is never held. The GPU is the limit: the command thread waits 16-18 ms a frame for it; the submit thread
      changes nothing (41.3 / 44.7). Far too much for this card and game, so the copies are the suspect. **Not run yet:**
      gpu4k_m01 (the GPU's time by kind of work, each copy switch alone).
    - **PC, mission 4 uncapped** (fps1_m04, same setup, one run): at the start 90.6 / 88.9 FPS, with the submit thread 100.1; at
      the heavy spot (back_spot) **61.0 / 61.3 FPS, with it 70.4**. What holds it is the CPU: the graphics command thread never waits
      for work (0.01 ms), and recording the five submits takes 3.7-3.8 ms of its 16.4 ms. So the submit thread gives 11-15% on
      the PC in both missions and nothing on the Deck, where the GPU is the limit.
    - **Second run, mission 1 at the start** (fps2_m01, new build): stock 175.0 / 176.4 / 170.7 FPS; submit thread 184.4; direct
      texture loads 173.5 / 168.2 (no gain on this card at 720p); both 197.5 / 195.2. Worst frames 9.8-23.1 ms stock, 8.7-17.1 with
      the thread. Stock was 148-151 in the first run, so only compare inside one run. Before the thread is the Windows default:
      **not run yet:** thr_tour_m01 (tour_m01.txt with it on, pictures) and fps8_m01 (fps2_m01.txt pinned to 4 cores / 8 threads).
    - **The front end's text under the menu** (rows6_front_4): the pointed row lights up and opens, but the text stayed the old row's; the
      widget's slot 80 isn't what changes it. Nor do the page's listeners (tried, rows7_front_1: same old text). The widget's own do (widget + 36, their slot
      36), told by `sub_823EF318` at the end of `sub_823DB9D8` (`sub_8223A188`, codes 37-40). The mouse now calls that, and
      the text follows it (rows8_front_1: PC Settings and Multiplayer rows). That run's START came too early for the start screen,
      so the PC settings pages' text is **not run yet**.
    - **Goggles pictures on the current build:** mission 1 by day (gog1_m01, 20_reload) mean RGB (226, 229, 237), as before and
      within the console footage's 225-248 (NOTES 43). Missions 2, 4 (day), 5, 10 (night): **not run yet** (gog1_m02 ... m10).
    - **4K: half the GPU's frame was one copy** (gpu4k_m01_1, mission 1 at the start, 3x, RTX 4090, one run, standing still). Trace of two
      frames: buffer to image copies (TexUpCopy) 12.5-15.1 ms of 21.8-24.9, drawing 3.6-3.8, transfers 1.8-2.0, untiling 1.3-1.5,
      dumps 1.0-1.4. Each switch alone: stock 41.7 / 43.2 / 43.7 FPS, **`vulkan_storage_image_texture_loads` 91.4 FPS**,
      `vulkan_direct_resolve_fast32` 41.6, `vulkan_deferred_resolve_clears` 43.3, `vulkan_scaled_resolve_write_barrier_overlap_only`
      42.9, all four 95.3. Same picture by eye. GRAW measured the same (76 -> 134 FPS). To be the default above 1x once these ran,
      **not run yet:** loads_pause_4k (pause_loads.txt: the same pixels?), loads4k_m01 (second run), loads4k_m04 (mission 4).
    - **GRAW's cheaper draws taken** (SDK 72134a01, 09cc3c19 from graw 25bf7c74, 8a1cc6a0): constants copied in runs, bit scans inline, shader
      loads and textures remembered. No switch. `vblank_on_demand` is off here: GRAW 2 unlocked never waits for a vblank. **Not
      run yet:** draws_m04_new / _old a and b (fps_m04.txt with both builds in turn; `$env:GRAW2_BIN` picks the build folder).
    - **Mission 4 on the Deck, the GPU's frame** (dk11_draws_m04, 1280x720, trace of two frames, 35.1-35.3 ms with the trace's own
      cost): TexUpCopy 3.6, TexUpload 2.6, CopyDump 2.9, RtTransfer 2.5, full resolves 1.6, fast resolves 0.6: **~14 ms moving
      pictures**, the rest drawing, spread thin (no draw over 1.3 ms). Direct texture loads take the first.

48. **2026-12-21 (23:00 on) - direct mouse aim, both programs.** PLAN 7.3's search (NOTES 33) is over: the way in was GRAW's NOTES 58.
    - **How the campaign's camera was found:** GRAW 2's YETI scripts are compiled into the AI DLL, and call the engine through a
      table at [885B9DAC] whose entries are GRAW's native numbers * 4 (0x2A8 frame time, 0x88 "next to nothing?", 0x90 / 0x91 abs /
      sign, 0x52 pad axis (port, axis; 18 / 19 = right stick)). So GRAW's decoded scripts can be matched by the natives a
      function calls, in order. Handles are opened by one accessor per object type (pad: `sub_8803E010`), then `*(obj + 4)` is
      its data: who calls the accessor and which offsets it reads finds the readers of a field.
    - **Chain:** pad object: + 32 length, + 36 angle snapped, + 40 angle, + 44 / + 48 x / y of the right stick (`sub_8822BE98`; the
      dead zone in `sub_8822CBF8`) -> `sub_8824D9C8` copies them to the camera, + 1420 length, + 1424 angle, unless + 1409 ("stick
      off") -> **`sub_88241820`(camera, angle, length) turns it**, once a game frame, from 23 camera states. In it:
      `sub_88242888` the aim mode's spring, `sub_882431E8` curve, zoom and smoothing (rad/s), `sub_88243588` the crosshair in aim
      mode; then yaw = pull (+ 1172) - x * dt, pitch = pull (+ 1176) + y * dt. + 1316 the last yaw, + 1408 aim mode, + 1555
      control mode, + 1556 returning. Turns under 0.001 rad are skipped.
    - **Hook** (`campaign/src/graw2_ai_aim.cpp`): the mouse's angle goes in as pull, for that call only; no frame time needed. Aim
      mode is off for the call (the camera turns, the crosshair stays in the middle), a skipped small turn waits for the next
      frame, "stick off" leaves the mouse to the pad emulation (the tactical map's cursor). The right stick takes over at once.
    - **Multiplayer** (`src/graw2_mp_aim.cpp`): GRAW's hook with this build's functions (`sub_824E2CF0`, `sub_824DF1B0`). **Not run
      yet:** no match is reached in the port. Test: `graw2_log_mouse_aim` in a match, the logged yaw / pitch against the turns.
    - Switches: `graw2_mouse_aim` (off = the stick, as before), `graw2_mouse_degrees` 0.022, `graw2_mouse_aim_ratio`,
      `graw2_mouse_aim_assist` (off), `graw2_high_fps_slow_turns`; rows on PC SETTINGS > Keyboard and mouse. SDK 2a517062 (`look`
      in input scripts), 43b3d4f7 (`TakeMouseLookDirect`, `mnk_click_aim`), from graw 6658bdaf and daf7e88c.
    - **Test** (`tests/input/camp_mouse_aim.txt`, `tools/aim_check.py`: the angle turned against the angle wanted), two runs on the
      Deck, mission 0, dk14_aim60 (60 FPS setting) and dk15_aimunl (unlocked). **Both really drew 34-39 FPS during the steps**, so
      they say nothing yet about 60 or more. Turned / wanted in degrees: 500 counts right and left 11.000 / 11.000; 300 down
      and up 6.600 / 6.600; aiming 11.051-11.129 / 11.000 and 44.117, 44.133 / 44.000 (the sights sway by about 0.1 in both axes);
      shooting 6.555, 6.580 / 6.600; 20 single counts 0.396 / 0.440 (the rest is under the 0.001 rad test and waits for the next
      turn). Furthest off 0.133. The stick turns before and after the mouse, up looks up.
      The first run had mouse up and down swapped; fixed, and right in dk15_aimunl (angles and pictures ma_down, ma_stick_up).
    - **Unlocked on the PC** (aim_unl_m00, 1280x720 inside, 125-219 FPS during the steps): 500 counts 11.000, 300 up / down 6.600;
      aiming 10.923 / 10.987 of 11.000, 44.101 of 44.000; shooting 6.461 of 6.600; furthest off 0.139. The slow stick step turned
      11.475 degrees (11.821 at 34-39 FPS on the Deck, one run each), the full stick 42.498 (42.472): the stick keeps its speed.
    - **At the 60 FPS setting on the PC** (aim60_m00, 49-60 FPS during the steps, NOTES 52): 500 counts 11.000, 300 up / down 6.600; aiming
      11.146 / 10.993 of 11.000, 43.884 of 44.000; shooting 6.740 of 6.600; furthest off 0.146. Slow stick 11.550, full stick 42.261.
    - Not tried yet: how it feels in the hand; every step here comes from a script.
    - The tactical map's cursor turned up on the way: `sub_88261B88` / `sub_88262540` / `sub_88262E58`, position at + 24 / + 28. A mouse
      could move it directly too; not done.

49. **2026-12-21 (23:10 on) - four cores, the new draw code on the Deck, and the 4K fault again.**
    - **PC pinned to 4 cores / 8 threads** (fps8_m01, mission 1 at the start, standing, 1280x720 inside, RTX 4090, unlocked, one run of 6 s
      a step): stock 176 / 184 / 186 frames drawn a second; direct texture loads 199 / 211; submit thread alone 181;
      **both 233 / 239**. The thread only pays once the loads are direct. Game speed at these rates not compared here.
    - **Cheaper draws on the Deck, mission 4** (1280x720, unlocked, one run each): old build 27.8 FPS, 14.3 W, 69 C
      (dk11_perf_m04), new 28.5 FPS, 13.0 W, 66 C (dk14_perf_m04). Too small to call from one run each; the new one also had one
      frame of 102 ms (old: worst 44). Pictures clean by eye. The command thread is at 100% and the GPU at its full
      1600 MHz: both are full there.
    - **G3, the 4K device fault: mission 0's intro, 2 of 2** (3x, every switch stock at that point, no other game): loads_pause_4k
      (2026-12-21 23:26:51, "instruction pointer invalid at 0x2088F1650", the build folder, its AI DLL 22 s old) and loads_pause_4kb
      (2026-12-22 00:20:21, at 0x2088FEB50, a kept copy: **not a matter of a fresh build**), both 25 s after the camera object
      appeared. (An earlier version of this entry said mission 1: `pause_loads.txt` picks mission 0.) Mission 1 at 3x
      ran through in gpu4k_m01_1 and loads4k_m01. On 2026-12-18 mission 0 at 3x ran through 4 of 4 (bA1 .. bB2, NOTES 21), so
      **the cheaper draws of SDK 72134a01 / 09cc3c19 (pushed) are a suspect.** **Not run yet:** i3x_old1 / new1 / old2 / new2
      (`tests/input/intro3x_m00.txt`, the build before them against the one with them, in turn).
      The queue wrote "exit 0" for the first crash: `work/gr4.sh` reads the game's own exit code.
    - **Direct texture loads at 4K, second timed run** (loads4k_m01, mission 1 at the start, 3x, RTX 4090, unlocked, standing): stock
      42.4 / 43.9 / 44.1 FPS (23.6 / 22.8 / 22.7 ms), direct 95.0 / 97.5 (10.5 / 10.3 ms), with the submit thread too 94.5 / 96.8. As the
      first run (NOTES 47: 41.7-43.7 and 91.4). Whether the pixels are the same is still open: loads_pause_4k_m01
      (`pause_loads_m01.txt`, mission 1), **not run yet**. Then they become the default above 1x.
    - **Direct texture loads on the Deck, second run** (dk14_texload, mission 1 at the start, 1280x720, unlocked): stock 33.5 / 34.2 / 34.2 FPS
      (29.8 / 29.2 / 29.2 ms), direct 37.0 / 37.6 (27.0 / 26.6 ms): 2.6 ms less a frame (first run 2.0). Power 12.2 W stock, 12.5-12.8 W
      direct, at the higher rate. Before it becomes the Deck's default: the same pixels there, dk14_pause's p02 / p02b / p02c.
    - **The submit thread through a whole tour** (thr_tour_m01, PC, mission 1, 60 FPS setting, 30 pictures looked through): no log error,
      60 held in 75 of 80 two-second windows (lowest 51.1, in the first 20 s). With fps8_m01 above that settles it: **`vulkan_submit_thread` becomes the Windows
      default**, once draws_m04_* and loads4k_* have run: `run_script.ps1` copies the config at each start, so a change
      now would give the queued runs another baseline than draws_m04_new_a had. The Deck waits for a second run (NOTES 47).
    - **Goggles, missions 2, 4, 5, 10** (Deck, dk14_gog_m*, 20_reload): by day near white with faint outlines (mean RGB 231 233 245 in
      mission 2, 203 207 218 in 4), by night grey and clear (143 146 145 in 5, 116 123 118 in 10). The same look as mission 1 and
      the console's footage (NOTES 43); not laid beside console frames of these missions.

50. **2026-12-22 (00:15 on) - field of view, first picture; no vibration on the Deck.**
    - **`graw2_field_of_view=95`** (dk14_fov95_m00, Deck, mission 0, 1280x720): the world shows more on all sides, nothing missing at the
      edges, HUD unchanged. The objective's yellow square sits 0.26 of the width from the middle against 0.375 at the console's 74
      degrees: exactly the ratio of the two tangents, so it stays on its target. Not looked at yet: zoom, cover, vehicles, 21:9.
    - **Fault: the intro widens too** (01_intro, 02_intro beside dk15_aimunl's), though the setting says cutscenes keep the
      console's view. `InPlay` (graw2_view.cpp) goes by the camera's update `sub_88222070`, which runs in cutscenes as well.
      **Next:** `--graw2_log_views=true` now logs each change of "the player's turn `sub_88241820` ran", stick off, aim, returning
      and control mode; dk16_camstate_m00 / m01 (Deck, **not run yet**) say which of them tells an intro from play.
    - **Deck test runs don't vibrate** (owner, ORDER.md): `tools/deck/run_native.sh` passes `--hid_rumble_enabled=false` last and prints
      the option the running program got. Seen in dk14_fov95_m00. The game's default stays on.

51. **2026-12-22 (00:25 on) - direct texture loads are the Deck's default; more Deck checks.**
    - **The same pixels on the Deck** (dk14_pause, mission 0 paused, 1280x720): stock, `vulkan_storage_image_texture_loads_unscaled`
      on, off again: 0 pixels differ. With the two timed runs (2.0 and 2.6 ms less a frame, NOTES 47, 49) it goes on for Linux:
      `config/graw2.linux.toml`, added to both programs' settings by the Deck package. Windows at 1x stays as it was (no gain on
      the RTX 4090). **Not run yet:** a Deck run with the default itself (the next package), and power at a locked rate.
    - **Pointing in the front end on Linux** (dk14_rows9): main menu, PC SETTINGS pages and a page's rows light up under the mouse and the text
      below follows, on the settings pages too. The 53 log errors are the game asking for shader sources (PSEffect.h and
      the like), the same in every front end run.
    - **Pause hooks** (dk14_pause): PC settings, Options, Restart (question, No) and Play as in pause13_1; the yellow objective square is still
      there while paused, for the shared menu to hide.
    - Exit Game's text on Linux said "return to Windows": now "Close the game." (**not run yet**).
    - **Mission 1 on the Deck, the GPU's frame** (dk14_draws_m01, 1280x720, two frames each, with the trace's own cost): stock 28.2 / 30.4 ms, of
      which draws 14.6 / 15.3, TexUpCopy 3.3 / 3.7, RtTransfer 2.9, CopyDump 2.6 / 3.0, TexUpload 2.4 / 2.7, full resolves 1.3 / 1.6.
      `vulkan_direct_resolve_fast32` 28.1 / 30.1 (CopyDump 0.5 less, its own resolves 0.3 more: not worth it, stays off). With direct
      loads as well 25.4 / 27.1: TexUpCopy is gone, TexUpload 0.7-0.8 more. Largest copies left: RtTransfer (94 a frame) and CopyDump.

52. **2026-12-22 (00:30 on) - the 60 FPS setting drops frames on a variable refresh display; old against new draws on the PC.**
    - **Found in aim60_m00:** 57.5 FPS on average at the 60 setting (lowest 48.9, single frames of 33 ms) in a scene that draws 125 and more
      unlocked. The log has 633 "Guest vblank" lines: `vblank_from_display` follows the display when n refreshes are within 2.5 % of
      the game's interval, and the compositor reported about 117.2 Hz here (2 x 8.53 = 17.06 ms, 2.4 % off), so single measurements fell on both
      sides and the schedule restarted each time. While locked the game also ran at 58.6, 2.4 % slow. thr_tour_m01 had 1 line and held 60. Not new:
      fps1_m01_4k has 153, rows8_front_1 91. Any port with this SDK feature on such a display can have it.
    - **Fix** (SDK, `vblank_from_display_steady`, on; off = as before): the lock starts after 30 frames in a row within 1 % and ends at 2.5 %.
      **Not run yet:** vblank_m01 (`tests/input/vblank_m01.txt`: before / steady in turn, three times; only says something if the
      display reports such a rate then).
    - **Old against new on the PC was never old:** `run_script.ps1` copied the SDK's newest DLLs into the folder it ran from, kept copies
      (`GRAW2_BIN`) too, so work/bin_old and bin_new held the same rexgpu-xenosrd.dll. draws_m04_new_a and old_a are two runs of the **same** new
      code (start 101.6 / 101.5 and 107.0 / 116.1 FPS, heavy spot 56.8 / 58.7 and 59.6 / 58.9): that is the spread between two runs, up to 15 %, and
      says nothing about the draws. Fixed: a kept copy runs with its own files, and each run prints its library's hash. The old library is
      built again from SDK 139b2a30 (work/sdk_old). **Not run yet:** i3x_old1 / new1 / old2 / new2 (G3) and draws_m04_old_c / new_c / old_d /
      new_d. The Deck's comparison (dk11 against dk14_perf_m04) used two packages and stands.
    - Results that rest on switches inside one run (fps8_m01, loads4k_m01, gpu4k_m01_1, the submit thread) are not touched by this.

53. **2026-12-22 (00:45 on) - the campaign's own pause menu (SDK pause-menu taken over: 596337eb to 0ad94bb3). Not run yet.**
    - `graw2_pause_menu` (**off** since 61, until a run shows it working; off = the console's), campaign/src/graw2_pause_menu.cpp: once a frame on the game's thread (after
      `sub_8237C090`). The pause list is up (`graw2_pause_list_tick`) -> our menu opens with the rows the game offers; a row gives its pick to the
      stock handler as before (NOTES 44), so sounds, saves and the world's pause stay the game's code.
    - Rows and questions are the game's own texts, in its language: `sub_82336448(*828674D0, id)` gives the text (UTF-16LE, no copy). Title 3000,
      Play game 3010, Load last save 3013, Restart mission 3014, Quit game 3016, Options 3017, Skip the training 3018, Ghosts' Headquarters
      2304; questions 3203 quit, 3204 restart, 3205 last save. game/Language/*.str: 36 bytes, then {u16 id, u32 offset in characters}, count at
      32, texts after one more record. PC Settings, Quit to Desktop and the help lines are ours, in the same five languages.
    - **One question, not two:** ours asks (focus on No); then `graw2_pause_yes` answers the game's: in the popup handler's read
      (`sub_8827EEF8` with event at data + 872) a pick in the list 0x34BDDAF6, and after `sub_88285A48` closed it data + 868 = 0 (Yes). Only
      for the questions 1, 2, 3 and 10 (+236); any other is shown.
    - **Hidden while it is up:** every MAGMA page (`sub_826B9288`), and with `graw2_pause_hide_hud` the renderer's plain 2D shapes
      (`sub_823DCB10(view, list)`, lists 3, 7, 1, 5): **expected** to be the objective's square and the crosshair.
    - Options, Skip the training and Headquarters stay the game's pages; ours comes back with the list.
    - PC Settings opens in place with the same rows as the page the game draws (src/graw2_pc_rows.h, shared); a new key replaces the action's first key,
      the others stay.
    - **Tests:** `pause_menu_m00.txt`, `pause_menu_quit.txt` (Deck, dk17_pausemenu / dk17_pausequit). Then keys and mouse
      (tools/deck/run_nested.sh), another language, 21:9, 4K, frame time and power while paused.

54. **2026-12-22 (01:07) - mission 4 at 4K (loads4k_m04, 3x = 3840x2160, unlocked, RTX 4090, one run, switches in turn).**
    - At the start: as the console copies 35.8 / 35.7 / 31.9 FPS; direct texture loads 68.2 / 72.0; with the submit thread too 75.5, and 46.3
      the second time. At the heavy spot: 30.5 / 36.2 / 36.6; direct 45.7 / 52.1; both 53.4.
    - From the middle on (start_both2, start_stock3, change, back_stock1) everything the CPU does took about 1.6 times as long (submits 4.2 -> 7.0 ms
      a frame, swap 2.2 -> 4.4), stock included: something else used the CPU then. So those four are not a fair measure of the switches.
    - What limits: stock waits 10-12 ms a frame for the GPU; with direct loads that wait is gone at the heavy spot, and the CPU's command
      thread holds it (submits 5.0-5.7 ms, which the submit thread takes off it).
    - **`vulkan_submit_thread` is on in Windows' settings now** (config/graw2.runtime.toml), off in the Deck's; the package script lets the Deck's
      file replace a common setting. **Not run yet** as a default; it ran as a switch in missions 1 and 4.

55. **2026-12-22 (01:14) - the 60 FPS setting: the first clock fix is not enough (vblank_m01, PC, mission 1's start, one run).**
    - Frames drawn, old / steady in turn: 58.1 / 27.3 (one stall of 230 ms, something else; no clock change in it), 59.5 / 60.0,
      60.0 / 58.3. Clock changes in the same six: 0 / 0, 10 / 0, 0 / 34. So neither side is steady: sometimes the display's rate stands still,
      sometimes not.
    - In the last one the lock started at 120.4-121.0 Hz, a near perfect match, and was gone 2-3 frames later each time. **Expected
      cause:** a variable refresh display follows the game, so following it feeds back.
    - **Second fix** (same switch, `vblank_from_display_steady`): up to 10 odd measurements in a row don't end a lock, and a lock that lasts less
      than 600 frames doubles the wait for the next (30 frames up to 3600). **Not run yet:** vblank2_m01, same script.

56. **2026-12-22 (01:15) - a crash of ours when pausing (loads_pause_4k_m01, PC, 3x, build bin_aim = the code of commit 0b0e49a).**
    - "Call to 0x00000000 (lr 0x826B597C)" 11 ms after the pause page came up, before any switch of the test was touched: not the GPU, and no
      verdict on the direct texture loads.
    - Whose call: 0x826B597C is where the menus' draw (`sub_826B57D0`) calls a page's draw, which is our hook. Guest frame 0 has return address
      0; a call by the game itself would show one in `sub_8237C3E0`. Only our helper `Call` makes such a frame. So it was `NoteRowsOn`
      (graw2_pause.cpp). (This entry first blamed the drawing thread it ran on: **wrong**, see 58.)
    - Only with `graw2_pause_own` (off by default in what is pushed). 5 earlier runs with the pause page up (3 on the Deck, 2 on the PC) had no such crash.
    - For the pause menu (NOTES 53) the rows are asked on the game's thread now; that didn't cure it (58).

57. **2026-12-22 (01:21) - G3, the 4K device fault: the cheaper draws are NOT the cause.**
    - i3x_old1 (the library before them, SDK 139b2a30, rexgpu 476597da05) lost the GPU in the same place: "instruction pointer invalid at
      0x208959450", 27 s after the mission was picked and 25 s after the camera object appeared. With loads_pause_4k and _4kb that is 3 of 3 lately, on both sides of the change. The
      other three runs of i3x didn't start (the lost game was still closing).
    - Always the same moment, so **expected**: one pipeline of that scene at 3x, not load or a fresh build. No pipelines were made while playing in
      these logs, but `vulkan_offline_log` was off, so fast links don't show.
    - **Not run yet:** g3_log, nooffline, lto, nocache, nofetch, nods3, log2 (work/chain36.sh, intro3x_m00.txt, bin_aim): one setting each.
    - The Deck's camera run dk16_camstate never started (the push gave up after an hour of a busy Deck); again as dk18_camstate.

58. **2026-12-22 (01:46) - the pause crash's cause; the second clock run proves nothing.**
    - loads_pause2_4k_m01 (build bin_pm, rows asked on the game's thread) crashed the same way 22 ms after the pause page. **Cause:** the pause list
      has two pages, with and without "Load last save" (7 and 6 rows). Mission 1 has the one without (page 0x0007): its savepoint row is handle
      0, and looking 0 up gives something else's widget 0, whose slot 32 is empty. All 5 earlier runs were in mission 0 (page 0x0107), so
      it was never seen; in mission 1 it would hit every pause. Fixed: rows with handle 0 or of another page are skipped. **Not run yet:** the
      pixel test and pause_often_m01, both in mission 1 (work/chain37.sh).
    - vblank2_m01 (second clock fix): 60.0 FPS held in all six phases, old and new, because the clock never followed the display in this run
      (1 "Guest vblank" line; 53 in vblank_m01). **So the fix is still unproven.** The display isn't always in that state; each later
      run at 60 with the new build counts its lines.

59. **2026-12-22 (01:56) - G3: one setting per run; the dynamic state 3 reading below is WRONG, see 60 (g3_*, seven runs of mission 0's intro at 3x, one setting each).**
    - Lost, always in the same place: stock with `vulkan_offline_log` (twice), `vulkan_offline_lto=1`, `vulkan_pipeline_cache_file=false`,
      `vulkan_offline_vertex_fetch=false`. Ran to the end: `vulkan_offline_pipelines=false` and `vulkan_offline_dynamic_state3=0` (one run each).
    - Both logs end with the same four links in one frame, 3.3 s before the loss is reported: vs 6C10CB6536469CE0 / ps A26F41F4A8B771F0,
      83E00C83A27A073E / DF83D98FB151E828, F140C1F7ECF1DA7C / 5F5A757A3BBA94EF and / 786CFD40D6507A21, all rpk 0x28E.
    - Reading UpdateOfflineDynamicState and the library keys showed no fault. **Not run yet:** g3_no_poly (30), no_clamp (29), no_samples (19),
      no_mask (23), no_blend (15), nods3b (0): one group left out each (work/chain38.sh).
    - What `vulkan_offline_dynamic_state3=0` costs: 15 libraries (0.00-0.04 ms each) made in the first second after the start that the preparation
      doesn't foresee, none in the intro (stock: 0). Its frame rate and the rest of the game with it: not measured.

60. **2026-12-22 (02:34) - G3: not dynamic state 3; the lead is the offline pipelines. The driver pipeline cache had grown to 11 GB.**
    - g3b, six more runs: each dynamic state 3 group left out, and all of them (nods3b): **all six lost the GPU.** The first nods3 run had only
      stood in the missions menu (no "camera object" in its log, both snaps show the menu): it tested nothing. Lesson: a run counts only
      if its log shows the scene was reached.
    - The loss is reported 24.3 - 27.1 s after the camera object in 14 of 14 lost runs: one moment, the cut to the soldier's back, where the four
      pipelines of 59 are linked. Not the cause: the cheaper draws, dynamic state 3, link-time optimisation, the shared vertex fetch, our cache file.
    - The only run through that moment: g3_nooffline (camera seen, i2 shows the soldier). **Not run yet:** nooff2, nooff3, and the draws of
      those four pixel shaders skipped, all and one by one (`debug_skip_draws_ps`; work/chain39.sh).
    - **Driver pipeline cache (555307F0.fbo.vkpc): 11,378,269,104 bytes**, read whole at every start (about 7 s here). About 160 MB for one version
      (cache_tour: 167 MB); each change of the shader translation adds a set, nothing removed the old ones. GRAW 2.2 GB, Knights Contract 1.6 GB.
      Fix (SDK, pipeline_cache.cpp): the file remembers its first size; above 3 x that + 64 MB (an old file: above 1 GB) it is begun afresh.
      **Not run yet:** cache_cap1 / cap2 (work/chain40.sh).

61. **2026-12-22 (02:54) - the pause menu's first two runs (Deck, dk17_pausemenu 02:49, dk17_pausequit 02:52): it never opened.**
    - The log: "rows on" and, in the same frame, "play goes on, the pause is over". **Cause:** ours. `playing`, the count of play camera updates that
      ends a pause after Quit and Restart, ran through all the play before the pause and was only set back by the list's first tick; the page
      is known a frame earlier. So the first frame of every pause was "over", and the console's own menu took the rest of the script.
      Fixed: counted from the pause's start. **Not run yet:** dk19_pausemenu, dk19_pausequit (work/deck42.sh), pause_often2_m01 (PC).
    - No pictures came back because `present_capture_burst` only saved frames with an overlay of ours on them, and there was none. It saves
      any frame now.
    - `graw2_pause_menu` is off by default until a run shows it working. The runs pass `--graw2_pause_menu=true`.
    - **Test scripts end themselves when they aren't in their scene** (SDK, input_script.cpp): `require <setting> [min]` ends the run with exit code 3
      and an error line; `graw2_play_tick 1` = a mission runs, `graw2_pause_menu_up 1` = our menu is open. work/gr5.sh says "NOT IN ITS SCENE, counts
      for nothing" for it. In intro3x_m00, pause_loads_m01, pause_often_m01, fps_m04, pause_menu_m00, pause_menu_quit. **Not run yet.**
    - Old against new draws, mission 4 (draws_m04, PC, 1280x720, unlocked, one pair so far): old_c 82.5 / 86.4 at the start, 57.7 / 47.1 at the heavy spot; new_c
      76.6 / 78.2 and 52.4 / 50.3. No gain to see on this PC; the second pair (old_d / new_d) is waiting.

62. **2026-12-22 (03:15) - G3, the 4K crash: one pixel shader, 5F5A757A3BBA94EF, and only with the offline pipelines.** g3c, seven runs of mission 0's
    intro at 3x (RTX 4090, driver 610.88, build bin_aim), all seven reached the intro:

    | Run | What was different | Result |
    |---|---|---|
    | nooff2, nooff3 | `vulkan_offline_pipelines=false` | to the end, both (3 of 3 with g3_nooffline) |
    | skip4 | draws of all four shaders of 59 left out | to the end |
    | skip_c | only 5F5A757A3BBA94EF left out | to the end |
    | skip_a, skip_b, skip_d | only A26F41F4A8B771F0, DF83D98FB151E828 or 786CFD40D6507A21 left out | lost, 24.5 - 24.6 s after the camera object |

    - One run per shader so far. 786CFD40D6507A21 has the same vertex shader and nearly the same flow, and is still drawn in skip_c.
    - The shader: 411 dwords, 3 forward jumps, no loop, 285 indices in a draw. The driver says "instruction pointer invalid".
    - **Next (not run yet):** g3d (work/chain44.sh): its library without optimisation, without link-time data, as a whole pipeline of the same translation
      (`debug_offline_ps_mode`), and the stock way at 2x (2x is the default on a 1440p display). Then our SPIR-V for it through spirv-val, and
      changed versions of it with `debug_spirv_replace`.
    - Runs merged after ORDER.md 03:10: dk18_camstate is gone, the camera states are logged in dk19_pausemenu / _pausequit. New for scripts: `waitset
      <setting> <min> <ms>` and `clock_test_speed` (faster guest time on the way in), both not run yet.

63. **2026-12-22 (03:29) - the port's pause menu opens and stays, and mission 1 no longer crashes on a pause** (pause_often2_m01, PC, build bin_42, one run).
    - 41 pauses in 46 s in mission 1: our menu opened 41 times, each closed by START only, no error line, normal exit. Before the row fix
      mission 1 crashed on its first pause with `graw2_pause_own` (NOTES 58).
    - `require` passed twice in its scene (graw2_play_tick 3557, graw2_pause_menu_up 1). **Not run yet:** that it stops a run in the wrong scene (require_miss).
    - The picture under the menu (snap `paused`, without our menu on it): the console's list, the HUD and the green objective square are gone.
      **Still there:** the squad's three blue diamonds, the crosshair's orange ticks, a yellow and a green arrow.
    - Guess: they are the objects the view draws over the finished world (`sub_8235FC78`, list at view + 752, count at + 758). New switch
      `graw2_pause_hide_marks`, **off**: the first person weapon may be in the same list. **Not run yet:** pause_marks_m01.
    - Our menu itself has not been looked at yet: dk19_pausemenu / _pausequit (Deck) are waiting. It stays off by default until then.

64. **2026-12-22 (03:33) - our pause menu seen for the first time** (Deck, native Linux, 1920x1080, dk19_pausemenu with 156 presented pictures, dk19_pausequit
    with 47). No crash, no error line, vibration off.
    - **Works:** opens in about 0.1 s and fades in; the game's font, colours and texts; rows Play game, Restart mission, Ghosts' Headquarters, Options, PC
      Settings, Quit game, Quit to Desktop; the restart question with the focus on No, No goes back to the menu; Options and Headquarters open the
      game's own pages and B brings our menu back; START and B close it. In the pictures looked at (two sheets, 44 of 157, and all of the quit run) no
      frame shows the console's own list or question.
    - **`graw2_pause_hide_hud` hides nothing visible:** on and off differ in 0 pixels. The yellow objective square and the crosshair's four orange ticks stay
      behind the menu. So the shapes of `sub_823DCB10` are something else; the guess in 53 was wrong. Next: `graw2_pause_hide_marks` (63).
    - **Focus:** after Options or Headquarters it was on Play game. It goes back to the row the player came from now (SDK: `PauseMenu::Open(rows, focus)`).
    - **Not tested by these runs, though the script meant to:** the restart itself (UP does not reach Yes, RIGHT does), PC Settings (the focus fault sent the
      script into Options) and Quit game: with Yes in focus the press of A had no effect. The press was 90 ms while the pictures held the UI thread
      for about 75 ms a frame, so it was probably missed; the code for Yes reads right. The next run uses 250 ms.
    - **Not run yet:** dk20_pausemenu, dk20_pausequit (work/deck47.sh) with the fixes; pause_marks_m01 (PC).
    - Field of view: turn, stick, aim mode and returning are the same in mission 0's intro and in play, so they can't tell a cutscene (50). Another sign is needed.

65. **2026-12-22 (03:42) - the 4K pixel test, `require` in the wrong scene, the crash shader's SPIR-V.**
    - **loads_pause3_4k_m01** (PC, 3x = 3840x2160, build bin_pm, mission 1 paused): stock, later, direct texture loads, stock, direct, direct with the submit
      thread: **0 pixels differ in all five comparisons.** Still to show: that the paused frame loads textures at all after each switch, else the test
      says nothing. pause_marks_m01 counts the loads of paused frames (`debug_log_frame_timing`). Until then `vulkan_storage_image_texture_loads` stays off.
    - **require_miss** (PC, build bin_42, in the main menu): ended by `require` at once, exit code 3, "REQUIRED graw2_play_tick >= 1, it is '0'". With 63 checked both ways.
    - **G3:** the 14 translations of 5F5A757A3BBA94EF at 3x (and the 14 of 786CFD40D6507A21) are valid (spirv-val, vulkan1.3, built from the SDK's
      own sources in WSL, /root/graw2-spirv). So a fault of the driver's compiler is more likely, not proven. The dump: work/bin_42/shdump. Next: g3d.

66. **2026-12-22 (03:46) - G3: the crashing shader's own translation, not how its pipeline is put together** (g3d, PC, 3x, build bin_44, one run each).
    - 5F5A757A3BBA94EF's library built without optimisation (mode 1), without link-time data (mode 2), and the same translation as an ordinary whole pipeline
      (mode 3): the GPU was lost in all three, 17-18 s after the camera object. So linking and link-time optimisation are not the cause.
    - What is different from the stock pipeline, which runs: the offline translation. It reads all 15 inputs (0-14) although the vertex shader (F140C1F7ECF1DA7C)
      writes 0-7, and zeroes the rest by a count at run time; it has the pixel-parameter branch; its centroid mask is a guess. Every offline pixel shader has the
      first two, so on their own they don't explain why only this one fails.
    - **Not run yet:** g3e, four runs with this shader's SPIR-V changed (`debug_spirv_replace`, work/spv): control, without inputs 8-14, without the
      pixel-parameter branch, without centroid. All four valid (spirv-val). The control must crash, or the others say nothing.
    - g3_2x says nothing: stopped by its 150 s limit before the intro, still preparing its shaders for that scale.

67. **2026-12-22 (03:47) - mission 4, old draws against new: no answer; the submit thread: yes** (draws_m04_old_c, new_c, old_d, new_d; PC, RTX 4090, 1280x720,
    unlocked, builds with rexgpu 476597DA05 and FBF8FE56A9, one after the other). Frames drawn per second, mean of the two "unlocked" steps:
    - Start: old 84.5 and 67.9, new 77.4 and 88.6. Heavy spot: old 52.4 and 48.8, new 51.4 and 64.7. New is 8 % slower at the start in the first pair, 30 % faster in
      the second. Two starts of the same build differ by up to 24 %, so this can't show the few percent the change was made for. **No third pair:** the
      change has no switch and stays, so the answer decides nothing. A speed comparison between builds needs both sides in one run.
    - **`vulkan_submit_thread`, compared inside each run** with the steps before and after it: start +14, +22, +20, +12 %; heavy spot +7, +17, +21, +14 %.
      Faster in 8 of 8, with both builds. In old_c's heavy spot it was above the mean of its neighbours, not above both.
      This supports the Windows default (still not run as a default, only switched on in a run).

68. **2026-12-22 (03:53) - a fast way into mission 0** (fast_m00, PC, shared slot, build bin_45, exit 0, no error line). `waitset graw2_play_tick 1` waits for the camera,
    `clock_test_speed 4` runs the intro (SDK 4c3d1716). In play at the latest 10 s after the camera appeared (f10), about 12 s after the mission was picked;
    the normal way takes about 105 s. Checked once against dk19_pausemenu's p00_play: the same place, view, HUD, text and ammunition (work/sheets/fast_vs_normal.png).
    Back at 1x the player walks normally. Use it for picture, menu and text tests; not for speed, power, sound or crash runs. On the Deck: not run yet.

69. **2026-12-22 (04:20) - the pause menu, every row but Quit to Desktop, with a controller** (dk20_pausemenu, dk20_pausequit: Deck, native Linux, 1920x1080,
    build bin_47, vibration off, exit 0, no error line; 156 and 46 presented pictures: the key ones of the first, its whole restart and all of the second looked at).
    - **Now also seen:** Restart mission with Yes (the menu fades out, the game's own black screen, the intro starts again), Quit game with Yes (the single player
      menu, whole, and it takes input), PC Settings with six of its seven tabs, B from there back to its row, START and B close the menu. After Options and
      Headquarters the focus is on the row the player came from. No picture shows the console's list or question.
    - Quit with a 250 ms press worked: the 90 ms press of dk19 was lost while pictures were saved (64).
    - **`graw2_pause_hide_marks`** hides the crosshair's four ticks and nothing else in mission 0 (504 pixels, all in that place); the weapon
      stays. On by default now. `graw2_pause_hide_hud` hid nothing: removed.
    - **The yellow objective square stays.** Something else draws it. pause_mouse_m00 (PC, **not run yet**) leaves out one of 27 steps of drawing the view per
      snap (`graw2_debug_skip_view`, campaign/src/graw2_debug_view.cpp).
    - The volume's help named a menu another game has ("GAME SETTINGS"): neutral wording now (**not run yet**).
    - **Mouse and keyboard: not run yet** (pause_mouse_m00, PC; `log post ...` lines, tools/post_events.ps1). The menu stays off by default until then.

70. **2026-12-22 (04:12) - behind the pause menu in mission 1; direct texture loads become the default above 1x** (pause_marks_m01, PC, 1280x720, bin_46, exit 0).
    - `graw2_pause_hide_marks` on / off, paused: also the arrows at the edges (green, yellow, blue) and the aiming ring go; the weapon stays, on the
      hip and aimed. Off again gives the same picture (0 pixels). **The squad's blue diamonds stay**, like the objective's square in mission 0: probably
      drawn by the same step (guess; pause_mouse_m00 looks for the square's).
    - **A paused frame loads 63-73 textures** (`debug_log_frame_timing`, four frames). So the 0 pixels of loads_pause3_4k_m01 (65) are a
      real comparison. That run was at 3x and this one at 1x; the game asks for the same loads at both (expected, not counted at 3x).
    - `vulkan_storage_image_texture_loads = true` in config/graw2.runtime.toml: 0 pixels different, and two timed missions agree (54). It only touches textures
      that hold scaled renders, so 1x is as before. **Not run yet as a default**; the Linux settings are unchanged. The queued 4K runs use kept
      builds with their own settings, so they are not affected.

71. **2026-12-22 (04:16) - G3: none of the three guesses of 66** (g3e, PC, 3x, bin_44; the shader's SPIR-V replaced in every variant, 14 of 14 in each run). The control, the one
    without inputs 8-14, the one without the pixel-parameter branch and the one without centroid all lost the GPU, 24.5-25.1 s after the camera object.
    - The loss is only noticed when a wait for the GPU gives up, so its time in the log is late. In g3_mode3 the pipeline was made 3.4 s before that
      message: the fault probably comes with the first draw that uses it (reading of one log, not proven).
    - **Not run yet:** g3f, three runs: the shader reduced to one colour, without texture reads, without cube map reads. If the one colour also crashes, the
      cause is not in this shader's code but in the draw (vertex shader, state, descriptors).

72. **2026-12-22 (04:40) - G3 by reading: the prepared pipeline declares what the draw binds. No mismatch found.** (No run; code, the shader dump of bin_42 and
    the logs of 59.) For pixel shader 5F5A757A3BBA94EF with vertex shader F140C1F7ECF1DA7C:
    - **Descriptor sets:** all 14 translations declare the same bindings: set 3 with 10 textures (0-9) and 5 samplers (10-14), set 1 bindings 0, 2, 3, 4, set 0 binding
      0. The library's layout and the draw's come from the same two counts through one function. In g3_log2 six other pixel shaders with the same counts (10, 5, two
      cube maps) were linked before it without a fault. The vertex shader has no textures.
    - **Push constants:** none on either side. **Colour and depth formats, samples:** the output library's key is the draw's render pass key (0x28E), the same as the
      three shaders beside it; the sample count is set by the draw.
    - **Vertex outputs against pixel inputs:** the pixel shader reads 0-14, the vertex shader writes 0-7. True for every offline shader, and the version
      without inputs 8-14 crashed too (71).
    - What sets it apart from 786CFD40D6507A21 (same vertex shader, no fault): one more 2D texture (fetch constant 1) and the code that uses it.
    - **Found on the way, not the cause:** the draw's thread looked up texture set layouts without the lock that the preparation threads hold
      (GetPipelineLayout, command_processor.cpp). The preparation is over long before the intro. Lock added, **not built**.
    - **New test switch `debug_link_only_ps`** (**not built**): the pipeline is made but the draw is left out. Lost = making it is the fault, fine = drawing with it.
    - **After g3f:** if one colour is fine, put the translation of the normal pipelines in with `debug_spirv_replace` (that one never crashed); if one colour crashes
      too, `debug_link_only_ps`, then the vertex shader.

73. **2026-12-22 (04:35) - cache_cap1 passed, half of the check.** Exit 0, 872,744 KB read, the intro reached; the file is 1.76 GB now. The 11 GB file was gone before that
    run, so "an old file above 1 GB is begun afresh" was not seen. **Not run yet:** cache_cap2b. The PC belongs to another project until 14:30; g3f, cache_cap2b and
    pause_mouse_m00 wait in work/chain60.sh.

74. **2026-12-22 (04:40) - the rest of dk20_pausemenu's pictures (1-24, 31-54, 56-79, 89-112).** The console's list is in none of them. START and the return to play are
    clean. **One flaw:** between our menu and the console's Options, two saved pictures in a row show the bright game without any menu (34, 35), and two more on the way
    back (58, 59): dark, bright, dark, about 0.1 s while pictures are being saved. Whether the console's own list does the same there: dk21_ref (Deck, **not run yet**).

75. **2026-12-22 (04:55) - pushed: the pause menu (off by default) with its fixes, tests and notes; the SDK's two test switches.** Written and **not in main yet**, because
    no run has used them: the drawing-step switch (`graw2_debug_skip_view`) with pause_mouse_m00, mouse and keys posted to the window (tools/post_events.ps1), the
    Deck's pause_mouse_deck_m00 and pause_ref_m00, `vulkan_storage_image_texture_loads` as the Windows default, the driver pipeline cache's limit, the neutral
    volume text. **Not built either:** `debug_link_only_ps` and the texture layout lock (72).
    - In the pushed menu, built but not run since: `graw2_pause_hide_marks` on from the start (it was switched on in the runs) and the quieter log.

76. **2026-12-22 (05:10) - written while the PC is taken; nothing here is built or run.** The build and its runs wait in work/chain61.sh (after 14:30, into work/bin_50).
    - **The bright game between our menu and the console's Options page (74).** Our menu now stays up, without input, until a page of the game's own is drawn that was
      not drawn while its list was up, then fades out over it; none within 1 s = it closes anyway, and the log says so. On the way back it opens in the frame
      in which the game asks for its list again, on the same row, at full strength (SDK: a menu opened with a `focus` row doesn't fade in). **Test:**
      pause_handover_m00: no picture of the bright game without a menu; the log says "the game's page is there" and "back with".
    - **Mouse aim in multiplayer, by reading: the place is right, three faults.** The soldier's update (`sub_82552DD0`) goes aim assist, yaw (`sub_824E2CF0`), pitch
      (`sub_824DF1B0`); the port turns there. (1) The computer's soldiers that this machine runs (a co-op host) take the same way with an angle instead of
      a rate: they would have taken the mouse, or counted as a second player. Now only soldiers with the game's own person bit (+ 0x6A4, bit 1). (2) Left / right and up / down were
      reversed: the stick's curve (`sub_821C1530`) is GRAW's, and GRAW's pictures show that a growing yaw turns left and a growing pitch looks down.
      (3) "Sensitivity while aiming" applied always: + 0x508 is the magnification, 1 without a zoom, and the test was "> 0". Now "> 1.01". GRAW has (3) too. **Test:** a
      multiplayer match with the mouse: right turns right, up looks up. No run has reached a match with the mouse yet, so the signs rest on GRAW.
    - **Field of view in the intro (50): the camera's own far plane tells.** The AI DLL sets up the player's camera with near 0.1 and far 2100
      (`sub_88220210`); the scenes get far 30000. Four logs of mission 0 and one of mission 1 have both: in mission 0 the
      1.6 rad camera with 2100 first comes 30 s after the start, when the pictures (dk14_fov95_m00 03_intro) show the soldier in the street with the HUD; zoomed in it is 2100 too
      (field 0.95). Before the scene's first frame there is one frame with 2100 (mission 0) or half a second (mission 1): those would be wide (**not looked at**). So the
      setting now only widens a camera with near below 0.2 and far below 20000, instead of "the player camera's update ran". Other functions that set 30000 may
      be a gunner's seat: there the console's view would stay (**not checked**, needs a mission with one). The loading's last frames have far 1500: widened. **Test:** the
      same run with the setting at 95 (pause_handover_m00): f05, the only picture of the intro, as in fast_m00; f10-n1 wider.
    - **G3:** g3f now starts with `debug_link_only_ps` on the new build, if that is ready; if that is fine, the same build without the switch, to see that it still loses the
      GPU. Then the one colour; the two finer variants only if the one colour is fine.

77. **2026-12-22 (05:20) - the console's own list never shows the bright game around Options; mouse and keys on the Deck, half checked** (dk21, bin_47).
    - **dk21_ref** (the console's list, `graw2_pause_menu=false`, pictures 25-44 and 51-66 of 98 looked at): into Options and back, its head bar and the dimmed game stay up in every picture. So the
      bright game of 74 was ours alone, and the hand-over of 76 is right to keep our menu up. Its three other bursts were not needed.
    - **dk21_mouse** (nested display, 1280x720): Esc opens our menu, the mouse picks a row, DOWN moves on, Enter takes it, and the help line shows Enter and Esc. The rest
      was **not checked**: the test's places are for 1080p and up, at 1280x720 the menu's text is larger and its rows lie lower, so the run ended up in the console's Options page
      and stopped itself (there click, wheel and right click work as before). Again as dk22_mouse at 1920x1080. pause_mouse_m00 on the PC (2560x1440) has the right places.

78. **2026-12-23 (20:09 to 21:15) - the waiting code reviewed, corrected and built (work/bin_50); nothing of it has run.** Everything is on the local branches `wip-pause` (here and SDK).
    - **Hidden switch in the build** (SDK `test_run_hidden`, from hidden-graw2). It reaches the other program both ways: src/graw2_relaunch.h hands on this program's
      arguments and gives no environment of its own, so REX_TEST_RUN_HIDDEN is inherited too (read, **not run**). The setup's start of the installed game hands on only the
      environment. `tools/run_script.ps1` now refuses a run without the switch, or with a build that doesn't know it (tried: three refusals, no start).
    - **The wrong function `sub_8825FE80` is the voice commands** (read: its 24 cases are Team, Squad, Drone, UAV ... Allies, the second half Goto, Advance, Regroup ...), called only by a loop over
      devices of type 0x2001. The code generator had read its table 4 bytes early (a table on a 64 KB boundary), so the "who" half ended in a call where no function starts. Fixed with SDK aa9637af.
      Generated again beside the old: 1 function of 16117 in the AI DLL differs, this one, its 24 targets are the table's; 24748 functions of the engine and 38141 of the front end are the same.
      **It has nothing to do with the 4K crash:** that needs offline pipelines and one pixel shader, and this function only sees a recognised word, which the port never delivers.
    - **Two reviews, 18 + 7 findings; 16 + 7 were right**, all corrected. The worst: the way back from Options would still have shown the bright game, as the game's list was hidden
      before ours was painted; now the game draws its own list until ours is (its first frames are the dimmed game without rows, dk21_ref). On the way in ours fades out four frames after that
      page came. The field of view setting would have widened vehicle cameras (far 3500 and 15000) and turned multiplayer's 90 degrees into 106 (its engine starts at 90, not 74); now
      only near 0.1 / far 2100, and never less than 90 there. The mouse turned a player whose screen shows the full cross-com. The cache limit would have thrown away a good file after the
      setup (first save 235 KB): now never below 1 GiB. Several tests passed without testing anything.
    - **The menu's own checks** (SDK tests/pause_menu, no game, no window): 148718, 0 failed, after one real fault: a settings page without rows gave `std::clamp` its limits the wrong way round
      (harmless in a normal build). My first try was a debug build, and its failed assertion **put an error box on the owner's desktop from 20:51 to 21:02**; the program now writes such messages to its output and
      has a time limit.
    - **`tools/burst_check.py`** finds pictures of the bare game among those saved in a pause. Tried on old pictures: dk20_pausemenu 34, 35, 58, 59 (the four of 74), none in dk21_ref.
    - **Corrections to older entries.** 60: by now 24 of 24 runs at 3x with offline pipelines that reached the moment and drew this shader were lost, each with event 153 in Windows' log in the same second.
      66: the centroid mask of a draw comes from the registers, it is no guess; mode 3 keeps the offline translation, so it was no ordinary pipeline. 71: the variants without inputs 8-14 and without the
      parameter branch each still declared other inputs that the vertex shader doesn't write, so they don't clear the interface. 72: a run lost with `debug_link_only_ps` would not have proven that making the
      pipeline is at fault (it loads the textures and sets up the render targets too).
    - **G3, what is left** (two readers and a third who tried to refute them; judgement, not measured): the offline translation of this pixel shader, its entry code or its inputs without a partner,
      together with its size at 3x, about 80 %; the offline state or layout around it about 15 %; textures at 3x about 4 %. The vertex shader is practically cleared (g3_nofetch had its ordinary translation).
    - **Answer A, written and off by default** (SDK branch `wip-g3`, built into work/bin_51): `vulkan_offline_exact_inputs=5F5A757A3BBA94EF:8` gives that pixel shader the ordinary translation in draws whose vertex shader writes
      8 interpolators, prepared at the start like all others. It replaces `debug_link_only_ps` and g3f as the first run: passing = the cure is found and stays free of builds in play.
      **Answer B, only on paper**, if A loses the GPU: for listed pixel shaders the whole ordinary pipeline (ordinary translations, all state fixed, the layout without the independent-sets flag),
      keyed by the full description, built at the start from the stored pipelines; before writing it, `const` (the shader as one colour) says whether the shader's code matters at all.
    - **Linux builds now use x86-64-v3** (both presets; _shared/PLAYBOOK.md G1), as Windows already does. With v2 every scalar multiply-add (`std::fma`, throughout the generated code) was a library call.
      The SDK takes the program's flags, so it is covered. tools/build_linux.sh now configures each time: it skipped that for an existing folder, which would have kept v2 without a word.
      **Not built yet.** Deck figures from before (watts, FPS) can't be compared with later ones, and Linux now needs a processor with AVX2 and FMA, as Windows does (the Deck has both).
    - **2x was not tested through that moment since 18 December** (g3_2x stopped too early), and 2x is the default on a 1440p display.

79. **2026-12-23 (22:00 to 22:40) - the 4K crash without losing the graphics card: what could be proven, and how.** The block of runs is off: after the losses of 2026-12-22 dead programs
    hung in the driver and the owner had to restart. A run that may lose the card needs the owner's own yes.
    - **Locks.** `tools/run_script.ps1`, which every run goes through, refuses the campaign above 1x (command line or settings file) with any script that presses a button; what stays at the menu is let
      through. The runs that can lose the card are only in work/crash_run.sh: one run for one yes, which has to be less than an hour old. Tried with nine cases on a folder without a game program
      (work/b/guard_test.ps1): all right. Old starters (chain40, 41, 60, 61, g3f) are retired.
    - **Part `first`** was to play mission 0 at 1x, through that very cut. It now plays mission 1 at 1x.
    - **Every lost run in this PC's logs, counted anew** (a fault report, a lost device or a submission that never ended; the Deck's logs left out):

      | | until 18 December, 15:10 | after |
      |---|---|---|
      | 1x | 4 of 141 (cmp27, pc4_m11, offl1_m00, offl2_m00) | **0 of 134**, 46 of them campaign play |
      | 2x and more | 5 of 12 | 25 of 61, all at 3x: 24 in mission 0 (every run that drew this shader with prepared shaders), 1 in mission 1 (sw3x_m01, 16 s into the intro, shader not known; seven others there passed) |

      The early ones came right after big shader compiles or with several games running (21), with prepared shaders and without. So there is an older, rarer fault besides the one of 62, not seen for five
      days, and **no play on this PC is proven free of risk**. 60 to 78 speak only of the runs since 21 December.
    - **Part `warm` is dropped:** it only prepared the block, and a big fresh compile is what most of the early losses followed.
    - **What the possible cure changes** (`vulkan_offline_exact_inputs`): which translation of pixel shader 5F5A757A3BBA94EF the draw uses. Two new test switches (SDK branch `wip-g3`, work/bin_52, built, **not run**):
      `debug_log_translations_of` logs version and hash of each translation made of a shader; `debug_stop_before_ps` ends the program at the first draw with a shader, before anything of that draw is
      made, and logs which version it would have used and whether it was prepared.

    | Way | What it does | What it would prove | What it would not | Risk for the card |
    |---|---|---|---|---|
    | **1. At the menu** | two starts at 3x that quit at the menu, with the cure and with prepared shaders off; both log the hashes of this shader's translations | the cure prepares, to the byte, the same translation that ran through this scene 3 of 3 times with prepared shaders off | that the draw really picks it; that it survives linked from prepared parts | no loss at the menu in any log. The shaders for 3x are already in the driver's cache, so no big compile |
    | **2. Stop before the draw** | mission 0 at 3x up to the cut, with and without the cure; ends itself before the first draw with this shader | without the cure this build would draw the version that was lost every time; with it the good one, prepared. Together with way 1 it replaces the control run | the same: nothing is drawn | small: every lost run got as far as this without a fault, and the two runs that left this draw out went on to the end. Not nil: mission 1's one loss shows that 3x can fail elsewhere too, and if the switch itself fails, the draw happens as in the control run |
    | **3. The cure drawn** | mission 0 at 3x with the cure, once or twice | that the crash is gone. After way 2 no control run is needed: 24 of 24 were lost without it, so two passes by luck are below 2 % | mission 1's one loss and the older fault above; other scenes above 1x | **real**: if the cure is wrong the card is lost, about one in three by judgement |
    | **4. Control run** | the same without the cure | that nothing else in the new build changed the outcome | - | **expected loss. Not needed after way 2: drop it** |
    | **5. No proof, a safe default** | prepared shaders off for a player who uses 2x or more (or 1x as the default on every display) | nothing about the cause | - | none to try; 3 of 3 passed at 3x with them off since 21 December, but 5 of the early losses above 1x had them off too. Price: pipelines are built while playing, against the owner's goal of none |

    - **Recommended order:** 1 now, 2 with the owner's yes, then the owner decides about 3 at a moment when a restart of the PC would not hurt. Until 3 has passed, no release says that 4K works, and way 5 is what a
      release would have to do.

80. **2026-12-23 (22:15) - the older losses of the graphics card, kept so that they are recognised; and what way 5 of 79 costs.** (Read from logs; no run.)
    - **All ten lost runs before 21 December** (same driver 610.88 as today). "After the pick" = seconds from the button that starts the mission to the message, which itself comes 2 to 3 s late:

      | Run | When | Scale | Prepared shaders | Where | After the pick | Circumstances |
      |---|---|---|---|---|---|---|
      | cmp27 | 17 Dec 21:23 | 1x | no | a new campaign's fly-in (campaign_flyin.txt), 167 s into the script | - | first days, other games not noted |
      | pc4_m11 | 18 Dec 04:07 | 1x | no | mission 11, intro | 21 s | four games on the card; three earlier runs of it were fine |
      | rs2_m00 | 18 Dec 05:54 | 2x | no | mission 0, intro | 27 s | 7 other game processes, card at 99 %, 5380 pipelines just compiled (7.7 s) |
      | rs3_m00 | 18 Dec 05:55 | 3x | no | mission 0, intro | 35 s | as above (8.6 s) |
      | rs4_m00 | 18 Dec 05:56 | 4x | no | mission 0, intro | 43 s | as above (7.9 s) |
      | rs2b_m00 | 18 Dec 06:00 | 2x | no | mission 0, first play | 98 s | 7 other game processes, nothing to compile |
      | rs3nohpo_m00 | 18 Dec 14:52 | 3x | no | mission 0, intro | 37 s | alone; 5380 pipelines just compiled (8.1 s) |
      | offl1_m00 | 18 Dec 15:00 | 1x | yes | mission 0, intro | 31 s | first start with prepared shaders, 54 s of compiling |
      | offl2_m00 | 18 Dec 15:05 | 1x | yes | mission 0, intro | 29 s | the same again with a cold driver; "instruction pointer invalid" |
      | sw3x_m01 | 19 Dec 22:11 | 3x | yes | mission 1, intro | 21 s | nothing to compile; "instruction pointer invalid" |

    - **What stands out** (a reading, not proven): offl1 and offl2 were lost 29 and 31 s after the pick, the runs of 21 and 22 December 26 to 27 s. That is close to the same moment of mission 0, the cut to the soldier, **at
      1x**. And pc4_m11 and sw3x_m01 were both lost 21 s after the pick, in missions 11 and 1. So the "older, rarer fault" may be the fault of 62 in a milder form, which needs a fresh compile or a full
      card at 1x and nothing else at 3x. If it comes back, note first: seconds after the pick, scale, "Prepared ... in N ms" or "Created ... in N ms" of that start, and what else ran.
    - **Way 5, prepared shaders off at 2x and above, as a fallback for a release.** Then the ordinary pipelines are used, made at the start from the recipe (5380 of them, the player's own files rebuilt).
      - *In the scenes we have played by script:* cold proof round 5 (pc6, 18 December, `vulkan_offline_pipelines` not there yet): front end and 13 missions, 39 minutes, 1x, driver cache off: **4 frames
        held back, 6 pipelines built during play, the longest 56 ms** (the others 50, 11, 1, 1 and 0). 12 of 15 runs had none. At 3x one whole tour of mission 0 (rs3n_m00): none.
      - *First start after a change of resolution:* 8 to 10 s of compiling, once (7.7 to 9.7 s in five logs); later starts 0.06 to 0.1 s.
      - *What that hides:* the tours show two to three minutes of each mission. Each new round met combinations the one before had not (72, 42, then 6 after 2879 variants were added), so a whole mission will meet more. A frame is held
        back until its pipeline is there: one repeated picture, about 10 to 60 ms each time, not a stop. How often in a whole mission: **not measured**. Multiplayer: never recorded, so its share would be higher.
      - *With prepared shaders* the same tours build 0 pipelines, only 8 to 10 tiny parts of at most 0.03 ms. So the fallback gives up "no builds in play" for players at 2x and above: 1080p, 1440p and 4K displays, which is
        nearly every PC. The Deck (1x) keeps it.
      - *And it is no proof against a loss:* above 1x, 5 of the runs without prepared shaders were lost on 18 December. Since 21 December 3 of 3 passed.
      - A narrower fallback would be cheaper: ordinary pipelines only for this one pixel shader (answer B of 78). But it has to be shown on the card like the cure.

81. **2026-12-24 (00:45) - where a Deck frame goes: what the old traces show, and the list for the Deck's next turn** (work/deck50.sh, bin_47, **not run yet**).
    - **Mission 1 at the start is held by the graphics card** (read from dk5_gpu, 2026-12-21): busy 30.1 of 30.2 ms a frame, while the SDK's command thread used about 21 ms of processor time. Direct texture loads, on by
      default since 51, take 2 to 2.6 ms of that. **Mission 4 is open:** the card was full (dk6) and the command thread was at 100 % as well; the direct loads came after that test, so the thread may be the limit now.
    - **The graphics card's time per pass** (new: `tools/deck/gpu_passes.py`, on dk14_draws_m01 and dk11_draws_m04; standing at the start, 1280x720, with the trace's own cost; ms a frame):

      | Pass | Mission 1 (6 frames) | Mission 4 (2 frames) |
      |---|---|---|
      | small views before the shadows | 1.5 | 2.8 |
      | shadow maps drawn / blurred | 1.9 / 3.4 | 2.5 / 4.5 |
      | the world in three bands | **14.7** (6.0 + 5.1 + 3.5) | **19.2** (8.6 + 6.5 + 4.2) |
      | after: glow, scaled pictures, final picture, HUD | 6.8 | 6.2 |
      | all | 28.2, of that 13.1 moving pictures between video memory and textures | 35.2, of that 14.1 |

      Each band draws the whole list again (mission 4: 818 color and about 490 depth draws, three times), which is what G8 (drawing the bands once) would save on both sides. The shadow blurs are 0.5 ms of drawing and 3 to 4 ms of
      moving pictures. Mission 1 draws its third shadow map only every other frame: that is the 28 / 30 ms change from frame to frame.
      60 FPS needs 16.7 ms: no single pass gets there alone.
    - **Both old processor profiles on the Deck are empty** (dk11_perf_m04, dk14_perf_m04: "no thread GPU_Commands"; the name is `GPU Commands (F`). perf_thread.sh is replaced by `tools/deck/perf_all.sh`: all threads, 12 s without
      sampling for the true costs, then 15 s of samples and 8 s with callers; `tools/deck/thread_times.py` gives ms a frame, thread and function.
    - **The limit, proven instead of guessed** (`deck_map_m01`, `_m04`, `_m04b` = the heavy spot): the submit thread takes work off the command thread only, the texture copy through a buffer adds work to the graphics card only.
      In turns (A B C A C B A), with each frame's card and thread time: the one whose change moves the frame time is the limit (`tools/deck/limit.py`).
    - **dk22_mouse was in mission 0**, which is left out: its successor `pause_mouse_deck_m01.txt` does the same in mission 1. `tools/deck/remote_run.sh` now stops our run when a game from Steam starts.

82. **2026-12-24 (01:45 on) - drawing the scene once instead of in three bands (`vulkan_merge_bands`, off; taken from GRAW and widened; NOT RUN).** SDK branch `wip-bands`, work/bin_53.
    - **Do GRAW 2's bands follow GRAW's pattern? Not quite** (read from old logs: the draws with their registers in hud2_m00, the resolves in rz1, the traces of 81). The same: three bands of 256, 256 and 208 lines
      (1280 x 720, 4x MSAA), the same draws in the same order (767 of 767 in each; missions 1 and 4: 330 + 278 and 818 + 495), only the window offset and four pixel shader constants (c360 to c363, screen position to
      texture position) change. With the first band's constants those formulas are right for all 720 rows. Different, so GRAW's version would never have merged anything here:

      | | GRAW | GRAW 2 |
      |---|---|---|
      | Resolves | at the end of a band | also in the middle: depth pass, **depth to a texture**, light pass (reads it), **light to a texture**, color pass (reads both), color |
      | Clearing a band | by the resolves before | by a draw of its own that has the first band's window offset in all three |
      | Color format | one name | two names for the same one (k_2_10_10_10 and its "AS" twin) in one scene |

    - **How it is done:** the resolves in the middle are made for all three bands at once in the first one (each to the place it had the frame before, moved with the texture), the clear is drawn three times, 256 rows further
      down each time, everything else once over 720 rows. Bands 2 and 3 leave out their draws and those resolves; the last resolve of each band reads its own rows. The game's own resolve arithmetic stays: the
      copy into the EDRAM buffer reads the tall target, so `vulkan_direct_resolve_msaa4x` isn't needed.
    - **What makes it stop:** a scene is merged only if the one before was a clean set of bands. If the first band stops fitting (another copy, another target), its rows go back to the usual targets and the frame goes on as
      before, whole. If a later band does, that one frame can be wrong; it then waits 4, 8, 16 ... frames. Clip rectangles are compared too, which GRAW's version doesn't do.
    - **What it saves is not measured.** By count: 1536 of 2304 draws in the logged frame of mission 0. The texture loads after the resolves in the middle also fall from three to one.
    - **One wanted difference:** the light pass looks a little past the edge of its band, where the next band's depth is still the last frame's (26). Merged, it is this frame's.
    - **Read by an independent reviewer and by GRAW's session:** no hang or crash found by reading. Corrected since: the picture check could have passed with nothing merged (it now needs merged scenes on both sides of
      every picture); textures, vertices and state are compared from band to band as well (constants are not: some have to differ, `debug_compare_bands` lists them); the clear has to write color, depth and stencil in
      full; copies made early go only into the texture the first band names, so they can't land in other memory.
    - **Occlusion queries** (pointed out by the SDK session): with real counts, on by default, a query open around draws of band 2 or 3 would have counted 0. A scene with an open query is not merged ("occlusion query" in the log).
      `vulkan_merge_bands_with_queries` (off) allows it: right only if the game adds up what its bands count, as GRAW's Direct3D does (read by its session). Before it goes on here: the same sums, stock and merged.
    - **Open:** the last band goes back to the usual targets in every frame, because the last resolve doesn't clear here (208 rows of 4x color and depth; cost to be measured on the Deck).
      A draw whose clip rectangle ends inside band 2 or 3 stops merging ("clips differ" in the log). A pass proves a still picture, not one in motion.
    - **Checked without the game:** `tests/unit/graphics/band_merge_test.cpp` (both games' kinds of scene, eighteen ways to stop fitting, the logged frame): 191 checks, 0 failed (02:36). **Built:** both programs, work/bin_53, SDK wip-bands 6a0d8af3.
    - Goggles, small views, glow: they lie outside the bands (81), so they are drawn as before; goggles may add draws inside, which are the same in every band or end the merge. **Not looked at in a run.**
    - **The test** (`tests/input/bands_m01.txt`, `_m04`; `tools/bands_diff.py`; `bash work/run_part.sh bands`): the world paused, every pixel compared: stock against itself, merged against itself, merged against stock and against
      stock with the arithmetic that merging uses (GRAW's `vulkan_bands_whole_viewport`, its NOTES 74). Then 12 s a side unpaused. It can't pass if nothing was merged. It stays off until that has passed and GRAW's 184 pixels are explained.
