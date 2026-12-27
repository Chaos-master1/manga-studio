# Crow Studio (`manga-studio-native`)

Native Windows-first **C++20 / Qt 6.10.3 / Direct3D 11 + Local DirectML AI** manga & webtoon construction workstation.

> **Authoritative Spec & Roadmap:** Read [`CLAUDE.md`](CLAUDE.md) for the single source of truth across product scope, 3D VRM → 2D Manga LT shaders, layer compositing, BYOK/local AI contracts, and wave status. See [`docs/README.md`](docs/README.md) for the full documentation map.

---

## Core Architecture

- **Non-Destructive 3D VRM → 2D Manga LT (`src/render3d/`):** Direct3D 11 hardware pipeline (+ bit-identical WARP software fallback) rendering VRM 0.0 & 1.0 avatars with `NormalizedBoneRig`, skeletal skinning, multi-morph expressions, Verlet `SpringBone` hair/cloth physics, multi-prop socket attachment, and separated ink / halftone tone / backdrop / depth speedline passes (`Live` ↔ `Baked` + Blue Pencil draft mode).
- **Local DirectML GPU AI (`src/ai/`):** ONNX Runtime DirectML inference (`MoveNet Thunder` Photo-to-3D-Pose, `MangaColorizationV2`, `Real-ESRGAN 4×`), WinHTTP local client, and local `Ollama`/`ComfyUI`/`sd.cpp` adapters behind `AssistGatewayClient`.
- **Print-True 2D Page Studio & Exporters (`src/app/`):** Physical-unit `PageSpec` geometry (`mm` & `1/1200`-inch), shared `PageRenderer` compositor (12 blend modes, layer groups, opacity, masks, clipping), `Clipper2` intersection vector eraser, COW-safe gesture undo, `.crow` SQLite WAL storage + content-addressed SHA-256 `blobs/`, `TiffWriter`, `PngMetadata` (`pHYs` DPI), lossless multi-page `QPdfWriter` + `PdfPageBoxPatch` (`/TrimBox`, `/BleedBox`, `/Direction /R2L`), streaming Webtoon slicer, and Clean-Room / Platform compliance preflight.
- **Standalone Dark Studio Shell:** Docked pages, cast, materials, story, inspector, layers, brushes, 3D stage, AI studio, snapshots, history, export queue, navigator minimap, and floating reference board.

---

## Repository Layout

| Path | Role |
|---|---|
| `CLAUDE.md` | Single authoritative Master Plan v3.0 (kept SHA-256 synced with `plans/crow-studio/CLAUDE.md`) |
| `README.md` / `DEVELOPMENT.md` | Entry overview and day-to-day build, storage, and test workflow |
| `CMakeLists.txt` / `CMakePresets.json` / `vcpkg.json` | C++20 / Qt 6.10.3 build definition (`default` Debug, `release`, `quick`) |
| `src/app/` | Qt workstation shell, document/session/undo engine, layer renderer, `.crow` SQLite WAL store, PDF/TIFF/PNG/PSD/Webtoon exporters |
| `src/render3d/` | D3D11/WARP LT shader pipeline, VRM/VRMA/GLB loaders, pose & Verlet SpringBone solver, `tinygizmo`, `QRhiWidget` viewport, WIC PNG/JPEG codec |
| `src/ai/` | ONNX Runtime DirectML engine, Kalido pose solver, WinHTTP client, local LLM/diffusion bridges |
| `third_party/` | Vendored static targets: `clipper2`, `SQLiteCpp` (+ `sqlite3`), `tinygizmo`, `minipsd`, `onnxruntime` |
| `library/` / `assets/` | Built-in JSON panel/balloon/tone/SFX/text/cast assets and brand icon resources |
| `scripts/` | `build-quick.ps1`, `run-native.ps1`, `bootstrap-vcpkg.ps1`, `verify_exports.py`, and archived v1 batch files in `scripts/legacy/` |
| `docs/` | `superpowers/specs/` (Waves 10–13 spec), `superpowers/plans/` (wave plans), `research/` (deep GitHub & ONNX catalog), and `archive/` (superseded v1 docs) |

---

## Quick Build & Verification (Windows PowerShell)

```powershell
# Fast Release build using prebuilt vcpkg Qt 6.10.3 (auto-discovers VS 2022 via vswhere)
powershell -ExecutionPolicy Bypass -File scripts\build-quick.ps1 -Action build

# Run headless + GUI self-tests
powershell -ExecutionPolicy Bypass -File scripts\build-quick.ps1 -Action selftest

# Launch GUI workstation
powershell -ExecutionPolicy Bypass -File scripts\build-quick.ps1 -Action launch
```

### Additional CLI Audit Modes (`mangastudio_native.exe`)

| Flag | Purpose |
|---|---|
| `--selftest` | Run headless unit, benchmark, SQLite, ONNX, WARP & export verification suite |
| `--selftest-gui` | Run Qt Widgets GUI self-test suite |
| `--gold-set <outDir>` | Generate 3D pose, expression, prop socket, Dutch-roll, and SRS gold sheets + WARP hashes |
| `--export-verify-samples <outDir>` | Export PNG/TIFF/PDF samples for independent verification via `python scripts\verify_exports.py <outDir>` |
| `--render-vrm-demo <vrmPath> <outDir>` | Render LT/Compositor sample strips on a local `.vrm` model |
| `--audit-vrm-dir <vrmDir> <outPng>` | Batch-audit `.vrm` avatars into a contact sheet |
| `--capture-showcase <outDir> [vrmPath]` | Capture full workstation & exporter showcase screenshots |
| `--crash-for-test` | Trigger deliberate test crash after 2 s when `MANGASTUDIO_ENABLE_CRASH_TEST=1` |

See [`DEVELOPMENT.md`](DEVELOPMENT.md) for CMake presets, environment variables, runtime `%AppData%` layout, and library seeding details.
