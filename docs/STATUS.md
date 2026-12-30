# Status

[Back to the README](../README.md)

Front end and campaign run with setup, prepared shaders and 4K scaling, while a 4K opening crash, full campaign play, ultra-wide and Steam Deck work remain open. As of version work in progress. The numbers are our own estimates, not measurements: they say how finished a part is, with what is still open.

The overall bar in the README is the weighted mean of the areas (their share stands in the heading), and an area is the weighted mean of its parts: x1 an extra, x2 important, x3 essential.

✅ done · 🔧 in progress · 🗺️ planned

### Core game (45%)

| | Part | Progress | Weight | What it means |
|---|---|---|---|---|
| 🔧 | **Campaign and offline modes** | ![60%](progress/60.svg) | x3 | The front end and campaign run and hand over between each other, and daytime goggles match the console. Full campaign play, returning to the front end, multiplayer matches and audio checks remain open. |
| 🔧 | **Graphics** | ![65%](progress/65.svg) | x3 | Renders cleanly without edge seams up to 4K. A crash still happens in the first mission's intro when playing at 4K and blocks release. |
| ✅ | **First-start setup** | ![100%](progress/100.svg) | x2 | Checks your disc, installs the game, prepares shaders and makes shortcuts with the game's icon. |

### Platforms and input (15%)

| | Part | Progress | Weight | What it means |
|---|---|---|---|---|
| 🔧 | **Windows** | ![75%](progress/75.svg) | x3 | Runs on Windows with setup and PC options in place. No public download is out yet while the 4K intro crash remains open. |
| 🔧 | **Steam Deck and Linux** | ![40%](progress/40.svg) | x3 | Early Steam Deck builds run the campaign and pause menu. Full Linux packaging and 60 FPS Steam Deck tuning remain open. |
| 🔧 | **Keyboard, mouse and controllers** | ![65%](progress/65.svg) | x2 | PC keyboard defaults, controllers, menu mouse and direct mouse aim in the campaign work. Raw mouse aim in multiplayer, keyboard button icons and mouse control in the new pause menu remain open. |

### Performance (15%)

| | Part | Progress | Weight | What it means |
|---|---|---|---|---|
| 🔧 | **No shader stutter** | ![80%](progress/80.svg) | x3 | Shaders are prepared ahead of play with no builds in tested runs. Some shaders still build at campaign start, wider mission checks are open, and a cap on shader cache growth is being finished. |
| 🔧 | **High frame rates** | ![75%](progress/75.svg) | x3 | Campaign keeps normal game speed at 120 and 144 FPS. Unlocked frame rates and steady 60 FPS on variable-refresh displays still need checking. |
| 🔧 | **4K speed** | ![85%](progress/85.svg) | x2 | 4K runs smoothly above 60 FPS in tested missions. Making the faster 4K path the default waits on final checks. |

### Graphics options (12%)

| | Part | Progress | Weight | What it means |
|---|---|---|---|---|
| 🔧 | **High resolutions** | ![70%](progress/70.svg) | x3 | Resolutions up to 4K render without edge lines and apply with an automatic restart. The 4K intro crash still needs fixing. |
| 🔧 | **Wide screens** | ![30%](progress/30.svg) | x2 | Wide monitors currently keep a 16:9 picture with black bars. True ultra-wide gameplay, centred menus and an aspect-ratio setting remain open. |
| 🔧 | **Performance overlay** | ![85%](progress/85.svg) | x1 | HUD-styled overlay using the game's own font works in the campaign. Multiplayer HUD layout and cutscene handling remain open. |

### Player features (13%)

| | Part | Progress | Weight | What it means |
|---|---|---|---|---|
| 🔧 | **In-game PC SETTINGS and Exit** | ![85%](progress/85.svg) | x3 | Game-drawn settings and Exit Game work in the main menu and campaign pause menu with Apply, Discard and Defaults prompts. The campaign single-player menu and multiplayer pause menu remain open. |
| 🔧 | **Pause menu** | ![45%](progress/45.svg) | x2 | A cleaner pause menu opens and works with a controller. Mouse and keyboard control, HUD cleanup, other languages, wide screens and 4K remain open. |
| 🔧 | **RecompLauncher** | ![85%](progress/85.svg) | x2 | Ready for RecompLauncher with disc checks, shader setup and seamless switching between modes. A run inside RecompLauncher itself is still open. |
