# Crow Studio (`manga-studio-native`)

Native Windows-first **C++20 / Qt 6.10.3 / Direct3D 11 + Local DirectML AI** manga & webtoon construction workstation (**v13.0**).

> **Authoritative Spec & Roadmap:** Read [`CLAUDE.md`](CLAUDE.md) for the single source of truth across product scope, 3D VRM → 2D Manga LT shaders, layer compositing, BYOK/local AI contracts, and wave status. See [`docs/README.md`](docs/README.md) for the full documentation map.

---

## Core Architecture

- **Non-Destructive 3D VRM → 2D Manga LT (`src/render3d/`):** Direct3D 11 hardware pipeline (+ bit-identical WARP software fallback) rendering VRM 0.0 & 1.0 avatars with `NormalizedBoneRig`, `fastgltf` SIMD parsing, `ozz-animation` IK/look-at, `JoltPhysics 5.7` hair/cloth simulation, `tinybvh` raytracing/RTAO, `meshoptimizer` Loop subdivision, Dual Quaternion Skinning, FXAA 3.11, `lilToon` tinted/pure-`#000` Anime NPR v5/v6 shaders, Character Forge v6.0 (`AnimeCharacterBuilder`, `MeshSculptKernel`, live sculpting, 52-channel ARKit FACS, VRM 1.0 export), 6 architectural 3D stage sets, external `.glb`/`.gltf` prop sockets + inspector, and separated ink / halftone tone / backdrop / depth speedline passes (`Live` ↔ `Baked` + Blue Pencil draft mode).
- **Local DirectML GPU AI (`src/ai/`):** 7-model ONNX Runtime DirectML suite (`MoveNet Thunder`, `DWPose 133-pt` body/30-finger/68-face, `MangaColorizationV2`, `Real-ESRGAN 4×`, `Depth-Anything-V2`, `Comic-Text-Detector`, `Anime2Sketch`), Reverse-Studio Importer 2.0 (RT-DETR + BFS narration detection, orientation auto-detect, border-preserving bubble cleaning, `MangaOcrEngine` Ollama VLM / Python sidecar), WinHTTP hardened client (with Winsock `WSAPoll` fast loopback probing), Windows DPAPI `ByokKeyStore`, fully async non-blocking `LocalAiDock` & `ModelManagerDialog`, and local `Ollama`/`ComfyUI`/`sd.cpp`/Gradio (`Hunyuan3D`/`TRELLIS`) adapters behind the 18-state `AssistGatewayClient`.
- **Print-True 2D Page Studio & Exporters (`src/app/`):** Physical-unit `PageSpec` geometry (`mm` & `1/1200`-inch), shared `PageRenderer` compositor (12 blend modes, layer groups, opacity, masks, clipping, slanted/polygonal panels with draggable corners & borderless `Tachikiri`/full-bleed support, expressive balloons/SFX), **direct on-canvas inline balloon lettering** (double-click / `Text` tool), **free-angle Panel Knife (`K`)** with physical aspect-corrected polygon clipping & Shift 15° snap, **5-mode interactive Symmetry Ruler** (Vertical/Horizontal/Quad/Radial 6/8), `Blend2D` AVX2 JIT vector canvas, `libmypaint` natural media (6 presets + `.myb`), `Clipper2` intersection vector eraser, HarfBuzz/FreeType vertical Japanese `jlreq` typography, LittleCMS 2 ICC/CMYK soft-proof & gamut warnings, per-page delta undo, `.crow` SQLite WAL storage + content-addressed SHA-256 `blobs/`, `TiffWriter`, `PngMetadata` (`pHYs` DPI), lossless multi-page `QPdfWriter` + `PdfPageBoxPatch` (`/TrimBox`, `/BleedBox`, `/Direction /R2L`), layered PSD read/write (`minipsd`), fixed-layout EPUB 3, Booth.pm ZIP, **universal `.cbz` Comic Archive (`ComicInfo.xml`)**, signed `.crowpack`, streaming Webtoon slicer, **2.5D Animatic Timeline 2.0** (pure-C++ animated GIF89a + FFmpeg MP4 + per-clip easing/zoom/FPS/resolution), and Clean-Room / 7-platform compliance preflight.
- **Standalone Dark Studio Shell:** Docked pages, cast, materials, story, inspector, layers, brushes (**Swap Ink/Paper `Shift+X` + Custom Color picker**), 3D stage, AI studio, snapshots, history, export queue, navigator minimap, floating reference board, **Crow Asset Store (`Ctrl+Alt+S`, native 3-tab Browse/Publish/Installed dialog backed by the self-hostable `store/` FastAPI + SQLite WAL marketplace & dark web storefront with 8 signed `.crowpack` starter bundles)**, **Chapter Script & Lettering Editor (`Ctrl+Alt+L`)**, **Canvas Transform HUD** (`View: 0°` pill, `Alt+Left/Right` rotate, `H`/`V` flip), **Command Palette (`Ctrl+K`)**, **Keyboard Shortcuts Editor**, **Workspace Presets** (`full`/`inking`/`staging3d`/`storyboard`), **Recent Projects MRU**, **Storyboard Wall 2.0** (SHA-1 thumbnail cache, drag-and-drop reorder, Delete Page, live stats), and live Preferences dialog (`Edit -> Preferences...`).
- **3D-Exact Face Detailer, Surgical AI Director, Cast Reference Sheet & Script Director (v13.0):** Zero-extra-VRAM per-character **3D-Exact Face Detailer** (`Panel3DManager::projectCharacterHeadBoxes()` + `LocalDiffusionBridge::buildFaceDetailerTargetsForPanel()` + shared `StableDiffusionXLControlNetImg2ImgPipeline` in `scripts/manga_render_sidecar.py` with scheduled `add_noise` latent injection, cosine-feathered elliptical blending, and SDXL-bucket-matched projection fixing tight multi-character faces like `P1.4`/`P3.3`/`P5.3`), **Surgical Per-Panel AI Director & Re-Roll Workspace** (`aiRenderSeed`, `aiPromptOverride`, `aiEnableFaceDetailer`, `aiEnableRegionalAttention` persisted on `PanelScene3D` + `LocalAiDock` controls), **Visual Bible `3×3` Cast Reference Sheet Generator** (`MangaWorldEngine::generateCastReferenceSheetDoc()` + `--generate-cast-sheet <outDir> [stylePreset]`), and **Structured Manga Script-to-One-Shot Director** (`[SCENE:]`, `INT.`/`EXT.`, `SPEAKER (emotion):`, `NARRATOR:`, `SFX:`, `[SILENT]`, 2-char staging, backward-compatible with plain prose).
- **Full One-Shot Manga Engine (v12.0):** True multi-page **Kishōtenketsu one-shot synthesis** (`MangaWorldEngine::generateOneShotManga()`, flagship 6-page **`THE VERMILION WATCH`** with 23 panels across 6 distinct layouts incl. slanted action cuts, silent `ma` beats, hero/finale splashes, 5 balloon shapes, and custom script mode), locked **Visual Bible `styleAnchors`** prompts (`0/1/2`-char left/right ordering + all 6 architectural sets), **shot-adaptive Dual ControlNet tuning** (`closeup`/`wide`/`action`/`medium` scales & `depth_end`/`canny_end`), **2-chunk 154-token zero-truncation SDXL CLIP encoding** with native **Flash/SDPA attention** + CPU-offloaded tiled VAE decode (`~10.5s`/panel on RTX 4070!), AI layer ordering strictly below vector `Effects`/`Drawing` (keeping double-stroked ambient/slash/burst SFX crisp on top), 1-click **"Render Full One-Shot (All Pages)"** (`LocalAiDock`), and `--render-oneshot <outDir> [stylePreset] [pages] [storyOrScriptPath]` exporting `page_01..NN.png`, `oneshot_overview.png`, `oneshot.pdf`, `oneshot.cbz`, interactive `reader.html`, `oneshot_manifest.json`, and an editable Crow Studio project.
- **Elite Neural Manga Engine & Pro Lettering (v11.0):** Built-in RTX neural manga sidecar (`scripts/manga_render_sidecar.py` on `:8788`, **Animagine XL 4.0 + `sdxl-vae-fp16-fix` + Depth/Canny `-small` fp16 ControlNets** with automatic VRAM offload guard), 1-click **"Render Elite Manga Page (All Panels)"** (`LocalAiDock` + `--render-elite-page <outDir> [stylePreset]` CLI), SDXL aspect-bucket snapping, Danbooru panel prompt synthesis, **4 style presets** (`Shonen Jump B&W`, `Seinen Gritty Ink`, `Webtoon Full Color`, `Cinematic Anime`), bundled **SIL OFL manga lettering fonts** (`assets/fonts/ComicNeue-Bold.ttf` + `Bangers-Regular.ttf`), real `"Dialogue oval"` ellipse rendering with exact `QTextLayout` auto-fit measurement, clamped tails, and unified B&W starter Page 1.
- **Print-Grade Manga Quality & Artist Overrides (v10.0):** Fine starter halftone settings (`screentonePitchPx = 3.2`, `screentoneDensity = 0.65`, `betaNuriThreshold = 0.24`), crisp published B&W manga ink SFX (`#ffffff` knockout + `#111111` ink + kinetic speed-streaks), `ChapterGenerationSpec::castVrmOverrides` for real artist-sculpted `.vrm` avatars, and ComfyUI `/object_info` auto-discovery chaining Depth + OpenPose + Lineart ControlNets.

---

## Repository Layout

| Path | Role |
|---|---|
| `CLAUDE.md` | Single authoritative Master Plan v3.0 (kept SHA-256 synced with `plans/crow-studio/CLAUDE.md`) |
| `README.md` / `DEVELOPMENT.md` | Entry overview and day-to-day build, storage, and test workflow |
| `CMakeLists.txt` / `CMakePresets.json` / `vcpkg.json` | C++20 / Qt 6.10.3 build definition (`CROW_STUDIO_SOURCES`, `default` / `release` / `quick`) |
| `src/app/` | Lean `main.cpp`, modular shell/domain/CLI/test TUs (`MainWindow.cpp`, `MainWindowDocks.cpp`, `MainWindowLibraries.cpp`, `StudioSession.cpp`, `StudioSessionCastAssist.cpp`, `StudioSession3DWorld.cpp`, `StudioSessionDrawing.cpp`, `CrowStoreClient`, `CrowStoreDialog`, `CommandPaletteDialog`, `ScriptEditorDialog`, `ShortcutEditorDialog`, `StoryboardWallWidget`, `AnimaticDialog`, `io/GifEncoder`, `io/BookPublisher` (EPUB 3 / Booth / CBZ), `CliCommands.h`, `SelfTestCore.cpp`, `SelfTestPart1b.cpp`, `SelfTestExtra.cpp`, `SelfTestExtraPart2.cpp`, `SelfTestGui.cpp`, `SelfTestV7.cpp`, `SelfTestV8.cpp`, `SelfTestV9.cpp`, `SelfTestV10.cpp`, `SelfTestV11.cpp`, `SelfTestV12.cpp`, `SelfTestV13.cpp`, `ShowcaseCapture.cpp`, `CliAuditCommands.cpp`), Qt workstation shell, document/session/undo engine, `Blend2D`/`libmypaint`/`HarfBuzz`/`LittleCMS` engines, `.crow` SQLite WAL store, PDF/TIFF/PNG/PSD/EPUB/Booth/CBZ/Webtoon/GIF89a exporters |
| `store/` | Self-hostable **Crow Asset Store** backend (`server.py`, FastAPI + SQLite WAL, PBKDF2/HMAC auth, `.crowpack` SHA-256 verification), `seed_packs.py` (8 signed starter bundles + byte-identical digest helpers), zero-build dark web storefront (`web/index.html`), `Dockerfile`, `requirements.txt`, and `test_store.py` |
| `assets/fonts/` | Bundled SIL OFL comic/manga lettering fonts (`ComicNeue-Bold.ttf`, `Bangers-Regular.ttf`, `OFL.txt`) embedded via Qt `font_resources` |
| `src/render3d/` | D3D11/WARP LT shader pipeline, Character Forge v6.0, VRM/VRMA/GLB loaders (`fastgltf`), `ozz-animation` IK, `JoltPhysics` hair/cloth, `tinybvh` raytracer, `VectorLineArtExtractor`, `tinygizmo`, `QRhiWidget` viewport, WIC PNG/JPEG codec |
| `src/ai/` | 7-model ONNX Runtime DirectML engine, Kalido 133-pt pose solver, `PoseSidecar`, `MangaOcrEngine`, Importer 2.0, `MangaWorldEngine`, `MangaVisualCritic`, DPAPI `ByokKeyStore`, WinHTTP client, local LLM/diffusion/3D-prop gateways |
| `third_party/` | 15 vendored third-party libs: `clipper2`, `SQLiteCpp` (+ `sqlite3`), `tinygizmo`, `minipsd`, `onnxruntime`, `lcms2`, `freetype` (+ `freetype_config`), `harfbuzz`, `meshoptimizer`, `joltphysics`, `blend2d`, `ozz-animation`, `fastgltf` (+ `simdjson` + `simdutf`), `tinybvh`, `libmypaint` (+ `libmypaint_config`) |
| `library/` / `assets/` | Built-in JSON panel/balloon/tone/SFX/text/cast assets and brand icon resources |
| `scripts/` | `build-quick.ps1`, `run-native.ps1`, `bootstrap-vcpkg.ps1`, `verify_exports.py`, `hunyuan3d_server.py`, `pose_sidecar.py`, `manga_ocr_sidecar.py`, and archived v1 batch files in `scripts/legacy/` |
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
| `--selftest` | Run headless unit, benchmark, SQLite, ONNX, WARP & export verification suite (`407/407`) |
| `--selftest-gui` | Run Qt Widgets GUI self-test suite (`64/64`) |
| `--generate-cast-sheet <outDir> [stylePreset]` | Render a 1-page `3×3` Visual Bible turnaround & expression sheet (`cast_reference_sheet.png` + `cast_sheet_manifest.json`) via RTX neural sidecar |
| `--render-oneshot <outDir> [stylePreset] [pages] [storyOrScriptPath]` | Generate & render a complete 4–6 page Kishōtenketsu one-shot manga (`vermilion_watch` or custom script) via RTX neural sidecar, exporting `page_01..NN.png`, `oneshot_overview.png`, `oneshot.pdf`, `oneshot.cbz`, `reader.html`, `oneshot_manifest.json`, and editable project |
| `--render-elite-page <outDir> [stylePreset]` | Render full Page 1 via the RTX neural manga sidecar (`Shonen Jump B&W`, `Seinen Gritty Ink`, `Webtoon Full Color`, `Cinematic Anime`) and write `before_page.png`, `after_page.png`, and `before_after.png` |
| `--gold-set <outDir>` | Generate 3D pose, expression, prop socket, Dutch-roll, and SRS gold sheets + WARP hashes |
| `--export-verify-samples <outDir>` | Export PNG/TIFF/PDF samples for independent verification via `python scripts\verify_exports.py <outDir>` |
| `--render-vrm-demo <vrmPath> <outDir>` | Render LT/Compositor sample strips on a local `.vrm` model |
| `--audit-vrm-dir <vrmDir> <outPng>` | Batch-audit `.vrm` avatars into a contact sheet |
| `--capture-showcase <outDir> [vrmPath]` | Capture full workstation & exporter showcase screenshots (30 PNGs) |
| `--crash-for-test` | Trigger deliberate test crash after 2 s when `MANGASTUDIO_ENABLE_CRASH_TEST=1` |

See [`DEVELOPMENT.md`](DEVELOPMENT.md) for CMake presets, environment variables, runtime `%AppData%` layout, and library seeding details.
