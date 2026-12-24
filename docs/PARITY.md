# GRAW 2: PC vs console (Stage A, 1:1)

Owner, 2026-12-17: no title update; match public Xbox 360 footage; PC first (Deck later).

References (YouTube, frames grabbed by seeking in the browser pane; NOTES boot log 15):
- **360 capture** "Ghost Recon Advanced Warfighter 2 (Xbox 360) part 1" (NGXzM08jxxk, 720p60): mission 1 from the
  gunship ride on. Used for the frame rate.
- **One X backward compatibility** "Xbox One X Walkthrough Part 1: Battle Simulator" (M8rePe5v_Og, 1080p60): runs the
  360 code; the New Campaign opening (Humvee ride, Fort Bliss load, simulator fly-in, training). Load times on it
  may be shorter than a real 360 (faster storage).
- **360** "Ghost Recon Advanced Warfighter 2 - Intro - Xbox 360" (4XWNq6IDoSg): title screen, then (edited) the
  Humvee ride.

| Part | PC (2026-12-17) | Console reference | Status |
|---|---|---|---|
| Title screen (framed soldier, Press START) | matches | 4XWNq6IDoSg 0-7 s | **matches** |
| Front-end main menu | 30.0 fps steady | no footage found yet | to compare |
| Campaign relaunch (front end -> YETI program) | separate exe, launch data passed | console reboots into the title | works |
| Campaign menus (Single player, Campaign, Difficulty) | right | no footage yet | looks right |
| System keyboard (campaign name) | SDK dialog (imgui), not the Guide keyboard | console keyboard | differs (system UI, Stage B) |
| "Saving content" warning | shown | One X 105 s | **matches** |
| First load (black + skull) -> Humvee ride | ~5 s | 360 ~5 s (8-13 s) | **matches** |
| Humvee ride (route, news/map insets, order) | matches | One X 5-105 s | **matches** |
| Fort Bliss -> simulator load | **~4 s** (was ~22 s before SDK 0792b2db) | One X ~3.5 s | **matches (fixed)** |
| Simulator fly-in (boot texts, sunset fly-over, "Initializing") | matches | One X 112-140 s | **matches** |
| Training gameplay (HUD, texts, lighting) | 60.0 fps on the 4090 | One X 140-240 s | looks the same |
| Campaign frame rate | 60 steady (vsync) | **360: 39-55 fps, vsync, uncapped** (same target; the console drops under load) | matches the game's target |
| Campaign above 60 (option) | 120 Hz: 90-120 FPS; 144 Hz: 70-144; same game speed as 60 (NOTES 24) | console: 60 max | **PC option**, default 60 |
| Unlocked frame rate, late frames shown at once | **not run yet** (`frame_rate_unlocked`, `graw2_late_frame_at_once`; NOTES 44) | console: vsync, a late frame waits a refresh past its threshold | **PC option** / PC default on |
| Detection goggles by day | mean RGB 204-232 / 207-234 / 219-246 (missions 1, 2, 4, 12) | Series X, 360 code: 225-248 | **matches** (white on the console too; NOTES 43) |
| Streamed level audio (4 mono XMA streams) | decodes clean (was ~350 errors/s, looping one packet) | - | **fixed** (SDK 0792b2db) |
| Audio overall | levels sensible, 0 decoder errors | not compared by ear | owner listen test |
| Campaign pause menu | + PC settings, + Exit game rows (8 rows, spacing 28 px instead of 30) | 6 rows | **PC addition** (`graw2_pc_menu_rows`) |
| Campaign pause menu, the port's own | PC Settings and Quit to Desktop in it, the game's texts; the crosshair hidden, the objective square still shows behind it | the game's list | **PC addition, off** (`graw2_pause_menu`): works with a controller (NOTES 69); mouse and keyboard not run yet |
| Exit game popup | the game's own WARNING Yes/No, message "exit to Windows" | - | **PC addition** (same switch) |
| Campaign pause > PC settings | the game's own General options page in a PC mode: title PC SETTINGS, the PC pages, then a page's rows (Left / Right change, A on a key row waits for the key, B up, then back to the pause menu); changes held until Apply: X asks "Apply these settings?" in the game's own Yes/No popup (with what still needs a restart, and why), leaving with changes asks the same (No puts the old settings back), Default settings asks its own question; no overlay | - | **PC addition** (same switch; overlay only with `graw2_test_overlay_settings`, testing) |
| Front-end main menu | + PC Settings, + Exit Game rows (4 rows, own descriptions) | 2 rows | **PC addition** (same switch) |
| Front-end Exit Game popup | the page's own popup (ACCEPT / CANCEL) with our title and message | - | **PC addition** (same switch) |
| Front-end PC Settings | the main menu page in a PC mode: title PC SETTINGS, the PC pages, then "Label: value" rows with help in the description box, B Back / X Apply / A Accept; changes held until Apply: X asks "Apply these settings?" in the page's own ACCEPT / CANCEL popup (with what still needs a restart, and why), leaving with changes asks the same (CANCEL puts the old settings back), Default settings asks its own question; no overlay | - | **PC addition** (same switch; overlay only with `graw2_test_overlay_settings`, testing) |
| Window | title "Tom Clancy's Ghost Recon Advanced Warfighter 2", icon from the player's disc thumbnail; first start borderless at the desktop's size and refresh rate; 60 FPS | - | **PC** |
| Install | installer from the player's ISO (refuses other games/versions), shortcuts, shaders before play; new driver: shaders redone before play | - | **PC** (`graw2_setup`, `graw2_gpu_check`) |
| Internal resolution 2x / 3x / 4x (1440p, 4K, 5120x2880) | same picture as 1x at the same spots; tile-end line fixed (NOTES 20, 26) | 1280x720 | **PC option**, default 1x (`draw_resolution_scaled_half_pixel_offset = false`, `draw_resolution_scaled_pixel_position_center = true`) |
| Render scale in PC SETTINGS | Apply restarts the game with it (the question says so; owner's choice) | - | **PC** (`graw2_live_render_scale`, off; on = applied live, the picture stands still ~30 s) |
| Window of another shape (16:10, 21:9, a small window) | the 16:9 picture kept, with bars | - | **PC** (`video_mode_follows_window = false`; true = the stretched picture) |
| Performance overlay | Off by default; Basic / Advanced in GRAW 2's HUD style (its IKE font from the disc, its colours), kept off the HUD | - | **PC addition** (Display > Overlay, `show_fps_counter`) |
| Achievement pop-ups / list | none | the console dashboard's toast | **PC** (`achievement_overlays`, off) |
| Mouse in the campaign's menus (pause menu and pages, Missions list, Team mates / Weapons) and the front end's | LMB A, RMB B, wheel up / down, X key X, Esc B (campaign; START in the front end); cursor free | - | **PC addition** (`graw2_menu_mouse`, on) |
| Mouse over a menu row selects it (both programs) | **not run yet** (`graw2_mouse_rows`, on; NOTES 44) | - | **PC addition** |
| Hor+ on wide windows, campaign and multiplayer | made at the projection, **not run yet**; test switch (`graw2_wide_aspect`, 0; NOTES 45) | 16:9 picture | **PC** (in progress, PLAN 7.6) |
| Field of view in play | right in mission 0 at 95 degrees; **also widens the intro, which it must not**: corrected and built, not run yet (`graw2_field_of_view`, 0 = the console's 74 degrees; NOTES 45, 50, 76) | fixed | **PC addition** |
| Mouse aim: the same angle for every count, no dead zone, curve or pull (both programs) | campaign: within 0.15 degrees at 34-39 FPS (Deck), the 60 setting and 125-219 FPS (PC); multiplayer **not run yet** (`graw2_mouse_aim`, on; NOTES 48) | - | **PC addition** |
| Mouse cursor in the menus' style (both programs) | **not run yet** (`menu_cursor`, on; `menu_cursor_scale`; NOTES 45) | - | **PC addition** |

Still open:
- Front-end main menu and campaign menus against footage (none found yet with these screens).
- Mission 1 proper (gunship ride) against the 360 capture: our scripted runs stop in the training.
- Audio by ear (I cannot listen; the checker finds no dropouts beyond two short gaps in the menus, at 8 and 10 s).
| Started by RecompLauncher | its data folder, no setup window, full screen in Big Picture (`RECOMPLAUNCHER*` variables) | n/a (PC) | **PC** (only with the launcher's variables) |
