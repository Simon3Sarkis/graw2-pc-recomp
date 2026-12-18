# GRAW 2 (Xbox 360): analysis

Written 2026-12-17 from the owner's disc image. Every number below comes from the files named; tools in `tools/`.

## The disc

| | |
|---|---|
| Image | `F:\Xbox 360 Recomps\Tom Clancy's Ghost Recon - Advanced Warfighter 2.iso`, 7,835,492,352 bytes, SHA-1 `F2F32981988C721681E1FCA5BBDF57F34BD7C14D` |
| Extracted | `game/` (1,813 files, 6.73 GiB; `tools/extract_iso.py`, XDVDFS partition at 0xFD90000) |
| Title ID / media ID | 555307F0 / 33672E43, disc 1 of 1, version 0.0.0.1 (base 0.0.0.1) |
| Region | Every XEX is region-free (game regions FFFFFFFF). Languages on the disc: English, French, German, Italian, Spanish (`Language/*.str`, `Sound_Bin_Xenon/<language>/`). |
| XDK | 2.0.4929 (D3D9, D3DX9, XACT, XAUD, X3DAUD, XMP, XONLINE, XHV) |
| Title update | **Unknown.** None on the disc. Web search found DLC (map packs) but no confirmed title-update file list. Stage A targets the disc as it is unless the owner has a TU. |

Hashes and the module list are in `config/supported-discs.json`.

## Four programs and a DLL: two engines

GRAW 2 on the 360 is two games in one box, like GRAW 1: the campaign was built by Ubisoft Paris on its **YETI**
engine, the front end and multiplayer by Red Storm on its own engine. Each is its own executable; switching is a title
relaunch (`XamLoaderLaunchTitle` + `XamLoaderSetLaunchData`, imported by all of them).

| File | Size | Load / entry | PE name, pdb | Role (evidence) |
|---|---|---|---|---|
| `default.xex` | 10,334,208 | 82000000 (0xB50000) / 822AB3E0 | `default.exe`, `...\game\ContentConverted\default.pdb` | **Front end + multiplayer + co-op (Red Storm).** Boots first. `P_Splash`, `P_MainMenu`, `RSUIStr`, `multiplayergamemode.gmf`, Agora online (`game:\data\Agora\`). Names the other three XEXes plus `-ActiveCtrl:%i` and `default.xex %i`. |
| `GRAW2Xbox 360_Release.xex` | 10,334,208 | 82000000 / 8221B798 | `GRAW2Xbox 360_Release.exe` | A second build of the Red Storm program, PE time one minute after `default.xex`; differs in 10.3 M bytes (different layout). Role to be seen at run time. |
| `Yeti_Final_Xenon.xex` | 9,285,632 | 82000000 (0x930000) / 824C8168 | `...\graw2_final\engine\Exe\Yeti_Final_Xenon.pdb` | **Campaign (YETI).** Reads `Yeti.big`, `newYetiShadersX360.*`, loads `AI_X360_F.XEX`, returns with `-returnfromgame DEFAULT.XEX`. |
| `AI_X360_F.xex` | 6,463,488 | **88000000** (0x640000) / 885879A8, DLL (module flags 9) | `AI_X360_F.dll`, `c:\GRAW2_Bigfile\AI_X360_F.pdb` | Campaign AI and campaign saves (`[CAMPAIGN] ...` strings). Loaded by the YETI exe with `XexLoadImage`. |
| `Xbox360AuthenticationSystem.xex` | 1,777,664 | 82000000 (0x1C0000) / 82054EE0 | `Xbox360Authentication.pe` | Small XUI program (XUIRUN, XUIRNDR, XNET, XeKeys/XeCrypt imports). Likely Ubisoft's online account step; offline it should never be needed. |

### Sections

`default.xex` (and the Release build): `.rdata 82000600`, `.pdata 820CEE00` (28,487 entries), `BINKBSS`, `.text
82110000-828F9A14` (7.9 MB), **`BINK 828F9C00-8290A034` (a second code section: the Bink video decoder)**, `.data
82910000-82AD186C`, `.tls`, `.XBMOVIE`, `BINKDATA`, `.edata`, `.idata`, `.XBLD`, `.reloc`.

`AI_X360_F.dll`: `.rdata 88000400`, `.pdata 88016E00`, `.text 88030000-885A07BC` (5.6 MB), `.data 885B0000`,
`.edata`, `.idata`, `.XBLD`, `.reloc`.

### Imports (`tools/import_audit.py` against SDK branch graw2)

| Program | xam | xboxkrnl | Not implemented |
|---|---|---|---|
| default.xex | 92 (73 implemented, 19 stub) | 140 (130 + 10 variables) | stubs only: Xbox Live networking (`NetDll_XNet*`, `XNetLogonGetTitleID`), `XamShow*UI`, `XamUserCreateStatsEnumerator`, `XamVoiceSubmitPacket` |
| Yeti_Final_Xenon.xex | 77 (68 + 9 stub) | 153 (143 + 10) | same kind of stubs |
| AI_X360_F.xex | - | 28 (26 + 2) | none |
| Xbox360AuthenticationSystem.xex | 43 (37 + 6) | 127 (114 + 3 stub + 10) | `XeCryptBnQwBeSigVerify`, `XeCryptRotSumSha`, `XeKeysGetKey` (stubs) |

No import is missing outright. All use SEH (`__C_specific_handler`, `RtlUnwind`, `RtlCaptureContext`): codegen has
`generate_exception_handlers = true`.

### CRT

setjmp/longjmp in every program, found by their f14-f31 save/restore (`tools/find_crt.py`), same layout as FIFA
Street 3's and Forza 3's (setjmp 0xCC bytes with a hook check, no .pdata; longjmp 0x114 bytes, .pdata):

| Program | setjmp | longjmp |
|---|---|---|
| default.xex | 8260A710 | 8260A5F0 |
| GRAW2Xbox 360_Release.xex | 827D8940 | 827D8820 |
| Yeti_Final_Xenon.xex | 82792780 | 82792530 |
| AI_X360_F.xex | 8858FFD0 | 88587620 |
| Xbox360AuthenticationSystem.xex | 8212B9B0 | 8212B770 |

No XAPI fibers found yet (Forza 3 had them); to check if a crash points there.

## How the port is built from this

Generated function names are global (`sub_82xxxxxx`), so two images that both load at 82000000 can't be linked into
one exe. So:

- `graw2.exe` (project root): `default.xex`, the front end + multiplayer.
- `graw2_campaign.exe` (`campaign/`): `Yeti_Final_Xenon.xex`, with `AI_X360_F.xex` as a `[[modules]]` entry (the SDK
  builds it as a host DLL that `XexLoadImage` finds).
- Later, if a run shows it is used: the Release build and the authentication program, the same way.
- **Switching programs** (`XamLoaderLaunchTitle`): the SDK only records the path and ends the title. The host must
  then start the other exe with the launch data and the `-ActiveCtrl` controller (to build; see PLAN.md).

## Data

| Kind | Files |
|---|---|
| Campaign archive | `Yeti.big` 2,255,959,317 bytes, header `S\0\0\0 ... PC-GR3PARIS-GRAW2-BIGFILE ... PROD167 (Modified) ... /Data/` |
| Campaign shaders | `newYetiShadersX360.sdf` (4,357,032 B, `SDFX` v4, compiled Xenos shaders with D3D9 constant tables, creator `ps_3_0.2.0.4929.0`), `newYetiShadersX360.sat` (178,252 B, `SATX` v4, 5,566 entries), `newshaderlist.txt` (feature keys) |
| Red Storm maps | `data/*_xmap.glb` (16 maps, 39-105 MB), `data/*.glb` other packs, `.mis` missions, `.remap`, `.elo/.llo`, `.vgr`, `.jef`, `.fse`, `.env` |
| Red Storm shaders | HLSL source compiled **at run time** by the D3DX9 compiler inside the XEX: `data/*.hlsl` (26), `data/*.h` (30), `data/ShaderFragmentsModel3/*.h` (15) |
| Textures | `data/*.xpr` (176) |
| Audio | XACT `data/*.xwb` (25) / `.xsb` (19) / `.xgs`; `Sound_Bin_Xenon/` (`MusicAll.SS4` 419 MB, 63 files per language) |
| Movies | Bink: `Video/*.bik` (445), `data/graw_attract.bik` (302 MB), `graw_attract_43.bik` (4:3 version) |
| Strings | `Language/*.str` (5) |
| Physics | Havok `.hkx` (1) |
| Saves | Not seen yet (campaign saves in the AI DLL's `[CAMPAIGN]` code). |

## Codegen state (2026-12-17)

| Image | Functions added by hand | Scanned (pointers) | Result |
|---|---|---|---|
| default.xex | setjmp/longjmp, 11 leaf functions, 32 funclet parents pinned to their .pdata size | 196 | 0 unresolved, 0 seal failures; links (48 MB exe) |
| Yeti_Final_Xenon.xex | setjmp/longjmp, 5 leaf functions | not run yet | 0 unresolved |
| AI_X360_F.xex | setjmp/longjmp, 1 leaf (memcpy tail) | not run yet | 0 unresolved |

Details of each entry are in the `config/*.toml` comments.
