# Redspace

C++ source of **Redspace** (`redspace.dll`, version **1.0.1667**, 32-bit x86) and its self-contained
installer/patcher (`redspace.exe`, embedding `redspace.dll`), evolved from the clean-room `openhourai` reconstruction
of `hourai.dll` with **zero copied bytes** from the original binary and **zero code-generation scripts**.

## Branches

| Branch | Purpose | Output |
| --- | --- | --- |
| **`master`** (this branch) | Ongoing Redspace development: installer integration, config/UI overhaul, bug fixes, dependency upgrades. | `redspace.dll` + self-contained `redspace.exe`. **Not** byte-identical to original `hourai.dll`. |
| **[`bitperfect`](https://github.com/CryoSpacewalk/openhourai/tree/bitperfect)** | Preserved reference snapshot of the original `hourai.dll`. | Bit-identical to original `hourai.dll` (SHA256 `5D86590766FAAEBAA0EF472C43887E4D6092D235D55E323DD54E293AFC911ED6`, 386,560 bytes) when built with its pinned toolchain. |

### How `master` differs from `bitperfect`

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

## Supported BYOND Version

- **BYOND 516.1667 or newer**: 32-bit x86 `dreamseeker.exe` + `byondcore.dll`, Direct3D 9 renderer.
- `redspace.exe` checks `dreamseeker.exe`'s version resource before patching and warns if the build is below `516.1667`.
- On injection, `InitThread` (`src/dllmain.cpp`) requires both that `FindOffsets()` succeeds and that
  `ByondLib::GetByondBuild()` returns **`>= 1667`** (`0x683`). Otherwise it logs the build and shows
  `"Offsets invalid for your build, use 1667 or newer"`.
- Compatibility with later BYOND builds depends on:
  1. All **11 byte-signature scans** in `FindOffsets()` (`src/byond/offsets.cpp`) succeeding against
     `byondcore.dll` and `dreamseeker.exe`.
  2. BYOND's internal struct layouts staying compatible. They are checked with `static_assert` in
     `src/byond/byond_types.h` (`ByondDisplayRec` size `0xd8`, `ByondWorld`, `ByondTypeRec`, `ByondGameObj`,
     `ByondClientView`, `ByondClickParams`, `ClickRec`).
  3. These mangled C++ exports of `byondcore.dll` staying unchanged: `ByondLib::GetByondVersion`/`GetByondBuild`,
     `DungClient::IsByondMember`, `DungClient::GetCidName`, `DungClient::GenMouse{Move,Over,Down,Up}Command`,
     `DungClient::GenClickCommand`, `DSStat::GetDefaultStatCid` and `md5`.

## Building

### Requirements

- Visual Studio 2022 or its Build Tools, with the **x86 C++ toolset (`v143`)**, MSBuild and a Windows 10/11 SDK.
  Any recent version works.

The target is 32-bit only (`Win32`).

### MSBuild via `build.bat`

```bat
build.bat                  rem incremental Release|Win32 build -> out\Release\redspace.dll + redspace.exe
build.bat Debug            rem incremental Debug|Win32 build   -> out\Debug\redspace.dll + redspace.exe
build.bat Release rebuild  rem full rebuild
build.bat Debug clean      rem remove intermediates and output for that configuration
build.bat clean            rem same as "Release clean"
```

`build.bat` finds `MSBuild.exe` through `vswhere.exe`, then falls back to the standard VS 2022 install folders. If
neither works, set `MSBUILD` to the full path of `MSBuild.exe`. It builds `redspace.sln` (`redspace.dll` first, then
`redspace.exe` with `redspace.dll` embedded as an `RCDATA` resource) with parallel compilation (`/m`). You can also open
`redspace.sln` in Visual Studio 2022.

| Path | Contents |
| --- | --- |
| `out\<Config>\` | `redspace.exe` (self-contained installer/patcher), `redspace.dll`, PDBs, import library |
| `build\obj\<Config>\` | `redspace.dll` MSBuild intermediates |
| `build\obj\installer\<Config>\` | `redspace.exe` MSBuild intermediates |

### Using `redspace.exe`

- **Double-click `redspace.exe`** (requests Administrator elevation via UAC): auto-detects BYOND's `dreamseeker.exe`
  from the registry or `Program Files (x86)\BYOND\bin\`, checks the BYOND build (`>= 516.1667`), verifies
  `dreamseeker.exe` is not running, saves a `dreamseeker.exe.bak` backup, extracts `redspace.dll` next to
  `dreamseeker.exe`, and patches its PE import table to load `redspace.dll!_ExportFunc@0` (preserving `.text` `[XR]`
  and `.rdata` `[R]` permissions).
- **Re-running `redspace.exe`** detects if `dreamseeker.exe` is already patched and prompts to either **update
  `redspace.dll`** in place (without adding duplicate imports/sections) or **uninstall** (restore `dreamseeker.exe.bak`
  and delete `redspace.dll`). If BYOND updated and replaced `dreamseeker.exe`, it refreshes the backup and re-patches.
- **Upgrading from `hourai.dll` / `byondred.dll`:** if `dreamseeker.exe` was previously patched for a legacy DLL and a
  clean `dreamseeker.exe.bak` is present, `redspace.exe` automatically restores the backup, removes the legacy DLL, and
  installs `redspace.dll`.
- **Custom path / CLI:** drag `dreamseeker.exe` onto `redspace.exe`, or run:
  ```bat
  redspace.exe --install [path\to\dreamseeker.exe]
  redspace.exe --uninstall [path\to\dreamseeker.exe]
  redspace.exe --install --force [path\to\dreamseeker.exe]
  ```

### Configuration (`redspace.ini`)

- Settings, hotkeys, and CID spoofer options are saved automatically to `Documents\BYOND\redspace.ini` (respecting
  BYOND's `userpath` if configured, without writing to the registry), with `%APPDATA%\Redspace\redspace.ini` as a
  fallback.
- Existing `byondred.ini` or `hourai.ini` files (including read-only ones under `Program Files`) are migrated
  automatically to `redspace.ini` on first run.
- For portable BYOND installs outside `Program Files`, if `<dreamseeker dir>\redspace.ini` already exists and is
  writable, it is used in place.
- All preferences, hotkeys, and spoofer settings can be edited in-game via **Settings & Spoofer** and **Edit hotkeys**.

### Rebuilding `detours.lib` (optional)

A prebuilt `third_party\detours\lib.X86\detours.lib` is included: Microsoft Detours commit `24357c6`, built with its
stock x86 `nmake` Makefile against SDK `10.0.19041` headers. To rebuild it from `third_party\detours\src`:

```bat
build_detours.bat
build_detours.bat "C:\Program Files (x86)\Windows Kits\10\Include\10.0.19041.0"
```

With no argument the default Windows SDK headers are used. Pass an SDK `Include` root to build against specific
headers instead.

## Project Layout

```text
redspace.sln, redspace.vcxproj(.filters)  MSBuild solution and DLL project (Debug/Release, Win32, C++20)
build.bat, build_detours.bat              Command-line build scripts
.github/workflows/build.yml               GitHub Actions CI & tagged Release builds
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
