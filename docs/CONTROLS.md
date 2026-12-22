# Controls: reference layouts and the PC port's defaults

## GRAW 2 PC (GRIN, 2007): default keyboard and mouse

Source: the PC manual's "Default controls" page (GRAW 2_PC_Manual_UK, 31/05/07, page 4; sections 3.1-3.2 and 4.4).
The reference for this port's keyboard and mouse defaults (owner's brief: "use their default key layout").

| Action | Key |
|---|---|
| Move forward / back, strafe left / right | W / S, A / D |
| Look / aim | mouse |
| Peek left / right | Q / E |
| Stance up / down | V / C |
| Go prone (dive while running) | Left Ctrl |
| Change stance while running (slide to crouch) | Space |
| Run | Left Shift (hold) |
| Night vision | N |
| Action / use | X |
| Menu | Esc |
| Quick save / quick load | K / L |
| Weapons list (wheel picks) | F (hold) |
| Fire / throw grenade | Mouse 1 |
| Reload | R |
| Rate of fire | Z |
| Zoom | Mouse 2 |
| Tag enemy | aim cursor (hold) |
| Select Ghost / support | mouse wheel, or 2 / 3 / 4 |
| Select whole team | 1 |
| Fullscreen Cross-Com 2.0 | G |
| Orders window / pick order / confirm | wheel click / wheel scroll / wheel click |
| Tactical map | Tab |
| Execute order / all orders | F5 / F6 |

Multiplayer: un-tag ally (wheel click), veterancy level up H, chat all T, chat team Y, send Enter, statistics Tab,
minimap M, minimap zoom J.

GRIN's PC game is a different engine and has PC-only features (quick save, waypoint clicks on the tactical map); the
port maps keys onto the Xbox 360 game's own actions, so only the keys whose action exists on the console are used.

## Xbox 360 GRAW 2: controller

Read from the game (campaign, pause menu > Options > Controller setup, "Controller configuration A", the default;
picture work/input1-controls/34_options_row2, run by `tools/proof_input.ps1 -Step controls`). Configurations B and C
exist (C recommends "CFV toggle mode"); not read yet.

| Control | Action (configuration A) |
|---|---|
| Left stick / click | Move / stance |
| Right stick / click | Sight (look) / scope |
| LT / RT | Aim / fire |
| LB / RB | Engagement mode / switch camera side, enter CFV (Cross-Com view) |
| A | Reload / fire mode |
| B | Select weapon |
| X | Vision (night / thermal) |
| Y | Action |
| D-pad up / down | Give orders |
| D-pad left / right | Cycle speaker |
| Back / Start | Tactical map / pause menu |

General options (same menu): Invert Y axis, Over the shoulder view, Action music, Intel display, Blood effects,
Brightness, Preferred rate of fire, and more below.

## The port's defaults (keyboard and mouse)

`config/graw2.runtime.toml` (`keybind_*`); every key can be changed in PC SETTINGS > Controls. GRIN's key where the
console has the action; where GRIN has none, a free key nearby.

| Action (console button) | Keys | GRIN PC |
|---|---|---|
| Move (left stick) | W A S D | same |
| Look (right stick) | mouse; turns the view itself, 0.022 degrees per count at sensitivity 1 (`graw2_mouse_aim`) | same |
| Stance (left stick click) | C, Left Ctrl, V | C / V stance, Ctrl prone |
| Aim (LT) | right mouse button | Mouse 2 zoom |
| Fire (RT) | left mouse button | Mouse 1 |
| Reload / fire mode (A); confirm in menus | R, Z; Enter, Space | R reload, Z rate of fire |
| Select weapon (B); back in menus | F, wheel down; Backspace | F weapons list |
| Vision (X) | N | N night vision |
| Action (Y) | X | X (owner, 2026-12-19: X use, E peek right) |
| Engagement mode (LB) | T | - |
| Camera side / Cross-Com view (RB) | G | G Cross-Com |
| Scope (right stick click) | middle mouse button | - |
| Give orders (d-pad up / down) | Up / Down, F5 / F6 | F5 / F6 execute orders |
| Cycle speaker (d-pad left / right) | Left / Right, 1 / 2 | 1-4 select team |
| Tactical map (Back) | Tab | Tab |
| Pause menu (Start) | Esc | Esc |

Not on the console, so not mapped: run (the stick's full tilt runs), peek, slide, quick save / load.
Q and E (GRIN's peek left / right) are left free for peek: they do nothing until the port has a peek.
