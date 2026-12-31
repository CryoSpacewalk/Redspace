<p align="center">
  <img src="assets/redspace.png" alt="Redspace" width="48" height="48" />
</p>

<h1 align="center">Redspace</h1>

<p align="center">
  32-bit client overlay, CID spoofer, and self-contained DreamSeeker patcher for BYOND 516.1667+ (Space Station 13).
</p>

<p align="center">
  <a href="https://github.com/CryoSpacewalk/Redspace/releases/latest"><img src="https://img.shields.io/github/v/release/CryoSpacewalk/Redspace?style=flat-square&color=c92a2a" alt="Latest Release" /></a>
  <a href="https://github.com/CryoSpacewalk/Redspace/actions/workflows/build.yml"><img src="https://img.shields.io/github/actions/workflow/status/CryoSpacewalk/Redspace/build.yml?branch=master&style=flat-square" alt="CI Build" /></a>
  <img src="https://img.shields.io/badge/BYOND-516.1667%2B-blue?style=flat-square" alt="BYOND 516.1667+" />
  <img src="https://img.shields.io/badge/Platform-Win32%20(x86)-lightgrey?style=flat-square" alt="Platform Win32 x86" />
</p>

## Quick Start

1. Download **`redspace.exe`** from the [**latest release**](https://github.com/CryoSpacewalk/Redspace/releases/latest).
2. Close BYOND / DreamSeeker, then **double-click `redspace.exe`** (prompts for Administrator rights via UAC).
   - Auto-detects `dreamseeker.exe` from the registry or `Program Files (x86)\BYOND\bin\`.
   - Checks that your BYOND build is `516.1667` or newer and saves a backup (`dreamseeker.exe.bak`).
   - Extracts `redspace.dll` next to `dreamseeker.exe` and patches its PE import table to load `redspace.dll!_ExportFunc@0` (keeping `.text` `[XR]` and `.rdata` `[R]` intact).
3. Launch BYOND normally — the overlay opens automatically when you join a server.

### Updating, Uninstalling, & CLI

- **Update or uninstall:** re-run `redspace.exe` anytime. If `dreamseeker.exe` is already patched, it prompts to **update `redspace.dll`** in place (no duplicate imports/sections) or **uninstall** (restore `dreamseeker.exe.bak` and delete `redspace.dll`).
- **After a BYOND update:** re-run `redspace.exe` — it detects the unpatched `dreamseeker.exe`, refreshes `.bak`, and re-patches.
- **Upgrading from `hourai.dll` / `byondred.dll`:** if a clean `dreamseeker.exe.bak` is present, `redspace.exe` automatically restores the backup, removes the legacy DLL, and installs `redspace.dll`.
- **Custom path or non-interactive CLI:** drag `dreamseeker.exe` onto `redspace.exe`, or run:
  ```bat
  redspace.exe --install [path\to\dreamseeker.exe]
  redspace.exe --uninstall [path\to\dreamseeker.exe]
  redspace.exe --install --force [path\to\dreamseeker.exe]
  ```

## Features

- **In-game Direct3D 9 overlay** built with Dear ImGui (`v1.93.1`) and an embedded Cozette font (scalable via Settings).
- **Vision & visibility:** Fullbright toggle, vision mode cycling (`NORMAL` / `THERMALS` / `XRAY` / `ESP`), and mob uncloaking.
- **Targeting & click helpers:** configurable aimbot radius, autoclicker with delay / Hold-LMB / Mouse4–5 options, Safeguard filtering, target selection, and a live Mobs & Friends list.
- **CID Spoofer:** enable/disable toggle, live MD5 hash & computed CID readout, one-click randomize, and optional randomize-on-every-launch — all configurable in-game.
- **Rebindable hotkeys & persistent config:** table-based hotkey editor with modifier & input-blocking toggles, plus automatic saving to `redspace.ini`.

### Default Controls

All hotkeys can be rebound (or reset) in-game via **Edit hotkeys**:

| Default Key | Action |
| --- | --- |
| `Shift + Home` | Show / hide UI |
| `Insert` | Toggle Fullbright |
| `Pause` | Cycle vision (`NORMAL` / `THERMALS` / `XRAY` / `ESP`) |
| `Home` | Toggle click redirection (aimbot) |
| `Scroll Lock` | Toggle autoclicker |
| `Middle Mouse` | Select target mob (or clear target when clicking empty space) |

## Configuration (`redspace.ini`)

- Settings, hotkeys, and CID spoofer options are saved automatically to **`Documents\BYOND\redspace.ini`** (respecting BYOND's `userpath` if configured, without writing to the registry), falling back to `%APPDATA%\Redspace\redspace.ini`.
- Existing `byondred.ini` or `hourai.ini` files (including read-only ones under `Program Files`) are migrated automatically to `redspace.ini` on first run.
- For portable BYOND installs outside `Program Files`, if `<dreamseeker dir>\redspace.ini` already exists and is writable, it is used in place.
- Edit everything in-game via **Settings & Spoofer** (includes **Open redspace.ini**, **Open folder**, and **Reset settings** buttons).

## Supported BYOND Version

- **BYOND 516.1667 or newer**: 32-bit x86 `dreamseeker.exe` + `byondcore.dll`, Direct3D 9 renderer.
- `redspace.exe` validates `dreamseeker.exe`'s file version before patching; at runtime, `InitThread` (`src/dllmain.cpp`) also checks `FindOffsets()` (11 byte-pattern scans) and `ByondLib::GetByondBuild() >= 1667`.
- Compatibility with future BYOND releases depends on those 11 patterns (`src/byond/offsets.cpp`), internal struct layouts checked via `static_assert` (`src/byond/byond_types.h`), and the mangled `byondcore.dll` exports (`ByondLib::GetByond{Version,Build}`, `DungClient::IsByondMember`, `DungClient::GetCidName`, `DungClient::Gen{MouseMove,MouseOver,MouseDown,MouseUp,Click}Command`, `DSStat::GetDefaultStatCid`, `md5`).

## Building from Source

### Requirements

- Visual Studio 2022 (or Build Tools) with the **x86 C++ toolset (`v143`)**, MSBuild, and a Windows 10/11 SDK. Target is 32-bit only (`Win32`).

### MSBuild via `build.bat`

```bat
build.bat                  rem incremental Release|Win32 build -> out\Release\redspace.dll + redspace.exe
build.bat Debug            rem incremental Debug|Win32 build   -> out\Debug\redspace.dll + redspace.exe
build.bat Release rebuild  rem full rebuild
build.bat Debug clean      rem remove intermediates and output for that configuration
build.bat clean            rem same as "Release clean"
```

`build.bat` locates `MSBuild.exe` via `vswhere.exe`, `PATH`, or standard VS 2022 install paths (or set `MSBUILD` explicitly). It builds `redspace.sln` (`redspace.dll` first, then `redspace.exe` with `redspace.dll` embedded as an `RCDATA` resource). You can also open `redspace.sln` directly in Visual Studio 2022.

| Path | Contents |
| --- | --- |
| `out\<Config>\` | `redspace.exe` (self-contained installer/patcher), `redspace.dll`, PDBs, import library |
| `build\obj\<Config>\` | `redspace.dll` MSBuild intermediates |
| `build\obj\installer\<Config>\` | `redspace.exe` MSBuild intermediates |

### Rebuilding `detours.lib` (optional)

A prebuilt `third_party\detours\lib.X86\detours.lib` (Microsoft Detours `24357c6`, built against SDK `10.0.19041`) is included. To rebuild it from `third_party\detours\src`:

```bat
build_detours.bat
build_detours.bat "C:\Program Files (x86)\Windows Kits\10\Include\10.0.19041.0"
```

## Project Layout

```text
redspace.sln, redspace.vcxproj(.filters)  MSBuild solution and DLL project (Debug/Release, Win32, C++20)
build.bat, build_detours.bat              Command-line build scripts
.github/workflows/build.yml               GitHub Actions CI & tagged Release builds
assets/redspace.png                       Redspace icon (48x48 PNG)
installer/         Self-contained installer & DreamSeeker PE patcher (builds out\<Config>\redspace.exe)
  redspace_installer.vcxproj(.filters)    MSBuild project (depends on redspace.vcxproj, embeds redspace.dll)
  main.cpp         BYOND auto-detection, version/process checks, DLL extraction, install/update/uninstall/upgrade CLI
  PEFile.{h,cpp}   PE32 import/section editor (Team AT4RE)
  installer.rc     Version info, application icon, and embedded RCDATA resource for redspace.dll
  redspace.ico     Red-recolored BYOND atom icon (48x48, 32x32, 16x16 RGBA)
  resource.h       Resource ID definitions
  LICENSE.txt      DSPatcher MIT licence (Lyut)
src/
  dllmain.cpp      DLL entry point, InitThread (offset/build check) and UiThread bootstrap
  redspace.rc      Version resource
  byond/           BYOND / DreamSeeker interop
    byond_types.h    Runtime structs, layout checked with static_assert
    offsets.{h,cpp}  Module handles, signature scans, exports, object/type lookup
    wrapper.{h,cpp}  Wrapper object model over BYOND records
  core/            Infrastructure
    scan.{h,cpp}     Byte-pattern scanner (PatternScan)
    config.{h,cpp}   INI config load/save, legacy migration, and CID helpers
    console.{h,cpp}  ImGui log console
    hotkeys.{h,cpp}  Hotkey persistence, table editor, reset, and dispatch
    timers.{h,cpp}   Rolling-average timers for the menu's debug readout
  features/
    state.{h,cpp}    Shared toggles, world caches, fullbright/sight helpers, CID tables
    aimbot.{h,cpp}   Safeguard checks, click redirection, per-frame world pass
  hooks/
    hooks.{h,cpp}    Detours hooks on BYOND / DreamSeeker functions
  ui/
    overlay.{h,cpp}  Kiero D3D9 Present/Reset hooks, Win32 input, ImGui lifecycle and theme
    menu.{h,cpp}     Main menu, Settings & Spoofer panel, mobs/friends panel, help dialog
    cozette_font.inc Embedded UI font (see below)
third_party/       Vendored dependencies, each with its upstream licence
```

## History & `bitperfect` Reference Branch

Redspace evolved from `openhourai`, a clean-room native C++ reconstruction of `hourai.dll` with zero copied bytes and zero code-generation scripts.

| Branch | Purpose | Output |
| --- | --- | --- |
| **`master`** (this branch) | Ongoing Redspace development: integrated installer, config/UI overhaul, bug fixes, dependency upgrades. | `redspace.dll` + self-contained `redspace.exe` (**not** byte-identical to `hourai.dll`). |
| **[`bitperfect`](https://github.com/CryoSpacewalk/Redspace/tree/bitperfect)** | Preserved reference snapshot of the original `hourai.dll`. | Bit-identical to original `hourai.dll` (SHA256 `5D86590766FAAEBAA0EF472C43887E4D6092D235D55E323DD54E293AFC911ED6`, 386,560 bytes) with its pinned toolchain. |

<details>
<summary>How <code>master</code> build settings differ from <code>bitperfect</code></summary>

| | `bitperfect` (`hourai.dll`) | `master` (`redspace.sln`) |
| --- | --- | --- |
| Source layout | One unity translation unit (`hourai.cpp` + `src/*.inl`) | Separate translation units under `src/<module>/` + `installer/` |
| Dear ImGui | `1.84 WIP` (`f99fe72c4`) with an 8-line edit | `v1.93.1`, unmodified (`imgui_demo.cpp` not vendored) |
| Toolchain | Pinned: MSVC `14.39`, Windows SDK `10.0.22621.0` | Whatever VS 2022 `v143` toolset and Windows 10 SDK are installed |
| Build driver | Hand-written `cl`/`link` calls in `build.bat` | MSBuild (`build.bat` → `redspace.sln`) |
| Buffer security checks | Off (`/GS-`) | On (`/GS`, plus `/sdl`) |
| RTTI | Off (`/GR-`) | On (compiler default) |
| Image base | Fixed (`/BASE:0x10000000`) | Linker default (ASLR, `/DYNAMICBASE`) |
| Linker map | `out\h.map` | Not generated |
| Debug info | None | Embedded `/Z7` objects and `.pdb` (`/DEBUG`) |
| PE timestamp | Pinned to the original's value | Real link time |
| Shared | `/O2 /Oy- /MD /GL /LTCG /EHsc`, C++20, Unicode | Same in Release, plus `/OPT:REF /OPT:ICF /Gy /Oi` |

</details>

## Third-Party Components

| Component | Version | Licence | Notes |
| --- | --- | --- | --- |
| [Dear ImGui](https://github.com/ocornut/imgui) | `v1.93.1` | MIT | Unmodified upstream core plus DX9/Win32 backends. `imgui_demo.cpp` is not vendored. |
| [Kiero](https://github.com/Rebzzel/kiero) | `1.2.6` | MIT | D3D9 vtable hooking, built on MinHook |
| [MinHook](https://github.com/TsudaKageyu/minhook) | `1.3.3` | BSD-2-Clause | |
| [Microsoft Detours](https://github.com/microsoft/Detours) | `24357c6` | MIT | Prebuilt `lib.X86\detours.lib` plus source |
| [Cozette](https://github.com/slavfox/Cozette) | `v.1.29.0` | MIT | Only the licence is stored in `third_party/cozette/`. The font is embedded in `src/ui/cozette_font.inc`. |
| [DSPatcher](https://github.com/Lyut/BYONDHook) | `1ee3c73` | MIT | Base for `installer/` (`installer/LICENSE.txt`). Includes `PEFile` by MohammadHi (Team AT4RE, 2008). |

`cozette_font.inc` is generated from the upstream CozetteVector release: `pyftsubset` to Dear ImGui's Cyrillic glyph
ranges, then ImGui's `binary_to_compressed_c -base85`. The file header records the exact commands and the upstream
file's SHA256, so you can regenerate and verify it.
