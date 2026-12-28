# Crow Studio — Development & Build Guide

Day-to-day build, test, debugging, and runtime storage guide for **`e:\projects\01_FLAGSHIPS\manga-studio-native`**.  
Architecture & product specifications live in [`CLAUDE.md`](CLAUDE.md) and [`docs/README.md`](docs/README.md). Historical June 2026 v1 internal notes are preserved verbatim in [`docs/archive/DEVELOPMENT_V1_NOTES.md`](docs/archive/DEVELOPMENT_V1_NOTES.md).

---

## Toolchain & Build Presets

- **Compiler / SDK:** MSVC 2022 (`x64`, C++20, `/W4 /permissive-`), Windows SDK (Direct3D 11, DXGI, D3DCompiler, WIC, DbgHelp), Qt `6.10.3` (from `out/build/default/vcpkg_installed/x64-windows`) + `ZLIB`.
- **Presets (`CMakePresets.json`):**

| Preset | Binary Dir | Purpose |
|---|---|---|
| `quick` *(recommended)* | `out/build/quick` | Fast **Release** Ninja build reusing prebuilt `out/build/default/vcpkg_installed/x64-windows`. |
| `release` | `out/build/release` | Full Release build invoking vcpkg toolchain. |
| `default` | `out/build/default` | Full Debug build (`--selftest` safe; Qt 6.10 Debug hits a Windows `Format_Mono` cursor assert in GUI mode). |

> **Mandatory VS Env Rule:** PowerShell turns do not retain `VsDevCmd.bat` environment variables. Always build via [`scripts/build-quick.ps1`](scripts/build-quick.ps1) or [`scripts/run-native.ps1`](scripts/run-native.ps1), which locate Visual Studio 2022 (`BuildTools` or `Community`) dynamically via `vswhere.exe`. Always run Release (`quick`/`release`) for any GUI launch.

---

## Common Commands (PowerShell)

```powershell
# 1. Build Release (quick preset; pass -Jobs 2 on tight commit memory)
powershell -ExecutionPolicy Bypass -File scripts\build-quick.ps1 -Action build -Jobs 2

# 2. Run headless + GUI self-tests (`407/407` headless + `64/64` GUI; do NOT set QT_QPA_PLATFORM=offscreen)
powershell -ExecutionPolicy Bypass -File scripts\build-quick.ps1 -Action selftest

# 3. Clean stale quick CMake cache if repo paths change
powershell -ExecutionPolicy Bypass -File scripts\build-quick.ps1 -Action clean

# 4. Launch Crow Studio GUI
powershell -ExecutionPolicy Bypass -File scripts\build-quick.ps1 -Action launch

# 5. Run Crow Asset Store backend/web storefront & automated API checks
pip install -r store\requirements.txt
python store\test_store.py
python store\server.py   # serves http://127.0.0.1:8787 (auto-seeds 8 signed .crowpack bundles)

# 6. Run RTX Neural Manga Renderer sidecar (Animagine XL 4.0 + Dual ControlNet) & unit tests
python scripts\test_manga_sidecar.py
python scripts\manga_render_sidecar.py   # serves http://127.0.0.1:8788
```

### Independent Export & Visual Audits

```powershell
$qtBin = (Resolve-Path "out\build\default\vcpkg_installed\x64-windows\bin").Path
$env:PATH = "$qtBin;$env:PATH"
$exe = "out\build\quick\mangastudio_native.exe"

# Verify lossless PNG pHYs DPI, Deflate TIFF (L/RGB/CMYK), and PDF Trim/Bleed boxes externally
& $exe --export-verify-samples out\export_verify
python scripts\verify_exports.py out\export_verify

# Generate Wave 11 3D Gold Set & WARP determinism manifest
& $exe --gold-set out\wave11_audit\gold_set

# Capture UI showcase screenshots
& $exe --capture-showcase out\wave11_audit\showcase
```

### Environment Variables

| Variable | Effect |
|---|---|
| `MANGASTUDIO_LOG_CONSOLE=1` | Mirror `StudioLog` output to `stderr` in addition to the log file |
| `MANGASTUDIO_PROFILE=1` | Enable scope profiler timings |
| `MANGASTUDIO_ENABLE_CRASH_TEST=1` | Required unlock before `--crash-for-test` writes a test `.dmp` |

---

## Vendored Third-Party Targets (`third_party/` & `CMakeLists.txt`)

- **Compiled at `/W0` / `/w` (isolated from first-party `/W4 /permissive-`):** `clipper2_bundled`, `sqlite3_bundled`, `sqlitecpp_bundled`, `tinygizmo_bundled`, `meshoptimizer_bundled`, `lcms2_bundled`, `freetype_bundled`, `harfbuzz_bundled`, `Jolt` (`5.7.0`, `/MD`), `blend2d` (`0.21.3` + `asmjit`), `ozz_animation` / `ozz_base`, `simdjson_bundled`, `simdutf_bundled` (`9.3.3`), `fastgltf` (`1.0.1`), and `libmypaint_bundled`.
- **Header/Import libs:** `third_party/minipsd/include`, `third_party/tinybvh`, `third_party/onnxruntime` (`onnxruntime.lib` + `bin/*.dll` post-build copy with `CONFIGURE_DEPENDS`), `ZLIB::ZLIB`, `Qt6::Core/Gui/GuiPrivate/Widgets/PrintSupport`.
- **Modular shell, domain, CLI & test translation units (`src/app/`):** `MainWindow.cpp` / `MainWindowDocks.cpp` / `MainWindowLibraries.cpp`, `StudioSession.cpp` (`3,511` lines) / `StudioSessionCastAssist.cpp` / `StudioSession3DWorld.cpp` / `StudioSessionDrawing.cpp` (`1,739` lines), `CrowStoreClient` (`442` lines), `CrowStoreDialog` (`678` lines), `CommandPaletteDialog`, `ScriptEditorDialog` (`480` lines), `ShortcutEditorDialog`, `io/GifEncoder`, `main.cpp` (lean entry point), `CliCommands.h`, `SelfTestCore.cpp`, `SelfTestPart1b.cpp` (split `_A`/`_B`/`_C` + flattened `#303` literal for MSVC `C1060` safety), `SelfTestExtra.cpp` (`3,211` lines) / `SelfTestExtraPart2.cpp` (`2,039` lines), `SelfTestGui.cpp`, `SelfTestV7.cpp`, `SelfTestV8.cpp`, `SelfTestV9.cpp` (`435` lines), `SelfTestV10.cpp` (`184` lines), `SelfTestV11.cpp`, `SelfTestV12.cpp`, `SelfTestV13.cpp`, `ShowcaseCapture.cpp` (split `captureShowcasePart2`/`Part3`), and `CliAuditCommands.cpp`. Large test/capture TUs wrap `#pragma optimize("", off/on)` to keep MSVC frontend heap usage bounded under `-Jobs 2`.
- See [`docs/research/2026-12-25-github-repo-deep-research.md`](docs/research/2026-12-25-github-repo-deep-research.md) and [`docs/research/2026-12-27-starred-full-technical-scan.md`](docs/research/2026-12-27-starred-full-technical-scan.md) for active, queued, and rejected repos.

---

## Runtime AppData Storage Layout

```text
%AppData%\MangaStudio\MangaStudio\
  logs\
    studio-YYYY-MM-DD.log         # rotated at 5 MB (test runners inspect tail here)
  crashdumps\
    .pending-crash
    studio-<stamp>-<pid>.dmp / .log
  models\                         # 7 DirectML ONNX weights (MoveNet, DWPose, Colorizer, Real-ESRGAN, Depth-Anything-V2, Comic-Text-Detector, Anime2Sketch)
  library\                        # seeded built-in + *.user.json overrides
  projects\
    <project>\
      <project>.crow              # Primary SQLite WAL project file (meta, pages, assist_jobs, manifests)
      blobs\<sha256>.png / .glb   # Content-addressed immutable baked 3D/AI layers & imported .glb props
      studio-session.json         # v2 atomic QSaveFile session (+ *.corrupt-*.bak quarantine on invalid JSON)
      autosave.json .. autosave-4.json
      snapshots\<label>\snapshot.json
```

---

## Adding Document Fields Safely (`Schema v2`)

1. Add the field with safe defaults in `src/app/DocumentModel.h` (+ helper enums/names in `DocumentModel.cpp`).
2. Wire serialization & deserialization in `src/app/ProjectStore.cpp` preserving backward migration from `v1` without breaking existing `.crow` / JSON files.
3. Update `Panel3DManager::computeSceneHash()` if the field affects 3D LT rendering.
4. Keep mutations routed through `StudioSession::mutateWithUndo()` (respecting `beginUndoGesture()`/`endUndoGesture()`).
5. Add round-trip and undo-equivalence coverage in `src/app/SelfTestV10.cpp` (or `SelfTestV9.cpp` / `SelfTestV8.cpp` / `SelfTestV7.cpp` / `SelfTestExtra.cpp`).
