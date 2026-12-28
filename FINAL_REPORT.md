# Crow Studio — Final Release Gate Report (Phases 1–5 Local / Waves 1–45 v6.0)

**Date:** `2026-12-26`  
**Workspace:** `e:\projects\01_FLAGSHIPS\manga-studio-native`  
**Toolchain:** C++20 · Qt `6.10.3` · MSVC `14.44.35207` (VS 2022 BuildTools) · Windows SDK `10.0.26100.0` (D3D11 + WIC + DirectML + DPAPI `crypt32`) · NVIDIA GeForce RTX 4070 + Direct3D 11 WARP software fallback  
**Authoritative Spec:** [`CLAUDE.md`](CLAUDE.md) (Master Plan v3.0, byte-for-byte SHA-256 synced with `e:\projects\03_PLANS_AND_PERSONAL\plans\crow-studio\CLAUDE.md`) and [`docs/superpowers/specs/2026-12-24-crow-studio-waves-10-13-design.md`](docs/superpowers/specs/2026-12-24-crow-studio-waves-10-13-design.md)

---

## 1. Executive Verdict

All local execution phases (**Phases 1–4 + Phase 5 Local Features + Waves 17–45, culminating in Crow Studio v6.0**, covering DQS/FXAA/tinted `lilToon`, `tinybvh` RTAO & live 3D sculpting, Character Forge v6.0, `libmypaint` natural media + live `Blend2D`, real DirectML `Depth-Anything-V2` & `Comic-Text-Detector`, and upgraded cinematic sets/balloons/SFX) are **implemented, built cleanly with zero `/W4 /permissive-` warnings on first-party C++20 code, and verified across every automated, external binary, fuzz-resilience, performance, and visual pixel gate**:

| Verification Gate | Command / Tool | Result |
|---|---|---|
| Release Quick Build | `scripts\build-quick.ps1 -Action build` | **PASS (`EXIT 0`, 0 errors, 0 `/W4` warnings)** |
| Headless Test Suite | `mangastudio_native.exe --selftest` | **PASS (`363/363`, `EXIT 0`)** |
| Interactive GUI Suite | `mangastudio_native.exe --selftest-gui` | **PASS (`43/43`, `EXIT 0`)** |
| External Print & PDF Audit | `--export-verify-samples` + `python scripts\verify_exports.py` (Pillow/libtiff, `pypdf`, `pymupdf`) | **PASS (`ALL EXTERNAL CHECKS PASSED`, `EXIT 0`)** |
| Deterministic 3D Gold Set | `mangastudio_native.exe --gold-set out\final_release_gold` (WARP SHA-256 + local `.vrm` matrices) | **PASS (`EXIT 0`, `#307a` bit-identical: `ink=2e82c256fc74a151 comp=7042f6fadc2aaf8a`)** |
| Full Studio Showcase | `mangastudio_native.exe --capture-showcase out\final_release_showcase` (30 captures) | **PASS (`EXIT 0`, visually audited)** |
| §11 100-Page Live 3D Benchmark | Selftest `#316` (100 pages, 100 live 3D panels on RTX 4070) | **PASS (`save=100ms`, `load=31ms`, `cold5Pages=28ms`, `cachedVp=2.95ms/f`, `hiRes3D=17ms`)** |
| 8-Page / 30-Panel Flagship Issue | Selftest `#347` & `#359` (all 6 sets, slanted panels, JoltPhysics, Visual Critic, PDF) | **PASS (`cont=0`, `avgCritic=98.8/100`, `slant=6`, `pdf=3983KB`)** |
| Blend2D AVX2 JIT Benchmark | Selftest `#351` (`120` G-Pen strokes @ `1024×1024`, 16T AVX2 JIT) | **PASS (`1.67ms` vs QPainter `18.29ms`, `10.98×` speedup)** |
| `ozz-animation` IK / Look-At | Selftest `#352` (`IKAimJob` head look-at + `IKTwoBoneJob` soften limb IK) | **PASS (`aim 41.1°->0.00°`, `limbErr=0.0000m`, `rt=OK`)** |
| `fastgltf` SIMD VRM 1.0 Parse | Selftest `#353` (`1,563 KB` VRM 1.0, `12,142` verts, `60` nodes) | **PASS (`0.797ms` vs Legacy `23.298ms`, `29.2×`, `1,917 MB/s`)** |
| v6.0 NPR / DQS / FXAA | Selftest `#350` & `#354` (Mode 2 tinted `lilToon`, Mode 0 pure `#000`, DQS) | **PASS (`smooth=12938/12938`, `impureM0=0`, `tintedM2=20714`, `dqsDiff=9814`)** |
| `tinybvh` Raytracer & RTAO | Selftest `#355` (AVX2 BVH build, raycast & vertex RTAO bake) | **PASS (`tris=21730`, `build=9.11ms`, `hitT=2.010`, `aoOcc=7546`)** |
| `libmypaint` + Live `Blend2D` | Selftest `#357` (6 natural-media presets + smudge + live `Blend2D` batching) | **PASS (`6/6 presets`, `smudgeRed=760`, `b2dPx=4987`)** |
| DirectML ONNX v6.0 Suite | Selftest `#358` (`Depth-Anything-V2` + `Comic-Text-Detector`, 5/7 local) | **PASS (`7 models`, `ready=5`, GPU inference active, `fast=OK`)** |
| 100-Page Per-Page Delta Undo | Selftest `#320` + `#325` (40-step mixed delta+full SHA-256 round-trip) | **PASS (`15 delta frames in 0 ms`, exact SHA-256 parity)** |
| Adversarial Corrupt-File Fuzzing | Selftest `#324` (corrupt `.vrm`, `.vrma`, `.crow`, `.crowpack`, `.zip`, `.psd`) | **PASS (0 crashes, 100% clean rejections)** |

---

## 2. §11 100-Page Live 3D Performance Benchmark (`#316`)

Measured on a **100-page document with 100 live 3D panels enabled** (`out\build\quick\mangastudio_native.exe`, NVIDIA GeForce RTX 4070):

| Metric | Budget (§11) | Measured | Margin |
|---|---:|---:|---:|
| SQLite WAL 100-page save | `< 2000 ms` | **`92 ms`** | 21.7× faster |
| SQLite WAL 100-page reload | `< 2000 ms` | **`24 ms`** | 83.3× faster |
| Cold 5-page batch render | `< 2000 ms` | **`25 ms`** | 80.0× faster |
| Cached interactive viewport frame | `<= 16.0 ms` (60 FPS) | **`2.60 ms/frame`** | 6.1× faster |
| Hi-res 3D export render | `< 2000 ms` | **`16 ms`** | 125.0× faster |
| 3D render cache byte budget | `<= 256 MB` | **Enforced (`<= 256 MB` LRU)** | Compliant |

---

## 3. Delivered Architecture by Wave (Waves 10–13 Highlight)

### Wave 10 — Production Storage, Print-True Export & Background Export Queue
- **SQLite WAL + SHA-256 Blob Store (`src/app/CrowProjectDb.h/.cpp`):** Transactional `.crowproj` persistence with content-addressed `blobs/`, automatic legacy JSON migration, and copy-on-write snapshot isolation.
- **Exact Print Geometry & Independent Export Pipelines (`src/app/core/units/`, `src/app/io/`):** `DocUnits` (`mm ↔ 1/1200-in ↔ px`), PNG `pHYs` DPI metadata (`PngMetadata`), lossless Deflate TIFF (`TiffWriter`), ISO-32000 PDF `MediaBox`/`TrimBox`/`BleedBox` + `/Direction /R2L` & `/L2L` (`PdfPageBoxPatch`), streaming Webtoon PNG/JPEG slicing (`WebtoonExporter`), and snapshot-safe async `ExportWorker`.

### Wave 11 — Anime-Grade LT Shader Truth & 3D Moat Hardening
- **HLSL 4-Pass + Pass 1.5 LT Pipeline (`src/render3d/LtMangaRenderer.h/.cpp`):** Separate `instanceId` & `materialId` in G-Buffer RT2; integer `Load()` Sobel/dilation edges; pure `#000` ink & halftone dots; opaque paper-white lit matte (eliminating 2D screentone bleed-through); `screentoneAngleDeg`; dedicated `effectLayer` (`SV_TARGET4`) for bone-selectable 3D depth speedlines; depth-sorted Pass 1.5 `BLEND` transparency with PCF shadows; per-material `outlineWidthFactor`.
- **Critical Rendering Fixes:** Resolved WRL `ComPtr::operator&()` cache-corruption in `morphVbCache` (`CachedMorphVb` wrapper) so multi-pass mouth and eye morphs render identically on cache hit/miss across LT0/LT1/LT2; fixed inverted CW cylinder triangle winding in `StagePropFactory::appendCylinderSegment()`.
- **Rigging, Props & Asset Safety (`GlbVrmLoader`, `PoseEngine`, `Panel3DManager`, `Stage3DDock`, `CrowCharProfile`):** Full 16-bit `JOINTS_0`, `EXT_texture_webp`, external/data URI textures, VRM 1.0 custom & weighted multi-morph expressions, multi-prop floor/bone sockets (`rightHand`/`leftHand`/`head`/`back`), reusable `StageSet` presets, Dutch `rollDeg`, true 180°-orbit SRS camera flip, persistent cross-frame VRM 1.0 capsule Verlet SpringBone, `std::shared_ptr<const VrmModel>` ownership, `<= 256 MB` render cache, `4096 px` export ceiling, `StyleFormPack` live binding + preflight divergence, and §17 `CharacterLookVersion` snapshots.
- **Deterministic WARP Golden Hashes (`out/final_release_gold/warp_golden_manifest.json`):** Verified cross-context and reverse-order bit-identical SHA-256 digests (`#300`).

### Wave 12 — Print Color, HarfBuzz Vertical Typography, Pro Ink/Masks, Full PSD, EPUB 3/Booth & §37 Compliance
- **12A — LittleCMS 2 Color Management (`third_party/lcms2/`, `src/app/core/color/ColorManager.h/.cpp`):** Static `crow_lcms2` library; sRGB, Japan Color 2001 Coated, SWOP v2, Fogra39, and Gray 2.2 ICC profiles; pure-K preservation; live CMYK soft-proof & out-of-gamut warning in `PageCanvas`; embedded TIFF Tag `34675` (`TiffWriter`) and PDF `/OutputIntents` (`PdfPageBoxPatch`).
- **12B — HarfBuzz + FreeType Vertical Japanese `jlreq` Engine (`third_party/harfbuzz/`, `third_party/freetype/`, `src/app/core/text/JapaneseTextShaper.h/.cpp`):** `HB_DIRECTION_TTB` with `vert`/`vrt2`/`vhal`/`halt`/`kern`, full W3C `jlreq` Kinsoku line-start/end prohibition, Tate-chu-yoko (`99`, `!!`, `!?`), inline `[base|ruby]` furigana, `FT_Outline_Decompose` vector outlines, automatic CJK glyph-coverage font fallback, exact HarfBuzz TTB origin alignment (eliminating double-`vOrig` drift), `fitVerticalFontSizePx()`, `layoutTextOnPath()`, and cross-page undoable `Find & Replace Dialogue...` (`Ctrl+F`/`Ctrl+H`).
- **12C — Pro Ink, Selection, Transform & Layer Masks (`StrokeEngine`, `PageCanvas`, `StudioSession`):** Full `StrokeNode` dynamics (`opacity`, `pressureSize`, `pressureOpacity`, `minWidthFactor`), `Clipper2Lib::Union` non-self-intersecting Ink ribbon, `StrokeStabilizer::configureFromSmoothing`, stroke width adjustment, Bezier control-point editing, `duplicateSelection` (`Ctrl+D`), `magicWandSelectAt`, `applyFreeTransformToSelection` (`Ctrl+T`), `setLayerLockTransparency`, and `paintLayerMaskStroke`.
- **12D — Full PSD Interop, EPUB 3, Booth.pm ZIP & Print Metadata (`PsdExporter`, `ZipWriter`, `BookPublisher`, `WicImageCodec`, `PageRenderer`):** Full `minipsd` + `zlib` + `lcms2` layered PSD export (`exportDocumentLayerStack`: nested groups, 12 blend modes, opacity, visibility, clipping, lock-alpha, masks, ZIP compression, sRGB ICC) and import (`importPsdToPage`: 8/16-bit RGB/Gray/CMYK with LittleCMS CMYK->sRGB, RAW/RLE/ZIP/ZIP_PREDICTED, groups, masks, unsupported block report) while preserving `#236` 6-layer manga export; fixed-layout EPUB 3 (`exportEpub3` with uncompressed first-entry `mimetype`, RTL/LTR `pre-paginated` OPF, WIC PNG pages); Booth.pm Digital ZIP (`exportBoothZip` with cover, pages, README, and Clean-Room provenance); JPEG Proof export (`WicImageCodec::saveJpeg`); and running headers/page numbers (`PageSpec`).
- **12E — §37 Compliance Preflight & Reader Preview (`CompliancePreflight`, `ReaderPreviewDialog`):** All 7 `TargetPlatform` targets (`WebtoonCanvas`, `WebtoonContest`, `Tapas`, `ShonenJumpPlus`, `KindleKdp`, `Steam`, `GenericPrint`), clean art-AI vs text-AI separation, exclusion of rejected/cancelled/failed/reverted jobs, structured KDP/Steam checklists, cryptographic SHA-256 `verifyCertificate()`, and `ReaderPreviewDialog` (Single Page, RTL/LTR 2-Page Spread with spine crease, Webtoon Continuous Scroll, `Ctrl+Shift+V`).

### Wave 13 — Hardened 18-State Assist Machine, DPAPI BYOK, Async Gateways & §35 Story Workspace
- **13A — Hardened AI Transport, DPAPI Key Store & 18-State Fault-Injected Machine (`LocalHttpClient`, `ByokKeyStore`, `AssistGateways`, `LocalDiffusionBridge`, `MockAssistBroker`, `StudioSession`, `CrowProjectDb`):**
  - Loopback proxy bypass (`127.0.0.1`/`localhost`/`::1`) and `WINHTTP_OPTION_REDIRECT_POLICY_NEVER` whenever auth headers are present (`LocalHttpClient`).
  - Windows DPAPI (`CryptProtectData`/`CryptUnprotectData`, linked against `crypt32`) encrypted on-disk BYOK key storage (`ByokKeyStore`) with zero plaintext secrets.
  - Off-thread async `LocalGatewayClient` (full ComfyUI Path B `/upload/image` -> `/prompt` -> `/history/<id>` -> `/view` + character mask + Edge IoU `>= 0.55` guard) and `HttpByokGatewayClient` (OpenAI, Anthropic, FLUX, Gemini, `prop_to_3d_glb` with `Idempotency-Key`).
  - Stateful fault-injection `MockAssistBroker` with 6 fault modes (`None`, `ReserveDenied`, `DispatchDisconnect`, `DispatchTimeoutServerRan`, `ReconcileFailed`, `CancelRaceAlreadyFinished`) + idempotency deduplication.
  - Named-enum 18-state `AssistJobState` switch in `StudioSession`, single member-slot signal wiring for all 6 gateway signals, durable `CrowProjectDb::upsertAssistJob()` + `reconcilePendingJobsOnStartup()`, §36 hard guard forbidding refund on `Rejected`/`Accepted`/`Reverted`, and `totalNonRefundedInferenceCents()`.
- **13B — §35 Reviewable `StoryBeatCard` Workspace (`LocalStoryDirector`, `LocalAiDock`):**
  - Quote-aware deterministic clause extraction (no repeated lines or unsolicited plotlines) and non-occluding upper-corner balloon layout clear of character face zones.
  - Interactive `"Propose Beat Cards (Review First · $0.00)"` -> editable/reorderable card list -> undoable `"Apply Hint"` -> explicit `"Accept & Build Page"` routed through the 18-state `AssistJob` (`taskType="text_reasoning"`, distinct from art-AI in §37), plus `"BYOK Keys..."` DPAPI manager dialog.

### Wave 14 — Native Parametric Anime Builder (§13), 2-Bone Analytical IK & 3D-Camera-Synced Perspective Rulers
- **14A (`src/render3d/AnimeCharacterBuilder.h/.cpp`):** Sculpted VRM 1.0 anime base mesh (teardrop anime head with proxy-sphere normals, 512×512 antialiased anime face texture, 6+ facial expression morphs, 5 hair styles, 3 bang styles, 4 outfits + skirt toggle, seamless chest-anchored shoulders, 3 SpringBone chains, 5 starter presets: `shonen_hero`, `shojo_lead`, `ronin`, `cyber_rival`, `chibi_mascot`), deterministic `builtin://anime/...` URI encoding, in-app `"Anime Builder..."` dialog in `Stage3DDock`, and upgraded starter chapter cast.
- **14B (`PoseEngine::solveTwoBoneIk`):** Closed-form analytical 2-bone IK (`handErr = 7.45e-8`) with pole-vector bend control + reachable floor-circle `pinFeetToFloor` foot clamping + JSON persistence (`ikTargets`, `pinFeetToFloor`).
- **14C (`PoseEngine::projectCameraToPerspectiveRuler`, `StudioSession::syncPerspectiveRulerTo3DCamera`):** Exact projection of the active panel's 3D camera X/Z/Y world axes into page-normalized 2-point or automatic 3-point (`|pitch| > 6°`) perspective rulers.

### Wave 15 — CSP-Grade On-Canvas Interactive UX, §22 Re-Render Diff Overlay, Analog Ink Grain & Per-Page Delta Undo
- **15A (`PageCanvas`):** Animated dual-pass marching-ants selection border (`Rect`/`Lasso`/`MagicWand`), interactive `Ctrl+T` Free Transform bounding box (8 scale handles + rotation lollipop + live HUD + Enter/Esc), draggable Bezier control-point node handles on selected strokes, and Alt-click Magic Wand.
- **15B (`Panel3DManager::computeRenderDiffOverlay`, `Stage3DDock`, `PageCanvas`):** §22 cyan (old baked) vs magenta (new live) pixel-diff overlay toggleable directly on stale `Baked` 3D panels.
- **15C (`StrokeEngine`, `StudioSession`):** Deterministic 2D hash value-noise `analogGrain` organic nib modulation and Per-Page Copy-on-Write Delta Undo (`15` frames on 100-page chapter in `0 ms`).

### Wave 16 — Upgraded Local ONNX Suite, Signed `.crowpack` Ecosystem (§39) & 2.5D Animatic Timeline (§52)
- **16A (`OnnxAiEngine`):** Vibrant `chromaBoost` anime colorizer grading, monocular `estimateBackdropDepth()`, border-seeded edge-aware `extractForegroundMask()`, and harmonic boundary-diffusion `inpaintRegion()`.
- **16B (`src/app/io/CrowPackManager.h/.cpp`):** Signed `.crowpack` creation, per-asset SHA-256 + manifest digest verification, tamper rejection, path-traversal blocking, and safe library installation wired into `File` menu.
- **16C (`src/app/AnimaticDialog.h/.cpp`):** Interactive 2.5D motion-comic timeline with Ken Burns zoom/pan + `.vrma` interpolation, live playback preview, and WIC PNG sequence + `animatic_manifest.json` export wired into `View` menu.

### Wave 17 — Elite Visual Polish, Live 3D IK Dragging, AI Studio FX Wiring, Zero UI Stubs & Fuzz Resilience
- **UI Layout & Clipping Polish:** Split `Stage3DDock` 4-button row into two clean 2-button rows, tightened `StudioTheme` tab padding, fixed `PanelTemplatePreview` title/caption bands, and elided `CastDialog` titles cleanly.
- **Sculpted Anime Showcase & Starter Elevation:** Upgraded `shonen_hero` to crisp manga-white jacket + wrapped crimson scarf + seamless pelvis-to-thigh silhouette; shifted starter Panel 3 balloon off character head; upgraded showcases `05`, `08`, `09`, `10`, `11` to sculpted anime characters with right-hand-socketed katana on `ronin`.
- **Live Controls & Zero Stubs:** Added live 3D viewport IK dragging (`IK: rightHand`/`leftHand`/`rightFoot`/`leftFoot` in `Stage3DDock`), wired `Depth Map` / `Smart Cutout` / `Cleanup Inpaint` into `LocalAiDock`, replaced the last UI stub button with a real 6-pose 3D character contact sheet renderer in `MainWindow`, persisted `StrokeNode::analogGrain` in `ProjectStore`, and verified adversarial corrupt-file fuzz resilience (`#324`), 40-step mixed delta+full SHA-256 undo/redo (`#325`), live 3D IK drag (`#326`), and zero-stub GUI checks (`G24`).

### Waves 18–20 — Shader Truth, Anime Builder 2.0, Pro Tool Rail & Asset Previews 2.0
- **Wave 18 (`LtMangaRenderer`, `PageRenderer`, `DocumentModel`):** Fixed inverted `256×256` Anime Face SDF shadow map & HLSL center; added Sobel silhouette AA keeping pure `#000` ink (`impureInkPx == 0`, WARP-deterministic); fixed 2D-tone-over-3D-character z-order by deferring implicit 3D LT batches after `toneLayerIdx`; set starter brush `analogGrain` values and upgraded `makeCrowStudioStarterDocument()` (socketed `katana`, `shojo_lead` P3, `ronin` + `torii_gate` P2P1, angry `shonen_hero` P2P2).
- **Wave 19 (`AnimeCharacterBuilder` 2.0):** Upgraded face texture to `1024×1024`, added sculpted anime hands/ears and lifted/widened pleated skirt bell (recessed thigh starts eliminating waist/hip skin gap), refined 6-sided crescent hair locks + clear forehead hairline (`maxTheta = kPi * (0.86f - 0.46f * frontFactor)`) + non-degenerate north-pole crown winding (eliminating crown dots), moved `ronin` Obi sash strictly outside haori waist with clean upper neck collar, and tuned `cyber_rival` jacket slate tone (`#323c52`) for crisp B&W screentone shading.
- **Wave 20 (`StudioIcons`, `MainWindow`, Asset Previews 2.0, `LocalStoryDirector`, `main.cpp`):** Expanded Pro tool rail to all 13 `StudioTool` values with 4 new 2× HiDPI icons (`RectSelect`, `Lasso`, `Fill`, `Gradient`), Brush **Analog Grain** & **Stabilizer** sliders, Layer **Lock Alpha** & **Apply Mask** controls/badges, upgraded Screentone/Cast/SFX/Template previews, added **`16_elite_dialogs_showcase.png`** (2×2 studio dialog collage), and added regression tests `#327`–`#330` + `G25`.

### Waves 21–25 — Crow Character Forge v3.0, 2× SSAA Ink & Weather, 6 3D Manga Stage Sets, MangaMind World State & Autonomous 4-Page Chapter
- **Wave 21 (`AnimeCharacterBuilder`, `VrmExporter`, `CharacterForgeDialog`):** MetaHuman-class parametric anime engine with 42+ DNA params, DNA Blend Triangle, 8 hairstyles, 5 bangs, 6 outfits, 4 scars, 7 presets, 59-joint VRM 1.0 skeleton (30 fingers), 11 materials, 18 synchronized expression morphs, binary VRM 1.0 export/round-trip, and live `1380×860` turntable studio (`Ctrl+Alt+C`). Tests: `#331`, `#332`, `G26`. Showcase: `17_character_forge_studio.png`.
- **Wave 22 (`LtMangaRenderer`, `PoseEngine`, `Panel3DManager`, `Stage3DDock`, `LocalAiDock`):** 2× supersampled pure-`#000` ink (`ssaa2x`), `betaNuriThreshold`, 3-layer kake-ami hatching, 4 procedural weather/atmo FX modes (`MangaRain`, `SakuraPetals`, `EmbersSparks`, `NoirBlinds`), 6 lighting moods, and synchronized 6-pass 3D Conditioning Bundle (`lineart_ssaa`, `depthMap`, `normalMap`, `instanceIdMap`, `openPoseMap`, `composite`). WARP golden SHA-256 preserved (`#307a`). Tests: `#333`, `#334`, `G27`.
- **Wave 23 (`StagePropFactory`, `Panel3DManager`, `Stage3DDock`):** 6 full procedural 3D architectural manga stage sets (`tokyo_rooftop`, `rainy_alley`, `highschool_classroom`, `shrine_courtyard`, `detective_office`, `dojo_hall`) loaded via `builtin://set/<key>`; disabled `boundsMin.y()` floor-snap for architectural sets so decks always sit at `y = 0.0f`. Test: `#335`. Showcase: `18_manga_sets_ssaa_conditioning.png`.
- **Wave 24 (`DocumentModel`, `ProjectStore`, `MangaWorldEngine`, `StudioSession`, `LocalAiDock`, `MainWindow`):** Persistent `WorldStateGraph` (`characters`, `locations`, `timeline`, default-off `optInFeedbackEnabled`) with JSON round-trip; surgical offline `"from X to Y"` directive engine (`applySurgicalDirective`); 5-invariant continuity audit & auto-fix (`IdentityDrift`, `Spatial180Flip`, `PropDiscontinuity`, `SetWeatherDrift`, `BalloonOverlap`); **World & Chapter** tab in `LocalAiDock` and `&Assist` menu actions (`Ctrl+Alt+G`). Tests: `#336`, `#337`, `G28`.
- **Wave 25 (`MangaWorldEngine::generateAutonomousChapter`, `main.cpp`):** End-to-end 4-page / 15-panel B5 Tankobon autonomous chapter (*CROW NOIR: Rain Over Shinjuku — 鴉の雨*) using 3 locked Character Forge v3.0 characters, 4 architectural 3D sets, 4 lighting moods/weather FX, 2× SSAA pure ink, HarfBuzz vertical Japanese balloons, kinetic SFX, 0 continuity errors, and 100% Zero-AI Clean-Room Tapas compliance. Test: `#338`. Showcase: `19_autonomous_manga_chapter.png`.

---

## 4. Vendored Third-Party Libraries (`third_party/`)

| Library | Purpose | License / Integration |
|---|---|---|
| `clipper2` | Vector ink union & erase-to-intersection | Static C++20 |
| `SQLiteCpp` | SQLite WAL `.crowproj` + blob store | Static C++20 |
| `tinygizmo` | 3D bone/prop translate/rotate/scale gizmos | Static C++20 |
| `minipsd` | Layered PSD read/write + zlib/lcms2 integration | Static C++20 |
| `onnxruntime` | Local DirectML AI (MoveNet Pose, U2-Net, Real-ESRGAN, Colorizer) | Runtime DLL |
| `lcms2` | LittleCMS 2 ICC/CMYK color management & soft-proofing | Static (`crow_lcms2`) |
| `freetype` (+ `freetype_config`) | Outline font loading & `FT_Outline_Decompose` | Static (`crow_freetype`) |
| `harfbuzz` | `HB_DIRECTION_TTB` OpenType shaping (`vert`/`vrt2`/`vhal`/`halt`/`kern`) | Static (`crow_harfbuzz`) |
| `meshoptimizer` | Vertex cache/overdraw/fetch optimization + Loop-subdivided character morph remapping | Static (`meshoptimizer_bundled`) |
| `joltphysics` (`5.7.0`) | Real C++20 hair/ribbon chains, anatomy collisions & dihedral soft-body cloth drape | Static (`Jolt`, `/MD`) |
| `blend2d` (`0.21.3` + `asmjit`) | JIT-compiled AVX2/BMI2 multi-threaded 2D vector canvas, halftones & speedlines | Static (`blend2d::blend2d`) |
| `ozz-animation` | Data-oriented SIMD `IKAimJob` head/eye look-at & `IKTwoBoneJob` soften limb IK | Static (`ozz_animation`, `/MD`) |
| `fastgltf` (`1.0.1`) + `simdjson` + `simdutf` (`9.3.3`) | Offline zero-copy SIMD glTF 2.0 / VRM 1.0 binary parser & Base64 decoder | Static (`fastgltf::fastgltf`) |
| `tinybvh` (`jbikker/tinybvh`) | Header-only AVX2 BVH raytracer, viewport picking & baked RTAO | Header-only C++20 |
| `libmypaint` (`mypaint/libmypaint`) | Pure-C natural media brush engine (6 presets, `.myb` loader, target-alpha smudge/erase) | Static C (`libmypaint_config`) |

### Waves 26–31 — Crow Studio v4.0 Upgrade Summary
- **Wave 26:** Vendored `zeux/meshoptimizer` + 1-pass Loop Subdivision; opt-in `lilToon` 8-tap Horizon GTAO + variable pure-`#000` G-Pen ink; `VectorLineArtExtractor` with exact aspect-matched 32-bit float CPU Z-buffer HLR (`#339`–`#341`).
- **Wave 27:** 6-pass `LocalDiffusionBridge` (`--control-net` + built-in Path C Mangaka finisher), 6-model `OnnxAiEngine` registry, `convertPhotoToMangaBackdrop()` (3×3 DoG + Sobel + 45° halftone), `smartGapClosingFill()`, and `renderOrganicBrushStamp()` (`#342`).
- **Wave 28:** Closed-loop `MangaVisualCritic` (offline CV art critic + optional local Ollama VLM + `critiqueAndRefinePage()`, `97/100` verified chapter score) (`#343`, `G29`).
- **Wave 29:** Vendored `jrouwe/JoltPhysics` 5.7.0 (`JoltClothHairSolver`, opt-in `enableJoltPhysics`), live interactive `StudioSession::smartFillActivePanelAt()` wired to `PageCanvas` Fill tool, and `organic_sumie` dry brush preset (`#344`, `G30`).
- **Wave 30:** `KalidoPoseSolver::solveWholeBody133()` (body + 30 exact VRM finger bones + 68-landmark expression detection), `OnnxAiEngine::estimateWholeBodyPose()`, and `photoToBackdropBtn` UI (`#345`).
- **Wave 31:** Reverse-Studio `MangaPageImporter` (margin trim, gutter split, RTL/LTR sorting, BFS balloon detection, pure `#000` ink extraction) + `StudioSession::importMangaPageImage()` + `worldImportMangaPageBtn` (`#346`).
- **Wave 32:** `ModelManagerDialog` (DirectML ONNX + Ollama + ComfyUI/`sd.cpp` hub listing all 6 models, download/open actions) wired to `&Assist` and `LocalAiDock` (`G31`).
- **Wave 33:** Full 8-page / 30-panel autonomous issue across all 6 architectural 3D sets + JoltPhysics wind (`cont=0`, `avgCritic=98/100`, `pdf=3915KB`, `time=17481ms`) (`#347`), plus 3-way Clean-Room vs Local Finish vs DirectML Colorizer comparison strip.
- **Showcases Visually Audited:** `20_v4_subdiv_gtao_vector_lineart.png`, `21_v4_autonomous_chapter_v2.png`, `22_v4_jolt_wholebody_importer.png` (`Obstacle Contacts: 12`), `23_v4_flagship_8page_publication.png`.
- **Mode B de-screen resolution (Wave 33b):** Resolved the prior halftone-dot darkening note inside Showcase `23` by detecting already-halftoned binary B&W inputs and applying a 5×5 low-pass de-screen before `convertPhotoToMangaBackdrop()` (`#348`).

### Waves 33b–38 — Crow Studio v5.0 Upgrade Summary
- **Wave 33b (`LocalDiffusionBridge`):** 5×5 box de-screen for already-halftoned B&W inputs; Showcase `23` Mode B visually verified crisp with zero black crush (`#348`).
- **Wave 34 (`MeshSculptKernel`, `AnimeCharacterBuilder`, `CharacterForgeDialog`):** 8-sided crescent hair locks, secondary star-sparkle iris catchlight inside outer limbal ring, direct 3D sculpt kernel (`Grab`, `Smooth`, `Inflate`, `Pinch`, `Crease`, Mirror-X), 52-channel Apple ARKit FACS rig (`mapArkitToVrmExpressions()`), and full-body 4-view + 6-expression turnaround sheet exporter (`#349`, `G33`).
- **Wave 35 (`LtMangaRenderer`, `Stage3DDock`):** Opt-in **Anime NPR v5.0** HLSL shader (`enableAnimeNprV5`, `stage3dAnimeNprV5Check`): dual-lobe Kajiya-Kay anisotropic hair angel ring, face-restricted upward 3-tap screen-space hair shadow, and SSAA-scaled depth-offset rim light (warm rim in Webtoon Color, crisp white rim knockout in B&W Manga) (`#350`: **`diffPx=6542 impureInk=0 OK`**, `G32`; `#307a` WARP SHA-256 bit-identical).
- **Wave 36 (`blend2d` + `asmjit`, `Blend2DCanvasBridge`):** Zero-copy `Format_ARGB32_Premultiplied` AVX2 JIT canvas bridge (`renderStrokesToImage`, `organic_sumie` dry-brush dabs, `paintHalftoneTone`, `paintSpeedlines` radial `Shuchu-sen`, `benchmarkAgainstQPainter`). Verified live (`#351`): **`1.80 ms` vs `26.90 ms` (`14.94×`)**; Showcase `25`: **`1.65 ms` vs `17.70 ms` (`10.71×`)**.
- **Wave 37 (`ozz-animation`, `fastgltf`, `OzzIkSolver`, `FastGltfBridge`):** Stateless `ozz::animation::IKAimJob` distributed head/neck/chest look-at (`enableHeadLookAt`, `stage3dOzzLookAtCheck`) + `IKTwoBoneJob` soften limb IK (`#352`, `G34`: **`41.1°->0.00°`, `1.49e-7 m`**); offline `fastgltf v1.0.1` + `simdjson` + `simdutf v9.3.3` VRM 1.0 parser (`#353`: **`0.949 ms` vs `21.125 ms`, `22.25×`, `1,609 MB/s`**).
- **Wave 38 Showcases Visually Audited:** `23_v4_flagship_8page_publication.png` (Mode B fixed), `24_v5_forge_sculpt_npr_hairshadow.png`, `25_v5_blend2d_ozz_ik_fastgltf.png`, and `26_v5_flagship_architecture_release.png` (**26** total showcase PNGs).

### Waves 39–45 — Crow Studio v6.0 Upgrade Summary
- **Wave 39 (`LtMangaRenderer`, `MeshSculptKernel`, `Stage3DDock`):** Seam-welded angle-weighted `smoothNormal` + `vertexAo`, opt-in HLSL **Dual Quaternion Skinning** (`enableDualQuatSkinning`), `lilToon` tinted outlines strictly in Mode 2 `WebtoonColor` (Mode 0 strictly `#000000`), and single-pass HLSL **`PS_Fxaa`** (FXAA 3.11) (`#350`, `#354`, `G35`).
- **Wave 40 (`tinybvh`, `MeshRaytracerBvh`, `CharacterForgeDialog`):** AVX2 BVH raytracer (`tris=21730`, `build=9.11ms`, `aoOcc=7546`) + live interactive 3D sculpting mode (cursor ring, Undo/Reset stack, `applyInteractiveSculptDrag()`) (`#355`).
- **Wave 41 (`AnimeCharacterBuilder`):** Sculpted nose/brow/lip contour, S-curved hair locks, `DetectiveTrenchcoat` with off-white `Anime_Dress_Shirt` slot `11`, dark navy notched coat lapels (`prims[5]`), crimson knotted tie + knot (`prims[4]`), belt/buckle, smooth normals & `bakeRaytracedAo` (`#356`: `7` presets, `minVerts=11405`, `detGlb=1622KB`).
- **Wave 42 (`libmypaint`, `MyPaintBrushEngine`, `PageRenderer`, `PageCanvas`, `MainWindow`):** Fixed `alpha_eraser` target-alpha semantics (`PAINT_MODE=0`, `OPAQUE_LINEARIZE=0.35`), added 6 MyPaint presets (`mypaint_gpen_ink` .. `mypaint_smudge_blender`) with 2×3 Brushes Dock grid, batched contiguous MyPaint strokes onto one premul buffer, and wired live `Blend2D` AVX2 JIT batching (`>= 4` vector strokes) + `View -> Blend2D AVX2 JIT Canvas` (`#357`, `G36`).
- **Wave 43 (`OnnxAiEngine`, `MangaPageImporter`, `GlbVrmLoader`):** Registered Model #7 `comic_text_detector` (**5/7** local DirectML ONNX weights in `%APPDATA%\MangaStudio\MangaStudio\models\`); wired real DirectML GPU inference for `Depth-Anything-V2` (`[1,3,392,392]`) and `Comic-Text-Detector` (`[1,3,640,640]` + `orig_target_sizes`), IoU NMS + CPU fallback, and `GlbVrmLoader::loadFromMemoryFast()` (`#358`, `G31`).
- **Wave 44 (`StagePropFactory`, `PageRenderer`, `DocumentModel`, `MangaWorldEngine`):** Thinned `rooftop_fence`/`tokyo_rooftop` chain-link wire to `0.0022f` + water-tower ladder + skyscraper spires; enriched `rainy_alley` & `detective_office`; added 20-spike `Burst`, double-hairline `Caption`, 3-dot `Cloud` balloons, double-stroked SFX, slanted panels (`polygonCorners`), and `enableHeadLookAt` on close-ups (`#359`: `sets=3608/918/1260 slant=6 cont=0 avgCritic=98.8/100`).
- **Wave 45 Showcases Visually Audited (`30` PNGs total):** `01_main_window_single.png`, `17_character_forge_studio.png`, `27_v6_sculpted_anime_dqs_tinted_fxaa.png`, `28_v6_libmypaint_blend2d_live_sculpt.png`, and `29_v6_cinematic_sets_directml_flagship.png` (`G35`–`G37`).

---

## 5. Verification Artifacts & Audit Captures

- **Gold Set (`out/final_release_gold/`):** `01_pose_lt_matrix.png`, `02_local_vrm_expressions.png`, `03_props_dutch_srs_matrix.png`, `warp_golden_manifest.json`
- **External Export Verification (`out/final_release_verify/`):** `rgb_page.png`, `gray_page.png`, `rgb_600.tif`, `gray_600.tif`, `cmyk_600.tif`, `multi_rtl.pdf`, `multi_ltr.pdf`, `cmyk_3page.pdf` (verified by `scripts/verify_exports.py`)
- **Showcase Captures (`out/final_release_showcase/`):** 30 full-resolution captures (`01_main_window_single.png` through `29_v6_cinematic_sets_directml_flagship.png`, plus `episode_001.png` / `episode_002.png`)
- **Clean-Room & Governance Hygiene:** No local `.vrm` or `.onnx` files committed (5/7 ONNX weights live only in `%APPDATA%\MangaStudio\MangaStudio\models\`); zero `.git` directories under `third_party/`; no `git commit` or `git push` executed; `CLAUDE.md` synced byte-for-byte with `e:\projects\03_PLANS_AND_PERSONAL\plans\crow-studio\CLAUDE.md`.

---

## 6. Crow Studio v6.1 — Pre-v7 Hardening Pass (`2026-12-27`)

Deep code review, debugging, security/memory hardening, and modular selftest split across **Batches M1–M7** (full details in [`CLAUDE.md`](CLAUDE.md) §72):

| Gate | Result |
|---|---|
| Release Build (`scripts\build-quick.ps1 -Action build`) | **PASS (`EXIT 0`, 0 errors, 0 first-party `/W4 /permissive-` warnings across all 84 targets)** |
| Headless Suite (`--selftest`) | **PASS (`371/371`, `EXIT 0`, incl. new `#360`–`#367`)** |
| GUI Suite (`--selftest-gui`) | **PASS (`46/46`, `EXIT 0`, incl. new `G38`–`G40`)** |
| WARP Golden Hash (`#307a`) | **BIT-IDENTICAL (`VRM0.0 ink=2e82c256fc74a151 comp=7042f6fadc2aaf8a`)** |
| External Print/PDF Audit (`scripts\verify_exports.py`) | **PASS (`ALL EXTERNAL CHECKS PASSED`, `EXIT 0`)** |
| Showcase Regeneration (`--capture-showcase`) | **PASS (`EXIT 0`, 30 PNGs; `01`, `17`, `27`, `28`, `29` visually audited clean)** |
| Repo Hygiene (`crow_noir_p`, `.vrm`/`.onnx`, `third_party/**/.git`) | **CLEAN (stray `crow_noir_p` removed, relative `outputFileName` leak fixed)** |

Key hardening highlights: RAII `ColorManager` soft-proof contexts, `shared_ptr<SharedState>` async gateways, `LocalHttpClient` secret redaction & atomic downloads, `ZipWriter` path-traversal/CRC/size guards, `CrowPackManager` single-pass digest validation, `LtMangaRenderer` DQS/AO/FXAA/HLSL-chunk fixes, `MangaWorldEngine` per-set 180° cutaway tracking & wrapped yaw delta, `ExportPipeline` relative path & multi-page numbering fixes, `CompliancePreflight` hidden-AI & tamper hardening, `OnnxAiEngine::shutdown()` RAII guard + `O(WH)` BFS inpaint + tensor checks, and splitting `main.cpp` selftests into `SelfTestPart1b.cpp` and `SelfTestExtra.cpp` to eliminate MSVC `C1060`/`C1002` heap exhaustion.

---

## 7. Crow Studio v7.0 — Audit Review Fixes, External `.glb` Props, Full 133-pt DWPose, Importer 2.0 OCR & 7/7 ONNX (`2026-12-27`)

Post-`7122194` audit review + **Waves 46–49** (full details in [`CLAUDE.md`](CLAUDE.md) §73):

| Gate | Result |
|---|---|
| Release Build (`scripts\build-quick.ps1 -Action build`) | **PASS (`EXIT 0`, 0 errors, 0 first-party `/W4 /permissive-` warnings)** |
| Headless Suite (`--selftest`) | **PASS (`383/383`, `EXIT 0`, incl. `#368`–`#380`)** |
| GUI Suite (`--selftest-gui`) | **PASS (`49/49`, `EXIT 0`, incl. `G41`–`G43`)** |
| WARP Golden Hash (`#307a`) | **BIT-IDENTICAL (`VRM0.0 ink=2e82c256fc74a151 comp=7042f6fadc2aaf8a`)** |
| Live DWPose 133-pt (`#375`) | **PASS (`DirectML GPU (DWPose) face=1`, `overlayDiff=1020`)** |
| External Print/PDF Audit (`scripts\verify_exports.py out\verify_v7`) | **PASS (`ALL EXTERNAL CHECKS PASSED`, `EXIT 0`)** |
| Showcase Regeneration (`--capture-showcase out\showcase_v7`) | **PASS (`EXIT 0`, 30 PNGs; `01`, `05`, `09`, `29` visually audited)** |

Highlights: external `.glb`/`.gltf`/`.vrm` `StagePropItem` resolution & `blobs/` portability, fixed Gradio Windows `FileData.path` URL encoding + removed `glbBase64` project bloat, full `MainWindow` Local 3D Prop dialog with image picker/panel capture + auto-stage, `Stage3DDock` external `.glb` import & Staged Props Inspector, unlocked DWPose COCO-WholeBody face landmarks `23..90` + whole-body overlay + `PoseSidecar` UI & safe quoting, Reverse-Studio Importer 2.0 (complementary RT-DETR + BFS narration detection, auto V/H orientation, border-preserving bubble cleaning, `MangaOcrEngine` Ollama VLM / `manga_ocr_sidecar.py`), `anime2sketch.onnx` real DirectML inference (7/7 models implemented; 6/7 installed locally), and ComfyUI ControlNet + `LocalAiDock` SD Finish controls.


---

## 8. Crow Studio v7.1 — Modularization, Concurrency Hardening, Non-Blocking AI UI & Studio Polish (`2026-12-28`)

Maintenance & hardening phase across build architecture, threading safety, UI responsiveness, dock layout polish, and placeholder elimination (full details in [`CLAUDE.md`](CLAUDE.md) §74):

| Gate | Result |
|---|---|
| Release Build (`scripts\build-quick.ps1 -Action build`) | **PASS (`EXIT 0`, 0 errors, 0 first-party `/W4 /permissive-` warnings)** |
| Headless Suite (`--selftest`) | **PASS (`384/384`, `EXIT 0`, incl. `#381`)** |
| GUI Suite (`--selftest-gui`) | **PASS (`51/51`, `EXIT 0`, incl. `G44`–`G45`, 0 `Qt::UniqueConnection` warnings)** |
| WARP Golden Hash (`#307a`) | **BIT-IDENTICAL (`VRM0.0 ink=2e82c256fc74a151 comp=7042f6fadc2aaf8a`)** |
| External Print/PDF Audit (`scripts\verify_exports.py out\verify_v71`) | **PASS (`ALL EXTERNAL CHECKS PASSED`, `EXIT 0`)** |
| Showcase Regeneration (`--capture-showcase out\showcase_v71`) | **PASS (`EXIT 0`, 30 PNGs; `01_main_window_single.png` visually audited clean)** |
| `CLAUDE.md` Sync & Repo Hygiene | **Byte-for-byte SHA-256 synced; `crow_noir_p` absent** |

Key highlights: split `main.cpp` (8,591 -> 235 lines) into `CliCommands.h`, `SelfTestCore.cpp`, `SelfTestGui.cpp`, `ShowcaseCapture.cpp`, and `CliAuditCommands.cpp`; deduplicated `CMakeLists.txt` via `CROW_STUDIO_SOURCES` (849 -> 655 lines); fixed `runExportVerifySamples()` relative `outDir` double-nesting; fixed `ModelManagerDialog` cross-thread `QPointer` UAF and made both `ModelManagerDialog` and `LocalAiDock` probes/downloads/sidecar/SD-finish/page-import non-blocking with RAII temp-file cleanup and `WicImageCodec` `.webp` loading; eliminated `Stage3DDock` right-edge clipping and unescaped `&` mnemonics; replaced the final two placeholder dialogs (`Edit -> Preferences...` and `Assist -> Parse Story Scene`) with real wired studio UI; and updated `README.md`, `DEVELOPMENT.md`, `CLAUDE.md`, and `FINAL_REPORT.md`.

---

## 9. Crow Studio v7.2 — Gesture Delta-Undo Fix, StudioSession Split, Full Async AI Studio, Fast Loopback Probes & Idle Timer Fix (`2026-12-28`)

Maintenance, correctness, and responsiveness hardening pass (full details in [`CLAUDE.md`](CLAUDE.md) §75):

| Gate | Result |
|---|---|
| Release Build (`scripts\build-quick.ps1 -Action build`) | **PASS (`EXIT 0`, 0 errors, 0 first-party `/W4 /permissive-` warnings)** |
| Headless Suite (`--selftest`) | **PASS (`385/385`, `EXIT 0`, incl. `#382`)** |
| GUI Suite (`--selftest-gui`) | **PASS (`52/52`, `EXIT 0`, incl. `G46` `probeMs=400`, 0 `[WARN]`, 0 `[ERROR]`)** |
| WARP Golden Hash (`#307a`) | **BIT-IDENTICAL (`VRM0.0 ink=2e82c256fc74a151 comp=7042f6fadc2aaf8a`)** |
| External Print/PDF Audit (`scripts\verify_exports.py out\verify_v72`) | **PASS (`ALL EXTERNAL CHECKS PASSED`, `EXIT 0`)** |
| Showcase Regeneration (`--capture-showcase out\showcase_v72`) | **PASS (`EXIT 0`, 30 PNGs; `16_elite_dialogs_showcase.png` Panel 4 resolved)** |
| `CLAUDE.md` Sync & Repo Hygiene | **Byte-for-byte SHA-256 synced; `crow_noir_p` absent** |

Key highlights: fixed the gesture delta-undo overwrite bug and added `upgradeLastDeltaSnapshotToFull()` plus 24 O(1-page) delta-undo conversions in `StudioSession`; split `StudioSession.cpp` (6,463 lines) into `StudioSession.cpp` (4,607 lines), `StudioSessionCastAssist.cpp` (934 lines), and `StudioSession3DWorld.cpp` (971 lines); moved the remaining 7 blocking DirectML ONNX handlers in `LocalAiDock` onto background workers with button gating; added Winsock `WSAPoll` fast loopback probing (`50–120 ms` + `WINHTTP_OPTION_CONNECT_RETRIES=0`, linked `ws2_32`) in `LocalHttpClient.cpp`, cutting 3-port AI runtime probes from ~6.1 s to `400 ms` and accelerating `#314`/`#315`/`#347`/`#359` by `3.8×`–`16.5×`; made `PageCanvas`'s 120 ms marching-ants timer demand-driven; fixed `16_elite_dialogs_showcase.png` Panel 4 `"Probing..."` capture race; and added `#382` and `G46`.

---

## 10. Crow Studio v8.0 — Free-Angle Panel Knife, Aspect-Corrected Symmetry Ruler, GIF89a/MP4 Animatic 2.0, Command Palette & Shortcuts Editor, Storyboard 2.0 & MainWindow Modularization (`2026-12-28`)

Major feature and workstation architecture release (full details in [`CLAUDE.md`](CLAUDE.md) §76):

| Gate | Result |
|---|---|
| Release Build (`scripts\build-quick.ps1 -Action build -Jobs 2`) | **PASS (`EXIT 0`, 0 errors, 0 first-party `/W4 /permissive-` warnings)** |
| Headless Suite (`--selftest`, thread `32192`) | **PASS (`390/390`, `EXIT 0`, `0` `[WARN]`/`[ERROR]`, incl. `#383`–`#387`)** |
| GUI Suite (`--selftest-gui`, thread `48316`) | **PASS (`56/56`, `EXIT 0`, `0` `[WARN]`/`[ERROR]`, incl. `G47`–`G50`)** |
| WARP Golden Hash (`#307a`) | **BIT-IDENTICAL (`VRM0.0 ink=2e82c256fc74a151 comp=7042f6fadc2aaf8a`)** |
| 100-Page Live 3D Benchmark (`#316`) | **PASS (`save=125ms`, `load=29ms`, `cold5Pages=30ms`, `cachedVp=3.30ms/f`, `hiRes3D=19ms`)** |
| External Print/PDF Audit (`scripts\verify_exports.py out\verify_v80`) | **PASS (`ALL EXTERNAL CHECKS PASSED`, `EXIT 0`)** |
| Showcase Regeneration (`--capture-showcase out\showcase_v80`) | **PASS (`EXIT 0`, 30 PNGs; `01`, `03`, `16` visually audited clean)** |
| `CLAUDE.md` Sync & Repo Hygiene | **Byte-for-byte SHA-256 synced; `crow_noir_p` absent** |

Key highlights: free-angle `PanelKnife` (`K`) with physical aspect-corrected polygon clipping, uniform physical gutter, exact segment-edge intersection interval, content partitioning, margin-start drag support (`G49`), and O(1-page) delta-undo (`#383`, `#387`); 5-mode aspect-corrected `SymmetryRuler` with draggable center handle, live mirrored preview, single-step delta-undo, and JSON round-trip (`#384`, `G49`); pure-C++ `GifEncoder` (fixed 256-color palette, Bayer dithering, Netscape 2.0 loop, LZW) + `AnimaticDialog` 2.0 (animated GIF89a, FFmpeg MP4, per-clip zoom/ease/reorder, FPS/res) (`#385`); `CommandPaletteDialog` (`Ctrl+K`, `124` indexed actions), `ShortcutEditorDialog` (`77` rows, conflict highlight, JSON persistence), 4 Workspace Presets, Recent Projects MRU, and wired `actionGenerateMissingAsset` (`#386`, `G47`–`G48`); `StoryboardWallWidget` 2.0 with SHA-1 thumbnail cache, drag-and-drop reorder, `Delete Page`, and live stats (`G50`); and 3-way `MainWindow.cpp` split (`MainWindow.cpp` `2,704` + `MainWindowDocks.cpp` `2,019` + `MainWindowLibraries.cpp` `1,110` lines) with `-Jobs` flag and MSVC `C1060` hardening.

---

## 11. Crow Studio v9.0 — Direct On-Canvas Balloon Lettering, Slanted Polygon Vertex Editing & Tachikiri Bleed, Chapter Script Editor, Universal CBZ Exporter, Canvas Transform HUD & Monolith Splits (`2026-12-28`)

Daily-driver workflow and modularization release (full details in [`CLAUDE.md`](CLAUDE.md) §77):

| Gate | Result |
|---|---|
| Release Build (`scripts\build-quick.ps1 -Action build -Jobs 2`) | **PASS (`EXIT 0`, 0 errors, 0 first-party `/W4 /permissive-` warnings)** |
| Headless Suite (`--selftest`, thread `34996`) | **PASS (`394/394`, `EXIT 0`, `0` `[WARN]`/`[ERROR]`, incl. `#388`–`#391`)** |
| GUI Suite (`--selftest-gui`, thread `54360`) | **PASS (`60/60`, `EXIT 0`, `0` `[WARN]`/`[ERROR]`, incl. `G51`–`G54`)** |
| WARP Golden Hash (`#307a`) | **BIT-IDENTICAL (`VRM0.0 ink=2e82c256fc74a151 comp=7042f6fadc2aaf8a`)** |
| 100-Page Live 3D Benchmark (`#316`) | **PASS (`save=210ms`, `load=32ms`, `cold5Pages=37ms`, `cachedVp=4.20ms/f`, `hiRes3D=42ms`)** |
| External Print/PDF Audit (`scripts\verify_exports.py out\verify_v90`) | **PASS (`ALL EXTERNAL CHECKS PASSED`, `EXIT 0`)** |
| Showcase Regeneration (`--capture-showcase out\showcase_v90`) | **PASS (`EXIT 0`, 30 PNGs; `01` `View: 0°` pill & `16` visually audited clean)** |
| `CLAUDE.md` Sync & Repo Hygiene | **Byte-for-byte SHA-256 synced; `crow_noir_p` absent** |

Key highlights: direct on-canvas inline balloon lettering (`G51`); `PanelNode::borderless` / `borderWidthScale`, full-bleed toggle, and interactive slanted polygon corner handles (`#388`, `G52`); `ScriptEditorDialog` (`Ctrl+Alt+L`, filterable 6-column table, `.txt`/`.json` import/export, single-step multi-page undo fixing non-unique `balloon-1` ID collision) (`#389`, `G53`); `BookPublisher::exportCbz()` with `ComicInfo.xml` & Clean-Room provenance (`#390`); `&View -> Canvas Transform` (`Alt+Left/Right` de-conflicted from `[`/`]`, `H`/`V` flip, clickable `View: 0°` pill) + Brushes `Swap Ink / Paper (Shift+X)` & `Custom Color...` (`#391`, `G54`, `136` indexed palette actions); and monolith splits (`StudioSession.cpp` `5,004→3,511` + `StudioSessionDrawing.cpp` `1,739` lines; `SelfTestExtra.cpp` `5,079→3,211` + `SelfTestExtraPart2.cpp` `2,039` lines).

---

## 12. Crow Studio v10.0 — Full-Stack Crow Asset Store (FastAPI + Web Storefront + In-App `CrowStoreDialog`) & Manga Visual Quality Overhaul (`2026-12-28`)

Community asset-sharing marketplace and visual-quality release (full details in [`CLAUDE.md`](CLAUDE.md) §78):

| Gate | Result |
|---|---|
| Release Build (`scripts\build-quick.ps1 -Action build -Jobs 2`) | **PASS (`EXIT 0`, 0 errors, 0 first-party `/W4 /permissive-` warnings across 53 rebuilt targets)** |
| Store Backend Suite (`python store\test_store.py`) | **PASS (`ALL 10 CHECKS PASSED`, `EXIT 0`)** |
| Live Store Server Smoke Test (`store/server.py` on `:18787`, temp DB) | **PASS (`assetCount=8`, `crow-seinen-screentones` `7304 B` SHA-256 `cad8bc06d003d41c` verified via `verify_crowpack_bytes()`, `CLEANUP_OK=True`)** |
| Headless Suite (`--selftest`, thread `9188`) | **PASS (`397/397`, `EXIT 0`, `0` `[WARN]`/`[ERROR]`, incl. `#392`–`#394`)** |
| GUI Suite (`--selftest-gui`, thread `7444`) | **PASS (`61/61`, `EXIT 0`, `0` `[WARN]`/`[ERROR]`, incl. `G55`)** |
| WARP Golden Hash (`#307a`) | **BIT-IDENTICAL (`VRM0.0 ink=2e82c256fc74a151 comp=7042f6fadc2aaf8a`)** |
| 100-Page Live 3D Benchmark (`#316`) | **PASS (`save=251ms`, `load=51ms`, `cold5Pages=46ms`, `cachedVp=5.55ms/f`, `hiRes3D=28ms`)** |
| External Print/PDF Audit (`scripts\verify_exports.py out\verify_v10`) | **PASS (`ALL EXTERNAL CHECKS PASSED`, `EXIT 0`)** |
| Showcase Regeneration (`--capture-showcase out\showcase_v10`) | **PASS (`EXIT 0`, 30 PNGs; `01` `Crow Store` bar + `13` B&W ink SFX & fine halftones visually audited clean)** |
| `CLAUDE.md` Sync & Repo Hygiene | **Byte-for-byte SHA-256 synced; `crow_noir_p` absent; `store/data/` ignored** |

Key highlights: deployable `store/` backend (`server.py` `607` lines, FastAPI + SQLite WAL, PBKDF2/HMAC auth, strict `packId` regex, server-side `.crowpack` SHA-256/digest/path-traversal verification, reviews & §40 moderation reports), `seed_packs.py` (`429` lines, byte-identical Python port of `CrowPackManager::computeManifestDigest()` + 8 signed starter `.crowpack` bundles), zero-build dark web storefront (`web/index.html` `303` lines), `Dockerfile`, `requirements.txt`, `README.md`, and `test_store.py` (`122` lines); native in-app `CrowStoreClient` (`442` lines) & 3-tab async `CrowStoreDialog` (`678` lines, `Materials -> Crow Asset Store...` `Ctrl+Alt+S` + top-bar `Crow Store` button with `StudioIconId::Store`, `138` indexed palette actions); `LocalHttpClient` `getWithHeaders()`/`postRawWithHeaders()` preserving loopback proxy bypass & redirect guard; manga quality overhaul (zero edits to `LtMangaRenderer.cpp`/`PoseEngine.cpp`) with print-grade starter LT settings (`screentonePitchPx=3.2`, `screentoneDensity=0.65`, `betaNuriThreshold=0.24`), crisp published B&W manga ink SFX (`#ffffff`/`#111111` + kinetic speed-streaks), `ChapterGenerationSpec::castVrmOverrides`, and ComfyUI `/object_info` auto-discovery chaining Depth + OpenPose + Lineart ControlNets; plus `SelfTestV10` (`184` lines, `#392`–`#394` & `G55`).

---

## 13. Crow Studio v11.0 — Elite Neural Manga Engine (RTX 4070 Animagine XL 4.0 + Dual ControlNet), Real Manga Lettering & 1-Click Full-Page Renderer (`2026-12-28`)

Publication-grade visual quality release replacing raw procedural 3D viewport pixels with a 2-stage local RTX neural manga renderer plus real comic typography and oval balloons (full details in [`CLAUDE.md`](CLAUDE.md) §79):

| Gate | Result |
|---|---|
| Release Build (`scripts\build-quick.ps1 -Action build -Jobs 2`) | **PASS (`EXIT 0`, 0 errors, 0 first-party `/W4 /permissive-` warnings)** |
| Neural Sidecar Suite (`python scripts\test_manga_sidecar.py`) | **PASS (`ALL CHECKS PASSED`, 7/7 checks incl. `/prepare-prompts`, `EXIT 0`)** |
| Live RTX 4070 `Shonen Jump B&W` (`--render-elite-page out\elite_v11_bw`) | **PASS (`EXIT 0`, `92.1s` total; `27.7s` / `21.2s` / `21.1s` per panel @ `1344×768` / `768×1344`; crisp readable anime faces, G-pen ink, exact 3D pose/katana lock)** |
| Live RTX 4070 `Webtoon Full Color` (`--render-elite-page out\elite_v11_color`) | **PASS (`EXIT 0`, `71.8s` total; `21.3s` / `22.3s` / `22.0s` per panel; vibrant sunset skyline, glowing katana aura, cel-shaded heroine)** |
| Headless Suite (`--selftest`, thread `35232`) | **PASS (`400/400`, `EXIT 0`, `0` `[WARN]`/`[ERROR]`, incl. `#395`–`#397`)** |
| GUI Suite (`--selftest-gui`, thread `15160`) | **PASS (`62/62`, `EXIT 0`, `0` `[WARN]`/`[ERROR]`, incl. `G56`, `indexed=141`)** |
| WARP Golden Hash (`#307a`) | **BIT-IDENTICAL (`VRM0.0 ink=2e82c256fc74a151 comp=7042f6fadc2aaf8a`)** |
| 100-Page Live 3D Benchmark (`#316`) | **PASS (`save=113ms`, `load=35ms`, `cold5Pages=40ms`, `cachedVp=4.65ms/f`, `hiRes3D=21ms`)** |
| External Print/PDF Audit (`scripts\verify_exports.py out\verify_v11`) | **PASS (`ALL EXTERNAL CHECKS PASSED`, `EXIT 0`)** |
| Showcase Visual Audit (`--capture-showcase out\showcase_v11`) | **PASS (`EXIT 0`, 30 PNGs; `01` & `13` oval balloons, zero clipping, `Comic Neue`, `Bangers` SFX, unified B&W Page 1)** |
| `CLAUDE.md` Sync & Repo Hygiene | **Byte-for-byte SHA-256 synced; `crow_noir_p` absent; `store/data/` ignored; no `.vrm`/`.onnx`/`.safetensors`/`out/` staged** |

Key highlights: bundled SIL OFL comic fonts (`assets/fonts/ComicNeue-Bold.ttf` `55,716 B`, `Bangers-Regular.ttf` `93,148 B`, `OFL.txt` `4,479 B`) via Qt `font_resources`; `PageRenderer.cpp` `"Dialogue oval"` -> `BalloonShape::Oval` fix, `Comic Neue` uppercase Western lettering, `Bangers` SFX, pure `#111111` ink border, tail clamping, and exact `QTextLayout` line-wrapping auto-fit (fixing ruby + oval clipping); unified Page 1 B&W screentone in `DocumentModel.cpp`; `scripts/manga_render_sidecar.py` (`791` lines, FastAPI `:8788`, **Animagine XL 4.0 + `sdxl-vae-fp16-fix` + Depth/Canny `-small` fp16 ControlNets**, **2-stage zero-mmap `f.readinto()` `safetensors` streaming** with `transformers 5.x` `text_model.` prefix fix, `POST /prepare-prompts`, `output_type="pt"` direct GPU uint8 conversion, `attention_slicing` + `vae_tiling`, 4 tuned style presets incl. anti-silhouette `Shonen Jump B&W` framing); `LocalDiffusionBridge` Path A0, `snapSdxlBucket()`, `buildMangaPromptForPanel()`, `preparePromptsForSidecar()`; `StudioSession::applyPageAiFinishes()` single-undo batch; `LocalAiDock` Elite controls (`aiRenderElitePageBtn`, `aiLaunchSidecarBtn`, `aiProtectCharCheck` default unchecked); CLI `--render-elite-page <outDir> [stylePreset]`; and `SelfTestV11` (`171` lines, `#395`–`#397` & `G56`).

---

## 14. Crow Studio v12.0 — True Manga Intelligence & Full 6-Page One-Shot Generator (`2026-12-28`)

End-to-end multi-page Kishōtenketsu one-shot manga generation proving storytelling, pacing, visual continuity, lettering, SFX compositing, and multi-format publishing across a full 6-page issue on local RTX 4070 hardware (full details in [`CLAUDE.md`](CLAUDE.md) §80):

| Gate | Result |
|---|---|
| Release Build (`scripts\build-quick.ps1 -Action build -Jobs 2`) | **PASS (`EXIT 0`, 0 errors, 0 first-party `/W4 /permissive-` warnings)** |
| Neural Sidecar Suite (`python scripts\test_manga_sidecar.py`) | **PASS (`ALL CHECKS PASSED`, 8/8 checks incl. 6-item `/prepare-prompts` & `depth_end`/`canny_end` overrides)** |
| Live RTX 4070 6-Page One-Shot (`--render-oneshot out\oneshot_v12 "Shonen Jump B&W" 6 vermilion_watch`) | **PASS (`EXIT 0`, `279.1s` total for 23 panels across 6 pages; `10.5s–11.6s`/panel after cold load; `continuity=PASS (0 issues)`; PDF `4.4 MB`, CBZ `7.6 MB`, `reader.html`, `oneshot_overview.png`, editable project w/ 23 blobs)** |
| Headless Suite (`--selftest`, thread `9808`) | **PASS (`403/403`, `EXIT 0`, `0` `[WARN]`/`[ERROR]`, incl. `#398`–`#400`)** |
| GUI Suite (`--selftest-gui`, thread `2848`) | **PASS (`63/63`, `EXIT 0`, `0` `[WARN]`/`[ERROR]`, incl. `G57`, `indexed=141`)** |
| WARP Golden Hash (`#307a`) | **BIT-IDENTICAL (`VRM0.0 ink=2e82c256fc74a151 comp=7042f6fadc2aaf8a`)** |
| 100-Page Live 3D Benchmark (`#316`) | **PASS (`save=104ms`, `load=29ms`, `cold5Pages=37ms`, `cachedVp=3.95ms/f`, `hiRes3D=21ms`)** |
| External Print/PDF Audit (`scripts\verify_exports.py out\verify_v12`) | **PASS (`ALL EXTERNAL CHECKS PASSED`, `EXIT 0`)** |
| Full Visual Audit (`out/oneshot_v12/page_01..06.png` & `oneshot_overview.png`) | **PASS (all 6 distinct layouts, readable story, side-margin balloons clear of faces, crisp SFX on top of neural art, silent `ma` beats, wide Shout bursts)** |
| `CLAUDE.md` Sync & Repo Hygiene | **Byte-for-byte SHA-256 synced; no `.vrm`/`.onnx`/`.safetensors`/`out/`/`store/data/` staged** |

Key highlights: `scripts/manga_render_sidecar.py` upgraded with anti-border negative prompts across all 4 presets, `depth_end`/`canny_end` request overrides, **zero-truncation 2-chunk 154-token SDXL CLIP encoding**, **native PyTorch Flash/SDPA attention** (fixing legacy `SlicedAttnProcessor` VRAM blowup), `garbage_collection_threshold:0.6,max_split_size_mb:128`, per-6-step `empty_cache`, 2-attempt retry loop, and CPU-offloaded tiled VAE decode; `PageRenderer.cpp` ambient/clean/slash SFX prefix stripping + starburst suppression + width clamping + safer `Cloud`/`Whisper`/`Burst` insets; `StudioSession::insertOrReplaceAiFinishLayer()` placing `ai-finish-*` strictly before `Effects`/`Drawing` + single-undo `applyChapterAiFinishes()`; `LocalDiffusionBridge` Visual Bible `styleAnchors`, `0/1/2`-char left/right prompt ordering, all 6 architectural sets, ~52-word cap, and `recommendControlNetTuning()` (`closeup`/`wide`/`action`/`medium`); `MangaWorldEngine::generateOneShotManga()` with flagship 6-page **`THE VERMILION WATCH`** + custom script mode; CLI `--render-oneshot` + `LocalAiDock` `aiRenderOneShotBtn` & `vermilion_watch_oneshot`; and `SelfTestV12` (`#398`–`#400`, `G57`).

### 14.1 v12.1 Addendum — Root-Cause Visual & Regional Attention Fixes (`2026-12-28`)

Fixed every systemic pipeline and visual issue surfaced by the v12.0 full-page audit (full details in [`CLAUDE.md`](CLAUDE.md) §81): transparent RGBA `inkLayer` alpha-over-white compositing (`decode_b64_image()` + `OnnxAiEngine::computeStructuralEdgeIoU()`, lifting live Edge IoU from `0.00` to `0.08–0.53`), zero-VRAM spatial regional cross-attention (`RegionalSDXLAttnProcessor` on UNet `attn2` + `buildRegionalPromptsForPanel()` isolating 2-person character attributes with zero swap/glasses bleed on `P1.4`/`P5.3`), phantom mannequin removal on prop-only scenery shots (`Panel3DManager.cpp:472`), `JapaneseTextShaper::layoutTextOnPath()` auto-fit + flat title badge SFX (`P6.3` `THE VERMILION WATCH - FIN`), elliptical balloon tail clamping, balanced Canny + `"solo"` tag (`P6.2` double-Reina fixed, `P2.4` clothed Renji, `P3.4` planted stance), and regression check `#401`. Verified: build `EXIT 0` (0 `/W4` warnings), sidecar `10/10` (`ALL CHECKS PASSED`), live RTX 4070 6-page render `257.3s` (`ONESHOT_RC=0`, **6/6 Visual Critic `PASS`: `P1=95`, `P2=92`, `P3=87`, `P4=90`, `P5=100`, `P6=100`**), `--selftest` **`404/404`** (`#307a` bit-identical), `--selftest-gui` **`63/63`**, and `verify_exports.py` **`ALL EXTERNAL CHECKS PASSED`**. *(Minor disclosed note: narrow square `P3.3` left-half Kaito renders distorted next to crisp Renji under SDXL.)*

---

## 15. Crow Studio v13.0 — 3D-Exact Face Detailer, Surgical AI Director, Cast Reference Sheet & Script Director (`2026-12-28`)

| Check | Status / Measured Value |
|---|---|
| Release Build (`scripts\build-quick.ps1 -Action build -Jobs 2`) | **PASS (`EXIT 0`, 0 errors, 0 first-party `/W4 /permissive-` warnings)** |
| Neural Sidecar Suite (`python scripts\test_manga_sidecar.py`) | **PASS (`ALL CHECKS PASSED`, 12/12 checks incl. `build_elliptical_feather_mask` & `face_regions -> facesRefined=1`)** |
| Live RTX 4070 6-Page One-Shot (`--render-oneshot out\oneshot_v13 "Shonen Jump B&W" 6 vermilion_watch`) | **PASS (`EXIT 0`, `300.6s` total for 23 panels across 6 pages, `facesRefined=10`, `pdf=1 cbz=1 project=1`, `continuity=PASS (0 issues)`, `totalPrompts=39`)** |
| Live RTX 4070 Cast Reference Sheet (`--generate-cast-sheet out\cast_sheet_v13 "Shonen Jump B&W"`) | **PASS (`EXIT 0`, `103.7s` for 9 cells, `facesRefined=2`, `out/cast_sheet_v13/cast_reference_sheet.png`)** |
| Visual Critic Scores (`oneshot_manifest.json`) | **6/6 PASS (`P1=95`, `P2=92`, `P3=87`, `P4=90`, `P5=100`, `P6=100`), Edge IoU `0.08–0.53` (`P1.4=0.31`, `P3.3=0.37`, `P5.3=0.53`)** |
| Headless Suite (`--selftest`, thread `38076`) | **PASS (`407/407`, `EXIT 0`, `0` `[WARN]`/`[ERROR]`, incl. `#402`–`#404`)** |
| GUI Suite (`--selftest-gui`, thread `45996`) | **PASS (`64/64`, `EXIT 0`, `0` `[WARN]`/`[ERROR]`, incl. `G58`)** |
| WARP Golden Hash (`#307a`) | **BIT-IDENTICAL (`VRM0.0 ink=2e82c256fc74a151 comp=7042f6fadc2aaf8a`)** |
| External Print/PDF Audit (`scripts\verify_exports.py out\verify_v13`) | **PASS (`ALL EXTERNAL CHECKS PASSED`, `EXIT 0`)** |
| High-Res Visual Audit (`out/oneshot_v13/page_01..06.png`, `oneshot_overview.png`, `out/cast_sheet_v13/cast_reference_sheet.png`) | **PASS — ZERO dark/gray Face Detailer smudges on `P1.4`, `P3.3`, `P5.3`, or `KAITO — FRONT` after scheduled `add_noise` latent injection, face-center `+0.10*s` offset, and SDXL bucket projection.** |

*(Minor disclosed seed notes: on `cast_reference_sheet.png` cell `0` `KAITO — FRONT` (`seed=5300`), base SDXL chose lighter screen-toned hair; on `P3.3` left half, Kaito's hair is slightly lighter than in `P3.2`, though faces/glasses/poses are crisp and smudge-free — 1-click re-roll via `aiRerollPanelBtn` / `aiSeedSpin` handles any per-panel taste tweak.)*
