# openhourai

C++ source of `hourai.dll` (**Hourai ver. 4.15.1667**, 32-bit x86), reconstructed from the original release as clean native C++ with **zero copied bytes** from the original binary and **zero code-generation scripts**.

## Branches

| Branch | Purpose | Output |
| --- | --- | --- |
| **`master`** (this branch) | Ongoing development: bug fixes, new features, dependency upgrades, restructuring. | **Not** byte-identical to the original, and will keep diverging. |
| **[`bitperfect`](https://github.com/CryoSpacewalk/openhourai/tree/bitperfect)** | Preserved reference snapshot. Use it whenever you need to know exactly what the original did. | Bit-identical to the original `hourai.dll` (SHA256 `5D86590766FAAEBAA0EF472C43887E4D6092D235D55E323DD54E293AFC911ED6`, 386,560 bytes) when built with its pinned toolchain. |

### How `master` differs from `bitperfect`

Besides source changes, `master` no longer builds the way `bitperfect` does, so its binaries can't be compared
section-by-section with the original:

| | `bitperfect` | `master` (`hourai.vcxproj` / `CMakeLists.txt`) |
| --- | --- | --- |
| Source layout | One unity translation unit (`hourai.cpp` + `src/*.inl`) | Separate translation units under `src/<module>/` |
| Dear ImGui | `1.84 WIP` (`f99fe72c4`) with an 8-line edit | `v1.93.1`, unmodified (`imgui_demo.cpp` not vendored) |
| Toolchain | Pinned: MSVC `14.39`, Windows SDK `10.0.22621.0` | Whatever VS 2022 `v143` toolset and Windows 10 SDK are installed |
| Build driver | Hand-written `cl`/`link` calls in `build.bat` | MSBuild (`build.bat` → `hourai.vcxproj`) or CMake |
| Buffer security checks | Off (`/GS-`) | On (`/GS`, plus `/sdl`) |
| RTTI | Off (`/GR-`) | On (compiler default) |
| Image base | Fixed (`/BASE:0x10000000`) | Linker default (ASLR, `/DYNAMICBASE`) |
| Linker map | `out\h.map` | Not generated |
| Debug info | None | Embedded `/Z7` objects and a `.pdb` (`/DEBUG`) |
| PE timestamp | Pinned to the original's value | Real link time |
| Shared | `/O2 /Oy- /MD /GL /LTCG /EHsc`, C++20, Unicode | Same in Release, plus `/OPT:REF /OPT:ICF` (MSBuild also adds `/Gy /Oi`) |

> **Note:** If you are tracing a behavioural difference back to the original, first rule out these settings (most often
> `/GS`, `/sdl` and RTTI) before suspecting the source.

## Supported BYOND Version

- **BYOND 516.1667 or newer**: 32-bit x86 `dreamseeker.exe` + `byondcore.dll`, Direct3D 9 renderer.
- On injection, `InitThread` (`src/dllmain.cpp`) requires both that `FindOffsets()` succeeds and that
  `ByondLib::GetByondBuild()` returns **`>= 1667`** (`0x683`). Otherwise it logs the build and shows
  `"Offsets invalid for your build, use 1667 or newer"`.
- Compatibility with later BYOND builds depends on:
  1. All **11 lookups** in `FindOffsets()` (`src/byond/offsets.cpp`) succeeding: byte-signature scans of
     `byondcore.dll` / `dreamseeker.exe` plus the exported functions listed below.
  2. BYOND's internal struct layouts staying compatible. They are checked with `static_assert` in
     `src/byond/byond_types.h` (`ByondDisplayRec` size `0xd8`, `ByondWorld`, `ByondTypeRec`, `ByondGameObj`,
     `ByondClientView`, `ByondClickParams`, `ClickRec`).
  3. These mangled C++ exports of `byondcore.dll` staying unchanged: `ByondLib::GetByondVersion`/`GetByondBuild`,
     `DungClient::IsByondMember`, `DungClient::GetCidName`, `DungClient::GenMouse{Move,Over,Down,Up}Command`,
     `DungClient::GenClickCommand`, `DSStat::GetDefaultStatCid` and `md5`.
- The in-menu Help text lists the SS13 codebases the original author tested: Colonial Marines, Monkeystation and Aurora.

## Building

### Requirements

- Visual Studio 2022 or its Build Tools, with the **x86 C++ toolset (`v143`)**, MSBuild and a Windows 10/11 SDK.
  Any recent version works.
- Optional: CMake 3.20+ (for `CMakeLists.txt` / `CMakePresets.json`).

The target is 32-bit only. Both build definitions refuse or ignore x64.

### MSBuild via `build.bat` (recommended)

```bat
build.bat                  rem incremental Release|Win32 build -> out\Release\hourai.dll
build.bat Debug            rem incremental Debug|Win32 build   -> out\Debug\hourai.dll
build.bat Release rebuild  rem full rebuild
build.bat Debug clean      rem remove intermediates and output for that configuration
build.bat clean            rem same as "Release clean"
```

`build.bat` finds `MSBuild.exe` through `vswhere.exe`, then falls back to the standard VS 2022 install folders. If
neither works, set `MSBUILD` to the full path of `MSBuild.exe`. It builds `hourai.vcxproj` with parallel compilation
(`/m`). You can also open `hourai.sln` in Visual Studio 2022.

| Path | Contents |
| --- | --- |
| `out\<Config>\` | `hourai.dll`, `hourai.pdb`, import library |
| `build\obj\<Config>\` | MSBuild intermediates |

### CMake (optional)

```bat
cmake --preset vs2022-x86
cmake --build --preset release
cmake --build --preset debug
```

CMake generates into `build\cmake\` and writes the DLL to the same `out\<Config>\` folders.

> **Warning:** `hourai.vcxproj` (with `hourai.vcxproj.filters`) and `CMakeLists.txt` each list the source files and
> compiler flags separately. When you add, remove or rename a file or change a flag, update both.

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
hourai.sln, hourai.vcxproj(.filters)   MSBuild project (Debug/Release, Win32, C++20)
CMakeLists.txt, CMakePresets.json      Equivalent CMake build
build.bat, build_detours.bat           Command-line build scripts
src/
  dllmain.cpp      DLL entry point, InitThread (offset/build check) and UiThread bootstrap
  hourai.rc        Version resource
  byond/           BYOND / DreamSeeker interop
    byond_types.h    Runtime structs, layout checked with static_assert
    offsets.{h,cpp}  Module handles, signature scans, exports, object/type lookup
    wrapper.{h,cpp}  Wrapper object model over BYOND records
  core/            Infrastructure
    scan.{h,cpp}     Byte-pattern scanner (PatternScan)
    config.{h,cpp}   INI config load/save and migration
    console.{h,cpp}  ImGui log console
    hotkeys.{h,cpp}  Hotkey persistence, editor and dispatch
    timers.{h,cpp}   Rolling-average timers for the menu's debug readout
  features/
    state.{h,cpp}    Shared toggles, world caches, fullbright/sight helpers, CID tables
    aimbot.{h,cpp}   Safeguard checks, click redirection, per-frame world pass
  hooks/
    hooks.{h,cpp}    Detours hooks on BYOND / DreamSeeker functions
  ui/
    overlay.{h,cpp}  Kiero D3D9 Present/Reset hooks, Win32 input, ImGui lifecycle and theme
    menu.{h,cpp}     Main menu, mobs/friends panel, help dialog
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

`cozette_font.inc` is generated from the upstream CozetteVector release: `pyftsubset` to Dear ImGui's Cyrillic glyph
ranges, then ImGui's `binary_to_compressed_c -base85`. The file header records the exact commands and the upstream
file's SHA256, so you can regenerate and verify it.
