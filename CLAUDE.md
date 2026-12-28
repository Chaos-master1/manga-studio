# Crow Studio — Master Plan (v3.0 — Final Execution Spec, December 2026)

**This file is the single authoritative product, architecture, and execution contract for Crow Studio.**  
It supersedes [`CLAUDE_v1_2026-08-03.md`](other%20plan/CLAUDE_v1_2026-08-03.md), `MANGASTUDIO_MASTER_PLAN_v8.1_UNIFIED.md`, `MANGASTUDIO_MASTER_PLAN_v8_UNIFIED.md`, `MANGASTUDIO_MASTER_PLAN_v7.md`, `7.1.md`, `MASTER_PLAN.md`, `BUSINESS.md`, and `CONTENT_PLAN.md`. Where code, older notes, or assumptions conflict with this file, this file wins until deliberately updated.

---

## Orientation (read this much and you know the project)

**What it is.** Crow Studio is a Windows-native, professional-grade manga and webtoon construction studio. A creator builds a page from posable 3D characters, 3D sets/props, panels, balloons, vector ink, screentones, and depth-aware manga effects — rendered into crisp 2D line-and-tone (LT) or cel-shaded webtoon artwork — and may optionally invoke AI assistance only for background/prop asset generation, story parsing, or final surface finish. Crow Studio combines CSP-depth comic production with **structural 3D identity**: a character looks like the exact same person in panel 1 and panel 300 because it is the same 3D mesh, posed and framed inside the panel, not a statistical gamble by an image generator.

**Where the live codebase lives.** The active C++20 / Qt 6.10.3 codebase sits at `e:\projects\01_FLAGSHIPS\manga-studio-native` (folder path intentionally retained to preserve Git history and prebuilt `vcpkg_installed` dependencies; application branding, window title, icon, and architecture are **Crow Studio**). Brand assets live in `e:\projects\03_PLANS_AND_PERSONAL\plans\crow-studio\crow studio logo\` (`logo ver3.png`). Older `Rust + Tauri v2` (`manga artist`) and early `v5–v8` notes remain archived as history.

**Who is building it.** One to two people with AI coding partners, no artificial deadline, and strict quality/milestone gates (§51).

**The stack (v3.0 locked-in alignment).** C++20, Qt 6 Widgets (`Qt 6.10.3`, incl. verified **`QRhiWidget`** / **`QRhiD3D11NativeHandles`**), unified **Direct3D 11 `GpuDevice`** with **D3D11 WARP** deterministic software fallback, Windows SDK **WIC** + **`DirectXTex`**, DirectXMath (`vs_5_0`/`ps_5_0`), `Blend2D` / shared **`PageRenderer`** (`QPainter` → D3D11 tile backend), self-contained `GlbVrmLoader` + **`NormalizedBoneRig`** (`VRM 0.0 & 1.0` rest-pose normalizer) + **`spnda/fastgltf`** / **`infosia/VRM.h`** / **`ozz-animation`**, **`ddiakopoulos/tinygizmo`** 3D manipulators, zero-dependency **One-Euro + Tapered Ribbon** C++20 ink engine (`ink-stroke-modeler` algorithm) + **`AngusJohnson/Clipper2`** intersection erasing, Windows Ink + Wintab, HarfBuzz + FreeType (`jlreq`), LittleCMS, SQLite (WAL) document format + SHA-256 blob store (target migration from current JSON), local `onnxruntime` + **`yeemachine/kalidokit`** math port for offline Photo-to-3D-Pose, and provider-agnostic BYOK/cloud AI adapters. Full stack details in Part II.

**Where things stand.** See Part XII, §51 ("Live Status & Execution Phases") — update that section, not this paragraph, as phases complete.

**Governing principles (binding everywhere below):**
1. **Quality is the only constraint.** Nothing ships broken or unreadable to hit a calendar date, because no artificial date exists.
2. **The moat is never cut.** Under scope pressure, the cut ladder (§55) removes secondary packs and integrations — never the 3D Cast/VRM pipeline, the Anime-Grade LT renderer, the `Live`/`Baked` safety contract, or the export fidelity contract.
3. **Commercialisation is undecided and non-architectural.** Part XI contains a complete business framework for *if* Crow Studio is sold, without forcing architectural compromises today. Core safety rules (§40) remain in place regardless.
4. **AI is never the source of truth.** Every AI output is opt-in, reviewable, revertible, provenance-tagged, and non-destructive.
5. **Complete and excellent with zero AI spend.** Offline 3D staging, LT rendering, 2D vector/raster drawing, lettering, and print/webtoon export work 100% locally with zero API keys or internet connection.
6. **Clean-Room / Zero-AI Provenance Toggle.** A comic or manga built with Crow Studio's core 3D→LT + hand-ink pipeline uses zero generative AI models and can emit a cryptographic **Zero-AI Clean-Room Certificate** (§37) so creators can easily meet strict no-AI upload checks on platforms like **Tapas** and **WEBTOON Contests**.

---

# Part I — Product

## §1. What Crow Studio is

### The one truth

**The unsolved problem in assisted manga creation was never single-panel prettiness. It was structural character, hand, perspective, and continuity control across 100+ pages.**

Even with modern in-context and multi-reference image models (e.g., FLUX Kontext, multimodal Gemini reference pipelines, and custom LoRAs), purely statistical generation shares the same structural failure modes: multi-character interactions still bleed features between faces, extreme low/high camera angles warp proportions, occlusion and object interaction stay brittle, background rooms shift subtly between cuts, and every single tweak costs wait time and tokens.

Crow Studio does not ask a diffusion model to re-hallucinate your cast from scratch for every panel. **It stages and renders real 3D geometry.** A character in Crow Studio is a posable 3D VRM avatar on a real humanoid rig. Face structure, hair silhouette, outfit details, proportions, hands, and room perspective remain exact from panel 1 to panel 300 by construction — while dedicated Anime-Grade NPR shaders (§21) strip away the "plastic 3D video game" look and output crisp 2D ink and screentone layers.

### Brand

**Crow Studio.** The legacy working title *"MangaStudio"* is retired in UI, icons, and documentation. The mark is a sharp black crow with crimson-red accents, clutching a stylus, perched on a manga panel border ([`logo ver3.png`](crow%20studio%20logo/logo%20ver3.png)). Black, white, and one crisp accent — matching how a comic page begins.

### The core workflow loop

```
CAST                    STAGE & LIBRARY            PAGE (2D)                PUBLISH
────                    ───────────────            ─────────                ───────
Import .vrm/.crowchar → Pose (preset / photo /  →  Anime LT Render      →  Preflight (Print/Web/AI check)
Adjust Look / MToon     VRMA / IK / tinygizmo)     Ink & Vector Erase       Export Print (PDF / 600+ DPI TIFF)
                        Add 3D Set / .glb Props    Balloons & Vertical Text Export Webtoon (800px scroll)
                        Frame Panel Camera         Depth Speedlines / Tones Clean-Room Certificate
                                                   Optional BYOK AI Finish
```

These are four simultaneous studio surfaces around one page canvas, not a rigid step-by-step wizard. An artist who only wants 2D vector ink and balloons can draw without ever touching a 3D panel; a Story Builder can construct whole chapters without drawing a line from scratch.

## §2. Who it is for

### §2.1 The Story Builder (~40%)
Has a story and pacing instincts, cannot hand-draw consistent characters/architecture, and is exhausted by AI character drift and distorted hands. Needs: drop in a character and room, apply a pose in seconds (from library or photo), get clean 2D manga linework/tones automatically, add balloons, and publish a full chapter. **Success metric:** completes and publishes a coherent 20+ page chapter end-to-end.

### §2.2 The Working Artist (~35%)
Draws daily, knows G-pen nib taper, vector intersection erasers, screentone moiré, and bleed margins. Needs: low-latency ink tools that feel sharp, proper `Live`/`Baked` 3D staging that never destroys manual inking on a camera nudge, reliable PSD round-trip, and print/webtoon preflight they can trust. **Success metric:** eliminates hours of perspective/background/pose setup without sacrificing hand-drawn voice.

### §2.3 The Hybrid Creator (~25%)
Combines 2D drawing, 3D posing, and AI backgrounds/finish — today bouncing painfully between VRoid Studio, Blender, Clip Studio Paint, ComfyUI/Midjourney, and Photoshop. Needs: one native desktop cockpit uniting exact 3D conditioning maps, 2D editing layers, and non-destructive AI assist. **Success metric:** replaces 3+ fragmented apps with Crow Studio.

## §3. Competitive landscape (calibrated for December 2026)

### §3.1 Clip Studio Paint (Ver. 3.0 → 5.2+) — an honest assessment
Clip Studio Paint is the incumbent benchmark, and v1 of this plan underestimated how fast Celsys moved on 3D:
- **What CSP already ships:** Native **VRM 0.0 and 1.0 import** with automatic humanoid bone mapping and import license/permission dialogs (since Ver. 3.0); PBR textures and adjustable lighting (Ver. 4.2+); facial expression shape keys; Ver. 5.0's dedicated **3D hand models** and Hand Scanner; Ver. 5.1/5.2's **simultaneous multi-hand editing**, **painting directly onto 3D head models**, **surface material customization**, **LT Conversion preset saving**, and 40,000+ community materials on CLIP STUDIO ASSETS. Pricing remains aggressive (**$63 PRO / ~$277 EX** perpetual, or ~$0.99+/mo subscriptions).
- **Where CSP genuinely falls short:**
  1. **Destructive LT Conversion:** Once you run LT conversion to extract manga lines and tones, resizing a pose or nudging the camera creates flattened legacy layers divorced from the 3D scene; re-rendering risks manual ink work.
  2. **Stiff 3D face shadows & fragmented character editing:** CSP renders standard 3D/MToon normals without anime proxy-sphere face normal smoothing or SDF face shadow maps unless the creator manually bakes models in Blender/Unity. Building custom outfits/characters still happens outside CSP (VRoid Studio/Blender), with no chapter-wide Cast version tracking across panels.
  3. **Zero generative AI integration (cultural lock-in):** Following intense artist backlash in 2022, Celsys cannot ship native AI background/prop generation or 3D-conditioned style finishing without alienating its core user base.
  4. **Complex legacy UI:** Heavy modal clutter for non-artists who just want to direct panels.

### §3.2 The statistical AI comic cohort (2026 landscape)
- **Market churn & consolidation:** **Dashtoon Studio** officially wound down its dedicated comic creation tool (its core team pivoted to AI video/short-drama under *Frameo*), underscoring the fragility of prompt-centric SaaS comic wrappers.
- **Current tools (`Anifusion`, `ComicsMaker.ai`, `ComicInk`, `Comistitch`, `LlamaGen`, `Drawstory`):** Have largely graduated from raw SD1.5/SDXL ControlNet prompts to **FLUX Kontext** (anchor-sheet in-context editing) and **Gemini** multi-reference multimodal pipelines.
- **Persistent gap:** They remain web canvas toys with shallow lettering, weak/nonexistent vector inking, zero print preflight/CMYK, stochastic hand/interaction drift across long serials, and **disqualification on Tapas and WEBTOON Contests** (where purely AI-generated comics are banned).

### §3.3 Krita, MediBang, ComiPo!
Krita and MediBang are strong 2D raster engines with no 3D character system or chapter-wide LT pipeline (Krita's monolithic single-canvas `KisImage` architecture and heavy KDE Frameworks Windows dependency tree make it a poor technical base for a 3D panel-centric manga tool compared to clean purpose-built C++20/Qt/D3D11). **ComiPo!** proved non-artists want drag-and-drop 3D manga construction, and died because its models were locked, uneditable, and unmistakably synthetic.

### §3.4 Daz 3D and Reallusion — the marketplace precedent
Daz 3D (~$19.8M revenue, ~132 staff) and Reallusion Character Creator prove the small-team creative-tool economics of a **free/accessible core studio + ~50/50 creator asset marketplace**, reinforced by Pixiv/Booth.pm's live **55,000+ item VRoid/VRM/VRMA economy**.

### §3.5 The sharpened Crow Studio moat (4 pillars competitors cannot easily copy together)
1. **Non-Destructive `Live` ↔ `Baked` 3D Panels:** Keep panels live and tweakable as 3D scenes throughout layout, freeze explicitly to high-DPI ink/tone layers when ready to paint over, and guard manual strokes on every re-render.
2. **Studio-Grade Anime NPR + Comic-First 3D Speedups:** Automatic **Proxy-Sphere Face Normals / SDF Face Shadows** (eliminating ugly 3D nose/cheek shadow blobs), **2-second Offline Photo-to-3D-Pose**, **"Anime Foreshortening Lie"** camera-axis bone exaggeration, and **3D Depth-Aware Speedlines/Focus Lines** — making 3D actually *look* like manga and feel effortless to pose.
3. **Chapter-Wide Cast & Set Architecture:** Track character Look versions (`character_version_tag`), reuse 3D classroom/street sets across 40 panels, and keep recurring props/characters perfectly synchronized.
4. **Clean Bifurcation — Zero-AI Clean-Room Mode OR Exact-3D-Conditioned AI Assist:** Users choose either verifiable 100% non-AI Clean-Room comics (Tapas/WEBTOON Contest compatible) OR opt-in AI assist (Text/Image-to-3D `.glb` props + FLUX Kontext/Gemini finish) anchored directly on geometric depth/normal/ID passes.

### §3.6 Market data confirming print + webtoon V1 scope
- Webtoon market: ~$14.4B+ (2026) growing far faster (~27% CAGR) than print manga ($19B+, ~16% CAGR), while mobile vertical-scroll tooling in desktop apps remains an afterthought.
- VRM + `.vrma` provides an open, pre-existing avatar and pose ecosystem rather than forcing users into a proprietary closed format.

## §4. The five pillars

1. **Cast** — 3D characters, VRM 0.0 & 1.0 support, Look Customizer, posing (presets, photo-to-pose, `tinygizmo`/IK, VRMA), expressions, and Cast versioning.
2. **Stage & Library** — 3D sets/environments, props (built-in + optional AI `.glb`), poses, balloons, screentones, SFX, and drag-and-drop construction.
3. **Page Studio** — Panels, gutters, **2-Page Spread View** & **Storyboard Name Wall**, `ReadingDirection` (`RTL`/`LTR`/`VerticalScroll`), depth-aware speedlines, vector ink (One-Euro taper + `Clipper2` intersection erase), **Blue Pencil Draft Mode**, halftone tones, mixed 2D/3D layers, balloons, and `jlreq` vertical typography.
4. **Assist (Opt-In)** — Provider-agnostic 18-state job gateway (`BYOK` in early releases, credits later) for style finish, 3D prop generation, backgrounds, and story parsing.
5. **Publish** — High-DPI print via shared `PageRenderer` (PDF/CMYK TIFF/EPUB), 800px Webtoon vertical scroll, Platform AI-Compliance preflight, and Clean-Room provenance reports.

## §5. Phased V1.0 vs V1.5 scope & explicit non-goals

**Reality check:** Trying to out-build VRoid Studio's full parametric topology/hair sculptor *plus* Krita's 2D paint engine *plus* Blender's shader editor in V1.0 is the #1 scope-creep trap for a 1–2 person team. Scope is split cleanly:

**V1.0 Ships:**
- Multi-page manga (`RTL` Japanese & `LTR` Western, including **2-Page Spread View** & **Storyboard Name Wall**) **and** vertical-scroll colour webtoon from one document model.
- **Zero-Friction "First 60 Seconds" Demo:** Ships with an interactive 3-panel starter page (procedural articulated 3D mannequin + speech balloons + live Screentone/Greyscale/Webtoon switcher) so new users see real 3D→2D manga in 5 seconds without external files.
- **VRM-First Cast:** Robust VRM 0.0 / 1.0 (`NormalizedBoneRig`) + GLB import, built-in articulated mannequin, curated starter VRM cast, **Look Customizer** (proportion sliders, head/body scale, hair/cloth/eye tint & MToon/lilToon ramp controls, morph expressions, prop sockets, Saved Looks, `.crowchar` packs).
- **Interactive 3D Stage & Anime-Grade 4-Pass LT Pipeline:** Direct3D 11 + WARP fallback, directional PCF shadows, transparent bangs/glasses, **Rim-Light White Knockout** + **Depth-Fog**, 6+ camera presets, 6+ pose presets + 2-character Shot-Reverse-Shot staging + bone sliders + Photo-to-3D-Pose (Phase 2), Anime Foreshortening Lie, Proxy-Sphere Face Normals + SDF shadow support, `B&W Screentone` / `Greyscale` / `Webtoon Color`, `Live`/`Baked` + **Blue Pencil Draft Mode**.
- **Page & Ink Tools:** Variable-width **Tapered Ribbon** Vector G-pen (`One-Euro` smoothing + `Clipper2` erase-to-intersection), shared WYSIWYG **`PageRenderer`**, 3D depth-aware speedlines, screentones, balloons, `jlreq`/HarfBuzz vertical Japanese text, export-DPI print/webtoon/PSD output, Platform AI Preflight + Clean-Room certificate.
- **Opt-In BYOK AI Assist:** Structured Story Tab, FLUX Kontext/Gemini finish pass, and Text/Image-to-3D `.glb` props.

**Deferred to V1.5 / V2.0:**
- Full parametric anime character/hair sculptor built on **native anime base meshes** (see §13).
- Public creator Marketplace UI & Stripe Connect payouts (§39), managed Cloud Credits backend (§36), motion-comic timeline (§52), macOS/Linux ports (§52).

**Permanent Non-Goals (never become Blender, Maya, or ZBrush):**
- No freeform polygon/topology sculpting or UV unwrapping.
- No photorealistic PBR path-tracer (render target is always manga/webtoon/NPR).
- No full cloth simulation (lightweight spring-bone hair/skirt physics with pose freeze only).
- No unrestricted "prompt → entire manga page" button (§34).

---

# Part II — Architecture

## §6. Stack, justification, and rejected alternatives

### Unified native stack (v2.1 pure-technical refinement)

| Layer | Technology | Rationale |
|---|---|---|
| **Language** | **C++20** (MSVC 14.44+ `/W4`) | Sub-16ms stylus/3D loop, deterministic memory layout, direct Windows SDK & C/C++ library integration. |
| **UI Shell & GPU Viewport** | **Qt 6 Widgets** (`Qt 6.10.3`, incl. verified **`QRhiWidget`** + **`QRhiD3D11NativeHandles`**) & later `Qt-Advanced-Docking-System` | Dense docked workstation UI; prebuilt Qt 6.10.3 already ships `qrhiwidget.h` + `qrhi.h`, enabling **zero-copy `ID3D11Device` viewport sharing** directly inside Qt Widgets (Phase 2–3), while Phase 1 uses offscreen D3D11 → `QImage` for clean panel clipping and bit-identical WARP/RTX tests. Always build/launch **Release** preset for GUI to avoid Qt 6.10 debug cursor assert. |
| **3D & GPU Core** | **Direct3D 11** (`d3d11`, `dxgi`, `d3dcompiler`, `DirectXMath`) + **WARP** (`D3D_DRIVER_TYPE_WARP`) behind `GpuDevice` | Ships on every Windows 10/11 PC with zero external SDK downloads, exposes full RTX-class hardware acceleration (`vs_5_0`/`ps_5_0`), and provides Microsoft's exact bit-reproducible software rasterizer (`WARP`) for headless tests and zero-GPU machines. Cleanly abstracts for future Metal/Vulkan macOS/Linux ports. |
| **3D Gizmos & Shading References** | **`ddiakopoulos/tinygizmo`** (~1,200 LOC, zero-ImGui 3D manipulator) + **`lilxyzw/lilToon`** / **`UnityURPToonLitShaderExample`** / **`akasaki1211/sdf_shadow_threshold_map`** HLSL techniques | Embeds lightweight interactive 3D move/rotate gizmos directly inside Qt/D3D11 viewports without Dear ImGui; brings Booth/VRChat-standard anime hair rims, face SDF shadows, and crisp line extraction to HLSL. |
| **2D Engine & WYSIWYG Parity** | Shared **`PageRenderer`** (`QPainter` → Unified **D3D11 Tile Compositor + `Blend2D/blend2d`** fallback) | **Fixes real codebase bug:** `ExportPipeline::renderPageContent()` currently uses a stripped-down duplicate renderer (ellipses only, grey boxes for tones). Unifying `PageCanvas` and `ExportPipeline` behind **`PageRenderer`** guarantees 100% canvas-to-export fidelity. Replacing mandatory `Skia/QtSkia` with D3D11 + `Blend2D` eliminates GN/QtSkia build pain and shares 3D textures zero-copy. |
| **VRM / glTF / Textures** | Self-contained C++20 `GlbVrmLoader` + **`NormalizedBoneRig`** (Phase 1) → **`spnda/fastgltf`** / **`infosia/VRM.h`** + **`ozz-animation`** + **`meshoptimizer`** + **`microsoft/DirectXTex`** & **Windows WIC** | Zero vcpkg rebuild risk in Phase 1 (3–5s builds); cleanly loads VRM 0.0 (`-Z` baked T-pose) & VRM 1.0 (`+Z` unbaked rest pose), DDS/PNG/JPEG/WebP textures, VRMA retargeting, IK, and up to 256+ skin joints. Note: glTF top-left UV origin matches D3D11 natively with no V-flip. |
| **Offline AI Pose** | **`microsoft/onnxruntime`** (CPU/DirectML) + **`yeemachine/kalidokit`** math ported to C++20 + `RTMW3D` / `MediaPipe` / `AmmarkoV/SAM3DBody-cpp` (Phase 2) | 2-second Photo/Webcam-to-3D-Pose running 100% locally offline: `onnxruntime` predicts 3D keypoints while `Kalidokit` solver math maps body/hand/face coordinates cleanly to VRM humanoid bone rotations. |
| **Manga Vector Ink & Brushes** | In-house ~250-LOC **One-Euro + Spring Stabilizer** (`ink-stroke-modeler` algorithm, **zero `abseil-cpp` bloat**) + **Tapered Ribbon Polygon** + **`AngusJohnson/Clipper2`** intersection erase (§28); **`mypaint/libmypaint`** optional | **Fixes real codebase bug & dependency trap:** `StrokeEngine::paintSmoothStroke()` currently reads only `points.first().pressure` (constant-width Ink); upgrading to Tapered Ribbon + One-Euro avoids `google/ink-stroke-modeler`'s ~200-target `abseil-cpp` CMake graph while matching its smoothness, and `Clipper2` handles intersection erasing cleanly. |
| **Stylus** | **Windows Ink** primary, **Wintab** fallback | Native Wacom/Huion/XP-Pen/Surface tablet support. |
| **Text** | **HarfBuzz + FreeType + `libraqm`** (`w3c/jlreq`, Phase 3) | True `HB_DIRECTION_TTB` vertical Japanese typesetting, `vert`/`vrt2`, ruby furigana, and kinsoku line-breaking. |
| **Colour & Export** | **LittleCMS (`lcms2`)** + `libpng`/`libtiff`/PDF (Phase 3) | Real ICC profiles, CMYK soft-proof, gamut warning, 600–1200 DPI print accuracy. |
| **PSD Interop** | **`EmilDohne/PhotoshopAPI`** (C++20, verified active `v0.9.1+`), **`psd_sdk`** fallback | Preserves nested layers, masks, and blend modes for seamless Clip Studio Paint / Photoshop round-trips. |
| **Storage & Sync** | **JSON ProjectStore (current) → SQLite WAL (`SRombauts/SQLiteCpp`) + content-addressed SHA-256 `blobs/` (Phase 3)** | Single portable project folder; WAL non-blocking autosaves + zero heavy binary bloat in DB. |
| **Telemetry & QA** | `StudioLog` + Windows `DbgHelp` minidumps (`StudioCrashHandler`) + `StudioProfiler` + **`wolfpld/tracy`** + `--selftest` golden tests | Built-in crash recovery, rotating autosaves, real-time frame profiling, and headless regression assertions already shipped in `manga-studio-native`. |

### Rejected alternatives (pure technical rationale)
- **Tauri / Rust + WebView (`manga artist` archive):** Bottlenecked by DOM/WebView IPC, fragmented GPU/tile control, no native CMYK/ICC pipeline, and >29K lines of monolithic DB/UI boilerplate. Kept archived only as historical reference.
- **Forking Krita:** Monolithic ~1M-line codebase built around a single-canvas raster `KisImage` + heavy KDE Frameworks dependency chain on Windows — adapting 25 years of single-canvas raster architecture to 3D panel-centric `Live`/`Baked` LT scenes adds far more friction than studying Krita's async stroke queue cleanly and building modular C++20/Qt6/D3D11. *(Note: SMPL-X parametric body shapes remain technically usable if helpful for proportions alongside native anime meshes.)*

### §6.1 Local-first privacy & telemetry posture
Crow Studio is **offline-first**. No canvas artwork, character `.vrm` meshes, story prose, or project metadata ever leaves the user's machine unless the user explicitly invokes an online Assist action (§32–§35) or opt-in cloud/marketplace feature (§39), or explicitly opens a crash dump directory (`crashdumps/` contains local `.dmp` + last 200 log lines and is **never** auto-uploaded without user action). All outbound AI requests log exact payload type and cost upfront (§36).

## §7. Repository and module layout (evolving from live codebase)

Rather than a disruptive greenfield rewrite, `e:\projects\01_FLAGSHIPS\manga-studio-native` evolves cleanly from its current modular `src/app/` tree toward full submodule separation:

```
e:\projects\01_FLAGSHIPS\manga-studio-native\
  CLAUDE.md                 ← Synced copy of this authoritative Master Plan
  README.md / DEVELOPMENT.md← Current workstation overview & VS2022/vswhere build guide
  CMakeLists.txt            ← C++20 / Qt 6.10.3 + Windows SDK D3D11 + WIC + ZLIB + third_party/
  CMakePresets.json         ← Portable presets (default / release / quick; no hardcoded user paths)
  vcpkg.json                ← Native package manifest
  scripts/
    build-quick.ps1         ← Portable VS2022/vswhere build + selftest + launch + VRM demo runner
    run-native.ps1          ← Full preset configurator/runner
    verify_exports.py       ← Independent Pillow / pypdf / PyMuPDF export verifier
    legacy/                 ← Archived June 2026 batch helpers
  docs/
    README.md               ← Documentation map (specs, plans, research, archive)
    superpowers/specs|plans ← Wave 10–13 design spec & per-wave implementation plans
    research/               ← Deep GitHub & local ONNX model catalog
    archive/                ← Archived v1/June 2026 docs (zero data loss)
  third_party/              ← Vendored static/runtime libs: clipper2, SQLiteCpp, tinygizmo, minipsd,
                              onnxruntime, lcms2, freetype (+ freetype_config), harfbuzz
  assets/                   ← Brand icon resources (crow-studio-logo.png)
  library/                  ← Built-in JSON templates, tones, SFX, balloons, text, cast
  src/
    render3d/               ← D3D11Context (HW+WARP), VrmTypes, GlbVrmLoader, VrmaLoader,
                               AnimeCharacterBuilder (§13 Parametric Anime Cast), NormalizedBoneRig,
                               PoseEngine (2-Bone IK + Floor Pin + 3D Ruler Projection + SpringBone),
                               LtMangaRenderer, StagePropFactory, GizmoController, Stage3DRhiViewport, WicImageCodec
    ai/                     ← OnnxAiEngine (DirectML + Depth/Cutout/Inpaint/ChromaBoost), KalidoPoseSolver,
                               LocalHttpClient (hardened), ByokKeyStore (DPAPI),
                               AssistGateways (Local + HTTP BYOK), LocalStoryDirector (§35), LocalDiffusionBridge
    app/                    ← Workstation shell, PageRenderer, DocumentModel (Schema v2 + PageSpec),
                               ReaderPreviewDialog, AnimaticDialog (§52 2.5D Timeline),
                               CompliancePreflight (§37), PsdExporter,
      ├── core/color/       ← ColorManager (LittleCMS2 ICC/CMYK soft-proof + gamut warning)
      ├── core/text/        ← JapaneseTextShaper (HarfBuzz TTB + FreeType + W3C jlreq Kinsoku)
      ├── core/units/       ← DocUnits + PageGeometry (mm ↔ 1/1200-in ↔ px)
      ├── core/threading/   ← Snapshot-safe async ExportWorker
      ├── drawing/          ← Tapered StrokeEngine (Clipper2 Union + Analog Grain), StrokeGeometry, VectorEraser
      └── io/               ← TiffWriter (Deflate + ICC 34675), PngMetadata (pHYs),
                               PdfPageBoxPatch (ISO-32000 + /OutputIntents), ZipWriter,
                               BookPublisher (EPUB 3 / Booth), CrowPackManager (§39 signed .crowpack)
```

## §8. Document model

```
DocumentModel
  └── Story (readingDirection: RTL | LTR | VerticalScroll)
        ├── Cast[] (CharacterDefinition: id, version, approvalState, vrmFilePath,
        │           lookOverrides, history[], providerArtifactId)
        └── Page[]
              ├── PanelNode[]
              │     ├── PanelScene3D      (renderState: None | Live | Baked; bluePencilDraftMode;
              │     │                      characters[], 3D set/props[], camera, ltSettings, bakedBlobs+hash)
              │     ├── LayerNode[]       (LT-derived ink/tone/color | vector ink | raster | imported)
              │     ├── SpeechBalloonNode[]
              │     ├── SceneObjectNode[] (2D props / SFX / backgrounds)
              │     └── StrokeNode[]      (vector ink / per-point pressure ribbon / layer assignment)
              ├── PageGuides
              └── PrintSpec / WebtoonSpec (trim/bleed/safe in 1/1200-in units OR 800px scroll geometry)
```

- **`ReadingDirection` (`RTL` | `LTR` | `VerticalScroll`):** Governs panel order/numbering hints, **2-Page Spread View** spine side (right-side binding for Japanese manga vs left-side for Western), balloon auto-ordering, and PDF/EPUB page sequence.
- Geometry stores resolution-independent document units (**1/1200-inch** target; current normalized `[0..1]` panel coordinates migrate deterministically onto physical page geometry). Viewport pixels are never the source of truth; both `PageCanvas` and `ExportPipeline` invoke the shared **`PageRenderer`** at target pixel resolution so exported pixels match canvas composition and remain machine-DPI-independent (§53).

## §9. Project format, blob store, SQLite (document) & Postgres (future cloud)

- **Document persistence (migration path):** Currently `ProjectStore` writes atomic versioned JSON (`studio-session.json` + 5-deep rotating `autosave.json` + named snapshots + `blobs/`). Phase 3 migrates metadata/pages/undo into **`project.sqlite` (WAL mode)** while keeping large binaries (VRM/GLB meshes, baked high-DPI ink/tone PNGs, tile blobs, reference images) inside content-addressed **`blobs/[sha256].blob`**.
- **Why SQLite locally & Postgres server-side:** SQLite is an embedded, copyable single-file document format (Lightroom/Chrome/Fossil pattern — zero daemon, zero port, USB/Dropbox portable). PostgreSQL runs strictly server-side if/when multi-user cloud accounts, credit ledgers, and the v2 marketplace launch (§39, §44).

## §10. Threading model, Undo Coalescing & Shared `PageRenderer`

The UI thread is sacred — nothing blocking (file I/O, mesh parsing, 600 DPI export, HTTP AI calls) runs on it:
- **UI Thread:** Input events (stylus/mouse), tool state, dock/inspector updates, lightweight viewport composite.
- **Render Thread:** Direct3D 11 3D/LT passes (headless offscreen + `QRhiWidget` zero-copy), shared **`PageRenderer`** page rasterization, thumbnail/preview generation.
- **Worker Pool:** Mesh loading, compression, SQLite/JSON/blob persistence, autosave rotation, AI `AssistGateway` HTTP calls, thread-safe `ExportWorker` over `DocumentSnapshot`, preflight checks.
- **Undo Coalescing & Delta Stack (fixes codebase snapshot bottleneck):** `StudioSession.cpp` currently deep-copies the full `ProjectDocument` at ~130 call sites. Phase 1 enforces **Undo Coalescing** on all live interactive 3D/camera/bone/light drags (`pushUndo = false` mid-drag, committing a single undo step on mouse release); Phase 3 upgrades undo storage to per-page Copy-on-Write / delta commands (`QUndoStack`).
- **`ExportPipeline` Preflight Snapshot Fix:** `ExportPipeline::runPreflight()` currently returns an error when constructed from an immutable `DocumentSnapshot` (`if (!m_session)`). Phase 1 fixes `runPreflight()` to inspect `document()` uniformly so background `ExportWorker` preflights succeed reliably.

## §11. Performance budgets — 2D and 3D (hard phase gates)

| Metric | Target |
|---|---|
| 2D stroke preview latency (stylus → screen) | **< 16 ms** (60 fps) |
| Canvas repaint @ 100% / 400% zoom | **< 8 ms** / **< 16 ms** |
| Interactive 3D panel posing framerate | **≥ 30 fps** (≥ 60 fps target on RTX-class GPU) with up to 4 posed VRM characters |
| Single-panel LT render @ preview resolution | **< 250 ms** on D3D11 hardware; **< 3 s** on WARP software fallback |
| Full-cast multi-character LT render (4 chars + set) | **< 8 s** even on WARP software fallback |
| Loaded VRM character memory footprint | **< 40 MB** avg in GPU/RAM LRU cache (max 8 active characters, evicting unused cast) |
| Cold project open (50 pages / 200 pages) | **< 3 s** / **< 8 s** (with SQLite + lazy asset loading in Phase 3) |
| Autosave UI pause (50 pages) | **< 200 ms** |
| Undo / Redo step | **< 50 ms** |
| App memory ceiling (50p / 200p) | **< 800 MB** / **< 2 GB** RSS; 4 GB minimum system RAM |
| GPU requirement | **None** — transparent fallback to `D3D_DRIVER_TYPE_WARP` (3D) + `Blend2D`/`QPainter` (2D) |

---

# Part III — The Cast System (the moat)

## §12. Character model & VRM `NormalizedBoneRig` math

A character is a persistent, posable 3D humanoid entity:
- **VRM 0.0 & VRM 1.0 via `NormalizedBoneRig` (critical coordinate & rest-pose fix):** VRM 0.0 (`extensions.VRM`) faces `-Z` and bakes T-pose bone rotations to identity (`[0,0,0,1]`), whereas VRM 1.0 (`extensions.VRMC_vrm`) faces `+Z` and preserves non-identity authoring rest rotations. Applying raw Euler poses directly to glTF nodes twists VRM 1.0 skeletons! `GlbVrmLoader` normalizes facing into unified `+Z` studio space, captures world rest orientations ($R_{\text{rest}}$) once on load, and `NormalizedBoneRig` evaluates every preset, gizmo, `.vrma`, and Photo-to-Pose via:
  $$R_{\text{raw\_local}} = R_{\text{parent\_rest}}^{-1} \cdot R_{\text{norm\_local}} \cdot R_{\text{bone\_rest}}$$
  ensuring identical anatomical poses across VRM 0.0, VRM 1.0, and the built-in mannequin, with full support for up to **256 joints per skin** (hair/skirt/accessory bones in real VRoid avatars).
- **Saved Looks & `.crowchar` package:** Combines source VRM/mesh ref, look overrides (tint, MToon/lilToon shade ramp, outline multiplier, morph sliders), proportion tweaks, and preview thumbnail.

## §13. Character customization (phased V1.0 → V1.5)

- **V1.0 (Pragmatic Launch — VRM-First + Look Customizer):**
  - Import any existing `.vrm` (VRoid Studio, Booth.pm, Blender VRM Add-on) or `.glb` prop/character, plus a built-in articulated mannequin and curated **starter cast** bundled in-app.
  - **In-app Look Customizer:** Adjust overall height, head-to-body ratio (chibi/teen/seinen presets), limb lengths, expression blendshapes, MToon/lilToon base/shade colors, hair/eye hue shift, line thickness factor, and attach `.glb` accessories/props to hand/head sockets — creating unlimited distinct variants cleanly without building a 3D hair sculptor first.
- **V1.5 / V2.0 (Native Parametric Anime Builder):**
  - Full modular anime head/hair/body/outfit builder using **native anime base meshes + morph targets** *(explicitly rejecting restyling realistic human meshes into anime — realistic facial topology breaks under cel-shaded anime NPR normals)*.
  - Optional stretch goal: **Look-from-Reference** suggesting starting morph/color parameters from an uploaded character sheet, strictly initializing the 3D asset (never replacing it).

## §14. Posing — manual, gizmos, library, and 2-second Photo-to-3D-Pose

- **Manga Pose Presets & `tinygizmo` Direct Control (V1.0–1.5):** Built-in humanoid Euler/quaternion pose library (`Neutral`, `Hero Confident`, `Action Punch`, `Dramatic Guard`, `Over Shoulder`, `Seated Calm`) applied retargetably across *any* VRM 0.0, VRM 1.0, or mannequin rig, paired with **`ddiakopoulos/tinygizmo`** 3D gizmos directly in panel space + curated **Hand Pose Grid** (fist, point, grip, peace, open palm, sword hold).
- **VRMA (`.vrma`) Retargeting (Phase 2):** Standard `VRMC_vrm_animation` cross-character retargeting powered by `ozz-animation`.
- **2-Second Offline Photo / Webcam-to-3D-Pose (Phase 2 killer feature):**
  - Drag or paste *any* reference photo, rough doodle, or quick webcam snapshot of yourself posing onto a character → local offline **`microsoft/onnxruntime`** (`RTMW3D` / `MediaPipe` whole-body + hands, informed by `SAM3DBody-cpp`) predicts 3D keypoints → **`yeemachine/kalidokit`** kinematics solver ported to C++20 converts keypoints into smoothed VRM humanoid bone rotations + facial blendshapes with **anime proportion & joint clamping** → instant editable 3D pose in <2 seconds offline.
- **Expressions, Gaze & Spring Bones:** Continuous blendshape expression sliders (`Happy`, `Angry`, `Sad`, `Surprised`, `Blink`), eye look-at camera/target lock, and settle-and-freeze Verlet spring bones for hair/skirts.
- **2-Character Interaction Staging Presets:** 1-click multi-character scene setups (*Dialogue Over-Shoulder*, *Face-Off*, *Action Clash*, *Shoulder Grab*) auto-positioning two VRM rigs relative to each other with matched ground height and unified lighting.

## §15. Panel camera, Shot-Reverse-Shot & "Anime Foreshortening Lie"

- **Per-panel camera & Shot-Reverse-Shot:** Position, FOV/focal length (24mm wide dynamic action → 85mm compressed portrait), 6 manga angle presets (`Bust`, `Full Body`, `Close-Up`, `Hero Low-Angle`, `High Dramatic`, `Three-Quarter`), auto-frame-to-panel, live rule-of-thirds/safe-area guides, plus a 1-click **Shot-Reverse-Shot Flip** button that mirrors the camera across the 180-degree dialogue axis to generate reverse reaction panels instantly.
- **Anime Foreshortening Lie (Dynamic Perspective Boost):** Real 3D lenses look stiff in manga punch/kick/sword cuts where traditional artists exaggerate foreground limbs. A single **"Foreshortening Punch"** slider per bone/socket subtly scales bones closer to the camera along the view vector (1.0× natural → 1.35× dynamic shōnen impact), instantly fixing sterile CG proportions.

## §16. 3D staging — sets, props, and AI `.glb` drop-ins

Solving perspective backgrounds once:
- Place modular **3D rooms/streets/furniture** or **AI-generated 3D `.glb` props** (`Tencent-Hunyuan/Hunyuan3D-2`, `microsoft/TRELLIS`, `VAST-AI-Research/TripoSG` / Tripo / Meshy in Phase 4 §34) inside `PanelScene3D`.
- Floor/surface snapping, character hand-socket snapping, real-world height scale ruler against characters, and **Set Reuse** across every panel in a scene so the hero's classroom never warps topology or window placement between cuts.
- Per-set directional/rim lighting rigs drive all characters + props consistently so cast shadows and halftone lighting unify automatically.

## §17. Character versioning & per-panel opt-in migration

Updating a Saved Look creates a new `characterVersionTag` (old versions remain intact). Every placed `Panel3DCharacter` tracks its version tag; panels referencing an older Look display a non-intrusive *"Update Look Available"* badge and **never auto-mutate without explicit user confirmation** panel-by-panel.

---

# Part IV — The Library and Drag-and-Drop

## §18. The Materials Library

Three asset sources, cleanly badged: **Built-In**, **Personal Imported** (VRM/GLB/VRMA/PNG), and **Accepted AI Assist** (tagged with AI provenance for §37 preflight).

Categories: *Characters (VRM / `.crowchar`)*, *Poses (Presets / VRMA / Photo-to-Pose)*, *Expressions & Hand Sets*, *Outfits & Accessories (GLB)*, *Props & Weapons*, *3D Sets (Interiors/Exteriors)*, *2D Backdrops*, *Screentones*, *Balloon Styles*, *SFX Presets*, *Panel Templates*, *Ink Brushes*, and *StyleFormPacks* (§23, §39).

## §19. The drag-and-drop construction model

| Drag this | Onto this | Result |
|---|---|---|
| Character (VRM / `.crowchar`) | Empty panel | Enters `Live` 3D scene, scaled and auto-framed to panel |
| Pose (`.vrma` / Preset) | 3D character | Retargets skeleton pose cleanly; Look, outfit, and props unaffected |
| Photo / Reference Image | 3D character (Pose Drop) | Offline ONNX pose estimator fits the character to the reference photo's pose (§14) |
| Expression / Hand Set | 3D character | Applies blendshape / finger rig weights non-destructively |
| Prop (`.glb`) | Character hand socket / floor | Snaps to hand grip or nearest valid horizontal surface with fallback warning if unmatched |
| 3D Set | Panel | Assigns stage geometry & lighting; reframes camera cleanly (prompts if replacing existing set) |
| Screentone / Balloon / Template | Panel / Page | Applies tone, creates editable balloon, or updates page gutter grid |
| StyleFormPack | Page / Project | Pins unified LT line curve, halftone pitch/angle, and cel-shade palette |

Every drop is **one atomic undoable command**.

## §20. Object placement & occlusion

True 3D depth occlusion handles characters behind desks, holding railings, or standing in crowds without manual masking layers; z-order overrides and 2D layer interleaving handle deliberate comic overlap effects (e.g., an arm breaking out of a panel border).

---

# Part V — Render and Consistency

## §21. The 4-Pass Anime-Grade LT (Lines & Tones) Render Pipeline

Standard 3D edge detection looks noisy on clothing folds, breaks on transparent hair/glasses, and turns anime faces muddy. Crow Studio's **4-Pass Direct3D 11 HLSL pipeline** (note: glTF/VRM top-left UV origin matches D3D11 natively with zero V-flip) solves all three explicitly:

```
3D Panel Scene (VRM Characters + 3D Set + Props + Camera + Key/Rim Light)
        │
        ▼
[Pass 0: Directional Shadow Map (`2048×2048 D32_FLOAT` + PCF)]
  └── Grounds characters onto floors/sets and casts crisp dramatic shadows across scene
        │
        ▼
[Pass 1: Opaque + `MASK` Alpha-Cutout MRT G-Buffer]
  ├── Geometry Skinning (up to 256 joints/skin, DirectXMath / StructuredBuffer, NormalizedBoneRig)
  ├── Proxy-Sphere Face Normal Transfer (smooths cheek/nose/brow normals on ANY imported VRM)
  ├── Optional SDF Face Shadow Map Evaluation (`lilToon` / `sdf_shadow_threshold_map` technique)
  ├── MToon / lilToon 2-Step Lit/Shade + PCF Shadow + Alpha Cutout (`doubleSided`, `clip()`)
  └── Multiple Render Targets:
        • RT0: MToon Lit + Shaded Albedo (RGBA8)
        • RT1: Smoothed View Normals + Linear View Depth (RGBA16F)
        • RT2: Object/Material ID + MToon `outlineWidth` Face-Suppress Mask + Luminance (RGBA8)
        + Inverted-Hull Silhouette Pass (distance-modulated backfaces)
        │
        ▼
[Pass 1.5: Forward Depth-Sorted Transparency (`BLEND`)]
  └── Renders anime glasses, translucent bangs, tears, and glass windows cleanly atop G-Buffer
        │
        ▼
[Pass 2: HLSL Manga LT Compositor — Export-DPI Accurate + Drama Effects]
  ├── Ink Layer (`RGBA`, transparent BG):
  │     3×3 Sobel on Depth + Normals + Material ID + Texture Luminance,
  │     modulated by distance & face-suppression mask (no black blobs over eyes!)
  │     + Rim-Light White Knockout (逆光): crisp white rim stroke separating dark hair from dark tones
  ├── Tone / Color Layer:
  │     • Depth-Fog Atmospheric Screentone Fade (progressively lightens distant backgrounds/crowds)
  │     • Mode 0 — B&W Screentone: Rotated (45°) clustered-dot ordered halftone + angled Crosshatch crevices + solid black ink
  │     • Mode 1 — Greyscale: Stepped tankōbon cel/greyscale wash bands + PCF shadow bands
  │     • Mode 2 — Webtoon Color: Crisp MToon cel-shading + colored shadow shifts + Rim Knockout
  └── Object Mask Layer: Crisp per-object alpha IDs for 3D depth speedlines & AI masking
```

All line widths, halftone dot pitches, crosshatching frequencies, and dithering screens scale mathematically against **export target DPI** (never stretched from a low-res viewport screenshot), ensuring deterministic, print-clean moiré-free output across machines (§53).

## §22. Live 3D versus Baked 2D — `Live`/`Baked` & `Blue Pencil Draft Mode`

- Every 3D panel explicitly tracks `PanelRenderState`: **`Live`** (driven dynamically by `PanelScene3D`) or **`Baked`** (`Freeze to Raster` saves SHA-256 content-addressed ink/tone/color PNG layers into `blobs/`, preserving `PanelScene3D` as frozen provenance).
- **`Blue Pencil Draft Mode` (`青鉛筆`, 1-click Working Artist toggle):** Renders `Live` 3D LT linework in pale non-photo cyan-blue (`#4DA6FF`, ~35% opacity) on canvas with `excludeFromExport = true` so hand-inkers trace crisp G-pen ink over exact 3D anatomy and automatically hide the 3D underdrawing on final export.
- **Never implicit:** Converting `Live` → `Baked` is always an explicit user button (`Freeze to Raster`).
- **Protecting manual ink:** Returning a `Baked` panel to `Live` or performing a destructive re-render checks for existing manual strokes/layers and prompts the user clearly (Phase 2 adds visual pixel-diff preview overlays + best-effort object-anchored stroke reprojection).

## §23. The consistency contract

Identity guarantees **who** the character is; the Consistency Contract guarantees **how the book looks**:
1. **Geometry:** Solved trivially by same VRM/mesh + version tag (§17).
2. **`StyleFormPack` Render Binding:** Ink thickness curve, normal/depth edge thresholds, screentone pitch/angle, and tone bands bind to the **Project / Active `StyleFormPack`**, not ad-hoc per panel (panel overrides are explicit, badged, and flagged in preflight §37).
3. **Project Default Lighting:** Key/rim azimuth defaults prevent light flipping randomly cut-to-cut unless overridden intentionally.
4. **Page-Level Stylisation (for optional AI finish):** If AI style pass is used, conditioning anchors on fixed seed, project style reference sheet, and multi-panel context — and **the untouched LT render must always look publishable on its own**.

## §24. The opt-in AI style pass (2026 Dual-Path Architecture)

When a creator explicitly runs AI Finish on a panel or page:
- **Exact geometric conditioning:** Feeds the *exact* rendered line/depth/normal/ID passes from §21 (zero lossy image-to-pose preprocessors).
- **Primary Path (2026 In-Context / Multi-Reference):** Cloud BYOK/Gateway adapters targeting **FLUX Kontext** or **Gemini Multimodal Reference Editing** receiving `(LT Line/Shaded Render + Character/Style Reference + Strength Cap)`, preserving character silhouette while painting atmospheric lighting, painterly webtoon texture, or detailed foliage backgrounds. Region ID masking restricts AI strictly to selected masks (e.g., *background only*, preserving 100% hand/3D characters clean!).
- **Secondary / Offline Path:** ControlNet-Union / `ComfyUI` local workflow graph adapter for creators running local models.
- **Structural-Agreement Guard:** Re-extracts line edges from returned pixels and compares IoU/SSIM against Pass 2's `inkLayer`; flags/rejects anatomy hallucinations before acceptance.

## §25. Colour, greyscale, mono paths & ICC handling

One unified document outputs **Pure Monochrome** (1200 DPI ink + 600 DPI halftone TIFF/PDF), **Greyscale** (600 DPI tankōbon), and **Full Color** (Webtoon vertical PNG strips + RGB/CMYK covers) via LittleCMS ICC soft-proofing in Phase 3.

---

# Part VI — Page Studio

## §26. Panels, gutters, Spread View, Name Wall & 3D Depth-Aware Speedlines

- Panel drafting, split/merge, polygonal/slant cuts, customizable gutter presets, snap-to-grid/panels/guides, 1/2/3-point perspective rulers snapped to the panel's 3D camera horizon!
- **2-Page Spread View (`見開き`) & Storyboard Name Wall (`ネーム`):** Toggle facing two-page spreads (automatically obeying `RTL` right-binding or `LTR` left-binding `ReadingDirection`) for double-page spread choreography, plus a multi-page thumbnail Storyboard Wall to inspect pacing and page-turn hooks across an entire chapter at a glance.
- **3D-Anchored Speedlines & Focus Lines (`集中線`):** Pick a character bone (head, fist, torso) and drag intensity → automatically focuses radial impact lines on that 3D joint and **masks lines behind the character** using the 3D Depth/ID mask pass (§21) in one click.

## §27. Mixed 2D / 3D layer stack

A panel's layer tree cleanly mixes LT-derived layers (`3D Ink`, `3D Tone`, `3D Color`, or `Blue Pencil Underdrawing`), Vector Ink layers, Hand Raster layers, Imported Images, and Balloons/SFX with standard blend modes (`Multiply`, `Screen`, `Overlay`, etc.), layer opacity, locking, clipping masks, and groups.

## §28. Manga-first paint & ink engine (Fixing `StrokeEngine` Taper)

Built around what manga artists actually ink with every day:
1. **Variable-Width Tapered Ribbon Vector Ink (Fixes real codebase bug):** `StrokeEngine::paintSmoothStroke()` currently reads only `stroke.points.first().pressure` and draws flat constant-width Ink lines. Phase 1 upgrades Ink rendering to **Tapered Ribbon Polygon** construction from per-point pressure + velocity/entry-exit nib taper, paired with a zero-dependency **~250-LOC C++20 One-Euro Filter + Spring-Mass Stabilizer** (implementing `google/ink-stroke-modeler`'s algorithm cleanly with **zero `abseil-cpp` CMake bloat**). Phase 3 adds Bezier node handles, post-stroke width adjustment, and **`AngusJohnson/Clipper2`-powered Vector Erase-Up-To-Intersection** (draws across overhanging cross-lines and snaps cleanly to line intersections in one flick).
2. **Raster Paint & Halftone Brushes:** GPU D3D11 / `Blend2D` tiled raster brush + tone paint-in/erase-out workflow (`libmypaint` dynamics optional for painterly webtoon brushwork).

## §29. Text — vertical Japanese done properly (`w3c/jlreq`)

- Built directly on **`w3c/jlreq`**, **`HarfBuzz`** (`HB_DIRECTION_TTB`, `vert`/`vrt2`, `vmtx`/`VORG` vertical glyph metrics), and `FreeType` in Phase 3 (replacing Qt's current basic rotated/character-stacked fallback in `PageCanvas`).
- Authentic vertical *tategumi*, *kinsoku shori* line-break rules, upright *tate-chu-yoko* numbers/short Latin runs, automatic *ruby* furigana alignment, balloon tails & auto-fit, and horizontal multi-language lettering with translation-layer toggle for global comics.

## §30. Screentones & halftone screening

Dot, line, hatch, crosshatch, noise, and gradient tones computed mathematically at output DPI using clustered-dot ordered dithering (plus custom bitmap tone patterns), paintable and erasable at uniform dot density without muddy scaling moiré.

## §31. PSD / CSP interoperability

Non-destructive `.psd`/`.psb` read and write via **`EmilDohne/PhotoshopAPI`** (C++20, active `v0.9.1+` with nested groups, masks, blend modes, 8/16/32-bit, RGB/CMYK/Gray) and `MolecularMatters/psd_sdk` conservative fallback — letting working artists import existing CSP/Photoshop pages cleanly and take Crow Studio layered outputs anywhere.

---

# Part VII — Assist

## §32. Provider-agnostic Assist Gateway & BYOK-First Rollout

An abstract capability contract (`ProviderTypes.h`, `AssistGatewayClient`) separating internal Studio jobs from external vendor APIs:
- `text_reasoning` (Story Tab script parsing → panel beats & dialogue slots)
- `image_finish_conditioned` (FLUX Kontext / Gemini reference editing / ComfyUI ControlNet)
- `prop_to_3d_glb` (`Tencent-Hunyuan/Hunyuan3D-2` / `microsoft/TRELLIS` / `VAST-AI-Research/TripoSG` / Tripo / Meshy text/sketch → `.glb` mesh)

**BYOK-First (Bring Your Own Key) Strategy:** Through Alpha and Early Access (v1.0–v1.2), creators plug in their own encrypted local API keys (Claude, Gemini, fal.ai, Replicate/Tripo, or local ComfyUI endpoint `localhost`). This delivers full AI flexibility from day one with **$0/month backend server liability, $0 tax/merchant-of-record burden, and $0 credit-fraud surface** for a 1–2 person team while the managed cloud tier (§36) matures.

## §33. The 18-state job machine

Implemented cleanly in `DocumentModel.h` (`AssistJobState`) — **all 18 states**:
1. `Draft` → 2. `CreditReservePending` → 3. `CreditReserved` → 4. `DispatchPending` → 5. `Dispatched` → 6. `Running` → `{7. ReconcilePending | 8. Succeeded | 15. FailedRetryable | 16. FailedTerminal}` → 9. `Offered` → `{10. Accepted | 11. Rejected}` → 12. `Reverted`, with `13. CancelRequested` → `14. Cancelled` and `17. RefundPending` → `18. Refunded`.

Idempotency keys prevent double-charges on retries or crashes; `ReconcilePending` resolves in-flight jobs after disconnects; BYOK mode maps `CreditReserve*` as local zero-cost pass-throughs while keeping the exact same state machine and test surface intact.

## §34. Allowed and forbidden AI jobs

- **Strictly Forbidden (blocked in UI, Gateway, and Adapters — zero override):**
  - Generating a complete multi-panel comic page from one prompt.
  - Modifying an approved character's locked 3D identity/outfit geometry silently.
  - Relocating/rewriting placed dialogue balloons automatically.
  - Overwriting user hand-drawn ink or `Baked` pixels without review/Accept.
- **Explicitly Allowed (Opt-In, Reviewable):**
  - Structured Story Tab parsing (§35).
  - Conditioned AI Finish / Background Paint over `Live` or `Baked` LT + ID masks (§24).
  - **Text/Image-to-3D Props & Environment Pieces (`.glb`)** snapped into 3D panel scenes (§16) *(humanoid cast remains VRM-based)*.
  - Local reference-sheet look parameter suggestions (§13, stretch goal).

## §35. Story Tab

Structured prose-to-storyboard assistant: turns script scenes into editable panel beat cards (`camera`, `cast needed`, `pose hint`, `3D set needed`, `dialogue drafts`) and highlights missing cast/sets with one-click shortcuts into Look Customizer or Library — never overwrites panel order or writes unsolicited plotlines.

## §36. Credits & BYOK

In BYOK mode, cost estimates display token/image estimator ranges directly against the user's provider. In future managed Cloud mode (§44), credits never expire, reserve on dispatch, refund automatically on provider error/pre-output cancel, and **do not refund when rejecting a valid generated output** (stated explicitly before first dispatch).

---

# Part VIII — Publish

## §37. Export profiles, Platform AI-Compliance Preflight & Clean-Room Certificate

| Profile | Format | Resolution & Color |
|---|---|---|
| Print — B&W Manga | TIFF + Print PDF | 1200 DPI ink / 600 DPI screened tone (Mono/CMYK/Gray) |
| Print — Greyscale | TIFF + Print PDF | 600 DPI Greyscale |
| Webtoon Vertical | PNG strip sequence (sliced by platform max height) | 800px / 1600px width, sRGB Color or Mono |
| Web Chapter / Doujinshi | PNG sequence / A5 600 DPI | 150–600 DPI |
| E-Book | EPUB 3 | 300 DPI |
| Portfolio / Proof | JPEG sequence / PSD | 72–300 DPI / Layered PSD |

**Upgraded Export Preflight runs before output:**
1. Geometry & print hygiene: bleed/trim/safe margins, balloon text overflow, embedded fonts, unrendered/stale `Live` 3D scenes, missing Look updates, halftone moiré warnings.
2. **Platform AI-Compliance & Clean-Room Check:** Tracks per-layer provenance across every page:
   - Zero generative AI layers used → emits an optional verifiable **`CLEAN_ROOM_PROVENANCE.json` / summary report** confirming 100% human-directed 3D staging + LT shading + 2D ink (ready for strict no-AI upload rules on **Tapas** and **WEBTOON Contests**).
   - Generative AI Finish or AI-generated `.glb` props present → flags **Tapas (AI disallowed)** and **WEBTOON Official Contests** before export, and auto-generates exact **Amazon KDP (`AI-Generated` vs `AI-Assisted`)** and **Steam (`Pre-Generated AI` disclosure)** checklist summaries!

## §38. Publishing targets & Webtoon Mobile-Pacing Preview

Direct export presets for **Naver/WEBTOON Canvas** (800×1280 auto-slicing + real-time phone-viewport scroll simulator to test vertical panel breathing room), **Tapas**, **Amazon KDP** (trim/spine/bleed presets), **Comic Market / Doujinshi** (B5/A5 600 DPI mono), and **Booth.pm** digital zip packages.

---

# Part IX — Platform (v2.0+)

## §39. Marketplace & `.crowpack` ecosystem (curated launch)

Curated launch first (first-party + invited creators) before public creator uploads:
- **Sellable items:** `.crowchar` Looks/morph packs, `.vrma` pose packs, hand/expression banks, modular 3D sets & `.glb` props, halftone screentones, brush/balloon/SFX packs, `StyleFormPack` bundles.
- **Format:** Signed `.crowpack` archive with manifest, schema compatibility range, asset hashes, usage notes, and preview thumbnail.
- **Economics:** Creator-friendly split (~50/50 following Daz/Reallusion precedent, revisited before launch), KYC + Stripe Connect payouts + Merchant-of-Record tax handling.

## §40. Content policy & safety

Mandatory regardless of monetization:
- **Zero-tolerance bright line:** Absolute prohibition on sexual or sexualized depictions of minors under any style or framing.
- **Moderation & reporting:** Basic reporting, AI-provenance tagging, and moderation tooling before any public community/upload showcase ships.

## §41. Day-1 schema hooks

`DocumentModel` and library manifests carry stable string IDs, `characterVersionTag`, `aiProvenanceTag`, and `schemaVersion` fields from Phase 1 onward so v2.0 features never break old chapters.

## §42. Community & Look Recipe Exchange

Opt-in chapter showcase + **Look Recipe Exchange** for sharing parametric sliders, MToon/lilToon palette configs, and Pose/Camera presets across the community.

---

# Part X — Open-Source & GitHub Stack (Pure Technical Selection)

> **Full Deep-Dive Catalog:** [`docs/research/2026-12-25-github-repo-deep-research.md`](docs/research/2026-12-25-github-repo-deep-research.md) *(mirrored under `e:\projects\03_PLANS_AND_PERSONAL\plans\crow-studio\`)* classifies active vendored dependencies, zero-dependency ONNX weight drops, IK/shader references, Wave 12–13 queues, and explicitly rejected bloat repos.

## §43. High-ROI GitHub repositories by subsystem (ranked purely by capability & speed)

| Subsystem | GitHub Repositories | Exact Problem Solved & Where It Plugs In |
|---|---|---|
| **3D VRM / glTF / IK / Starter Assets** | **`guillaumeblanc/ozz-animation`** · **`ddiakopoulos/tinygizmo`** *(vendored)* · **`vrm-c/UniVRM`** · **`spnda/fastgltf`** · **`infosia/VRM.h`** · **`zeux/meshoptimizer`** · **`microsoft/DirectXTex`** · `jkuhlmann/cgltf` · `vrm-c/vrm-specification` · `V-Sekai/godot-vrm` · `pixiv/three-vrm` · `ruyo/VRM4U` · **`ffunch/vrm-avatar-maker`** · **`ANonABento/lochara`** · **`M3-org/CharacterStudio`** | **`tinygizmo`** runs 3D viewport bone/prop manipulators inside `GizmoController`. **`ozz-animation`** (`IKTwoBoneJob`) is the top target for natural hand/foot IK dragging in `PoseEngine`. **`UniVRM`** provides exact MToon / blendshape semantics; `fastgltf` + `meshoptimizer` + `DirectXTex` handle optional heavy-VRM/WARP speedups. **`vrm-avatar-maker`**, **`lochara`**, and **`CharacterStudio`** supply CC0 modular VRM assembly patterns for better starter characters. |
| **Qt GPU & Anime NPR / Halftone Line Art** | **`Qt 6.10 QRhiWidget`** *(active)* · **`lilxyzw/lilToon`** · **`ColinLeung-NiloCat/UnityURPToonLitShaderExample`** · **`akasaki1211/sdf_shadow_threshold_map`** · **`JSandusky/HLSL-Toon-Shader`** · **`nvpro-samples/vk_toon_shader`** · **`mochiya-labs/three-liltoon`** · `Santarh/MToon` · **`johnisking/godot-manga-screentone`** · **`Joy-less/MangaShader`** · `libretro/glsl-shaders` (`cmyk-halftone-dot`) · Blender Grease Pencil Line Art (`blender/blender`) · `manga109/manga109api` | Active zero-copy `QRhiWidget` D3D11 viewport in `Stage3DRhiViewport`. `lilToon`, `NiloCat`, `JSandusky/HLSL-Toon-Shader` (hat/bang shadows, MSDF linework), `nvpro-samples/vk_toon_shader` (silhouette/depth/ID edges), and `sdf_shadow_threshold_map` drive HLSL anime NPR shading in `LtMangaRenderer`; `godot-manga-screentone`, `MangaShader`, and Blender Line Art inform halftone contrast & joint crease filtering. |
| **Local AI Pose, Hands, Depth & Selection (ONNX/C++)** | **`microsoft/onnxruntime`** *(DML 1.22.1 vendored)* · **`open-mmlab/mmpose` (`RTMW3D`)** · **`Tau-J/rtmlib`** · **`hexiangdong2020/human_onnx_deploy`** · **`IDEA-Research/DWPose`** (`onnx`) · **`facebookresearch/wilor`** · **`geopavlakos/hamer`** · `isarandi/metrabs` · **`AmmarkoV/SAM3DBody-cpp`** · **`yeemachine/kalidokit`** *(C++ ported)* · **`fabio-sim/Depth-Anything-ONNX`** · **`spacewalk01/depth-anything-tensorrt`** · **`Acly/vision.cpp`** (`BiRefNet`/`SAM`/`ESRGAN`) · **`Yummy198913/MobileSAM-ONNXRuntime`** · **`zz990099/sam2_cpp`** · `vietanhdev/samexporter` · `Zeyi-Lin/HivisionIDPhotos` | `onnxruntime` DirectML executes local models in `OnnxAiEngine.cpp`. Upgrading MoveNet Thunder → **`RTMW3D`** (`rtmlib` C++ SimCC port) or **`DWPose` ONNX** + **`WiLoR`/`HaMeR`** solves Z-depth & 30-bone hand posing. **`Depth-Anything-ONNX`** extracts panel depth/occlusion from 2D photo backdrops; **`MobileSAM-ONNXRuntime`** / **`sam2_cpp`** / **`Acly/vision.cpp`** (`BiRefNet`) enable 1-click smart Magic Wand & clean character cutouts in C++ without Python. |
| **Local Diffusion, Manga Lineart, Inpaint & 3D Props** | **`leejet/stable-diffusion.cpp`** · **`Acly/krita-ai-diffusion`** · **`zhenglinpan/AniLines-Anime-Lineart-Extractor`** · **`ljsabc/MangaLineExtraction_PyTorch`** · `Mukosame/Anime2Sketch` · `hepesu/LineDistiller` · `hmohlberg/ImageEditor` (Qt6 + LaMa ONNX) · `advimman/lama` · **`k-omiq/Bear`** (`lama-manga.onnx`) · `natethegreate/Screentone-Remover` · `dmMaze/comic-text-detector` · `kha-white/manga-ocr` · `zyddnys/manga-image-translator` · `BalloonsTranslator/BalloonsTranslator` · **`lllyasviel/IC-Light`** · `lllyasviel/Paints-UNDO` · `ashukae/ComfyUI-MangaScreen` · **`Stability-AI/stable-fast-3d`** · **`Tencent-Hunyuan/Hunyuan3D-2` (`2.1`)** · **`microsoft/TRELLIS` (`TRELLIS.2`)** · **`VAST-AI-Research/TripoSG`** | **`stable-diffusion.cpp`** delivers pure C/C++ GGML SD/FLUX/ControlNet down to <=4 GB VRAM; **`Acly/krita-ai-diffusion`** provides Qt-to-ComfyUI ControlNet/Inpaint UX patterns; **`AniLines`** / **`MangaLineExtraction`** extract clean ink lines across screentones; **`hmohlberg/ImageEditor`** shows Qt6 + LaMa ONNX inpainting for photo/text cleanup; **`IC-Light`** relights foreground subjects into panel backgrounds; **`SF3D`**, **`TripoSG`**, **`Hunyuan3D-2`**, and **`TRELLIS`** power local `.glb` prop generation. |
| **2D Vector Ink, Noise, SQLite, Export & Profiling** | **`AngusJohnson/Clipper2`** *(vendored)* · **`Auburn/FastNoiseLite`** · `mypaint/libmypaint` · `google/ink-stroke-modeler` *(One-Euro algorithm ported)* · `Blend2D/blend2d` *(deferred)* · `KDE/krita` *(queue ref)* · **`ShadobaDev/minipsd`** *(vendored)* · **`madler/zlib`** *(linked)* · `richgel999/miniz` · **`harfbuzz/harfbuzz`** (`hb-directwrite`) · **`freetype/freetype`** · **`mm2/Little-CMS`** · **`SRombauts/SQLiteCpp`** *(vendored)* · `aseprite/laf` · `w3c/jlreq` · **`wolfpld/tracy`** | **`Clipper2`** powers intersection erase; **`FastNoiseLite`** supports analog ink wobble/paper grain; **`SQLiteCpp`** backs `.crow` WAL persistence; **`minipsd` + `zlib` + `lcms2`** handle layered PSD & CMYK ICC print PDF/TIFF in Wave 12 (replacing rejected **`PhotoshopAPI`**); **`harfbuzz` + `freetype`** handle `HB_DIRECTION_TTB` Japanese vertical shaping (`aseprite/laf` & `hb-directwrite` as OS font refs, replacing rejected **`libraqm`**); **`tracy`** instruments 100-page §11 benchmarks. |

*Engineering discipline:* Keep the build graph lean — actively link compact C/C++ static targets (`Clipper2`, `SQLiteCpp`, `tinygizmo`, `minipsd`, `zlib`, `harfbuzz`, `freetype`, `lcms2`), drop-in upgrade `.onnx` models on our existing `onnxruntime` DirectML runner before adding Python bridges, avoid multi-hundred-target dependency trees (`abseil-cpp`, `PhotoshopAPI`/OpenImageIO), and port targeted math/shaders in-house (`kalidokit`, `One-Euro`, `lilToon`, `vk_toon_shader`, `Blender Line Art`).

---

# Part XI — Business & Operations (Optional Framework)

## §44. Pricing & licensing (undecided; tension documented cleanly)
Two viable models for whenever commercialisation is evaluated:
1. **CSP-style accessible Core App ($39–$59 perpetual) + optional Pro Packs:** Predictable cashflow without needing Day-1 marketplace scale.
2. **Daz 3D Model (Free Core Studio + 50/50 `.crowpack` Marketplace + Managed Cloud Credits):** Maximises adoption funnel for booth/VRoid/webtoon creators and feeds marketplace volume. **Current lean if sold:** Core free/low-friction + BYOK free forever + optional Cloud/Marketplace tiers.

## §45. Unit economics
Deferred cleanly until pricing model and Cloud Assist provider unit costs stabilize; managed Cloud Credits (v1.5+) must stay margin-positive with hard per-job reserve/confirm accounting (§33).

## §46. Go-to-market for a 1–2 person studio
**"Show the 100-panel character drift + ugly 3D look problem — then show Crow Studio solving both in 10 seconds."** Target **VRoid/Booth.pm VTuber/3D avatar creators** (who already own VRM characters and want to make comics!) and **Webtoon Canvas writers/artists** via process videos building real multi-page chapters.

## §47. Support, legal, compliance & privacy
Plain-English EULA + Privacy Policy reflecting §6.1's local-first guarantee, upfront non-refundable credit rule (§36), Merchant-of-Record (Paddle/Lemon Squeezy) for VAT/tax compliance if sold, and explicit moderation budget (§40) before public uploads exist.

---

# Part XII — Execution

## §48. Release ladder
**v0.5 Vertical Slice (Phase 1)** → **v0.8 Creator Alpha (Phase 2: Anime Face NPR + Photo-to-Pose + 3D Speedlines + Look Customizer)** → **v1.0 Production Candidate (Phase 3: SQLite WAL + Vector Erase-to-Intersection + HarfBuzz + LittleCMS + PSD + Clean-Room Certificate)** → **v1.2 BYOK AI Assist (Phase 4)** → **v2.0 Native Parametric Builder + Cloud/Marketplace (Phase 5)**.

## §49. Benchmarks & Market Validation Gates
Every release tracks concrete gold-set quality against Clip Studio Paint EX + pure-AI comic tools across 5 fixed test pages: 3D-to-LT line clarity on real VRM 0.0 & 1.0 avatars (no face shadow blobs or hair alpha artifacts), cross-panel character proportion identity, 600 DPI halftone print sharpness, and 800px Webtoon vertical pacing.

## §50. Quality-first working cadence
No calendar sprint deadlines; no phase closes until every test gate (§53) and visual pixel audit passes without regressions.

## §51. Live status & execution phases (Updated `2026-12-26`)

**Phases 1–5 (Local Windows Flagship) + Waves 1–33 (Crow Studio v4.0 Complete) Verified (`2026-12-26`):**
- Repo path: `e:\projects\01_FLAGSHIPS\manga-studio-native` (native C++20/Qt 6.10.3 + Direct3D 11 HLSL workstation on VS 2022 BuildTools `MSVC 14.44.35207` + Windows SDK `10.0.26100.0` D3D11 + NVIDIA **RTX 4070** + WARP fallback).
- Automated suite: **`351/351` headless `--selftest` + `37/37` GUI `--selftest-gui` assertions passing (`EXIT 0`, zero `/W4` warnings)** plus independent external binary verification (`scripts/verify_exports.py` via Pillow/libtiff, `pypdf`, and `pymupdf` `EXIT 0`), visually audited Gold Set (`out/final_release_gold/`, `#307a` bit-identical WARP SHA-256 `ink=2e82c256fc74a151 comp=7042f6fadc2aaf8a`), all **23** visually audited Showcase captures (`out/final_release_showcase/`, incl. `17_character_forge_studio.png`, `18_manga_sets_ssaa_conditioning.png`, `19_autonomous_manga_chapter.png`, `20_v4_subdiv_gtao_vector_lineart.png`, `21_v4_autonomous_chapter_v2.png`, `22_v4_jolt_wholebody_importer.png`, and `23_v4_flagship_8page_publication.png`), **100-page Live 3D benchmark** (`save=315ms`, `load=40ms`, `cold5Pages=37ms`, `cachedVp=4.00ms/frame <= 16ms`, `hiRes3D=21ms < 2000ms`), **8-page / 30-panel Autonomous Issue** (`cont=0`, `avgCritic=98/100`, `pdf=3915KB`, `time=17481ms`), **100-page Per-Page Delta Undo** (`15` frames in `0 ms`), corrupt-file fuzz resilience across all 6 binary parsers, and zero UI stubs.
- **Honest phase status:**
  - **Phase 1:** **DONE** (verified `225/225` + real `.vrm` visual audit).
  - **Phase 2 (Comic-First 3D Polish):** **DONE (Waves 11 + 14)** — including analytical 2-Bone IK (`handErr = 7.45e-8`) with floor foot-pinning and 3D-camera-synced 2/3-point perspective rulers.
  - **Phase 3 (Production Hardening & Manga Ink/Print Pro Depth):** **DONE (Waves 10 + 12 + 15)** — including LittleCMS (`lcms2`), HarfBuzz + FreeType `jlreq` vertical Japanese, full layered PSD, EPUB 3 / Booth.pm, §37 7-platform Compliance Preflight, `ReaderPreviewDialog`, interactive `Ctrl+T` Free Transform box, animated marching-ants selection, draggable Bezier control-point nodes, §22 cyan/magenta Re-Render Diff Overlay, deterministic Analog Ink Grain, and per-page delta undo.
  - **Phase 4 (BYOK AI Assist & Story Workspace):** **DONE (Waves 7 + 13 + 16A)** — hardened 18-state fault-injected `AssistJob` state machine, Windows DPAPI `ByokKeyStore`, async Local + HTTP BYOK gateways, §35 `StoryBeatCard` workspace, plus upgraded local ONNX suite (vibrant `chromaBoost` colorizer, monocular backdrop depth estimation, smart foreground cutout, and harmonic cleanup inpainting).
  - **Phase 5 (v2.0 Local Features DONE in Waves 14 & 16; Cloud/Cross-Platform Optional Future):** Native Parametric Anime Builder (`AnimeCharacterBuilder`, §13), signed `.crowpack` asset bundle manager (`CrowPackManager`, §39), and 2.5D Animatic Motion-Comic Timeline (`AnimaticDialog`, §52) are **DONE**; multi-user cloud backend/Stripe Connect marketplace and macOS/Linux ports remain optional future extensions.

### Sequenced Execution Phases (Moat First)

| Phase | Name & Objective | Concrete Deliverables & Exit Gate |
|---|---|---|
| **Phase 1** *(DONE — Verified `225/225` + Real `.vrm` Visual Audit)* | **Unify Crow Studio + Portable Build + Fix Core Bugs + 3D VRM → 2D Manga LT Vertical Slice** | **Brand & Build:** Rebranded window/icon (`assets/crow-studio-logo.png`); portable `CMakePresets.json` & `scripts/build-quick.ps1` (`vswhere`).<br/>**Codebase Bug Fixes & Starter UX:** Shared **`PageRenderer`**, snapshot-safe `ExportPipeline::runPreflight()`, **Tapered Ribbon + One-Euro** Ink, **Undo Coalescing**, `ReadingDirection`, native **`WicImageCodec`** PNG codec, and **3-panel 3D Starter Page**.<br/>**`src/render3d/`:** `D3D11Context`, `VrmTypes`, `GlbVrmLoader`, `NormalizedBoneRig`, `PoseEngine`, 4-pass `LtMangaRenderer`.<br/>**App Integration (`src/app/`):** `DocumentModel`, `ProjectStore`, `Panel3DManager`, `Stage3DDock`, `PageCanvas`, `MainWindow`, `--selftest` (`225/225`) & `--render-vrm-demo` (`8.vrm`, `Aiko.vrm`). |
| **Phase 2** *(DONE — Wave 11 Verified `311/311` + `27/27` GUI + Gold Set)* | **Comic-First 3D Polish (`QRhiWidget`, Face NPR, 2s Photo-to-Pose, Gizmos, Staging)** | **`QRhiWidget` zero-copy `ID3D11Device` viewport** sharing; **Proxy-Sphere Face Normal Smoothing** + **SDF Face Shadow Map**; **`ddiakopoulos/tinygizmo`** unclamped quaternion 3D bone/prop manipulators; **2-second Offline Photo-to-3D-Pose** (`onnxruntime` + **`kalidokit`** C++20 solver); **2-Character Staging & True 180°-Orbit SRS Camera Flip**; **Anime Foreshortening Lie**; **3D Depth-Aware Speedlines** (dedicated layer); **Look Customizer** (`.crowchar` + §17 look versioning); multi-prop sockets, `StageSet` presets, Dutch roll, `.vrma`, persistent capsule SpringBone, and WARP golden SHA-256 determinism. |
| **Phase 3** *(DONE — Waves 10 + 12 Verified `316/316` + `28/28` GUI + `verify_exports.py`)* | **Production Hardening & Manga Ink/Print Pro Depth (v1.0)** | **SQLite WAL (`SQLiteCpp`) + content-addressed `blobs/`** with legacy JSON importer & COW-safe undo; **Print-true PNG/TIFF/PDF/JPEG/EPUB 3/Booth ZIP + async Queue export + streaming PNG Webtoon**; **Vector Ink Bezier Nodes + `Clipper2` Union/Erase-Up-To-Intersection + Free Transform + Magic Wand + Lock Transparency + Layer Masks**; **HarfBuzz + FreeType `jlreq`** true vertical CJK + Tate-chu-yoko + ruby + Find & Replace Dialogue; **LittleCMS (`lcms2`)** real ICC/CMYK soft-proof + gamut warning + TIFF 34675 + PDF `/OutputIntents`; **`minipsd` + `zlib` + `lcms2`** full PSD read/write; **7-platform §37 AI-Preflight + SHA-256 Clean-Room Certificate + `ReaderPreviewDialog`**. |
| **Phase 4** *(DONE — Waves 7 + 13 Verified `320/320` + `28/28` GUI + 100p Live 3D Benchmark)* | **BYOK AI Assist & Story Workspace (v1.2)** | Hardened **18-state `AssistJob`** machine with SQLite WAL persistence, startup reconciliation, §36 non-refundable guard, and 6 fault-injection modes; **Windows DPAPI `ByokKeyStore`**; proxy-bypass & redirect-hardened `LocalHttpClient`; real async off-thread **`LocalGatewayClient`** (ComfyUI Path B + Edge IoU `>= 0.55`) & **`HttpByokGatewayClient`** (OpenAI/Anthropic/FLUX/Gemini/`prop_to_3d_glb`); **§35 reviewable `StoryBeatCard`** workspace (`text_reasoning` separate from art-AI); **100-page Live 3D stress benchmark** passing all §11 budgets. |
| **Phase 5** *(Local v2.0 Features DONE in Waves 14 & 16; Cloud/Cross-Platform Optional)* | **v2.0 Native Parametric Builder, `.crowpack`, Animatic Timeline, Cloud & Cross-Platform** | **DONE locally:** Native parametric anime character/hair/outfit builder (`AnimeCharacterBuilder`, §13); signed `.crowpack` asset bundle creator/verifier/installer (`CrowPackManager`, §39); 2.5D motion-comic animatic timeline + PNG sequence export (`AnimaticDialog`, §52). **Optional future:** Hosted cloud marketplace/Stripe Connect/Postgres server credits; macOS (Metal) & Linux (Vulkan) `GpuDevice` backends. |

### Phase 1 Completed File & Verification Checklist (All Verified `2026-12-14`)
1. **Brand, Presets & Build Scripts:**
   - [x] `assets/crow-studio-logo.png`, `:/brand/crow-studio-logo.png`, `Crow Studio` titles in `MainWindow.cpp` / `main.cpp`.
   - [x] Portable `CMakePresets.json`, `scripts/run-native.ps1`, and `scripts/build-quick.ps1` (`vswhere.exe` auto-discovery, `-Action build|selftest|launch|demo|clean`).
   - [x] Updated `CMakeLists.txt` (`d3d11`, `dxgi`, `d3dcompiler`, `windowscodecs`, `ole32`, `DbgHelp`, `src/render3d/`, `src/app/`).
2. **Core Bug Fixes & Starter UX:**
   - [x] Extracted shared **`src/app/PageRenderer.h/.cpp`** used identically by `PageCanvas.cpp` and `ExportPipeline.cpp`; fixed `ExportPipeline::runPreflight()` for `DocumentSnapshot` + added worker-thread `Panel3DManager` isolation.
   - [x] Upgraded **`StrokeEngine.cpp`** Ink path to Tapered Ribbon Polygon + zero-dependency One-Euro + spring stabilizer; wired into `PageCanvas::continueStrokeAt()`.
   - [x] Added **Undo Coalescing**, `ReadingDirection`, and 3-panel **Starter 3D Page** (`makeCrowStudioStarterDocument()`).
   - [x] Added **`src/render3d/WicImageCodec.h/.cpp`** native Windows WIC PNG codec bypassing vcpkg Qt6's `QT_NO_IMAGEFORMAT_PNG` disablement.
3. **Isolated 3D VRM → 2D Manga LT Pipeline (`src/render3d/`):**
   - [x] `VrmTypes.h` · `D3D11Context.h/.cpp` (RTX 4070 HW + `WARP`) · `GlbVrmLoader.h/.cpp` · `NormalizedBoneRig.h/.cpp` · `PoseEngine.h/.cpp` · `LtMangaRenderer.h/.cpp` · `WicImageCodec.h/.cpp`.
4. **App Integration (`src/app/`):**
   - [x] `DocumentModel.h/.cpp` · `ProjectStore.h/.cpp` · `StudioSession.h/.cpp` · `Panel3DManager.h/.cpp` · `Stage3DDock.h/.cpp` · `PageCanvas.h/.cpp` · `MainWindow.h/.cpp` · `main.cpp`.
5. **Phase 1 Exit Gates (`--selftest` + Real `.vrm` Visual Audit):**
   - [x] Clean Release quick build (`EXIT 0`).
   - [x] `mangastudio_native.exe --selftest` passed **`225/225`** assertions (`EXIT 0`).
   - [x] `--render-vrm-demo` visually verified across real `.vrm` avatars `8.vrm` and `Aiko.vrm`.

## §52. Post-1.0 expansion paths
Cross-platform `GpuDevice` ports (Metal/Vulkan), lightweight 2.5D/animatic motion-comic timelines atop `ozz-animation` + `.vrma`, additional genre `StyleFormPack`s, and public creator marketplace submissions gated on §40 moderation capacity.

## §53. Test plan and release gates
- **`204+` legacy + progressive per-phase `--selftest` assertions (`225+` in Phase 1):** 0 crashes, deterministic exit codes.
- **Bit-identical WARP Golden-Image Regression:** Fixed VRM 0.0 & 1.0 scenes rendered via `D3D_DRIVER_TYPE_WARP` produce identical pixels independent of display scaling or machine GPU (`--selftest`).
- **Real `.vrm` Visual Smoke Audits:** Automated CLI demo (`--render-vrm-demo`) rendering real VRM avatars into `Screentone`, `Greyscale`, `Webtoon Color`, `Blue Pencil`, and shared-`PageRenderer` composed manga pages inspected before closing each 3D milestone.
- **Fault Injection (Phase 4):** Simulated network loss, duplicate dispatch, and crash recovery verifying all 18 `AssistJobState` transitions.
- **Bake Policy & Clean-Room Provenance Tests:** Verify manual strokes are never silently destroyed on `Return to Live`, `Blue Pencil` stays hidden in export, and AI layers deterministically toggle Tapas/Contest/Clean-Room preflight status.

## §54. Risk register

| Risk | Severity | Mitigation |
|---|---|---|
| **3D renders look "plastic CG" or show lumpy cheek/nose shadows** | High | **Phase 1 Pass 0 PCF Shadow Map + Rim White Knockout + Depth-Fog; Phase 2 Proxy-Sphere Face Normals + `lilToon`/`sdf_shadow_threshold_map` Face Shadows + face-suppression mask** (§21). |
| **VRM 1.0 skeletons twist when applying preset/gizmo Euler poses** | High | **`NormalizedBoneRig`** computes world-rest quaternions once on load and maps normalized pose rotations cleanly to unbaked VRM 1.0 raw nodes (§12). |
| **Transparency (glasses/bangs) corrupts deferred G-Buffer / alpha-hair fails** | High | Separate **Pass 1 `MASK` (`clip()`)** from **Pass 1.5 depth-sorted `BLEND` transparency**, toggle backface culling via `doubleSided`, support **256 joints per skin**, decode JPEG/WebP via Windows WIC / `DirectXTex`. |
| **Canvas vs Export look different / `DocumentSnapshot` preflight fails / slow full-doc undo** | High | **Phase 1 shared `PageRenderer` + snapshot-safe `runPreflight()` + Undo Coalescing** (§10). |
| **MSVC build stalls from `abseil-cpp` / `QtSkia` or Qt 6.10 Debug cursor assert** | Medium | Zero-dependency **One-Euro + Tapered Ribbon** C++20 stroke engine (`~250 LOC`), `Blend2D`+D3D11 (`QRhiWidget`), Release (`quick`) preset for GUI + portable `vswhere` script (`build-quick.ps1`). |
| **Scope stall trying to out-build VRoid/Krita before proving LT quality** | High | **Strict Phase 1–2–3 split:** prove VRM → Manga LT + Comic tools in Phases 1–2 before parametric topology builder (Phase 5) or full SQLite/HarfBuzz rewrite (Phase 3). |
| **Improper content / forbidden-AI bypass** | High | **Platform Compliance Preflight** (§37), hard Forbidden-AI locks (§34), and **§40 bright-line safety rules** enforced in core UI & Gateway. |

## §55. Cut ladder (the moat is never on this list)
Under scope pressure, cut strictly in reverse order:
1. Extra `StyleFormPack` genres beyond core Shōnen B&W + Webtoon Color.
2. Public Marketplace & server billing (BYOK covers Phase 4 indefinitely).
3. macOS / Linux ports and motion-comic animatic timeline.
4. Direct upload API integrations (keep Naver/Tapas/KDP file specs, drop OAuth auto-submit).
5. Look-from-reference parametric initialization.

**Never cut:** VRM 0.0/1.0 `NormalizedBoneRig`, 4-Pass Anime-Grade LT shader pipeline, shared `PageRenderer`, `Live`/`Baked`/Blue Pencil workflow, Consistency Contract, Tapered Ribbon Ink + `Clipper2` intersection erase, Print + Webtoon Export, Vertical Japanese `jlreq` text, or Clean-Room Provenance toggle.

## §56. Assumptions, open questions & decisions log

- **Assumptions:** Windows 10/11 primary; VS 2022 BuildTools (`x64`) + Qt 6.10.3 (`QRhiWidget`) + D3D11 + WARP fallback; local-first privacy; 1–2 developers; no artificial deadline.
- **Open questions (genuinely deferred, do not block Phases 1–3):** Commercial pricing model (CSP-style perpetual vs. Daz-style free+marketplace, §44); v2 marketplace creator split percentage (§39); partner hosting provider for optional Phase 4+ managed cloud proxy.
- **Decisions log (append-only):**
  - *2026-08-03 (v1.0):* Moved character identity from statistical AI face-embeddings to deterministic 3D VRM geometry; prioritized C++20/Qt 6/D3D11 native architecture over Tauri/WebView and Krita codebase; included Webtoon in V1.
  - *2026-12-14 (v2.0 Critique & Elevation):* Retained `e:\projects\01_FLAGSHIPS\manga-studio-native` folder path while rebranding app to **Crow Studio**; replaced throwaway M0 greenfield rebuild with evolutionary Phase 1–5 sequence putting **3D VRM → 2D Manga LT vertical slice first**; replaced fragile `Skia/QtSkia` with **unified D3D11 `GpuDevice` + `Blend2D`/QPainter CPU fallback**; split **V1.0 VRM-First + Look Customizer** from **V2.0 Native Anime Mesh Builder**; upgraded LT spec with **Proxy-Sphere Normals, SDF Face Shadows, Photo-to-Pose (ONNX), Anime Foreshortening Lie, and 3D Depth Speedlines**; added **Vector Erase-to-Intersection**, **BYOK-First Assist**, **Platform AI-Compliance Preflight (Tapas/WEBTOON/KDP/Steam) + Zero-AI Clean-Room Certificate**; fixed all `18-state` counts and broken cross-references.
  - *2026-12-14 (v2.1 — Pure Technical Stack Upgrade):* Curated and integrated high-leverage C++/HLSL GitHub libraries purely for engineering performance and visual quality (`spnda/fastgltf`, `infosia/VRM.h`, `ddiakopoulos/tinygizmo`, `microsoft/DirectXTex`, `lilxyzw/lilToon`, `UnityURPToonLitShaderExample`, `akasaki1211/sdf_shadow_threshold_map`, `yeemachine/kalidokit` C++ port, `AmmarkoV/SAM3DBody-cpp`, `AngusJohnson/Clipper2`, `Tencent-Hunyuan/Hunyuan3D-2`, `microsoft/TRELLIS`, `VAST-AI-Research/TripoSG`, `SRombauts/SQLiteCpp`, `libraqm`), removing non-technical licensing/legal gates from engineering pipelines.
  - *2026-12-14 (v3.0 — Final Locked-In Execution Spec):* Deep source audit uncovered 3 active bugs in `manga-studio-native` and added 7 final breakthroughs: unified **`PageRenderer`** + snapshot-safe `runPreflight()`, variable-width **Tapered Ribbon** Ink + ~250-LOC **One-Euro** stabilizer (eliminating `abseil-cpp` bloat from `ink-stroke-modeler`), **Undo Coalescing** → delta stack, **`NormalizedBoneRig`** (solving VRM 0.0 vs 1.0 rest-pose twist math), verified **Qt 6.10 `QRhiWidget`** zero-copy D3D11 viewport path, **4-Pass D3D11 LT pipeline** (Pass 0 PCF shadows + Pass 1.5 sorted transparency + **Rim White Knockout**, **Depth-Fog**, **Crosshatch+Halftone**), **`Blue Pencil Draft Mode`**, **2-Character Shot-Reverse-Shot** staging, **`ReadingDirection` + 2-Page Spread View + Storyboard Name Wall**, and a **3-panel First-60-Seconds Starter Page** + exact Phase 1 file/test execution checklist.
  - *2026-12-24 (Waves 10–13 Roadmap & Approved Deviations):* User approved the full Waves 10–13 sequence and five scoped engineering deviations: (1) PSD read/write via vendored `minipsd` + `zlib` + `lcms2` instead of `PhotoshopAPI` (avoids OpenImageIO dependency tree); (2) defer `Blend2D` / D3D11 2D tile compositor in favor of the high-DPI `PageRenderer` QPainter layer compositor + cached periodic halftone tiles; (3) defer `Qt-Advanced-Docking-System` and keep styled `QDockWidget`s; (4) vendor `harfbuzz` + `freetype` + `lcms2` directly in `third_party/` (skip `libraqm`) for `HB_DIRECTION_TTB` shaping and exact FreeType glyph-ID outlines (`FT_Outline_Decompose`); (5) replace Wave 7's one-prompt auto-committing `LocalStoryDirector` flow (which violated §34) with §35 reviewable beat cards in Wave 13. Wave 10 also established physical `PageSpec` (`mm`), canonical panel-local normalized strokes (`coordSpace="panelNorm"` + `widthMm`), `.crow` SQLite WAL primary lifecycle with content-addressed SHA-256 `blobs/`, and lossless PNG/TIFF/PDF export verified by external decoders.
  - *2026-12-25 (Deep GitHub Repo & Local ONNX Research Catalog):* Conducted comprehensive audit and documented full subsystem research in `docs/research/2026-12-25-github-repo-deep-research.md` + updated `§43`, adding high-ROI local ONNX/C++ upgrades (`leejet/stable-diffusion.cpp`, `fabio-sim/Depth-Anything-ONNX`, `Yummy198913/MobileSAM-ONNXRuntime`, `zz990099/sam2_cpp`, `Acly/vision.cpp`, `Acly/krita-ai-diffusion`, `Tau-J/rtmlib`/`RTMW3D`, `IDEA-Research/DWPose`, `facebookresearch/wilor`, `zhenglinpan/AniLines-Anime-Lineart-Extractor`, `ljsabc/MangaLineExtraction_PyTorch`, `hmohlberg/ImageEditor` Qt6 LaMa, `k-omiq/Bear`, `dmMaze/comic-text-detector`, `kha-white/manga-ocr`, `lllyasviel/IC-Light`, `lllyasviel/Paints-UNDO`, `Stability-AI/stable-fast-3d`, `vrm-c/UniVRM`, `JSandusky/HLSL-Toon-Shader`, `nvpro-samples/vk_toon_shader`, `johnisking/godot-manga-screentone`, `ffunch/vrm-avatar-maker`, `ANonABento/lochara`, `M3-org/CharacterStudio`, `Auburn/FastNoiseLite`, `aseprite/laf`, `hb-directwrite`), keeping heavy transitive bloat (`PhotoshopAPI`, `libraqm`, `abseil-cpp`) excluded.

## §57. Working agreement for AI / engineering sessions in this repo

- **Single source of truth:** Keep `e:\projects\03_PLANS_AND_PERSONAL\plans\crow-studio\CLAUDE.md` and `e:\projects\01_FLAGSHIPS\manga-studio-native\CLAUDE.md` synced. Update both in the same change whenever an architectural decision shifts.
- **Definition of done per task/phase:** Code compiles cleanly via `build-quick.ps1`, all legacy + new `--selftest` assertions pass with exit `0`, visual outputs (when touching canvas/shaders/export) are read and verified pixel-level, and `CLAUDE.md §51` is updated.
- **Non-negotiable boundaries:** Never push to GitHub without explicit user permission; never violate §34 forbidden AI jobs or §22 `Live`/`Baked` manual-stroke safety.

## §58. Flagship Capstone Progress Log (Waves 1–5 Complete)

- **Wave 1 (Code Hygiene, Ruby Text, Undo Coalescing, 1024-Bone GPU & Anime LT Upgrades):**
  - Stripped dead duplicate code in `PageCanvas.cpp`, enforced zero `/W4 /permissive-` warnings across first-party sources, added Ruby furigana stacked text rendering in `PageRenderer.cpp`, and wired slider undo coalescing (`captureUndoPoint()`) across `Stage3DDock.cpp`.
  - Expanded GPU skinning to 1024 bones (`StructuredBuffer<BoneMatrix>` at `t2`), classified `VrmMaterialRole` (`FaceSkin`, `Hair`, `BodyCloth`, `EyeFeature`), added Proxy-Sphere Face Normal Smoothing (`GlbVrmLoader.cpp`), `256x256` Anime Face SDF (`t3`), Hair Angel-Ring crown specular, EyeFeature suppression/lift, Anime Foreshortening Lie, and 3D depth-aware speedlines (modes `1`/`2`/`3`), verified across **19/19** unique `.vrm` avatars via `--audit-vrm-dir`.
- **Wave 2 (Vendored GitHub Libraries under `third_party/`):**
  - Integrated `AngusJohnson/Clipper2` (`VectorEraser` trim-to-intersection), `minipsd` (`PsdExporter` 6-layer RLE PSD export), `SQLiteCpp` + `sqlite3` (`CrowProjectDb` atomic WAL `.crow` storage + JSON migration), and `ddiakopoulos/tinygizmo` (`GizmoController` interactive 3D bone gizmos in `Stage3DDock`).
- **Wave 3 (`.vrma` Retargeting, `.crowchar` Customizer & Zero-Copy D3D11 QRhiViewport):**
  - Added `VrmaLoader.h/.cpp` (VRM Animation 1.0 GLB parser, slerp retargeting, timeline scrubber, procedural demo slash), `CrowCharProfile.h/.cpp` (`crowchar/1` non-destructive overrides + GPU tinting/outline scaling), and `Stage3DRhiViewport.h/.cpp` (`Qt6::GuiPrivate` `QRhiWidget` D3D11 zero-copy `CopySubresourceRegion`).
- **Wave 4 (Multi-Page Storyboard, Spread View, Webtoon Slicer & Clean-Room Compliance):**
  - Added `CanvasViewMode::TwoPageSpread` side-by-side RTL/LTR rendering (`PageCanvas`), `StudioSession::movePage()`, `StoryboardWallWidget` responsive page grid, `WicImageCodec::saveJpeg()` (`GUID_ContainerFormatJpeg`), `WebtoonExporter` (`800px` smart-cut vertical slicer), and `CompliancePreflight` (SHA-256 JSON/Markdown Clean-Room Certificates).
- **Wave 5 (Obsidian & Crimson Ink UI, 2x Vector Icons & Built-In Asset Vault):**
  - Built `StudioTheme` (`Fusion` + Obsidian/Crimson palette & QSS), `StudioIcons` (28 2x HiDPI `QPainterPath` icons), Left Drawing Tool Rail + Top Studio Command Bar, live thumbnail/swatch/avatar docks, 4-tab `Stage3DDock`, unified dark library dialogs, drafting-dot & B4 Tombo `PageCanvas`, curved `QPainterPath::united` balloon tails, multi-layer vector manga SFX, full 10-pattern screentones (`Sunburst` focus speedlines, `Stars` sparkles, `Bricks`, `Mesh`, `Wave`, `Stipple`, `Zip`), `StagePropFactory` (6 procedural `builtin://prop/*` 3D meshes), 14 poses / 10 cameras in `PoseEngine`, and expanded `library/*.built-in.json` + 2-page `makeCrowStudioStarterDocument()`.
- **Verified Release Gates (`2026-12-15`):**
  - `build-quick.ps1 -Action build` -> `EXIT 0` (0 errors, 0 `/W4` warnings).
  - `build-quick.ps1 -Action selftest` -> `EXIT 0`: **`248/248` headless assertions + `8/8` GUI assertions PASS** (NVIDIA GeForce RTX 4070 `WARP=no` + D3D11 WARP deterministic fallback).
  - `--audit-vrm-dir` -> **`19/19` unique `.vrm` models PASS** (`failures=0`).
  - `--capture-showcase` -> 5 UI/Spread/Storyboard/Webtoon-800px/3D-Prop showcase captures visually verified pixel-level.

## §59. Wave 6 Progress Log (AAA Studio Polish, HLSL Backdrops, 10-Prop Vault & Card/Undo Fixes)

- **UI, Docks, Layers & Brushes Workstation Upgrades (`MainWindow`, `StudioTheme`, `PageCanvas`, `StoryboardWallWidget`):**
  - Eliminated dock tab elision (`Pag...`, `Inspect...`, `Histo...`) via North dock tab placement (`setTabPosition`), removing subcontrol QSS `font-weight` width mismatch in `StudioTheme.cpp`, `MainWindow::polishDockTabBars()` (`QTabBar::setElideMode(Qt::ElideNone)`, `setExpanding(false)`, `resizeDocks` after `showEvent`), and widening `m_brushSizeSpin` + spinbox QSS padding.
  - Upgraded **Layers** dock (`m_layerBlendCombo` `Normal/Multiply/Screen/Overlay/Soft Light`, `layerOpacitySlider`, `+ Layer`, `Lock / Unlock`) and added **Brushes** dock (`6` pressure-curve brush buttons matching all `6` `BrushPreset` entries including new `Maru Pen`, plus `8` curated Manga/Webtoon ink & skin/accent color swatches wired into `StudioSession::strokeColor()` and `PageCanvas::beginStrokeAt()`).
  - Styled `PageCanvas` panel badges into dark obsidian-and-crimson capsule pills (`P1 · 3D LIVE`) and fixed `StoryboardWallWidget` horizontal multi-column gallery layout (`showEvent` deferred rebuild, reset grid column stretches `0..6`, elided 2-line card captions, and `setCurrentWidget()` ordering in `MainWindow`).
- **Atmospheric HLSL Backdrops (`LtMangaRenderer`, `VrmTypes`, `DocumentModel`, `ProjectStore`, `Panel3DManager`, `Stage3DDock`):**
  - Added `backdropMode = 0..4` (`Paper White`, `Manga Sky / Sunset`, `Shojo Sakura Bloom`, `Noir Vignette`, `Cyber Horizon`) across GPU constant buffer `CbPostData::backdropParams`, `PS_LtComposite` procedural HLSL (strictly gated on background pixels `maskCenter < 0.5 && !isHull`), JSON persistence, cache hashing, starter document panels, and `Stage3DDock` `Backdrop` combo.
- **10 Built-In 3D Props & Asset Library Polish (`StagePropFactory`, `CastPreview`, `SfxPreview`):**
  - Refined `rooftop_fence` wire radius (`0.0042f`, `outlineWidthFactor=0.40f`) and added `shrine_lantern`, `street_lamp`, `cafe_table`, and `cyber_arch` (**10** total `builtin://prop/*` meshes).
  - Fixed opaque `#f3e6c4` overdraw bug & duplicate text in `CastPreview.cpp` with an Obsidian-Crimson anime silhouette portrait card; fixed `SfxPreview.cpp` minimum height (`72px`) and upgraded to `#fcfbf7` white paper cards; repositioned Katana + added Stone Shrine Lantern + Manga Sky backdrop in `05_3d_prop_stage.png`.
- **Copy-On-Write Layer Undo Fix (`StudioSession.cpp`):**
  - Fixed Qt `QList` implicit-sharing (`COW`) stale-reference mutation bug in `setLayerVisibility`, `setLayerOpacity`, `setLayerBlendMode`, `setLayerLocked`, and `moveLayer` by reading via `const` refs before `pushUndoSnapshot()` and re-indexing after snapshot copy.
- **Verified Wave 6 Release Gates (`2026-12-15`):**
  - `build-quick.ps1 -Action build` -> `EXIT 0` (0 errors, 0 `/W4` warnings).
  - `build-quick.ps1 -Action selftest` -> `EXIT 0`: **`252/252` headless assertions + `10/10` GUI assertions PASS** (NVIDIA GeForce RTX 4070 `WARP=no` + D3D11 WARP).
  - `--capture-showcase` -> All **6** renders (`01_main_window_single.png`, `02_main_window_spread.png`, `03_main_window_storyboard.png`, `04_webtoon_slice_001.jpg`, `05_3d_prop_stage.png`, `06_asset_gallery_showcase.png`) visually inspected and verified clean.

## §60. Wave 7 Progress Log (100% Local DirectML Neural AI Studio)

- **Vendored ONNX Runtime DirectML 1.22.1 + 3 Real Neural Models (`third_party/onnxruntime/`, `src/ai/`):**
  - Integrated `Microsoft.ML.OnnxRuntime.DirectML 1.22.1` + `Microsoft.AI.DirectML 1.15.4` with D3D11/DirectML GPU EP (`Ort::GetApi().GetExecutionProviderApi("DML", ...)` -> NVIDIA GeForce RTX 4070) + CPU fallback.
  - Downloaded & integrated 3 real models under `%APPDATA%/MangaStudio/MangaStudio/models/`: `movenet_singlepose_thunder.onnx` (25 MB), `manga-colorize-fp16.onnx` (61.6 MB), and `realesr-general-x4v3.onnx` (4.8 MB).
- **Local AI C++20 Modules (`src/ai/` & `src/app/LocalAiDock.h/.cpp`):**
  - `LocalHttpClient`: native WinHTTP HTTP client (`get`/`postJson`/`postRaw`/`downloadFile`) with zero external dependencies.
  - `OnnxAiEngine` + `KalidoPoseSolver`: Photo-to-3D-Pose (`MoveNet Thunder` 17-joint + `T-Pose`-referenced `KalidoPoseSolver` with shoulder-normalized foreshortening depth recovery), `MangaColorizationV2` B&W-to-Color (`meanChroma=9.1`, ink preservation), `Real-ESRGAN` 4× tiled Anime Super-Resolution, Sobel `computeStructuralEdgeIoU`, and `compositeBackgroundOnly` (Strict Edge IoU lock `>= 0.55`).
  - `LocalStoryDirector`: probes local `Ollama` (`:11434`) & `llama.cpp` (`:8080`) with built-in deterministic EN/AR/JA cinematography engine generating 3–4 live 3D `PanelNode`s (`appendDirectedPage`).
  - `LocalDiffusionBridge`: integrates local `ComfyUI` (`:8188`) + `sd.exe`/`sd-cli.exe` (`stable-diffusion.cpp`) with automatic Canny/Lineart Edge IoU enforcement + `CompliancePreflight` `aiProvenanceTag` / Clean-Room tracking + `Panel3DManager::bakeCustomCompositeToBlobs()`.
  - `LocalAiDock` + `SplitCompareWidget`: interactive before/after split comparator wired as Top Command Bar `"AI Studio"` toggle & 7th right-dock tab.
- **Verified Wave 7 Release Gates (`2026-12-15`):**
  - `build-quick.ps1 -Action build` -> `EXIT 0` (0 errors, 0 `/W4` warnings).
  - `build-quick.ps1 -Action selftest` -> `EXIT 0`: **`260/260` headless assertions + `12/12` GUI assertions PASS** (MoveNet DirectML ~285-478ms, MangaColorizationV2 DirectML ~827ms).
  - `--capture-showcase` -> Showcases `07_ai_story_director_page.png`, `08_ai_neural_colorize_upscale.png`, and `09_photo_to_3d_pose_vrm.png` visually audited & refined cleanly.

## §61. Wave 8 Progress Log (Pro Manga Tools, Tategumi, Verlet Wind & Webtoon Simulator)

- **W3C JLREQ Japanese Tategumi Vertical Text (`PageRenderer`, `DocumentModel`, `StudioSession`, `MainWindow`):**
  - Top-to-bottom right-to-left multi-column engine with **Tate-chu-yoko** 2-char digit/exclamation (`!!`/`99`) horizontal grouping, **Kinsoku Shori** line-start hang & line-end opening bracket wrapping, `90°` CW glyph rotation for brackets/dashes, optical quadrant shifts for `。、`/small kana, vertical Furigana ruby, `verticalText` persistence, and Text Dock toggle.
- **Interactive 1 / 2 / 3-Point Perspective Rulers & Magnetic Stroke Snap (`PageCanvas`, `StudioSession`, `MainWindow`):**
  - Draggable `VP1` / `VP2` / `VP3` vanishing handles (synchronized with horizon unless Shift-held), converging ray fans, and angular-locked `snapPointToPerspectiveRay()` (`< 0.5°` alignment) triggered during `Pencil`/`Ink` drawing + `View -> Perspective Rulers` (`Ctrl+Shift+P`).
- **30-Bone Hand Poses + VRM SpringBone Verlet Wind Physics (`NormalizedBoneRig`, `GlbVrmLoader`, `PoseEngine`, `Stage3DDock`):**
  - Mapped all `30` VRM 0.0/1.0 finger bones across `8` hand grip presets (`Relaxed`, `Open Palm`, `Closed Fist`, `Pointing`, `Peace V`, `Sword Grip`, `Gun Finger`, `Dramatic Claw`).
  - Added VRM 1.0 `VRMC_springBone` + VRM 0.0 `secondaryAnimation` parsers, hair/skirt/scarf heuristic chains, 3-joint `HeroScarf` spring chain on `createProceduralMannequin()`, and 12-substep **Verlet Wind Solver** with rigid bone-length constraint & collider push-out.
- **StyleFormPack Locking & Naver Webtoon 390px Smartphone Pacing Simulator (`StudioSession`, `Stage3DDock`, `WebtoonPreviewDialog`):**
  - Added `5` `StyleFormPack` presets with locked auto-application to new/directed panels, plus `WebtoonPreviewDialog` `390px` mobile bezel preview with `1280px` slice cut guides, reading-time estimator, and 30fps auto-scroll (`Ctrl+4`).
- **Verified Wave 8 Release Gates (`2026-12-15`):**
  - `build-quick.ps1 -Action build` -> `EXIT 0` (0 errors, 0 `/W4` warnings).
  - `build-quick.ps1 -Action selftest` -> `EXIT 0`: **`266/266` headless assertions + `14/14` GUI assertions PASS**.
  - `--capture-showcase` -> Showcases `10_tategumi_perspective_page.png`, `11_springbone_wind_handposes.png`, and `12_webtoon_phone_simulator.png` visually audited.


## §62. Wave 9 Progress Log (Creator UX, Slant Panels, Live Fill/Gradient, Navigator, Reference Board & 50-Page Benchmark)

- **Slant / Polygonal Action Panels (`DocumentModel`, `ProjectStore`, `PageRenderer`, `StudioSession`, `MainWindow`):**
  - `PanelNode::polygonCorners` (page-normalized, `>= 3` vertices, JSON round-trip), `PageRenderer::panelClipPathInPage()` clips tone / 3D LT / strokes / gradients to the polygon and strokes the diagonal frame, `StudioSession::slantSplitActivePanel()` (trapezoid pair with `0.018` gutter, undoable) + `Page -> Slant-Split Panel (Action Cut)` (`Ctrl+Shift+K`).
- **Live Canvas Fill & Linear Gradient (`StrokeEngine`, `StudioSession`, `PageCanvas`):**
  - `Fill` / `Gradient` strokes now render in panel-local `[0..1]` coordinates identically in canvas and export; `StudioTool::Gradient` drag shows a dashed vector preview and commits via `addGradientToActivePanel()`.
- **Navigator Minimap Dock & Floating Reference Board (`NavigatorDock`, `ReferenceWindow`):**
  - Navigator (bottom dock beside History / Snapshots / Queue): cached page thumbnail, crimson viewport box, click-drag pan, `25%..300%` zoom slider + Fit / 100% / 200%; `PageCanvas` gained `viewportChanged()`, `panOffset()/setPanOffset()`, `visibleNormalizedPageRect()`.
  - Reference window (`Ctrl+Shift+R`): always-on-top, open / drag-drop / grab active 3D panel, Flip H, grayscale Value Check, opacity slider.
- **Polish:** spiky balloons (`Burst`/`Jagged`/`Spike`/`Spiked`) use a `0.21` text inset so vertical and horizontal dialogue stays inside the teeth.
- **Verified Wave 9 Release Gates (`2026-12-15`):**
  - `build-quick.ps1 -Action build` -> `EXIT 0` (0 errors, 0 `/W4` warnings).
  - `build-quick.ps1 -Action selftest` -> `EXIT 0`: **`270/270` headless assertions + `16/16` GUI assertions PASS** (NVIDIA GeForce RTX 4070 `WARP=no`).
  - **#269 50-Page Stress Benchmark (measured):** SQLite WAL 50-page save + reload `525 ms`; cached interactive viewport (`720x1020`) `10.60 ms/frame` (target `<= 16 ms`); `1800x2550` export render `44 ms` (target `< 2000 ms`). Note: the benchmark pages have 3D disabled (ink + tone + balloons only), so it does not measure live 3D re-render cost.
  - `--capture-showcase` -> all `14` showcases generated; `01`, `10`, `13`, `14` visually audited clean.
- **Known limits (honest):** MangaColorizationV2 output is fairly muted (`meanChroma ~9.1`, edge IoU `~0.78`); MoveNet gives 10-11 solved bones and depth is approximated from limb foreshortening; SpringBone wind was visually verified only on the procedural mannequin `HeroScarf` chain, not on a real third-party `.vrm` hair chain.

## §63. Wave 10 Progress Log (Zero Data Loss & Print-True Foundation)

- **Lossless Schema v2 Persistence & Recovery (`DocumentModel`, `ProjectStore`, `PageGeometry`, `StrokeGeometry`):**
  - Added `schemaVersion = 2`, physical `PageSpec` (`trimWidthMm`, `trimHeightMm`, `bleedMm`, `safeMarginMm`, crop marks, page numbers, running header), `LayerGroup`, full layer/stroke/balloon/object/view/toolState/exportProfile JSON round-trip, legacy v1 panel-stroke migration (`pageNorm` → `panelNorm`), atomic `QSaveFile` writes, and corrupt/unknown-version `studio-session.json` quarantine without silent overwrite.
- **COW-Safe Undo & Drag Coalescing (`StudioSession`, `PageCanvas`, `MainWindow`):**
  - Centralized document mutations through `StudioSession::mutateWithUndo()` (detaching top-level `QList`s before mutating after snapshot capture) and `beginUndoGesture()`/`endUndoGesture()` so multi-frame drags coalesce to one undo frame and undo snapshots are never corrupted by stale COW references.
- **Real Layer Compositor & Lock Enforcement (`PageRenderer`, `StudioSession`, `MainWindow`):**
  - Implemented all 12 `LayerBlendMode` mappings (`QPainter::CompositionMode`), layer groups, isolated offscreen surfaces for non-beading layer opacity, luminance masks (`DestinationIn`), clipping masks (`clipToBelow`), raster layer images, special-layer visibility (`Tone`, `Dialogue`, `Panel frames`), locked-layer guards on draw/move/resize/delete, and top-first Layers dock ordering.
- **Physical Coordinates, Canvas Transform, Selection, Clipboard & Eyedropper (`PageCanvas`, `StrokeEngine`, `VectorEraser`, `StudioSession`, `MainWindow`):**
  - Canonicalized `panel.strokes` to `panelNorm` with physical `widthMm` scaling via `pxPerMm`; unified `PageCanvas` rotation/flip/zoom/pan render & inverse pointer transform; fixed isolated-stroke `VectorEraser` capsule slicing while preserving crossed-stroke trim-to-intersection; implemented real lasso/rect selection move/delete, `QClipboard` (`application/x-crow-studio-selection` + rendered image), and rendered-pixel Eyedropper sampling.
  - Proportional `QFont::setPixelSize` balloon/ruby/tategumi scaling (removed the `2.5×` cap and device-DPI dependence); replaced the `O(10k)` per-panel halftone `drawEllipse` loop with a mutex-protected cached supersampled periodic `QBrush` tile locked to page origin (cutting `#269` viewport frame time to `7.20 ms/frame`) and synchronized `loadImageCached` for worker-thread safety.
- **Content-Addressed Blobs & `.crow` Primary Lifecycle (`WicImageCodec`, `Panel3DManager`, `CrowProjectDb`, `MainWindow`):**
  - Added in-memory WIC PNG encoding (`encodePng`), SHA-256 immutable `blobs/<sha256>.png` writes via `QSaveFile`, strict `Baked` failure without silent Live substitution, `CrowProjectDb` `assist_jobs` persistence + blob copy + SHA-256 manifest verification on load, and `MainWindow` `.crow` Save/Open/dirty-tracking/Save-Discard-Cancel close lifecycle.
- **Print-True Export v2, Async Queue & Streaming Webtoon (`TiffWriter`, `PngMetadata`, `PdfPageBoxPatch`, `ExportPipeline`, `ExportWorker`, `WebtoonExporter`, `WebtoonPreviewDialog`):**
  - Added lossless PNG `pHYs` DPI chunk injection (zero burned colored bleed guides; optional black hairline crop marks), native multi-strip Deflate TIFF (`Grayscale`/`RGB`/`CMYK` with pure-K black separation, exact DPI), and lossless multi-page PDF (`QPdfWriter` `PdfVersion_1_4` + `QPageSize::ExactMatch` + `LosslessImageRendering` + `Format_CMYK8888` + atomic `.part` finalize + xref-driven ISO-32000 incremental `MediaBox`/`TrimBox`/`BleedBox` & `/ViewerPreferences /Direction` `/R2L` or `/L2L` patching).
  - Rewrote `ExportWorker` with library forwarding, single-PDF batch support, cooperative atomic cancellation, lock-free signal emission, and safe `~ExportWorker`/`closeEvent` thread teardown wired to the Queue dock `QProgressBar` + Cancel button + export menu lock.
  - Refactored `WebtoonExporter` to bounded rolling-buffer streaming with PNG default (§37), pre-validated null-image rejection, and shared smart-cut planning matching `WebtoonPreviewDialog` 1:1.
  - Upgraded `ExportPipeline::runPreflight(profile)` with shared `PageRenderer::balloonTextOverflows()` measurement, installed-font verification (`QFontDatabase::families()`), invalid-DPI blocking errors, and Webtoon-color 3D monochrome conversion advisories (`PageRenderOptions::forceGrayscaleLt`).
- **Verified Wave 10 Release Gates (`2026-12-24`):**
  - `build-quick.ps1 -Action build` -> `EXIT 0` (0 errors, 0 `/W4` warnings).
  - `--selftest` -> `EXIT 0`: **`299/299` headless assertions PASS** (NVIDIA GeForce RTX 4070 `WARP=no`).
  - `--selftest-gui` -> `EXIT 0`: **`25/25` GUI assertions PASS**.
  - **#269 50-Page Stress Benchmark (measured):** SQLite WAL 50-page save + reload `109 ms`; cached interactive viewport (`720x1020`) **`7.20 ms/frame`** (target `<= 16 ms`); `1800x2550` export render **`71 ms`** (target `< 2000 ms`).
  - **External Independent Verification (`--export-verify-samples` + `python scripts/verify_exports.py`) -> `EXIT 0`:** Pillow/libtiff verified 600 DPI PNG `pHYs` + zero burned guides and L/RGB/CMYK Deflate TIFF decoding with K-only black; `pypdf` + `pymupdf` verified 1-file/3-page lossless PDFs with exact `360.0 × 515.906 pt` `MediaBox`/`TrimBox`/`BleedBox`, `/Direction /R2L` & `/L2L`, zero `/DCTDecode`, and clean Gray/CMYK renders.
  - **Visual Pixel Audit (`--capture-showcase`, `--render-vrm-demo` on local `8.vrm`, MuPDF PDF PNGs):** Inspected `multi_rtl_p1_tile.png`, `01_main_window_single.png`, `10_tategumi_perspective_page.png`, `09_manga_page_export.png`, and `12_webtoon_phone_simulator.png` — crisp halftone tiles, zero burned guides, clean inter-page Webtoon `SLICE 1 CUT` parity.
- **Honest remaining limits (queued for Waves 11–13):**
  - In `09_manga_page_export.png` Panel 1, 3D LT `toneLayer` lit-skin/shirt pixels carry partial alpha, letting 2D panel `Dots` tone bleed through the character silhouette — fixed in Wave 11 (`§64`).
  - CMYK conversion currently uses mathematical pure-K UCR rather than ICC profile transforms (`lcms2` lands in Wave 12).
  - PSD export still writes via minimal 6-layer RLE path (`minipsd` + `zlib` + `lcms2` full read/write lands in Wave 12).
  - Vertical Japanese text still uses Qt glyph stepping rather than HarfBuzz `HB_DIRECTION_TTB` + FreeType outlines (lands in Wave 12).

## §64. Wave 11 Progress Log (Anime-Grade LT & 3D Moat Truth)

- **HLSL LT Shader Truth, Morph VB Cache & Pass 1.5 (`LtMangaRenderer`, `PageRenderer`, `StagePropFactory`):**
  - Separated per-instance ID (`instanceId`) and per-material ID (`materialId`) in G-Buffer RT2; upgraded `PS_LtComposite` to integer `Load()` Sobel/dilation edges with pure `#000` ink & halftone dots, opaque lit paper-white skin/clothing matte (no 2D screentone bleed-through), `screentoneAngleDeg`, dedicated `effectLayer` (`SV_TARGET4`) for bone-selectable 3D depth speedlines (cleanly decoupled from IoU ink), depth-sorted Pass 1.5 `BLEND` transparency with PCF shadows, and per-material `outlineWidthFactor` hull scaling.
  - Fixed a critical WRL `ComPtr::operator&()` cache-corruption bug in `morphVbCache` (`QHash<QString, CachedMorphVb>`) so multi-pass opaque mouth morphs (`a/i/u/e/o`) and multi-frame `BLEND` eye/eyelash morphs (`joy`, `angry`, `sorrow`, `fun`, `Surprised`, `blink`) render identically across cache miss & hit and all 3 LT styles.
  - Fixed inverted CW cylinder triangle winding in `StagePropFactory::appendCylinderSegment()` (side walls + end caps) so procedural cylinder props (`cafe_table`, `katana` hilt/guard, `shrine_lantern`, `street_lamp`, `torii_gate`, `manga_pedestal`) render with proper outward CCW normals & walnut/metal cel shading instead of black inverted-hull silhouettes.
- **Cache Ownership, Native Export-Res LT, Live/Baked Safety & `StyleFormPack` (`Panel3DManager`, `ExportPipeline`, `StudioSession`):**
  - Switched model cache ownership to `std::shared_ptr<const VrmModel>` (immune to `QHash` rehash dangling pointers), enforced byte-budgeted `<= 256 MB` render cache eviction, raised export LT resolution cap to `4096 px`, preserved `Baked` panels on Stage3D edits with stale-bake detection/badge until explicit re-bake, routed AI finish onto its own provenance-tagged layer, and added `StyleFormPack` live binding + per-panel override & preflight divergence checks.
- **GLB/VRM Loader, Multi-Prop Sockets, StageSets, Dutch Roll, SRS, Capsule SpringBone & §17 Look Versioning (`GlbVrmLoader`, `PoseEngine`, `CrowCharProfile`, `Stage3DDock`, `DocumentModel`, `ProjectStore`):**
  - Upgraded `GlbVrmLoader` to full 16-bit `JOINTS_0` (>255 bones), `EXT_texture_webp`, external/data `uri` texture loading with loud missing-asset warnings, VRM 1.0 `expressions.custom`, and weighted multi-morph `expressionWeights`.
  - Added `StagePropItem` lists (multiple props, floor snap, `rightHand`/`leftHand`/`head`/`back` bone sockets + grip offsets), reusable `StageSet` presets, camera `rollDeg` Dutch angles, true 180°-orbit SRS camera flip, `Stage3DDock` character/prop selectors + unclamped quaternion-delta gizmo rotation with undo coalescing, VRM 1.0 capsule `tail` colliders + persistent cross-frame Verlet SpringBone simulation (audited on local `.vrm` hair), lossless atomic `.crowchar` load/save, and §17 `CharacterLookVersion` snapshots + `"Update Look Available"` explicit migration.
- **Verified Wave 11 Release Gates (`2026-12-25`):**
  - `build-quick.ps1 -Action build` -> `EXIT 0` (0 errors, 0 `/W4` warnings).
  - `--selftest` -> `EXIT 0`: **`311/311` headless assertions PASS** (incl. `#300`–`#307c`: §53 WARP cross-context/reverse-order bit-identical SHA-256, surgical edit locality, morph VB cache-hit fidelity, outward CCW cylinder winding, and local `.vrm` SpringBone audit).
  - `--selftest-gui` -> `EXIT 0`: **`27/27` GUI assertions PASS** (incl. `G20`, `G21`).
  - `--gold-set out/wave11_audit/gold_set` -> `EXIT 0`: Visually inspected `01_pose_lt_matrix.png`, `02_local_vrm_expressions.png` (all 6 real `.vrm` expressions + Neutral crisp across LT0/LT1/LT2), and `03_props_dutch_srs_matrix.png` (warm walnut `cafe_table`, crimson/gold `katana`, rooftop fence, 26° Dutch roll, 180° SRS).

## §65. Wave 12 Progress Log (LittleCMS Color, HarfBuzz Vertical Japanese, Pro Ink/Masks, Full PSD, EPUB 3 / Booth.pm & §37 Compliance)

- **12A — `lcms2` Color Management & Print ICC (`third_party/lcms2/`, `src/app/core/color/ColorManager`, `TiffWriter`, `PdfPageBoxPatch`, `PageCanvas`, `MainWindow`):**
  - Vendored LittleCMS 2 (`lcms2`) as static library `crow_lcms2`; implemented `ColorManager` supporting sRGB, Japan Color 2001 Coated, SWOP v2, Fogra39, and Gray 2.2 profiles, exact CMYK pure-K ink preservation, perceptual/relative-colorimetric/saturation/absolute rendering intents, real-time `softProofToSrgb()`, and out-of-gamut warning overlays wired live into `PageCanvas` + `View` menu.
  - Embedded ICC profiles directly into TIFF Tag `34675` (`TiffWriter`) and ISO-32000 PDF `/OutputIntents` (`PdfPageBoxPatch`), externally verified via Pillow/libtiff + `pypdf` + `pymupdf`.
- **12B — `harfbuzz` + `freetype` True Vertical Japanese `jlreq` Typography (`third_party/harfbuzz/`, `third_party/freetype/`, `src/app/core/text/JapaneseTextShaper`, `PageRenderer`, `MainWindow`):**
  - Vendored HarfBuzz + FreeType (`crow_freetype`, `crow_harfbuzz`); built `JapaneseTextShaper` with `HB_DIRECTION_TTB`, OpenType `vert`/`vrt2`/`vhal`/`halt`/`kern`, full W3C `jlreq` Kinsoku line-start/line-end prohibition, Tate-chu-yoko (`99`, `!!`, `!?`), inline `[base|ruby]` furigana, `FT_Outline_Decompose` vector outlines, automatic CJK glyph-coverage font fallback (so Western default fonts like `"Segoe UI"` automatically resolve to `Yu Gothic` / `MS Gothic` / `Meiryo` for kanji/kana), `fitVerticalFontSizePx()`, and `layoutTextOnPath()`.
  - Added cross-page undoable `Edit -> Find & Replace Dialogue...` (`Ctrl+F` / `Ctrl+H`).
- **12C — Pro Ink Dynamics, Magic Wand, Free Transform, Node Edit, Lock Transparency & Layer Masks (`StrokeEngine`, `PageCanvas`, `StudioSession`):**
  - Wired `StrokeNode` dynamics (`opacity`, `pressureSize`, `pressureOpacity`, `minWidthFactor`), `Clipper2Lib::Union` non-self-intersecting Ink ribbon polygon (`StrokeEngine::buildRibbonPath`), and `StrokeStabilizer::configureFromSmoothing()` in `PageCanvas::beginStrokeAt()`.
  - Added `adjustStrokeWidth()`, `moveStrokeControlPoint()`, `duplicateSelection()` (`Ctrl+D`), `magicWandSelectAt()`, `applyFreeTransformToSelection()` (`Ctrl+T`), `setLayerLockTransparency()`, `paintLayerMaskStroke()`, and layer-group helpers.
- **12D — Full Layered PSD Import/Export, EPUB 3 Fixed-Layout, Booth.pm Digital ZIP, JPEG Proof & Running Headers (`PsdExporter`, `ZipWriter`, `BookPublisher`, `WicImageCodec`, `PageRenderer`, `MainWindow`):**
  - Upgraded `PsdExporter` with `zlib` deflate/inflate callbacks, full `exportDocumentLayerStack()` (nested `LayerGroup`, all 12 blend modes, opacity, visibility, clipping, `lockTransparency`, `maskBlobId`, ZIP compression, embedded sRGB ICC, flattened composite) and full `importPsdToPage()` (8/16-bit RGB/Gray/CMYK with inverted-CMYK -> LittleCMS sRGB conversion, RAW/RLE/ZIP/ZIP_PREDICTED, nested groups, masks, blend modes, locks, composite fallback, unsupported block report) while preserving `#236` 6-layer manga separation in `exportLayeredPage()`.
  - Added `src/app/io/ZipWriter.h/.cpp` (zlib Stored + Deflate reader/writer) and `src/app/io/BookPublisher.h/.cpp` (`exportEpub3` with uncompressed first-entry `mimetype`, RTL/LTR `pre-paginated` `content.opf`, `nav.xhtml`, WIC-encoded XHTML/PNG pages; `exportBoothZip` with `cover.png`, `pages/NNN.png`, `README.txt`, `CLEAN_ROOM_PROVENANCE.json/.md`).
  - Added `ExportFormat::Jpeg` (`WicImageCodec::saveJpeg`), `PageSpec::showPageNumbers` & `runningHeader` rendering, and `File` menu import/export actions.
- **12E — §37 7-Platform AI Compliance Preflight & `ReaderPreviewDialog` (`CompliancePreflight`, `ReaderPreviewDialog`, `MainWindow`):**
  - Upgraded `CompliancePreflight` with all 7 `TargetPlatform` targets (`WebtoonCanvas`, `WebtoonContest`, `Tapas`, `ShonenJumpPlus`, `KindleKdp`, `Steam`, `GenericPrint`), clean art-AI vs text-AI separation, exclusion of rejected/cancelled/failed/reverted jobs, structured KDP (`None` / `AI-Assisted` / `AI-Generated`) & Steam (`Pre-Generated AI`) checklists, and cryptographic SHA-256 `verifyCertificate()`.
  - Created `ReaderPreviewDialog` (Single Page, RTL/LTR 2-Page Spread with spine crease, Webtoon Continuous Scroll) wired into `View -> Reader Preview...` (`Ctrl+Shift+V`).

## §66. Wave 13 Progress Log (Hardened 18-State Assist Machine, DPAPI BYOK & Async Gateways, §35 StoryBeatCard Workspace & 100-Page Live 3D Benchmark)

- **13A — Hardened 18-State Assist Machine, Fault-Injection Broker, DPAPI `ByokKeyStore` & Real Async Gateways (`LocalHttpClient`, `ByokKeyStore`, `AssistGateways`, `LocalDiffusionBridge`, `MockAssistBroker`, `StudioSession`, `CrowProjectDb`):**
  - Hardened `LocalHttpClient` with loopback proxy bypass (`127.0.0.1`/`localhost`/`::1`) and `WINHTTP_OPTION_REDIRECT_POLICY_NEVER` whenever auth headers (`Authorization`, `x-api-key`, `x-key`) are attached.
  - Added `src/ai/ByokKeyStore.h/.cpp` (Windows DPAPI `CryptProtectData`/`CryptUnprotectData` linked against `crypt32`; encrypted on disk, zero plaintext API keys).
  - Created `src/ai/AssistGateways.h/.cpp`: `estimateAssistCost()` (§36 upfront estimates), off-thread `LocalGatewayClient` (full ComfyUI Path B `/upload/image` -> `/prompt` -> `/history` -> `/view` + character mask + Edge IoU `>= 0.55` guard), and off-thread `HttpByokGatewayClient` (OpenAI / Anthropic / FLUX / Gemini / `prop_to_3d_glb` with `Idempotency-Key` & DPAPI keys).
  - Rebuilt `MockAssistBroker` with per-job state, idempotency deduplication, and 6 fault-injection modes (`None`, `ReserveDenied`, `DispatchDisconnect`, `DispatchTimeoutServerRan`, `ReconcileFailed`, `CancelRaceAlreadyFinished`).
  - Replaced magic integer transitions in `StudioSession` with a named-enum 18-state `AssistJobState` switch, connected all 6 `AssistGatewayClient` signals once via member slots (wiring `jobCancelled` and `jobResultReady`), added durable `CrowProjectDb::upsertAssistJob()` + `reconcilePendingJobsOnStartup()`, enforced the §36 hard guard forbidding refund on `Rejected`/`Accepted`/`Reverted`, and exposed `totalNonRefundedInferenceCents()`.
- **13B — §35 Reviewable `StoryBeatCard` Workspace (`LocalStoryDirector`, `LocalAiDock`, `MainWindow`):**
  - Upgraded `LocalStoryDirector` with `StoryBeatCard`, quote-aware deterministic clause extraction (zero repeated lines or unsolicited plotlines), and `buildStagedPageFromBeats()` with non-occluding upper-corner balloon layout clear of character faces.
  - Upgraded `LocalAiDock` from one-click auto-commit to `"Propose Beat Cards (Review First · $0.00)"` -> editable/reorderable card list -> undoable `"Apply Hint"` -> explicit `"Accept & Build Page"` (routed through the 18-state `AssistJob` with `taskType="text_reasoning"`, distinct from art-AI in §37), plus `"BYOK Keys..."` DPAPI manager dialog.
- **13C — §11 100-Page Live 3D Stress Benchmark (`#316`) & Final Release Gate (`2026-12-25`):**
  - **100-Page Live 3D Benchmark (100 pages, 100 live 3D panels enabled on NVIDIA RTX 4070):** SQLite WAL `save=92 ms`, `load=24 ms`, `cold5Pages=25 ms`, cached interactive viewport **`2.60 ms/frame`** (budget `<= 16 ms`), hi-res 3D export render **`16 ms`** (budget `< 2000 ms`).
  - **Full Release Gate (`EXIT 0` across every check):**
    - `build-quick.ps1 -Action build`: **`EXIT 0`** (0 errors, 0 `/W4` warnings on first-party C++20).
    - `--selftest`: **`320/320` headless assertions PASS (`EXIT 0`)**.
    - `--selftest-gui`: **`28/28` GUI assertions PASS (`EXIT 0`)**.
    - `--export-verify-samples` + `python scripts/verify_exports.py`: **`ALL EXTERNAL CHECKS PASSED` (`EXIT 0`)**.
    - `--gold-set out/final_release_gold`: **`EXIT 0`** (WARP deterministic hashes + local `.vrm` expression & prop matrices visually verified).
    - `--capture-showcase out/final_release_showcase`: **`EXIT 0`** (all 14 showcase captures regenerated and visually audited, including CJK HarfBuzz vertical typography in `10_tategumi_perspective_page.png`).

## §67. Waves 14–16 Progress Log (Native Parametric Anime Builder, 2-Bone IK, 3D-Synced Perspective Rulers, CSP On-Canvas UX, Delta Undo, ONNX Depth/Cutout/Inpaint, Signed `.crowpack` & 2.5D Animatic Timeline)

- **Wave 14 — Native Parametric Anime Builder (§13), 2-Bone Analytical IK & 3D-Camera-Synced Perspective Rulers (`AnimeCharacterBuilder`, `PoseEngine`, `Stage3DDock`, `StudioSession`, `DocumentModel`):**
  - Created `src/render3d/AnimeCharacterBuilder.h/.cpp` generating sculpted VRM 1.0 anime base meshes (teardrop anime head with proxy-sphere normals, 512×512 antialiased anime eye/lash/blush face texture, 6+ facial expression morph targets, 5 hair styles, 3 bang styles, 4 outfits + skirt toggle, seamless chest-anchored shoulders, 3 SpringBone chains, and 5 starter presets: `shonen_hero`, `shojo_lead`, `ronin`, `cyber_rival`, `chibi_mascot`), encoded losslessly via `builtin://anime/...` URIs, wired into `Stage3DDock` `"Anime Builder..."` dialog and `makeCrowStudioStarterDocument()`.
  - Added closed-form `PoseEngine::solveTwoBoneIk()` (`handErr = 7.45e-8`) with pole-vector control + reachable floor-circle `pinFeetToFloor` clamping, persisted via `Panel3DCharacter::ikTargets` & `pinFeetToFloor`.
  - Added `PoseEngine::projectCameraToPerspectiveRuler()` & `StudioSession::syncPerspectiveRulerTo3DCamera()` projecting exact 3D camera X/Z/Y axes into 2-point or automatic 3-point (`|pitch| > 6°`) 2D perspective rulers.
- **Wave 15 — CSP-Grade On-Canvas Interactive UX, §22 Re-Render Diff Overlay, Analog Ink Grain & Per-Page Delta Undo (`PageCanvas`, `Panel3DManager`, `Stage3DDock`, `StrokeEngine`, `StudioSession`):**
  - Added animated dual-pass marching-ants selection marquees (`Rect`/`Lasso`/`MagicWand`), live `Ctrl+T` Free Transform bounding box (8 scale handles + rotation lollipop + live HUD + Enter/Esc), draggable Bezier control-point node handles on selected strokes, and Alt-click Magic Wand on `PageCanvas`.
  - Added `Panel3DManager::computeRenderDiffOverlay()` (cyan=old baked vs magenta=new live) + `Stage3DDock` `"Diff Preview"` toggle wired into `PageCanvas::setShowRenderDiffOverlay()`.
  - Added deterministic FastNoiseLite-style 2D value-noise `analogGrain` modulation to `StrokeEngine::buildRibbonPolygon()` and upgraded `StudioSession` to Per-Page Copy-on-Write Delta Undo (`15` delta frames on a 100-page chapter in `0 ms`).
- **Wave 16 — Upgraded Local ONNX Tools, Signed `.crowpack` Bundles (§39) & 2.5D Animatic Timeline (§52) (`OnnxAiEngine`, `CrowPackManager`, `AnimaticDialog`, `MainWindow`):**
  - Upgraded `OnnxAiEngine` with vibrant `chromaBoost` anime post-grading on `colorizeMangaPanel()`, monocular `estimateBackdropDepth()`, border-seeded edge-aware `extractForegroundMask()`, and harmonic boundary-diffusion `inpaintRegion()`.
  - Created `src/app/io/CrowPackManager.h/.cpp` (signed `.crowpack` creation, per-asset SHA-256 + manifest digest verification, tamper rejection, path-traversal blocking, and safe installation) wired into `MainWindow` `File` menu.
  - Created `src/app/AnimaticDialog.h/.cpp` (interactive 2.5D motion-comic timeline with Ken Burns + `.vrma` interpolation, live playback preview, and WIC PNG sequence + `animatic_manifest.json` export) wired into `MainWindow` `View` menu.
- **Wave 17 — Elite Visual Polish, Live 3D IK Dragging, AI Studio FX Tools, Real 3D Pose Sheets & Fuzz Resilience (`AnimeCharacterBuilder`, `Stage3DDock`, `LocalAiDock`, `MainWindow`, `PanelTemplatePreview`, `CastDialog`, `StudioTheme`, `ProjectStore`, `StudioSession`):**
  - Eliminated all UI clipping across right dock buttons (split 4-button row into two crisp 2-button rows), right dock tabs (compact tab padding), `PanelTemplatePreview` (proper top/bottom text bands with ellipsis), and `CastDialog` (elided card titles + tooltips).
  - Elevated `AnimeCharacterBuilder` `shonen_hero` to a high-contrast manga-white jacket + full wrapped crimson scarf + seamless pelvis-to-thigh silhouette; shifted starter Panel 3 balloon clear of character head; upgraded showcases `05`, `08`, `09`, `10`, `11` to sculpted anime characters (including right-hand-socketed katana on `ronin` before the Torii gate in `05_3d_prop_stage.png`).
  - Added live 3D viewport 2-Bone IK dragging (`IK: rightHand`/`leftHand`/`rightFoot`/`leftFoot` in `Stage3DDock` + `Stage3DPreviewWidget::applyIkTargetDelta`), wired `Depth Map` / `Smart Cutout` / `Cleanup Inpaint` buttons directly into `LocalAiDock`, replaced the last UI `"Generate Pose Bank (stub)"` button with a real 6-pose 3D character contact sheet renderer, persisted `StrokeNode::analogGrain` in `ProjectStore`, wired `Free Transform`, `Magic Wand`, and `Sync Ruler to Active 3D Camera` into `MainWindow` menus, and passed adversarial corrupt-file fuzz resilience (`#324`), 40-step mixed delta+full-doc SHA-256 undo/redo stress (`#325`), live 3D IK drag (`#326`), and zero-stub GUI verification (`G24`).
- **Verified Waves 14–17 Final Elite Release Gate (`2026-12-25`):**
  - `build-quick.ps1 -Action build`: **`EXIT 0`** (0 errors, 0 `/W4` warnings).
  - `--selftest`: **`330/330` headless assertions PASS (`EXIT 0`)** (`#317`–`#326`).
  - `--selftest-gui`: **`30/30` GUI assertions PASS (`EXIT 0`)** (`G23`–`G24`).
  - `scripts/verify_exports.py`: **`ALL EXTERNAL CHECKS PASSED` (`EXIT 0`)**.
  - `--gold-set` + `--capture-showcase` (all **15** shots visually audited pixel-by-pixel): **`EXIT 0`**.

## §68. Waves 18–20 Progress Log (Shader Truth, Anime Builder 2.0, Pro Tool Rail & Asset Previews 2.0)

- **Wave 18 — Shader Truth, Anti-Aliased Pure-`#000` Ink, 3D-Above-2D-Tone Z-Order & Starter Scene (`LtMangaRenderer`, `PageRenderer`, `DocumentModel`):**
  - Fixed inverted procedural `256×256` Anime Face SDF shadow map and re-centered HLSL `ComputeFaceSdfLit()` around geometric face center with front-lit wrap and tuned `PS_GBuffer` shadow blend (`lerp(0.74, 1.0, shadow)`).
  - Upgraded `PS_LtComposite` silhouette edge anti-aliasing via Sobel mask gradient + feathered outer hull fringe while keeping `inkRgb = float3(0,0,0)` pure `#000` (`impureInkPx == 0`, 100% WARP-deterministic).
  - Fixed `PageRenderer` 2D-tone-over-3D-character z-order by deferring implicit 3D LT batches until right after `toneLayerIdx` whenever no explicit `"3D Stage"`/`"3D Tone"`/`"3D Ink"` layer exists.
  - Configured starter `BrushPreset` `analogGrain` values (`Pencil=0.35`, `Ink=0.08`, `Marker=0.18`, `Soft Brush=0.22`, `Maru Pen=0.04`, `Eraser=0.0`) and upgraded `makeCrowStudioStarterDocument()` (cleared redundant `tonePreset`s on GPU-backdrop panels, right-hand-socketed `katana` on `P2`, `shojo_lead` on `P3` with non-occluding balloon tail, `ronin` + `katana` + `torii_gate` on Page 2 `P1`, angry `shonen_hero` on Page 2 `P2`).
- **Wave 19 — Sculpted Anime Character Builder 2.0 (`AnimeCharacterBuilder`):**
  - Fixed `appendLoftedTube()` axis framing for horizontal limbs, added `appendSculptedAnimeHand()` (closed wrist collar, palm wedge, curled fingers, angled thumb), added `appendPleatedSkirt()` (lifted/widened waist bell with recessed thigh starts so skin never peeks through the skirt under tilted poses), and added sculpted ears weighted to `head`.
  - Upgraded `generateAnimeFaceTexture()` to **`1024×1024`** studio manga quality (tapered winged upper lash, cool sclera shadow, multi-stop jewel iris gradient, lower crescent glow, dual catchlights, segmented lower lash, eyelid crease, expressive brows, cheek blush ticks, nose tick, mouth + lower-lip tick).
  - Upgraded `appendHairVolumeShell()` (verified clear forehead hairline `maxTheta = kPi * (0.86f - 0.46f * frontFactor)` above eyes/brows + non-degenerate north-pole crown triangle winding eliminating dark crown dots) and 6-sided crescent `appendHairLock()` ribbons across all 5 hairstyles.
  - Extended torso hem cleanly outside pelvis, wrapped `ronin` Obi sash strictly outside haori waist (zero banana-belt clipping), replaced mid-chest lapel with clean upper neck collar, and tuned `cyber_rival` primary jacket color (`#323c52`) for crisp halftone screentone detail in B&W manga mode.
- **Wave 20 — Pro Studio Tool Rail, Asset Previews 2.0, Showcases & Tests (`StudioIcons`, `StudioSession`, `MainWindow`, `ScreentonePreview`, `CastPreview`, `SfxPreview`, `PanelTemplatePreview`, `LocalStoryDirector`, `main.cpp`):**
  - Added 4 crisp 2× HiDPI vector icons (`RectSelect`, `Lasso`, `Fill`, `Gradient`), propagated `analogGrain` in `StudioSession::beginStroke()`, expanded `MainWindow` tool rail to all `13` `StudioTool` values, widened status-bar brush size spinbox, and added **Analog Grain** / **Stabilizer** sliders in Brushes dock plus **Lock Alpha** / **Apply Mask** controls and badges in Layers dock.
  - Upgraded Asset Library Previews 2.0: obsidian-label `ScreentonePreview`, 6 distinct anime bust portraits in `CastPreview`, comic lettering in `SfxPreview`, and numbered/high-contrast `PanelTemplatePreview` cards.
  - Upgraded `LocalStoryDirector` defaults (`shonen_hero` + `cyber_rival`, `clothTintHex="#8ea4c2"`, `clothTintStrength=0.65`, narrow-panel non-occluding balloon rects) and showcases `03`/`07`/`10` (inline `[決着|けっちゃく]` & `[行|い]` furigana, socketed katana, populated Panel 2); added **`16_elite_dialogs_showcase.png`** (2×2 collage: §37 Compliance Preflight, RTL Reader Preview, §52 Animatic Timeline, AI Studio Dock DirectML 3/3).
  - Added regression tests **`#327`** (Face SDF lit>shadow & AA pure-`#000` ink), **`#328`** (3D-above-2D-tone layer order), **`#329`** (`AnimeCharacterBuilder` 2.0 1024px face, >2500 verts, zero NaN, `ronin` Obi non-clipping), **`#330`** (`analogGrain` propagation), and **`G25`** (Pro tool rail + brush dynamics sliders + lock alpha button).
- **Verified Waves 18–20 Final Release Gate (`2026-12-25`):**
  - `build-quick.ps1 -Action build`: **`EXIT 0`** (0 errors, 0 `/W4` warnings).
  - `--selftest`: **`334/334` headless assertions PASS (`EXIT 0`)**.
  - `--selftest-gui`: **`31/31` GUI assertions PASS (`EXIT 0`)**.
  - `--export-verify-samples` + `python scripts/verify_exports.py`: **`ALL EXTERNAL CHECKS PASSED` (`EXIT 0`)**.
  - `--gold-set out/final_release_gold` + `--capture-showcase out/final_release_showcase` (all **16** captures visually audited): **`EXIT 0`**.

## §69. Waves 21–25 Progress Log (Character Forge v3.0, 2× SSAA Ink & Weather, 6 3D Manga Stage Sets, MangaMind World State & Autonomous 4-Page Chapter)

- **Wave 21 — Crow Character Forge v3.0 (`AnimeCharacterBuilder`, `VrmExporter`, `CharacterForgeDialog`, `Stage3DDock`, `MainWindow`):**
  - Built a MetaHuman-class parametric anime character engine: **42+ DNA parameters**, `blendArchetypes()` continuous interpolation, backward-compatible `toUri()`/`fromUri()`, **8 hairstyles**, **5 bang styles**, **6 outfits** (incl. `DetectiveTrenchcoat` w/ open collar & tapered crimson tie and contoured `TacticalArmor`), **4 scars**, and **7 presets** (`seinen_detective`, `noir_antagonist`, `shonen_hero`, `shojo_lead`, `ronin`, `cyber_rival`, `chibi_mascot`).
  - Upgraded rig & geometry to a **59-joint VRM 1.0 skeleton** (all 30 articulated fingers `leftThumbProximal..rightLittleDistal`, cape chain, 4 SpringBone chains), **11 materials** (3D layered sclera/iris/lashes/brows/mouth, `512×512` jewel iris texture), **48×40 head + 18 synchronized expression morph targets**, and lofted meshes (`5,851–6,297+` verts, 0 NaN).
  - Created standards-compliant binary `.vrm`/`.glb` exporter **`src/render3d/VrmExporter.h/.cpp`** (`VRMC_vrm`, `VRMC_materials_mtoon`, `VRMC_springBone`, WIC PNG textures, atomic `QSaveFile`) and **`src/app/CharacterForgeDialog.h/.cpp`** (`1380×860` Obsidian & Crimson live turntable studio, DNA Blend Triangle, 5 mnemonic-safe tabs, 18 expressions, 5 hand poses, `6 ms` live rebuilds; `Ctrl+Alt+C`).
  - Added tests **`#331`** (7 presets, 59 joints, 18 morphs, DNA blending, URI round-trip), **`#332`** (binary VRM 1.0 export -> `GlbVrmLoader` -> `LtMangaRenderer` round-trip), **`G26`** (CharacterForgeDialog studio), and **`17_character_forge_studio.png`**.
- **Wave 22 — Published-Manga 2× SSAA Ink, Beta-Nuri, 3-Layer Kake-Ami, Weather FX, Lighting Moods & 6-Pass Conditioning Bundle (`VrmTypes`, `LtMangaRenderer`, `PoseEngine`, `DocumentModel`, `ProjectStore`, `Panel3DManager`, `Stage3DDock`, `LocalAiDock`):**
  - Added `ssaa2x` (2× supersampled box downsample preserving pure `#000` ink RGB on `inkLayer`), `betaNuriThreshold`, 3-layer kake-ami hatching, 4 procedural weather/atmo FX modes (`MangaRain`, `SakuraPetals`, `EmbersSparks`, `NoirBlinds`), 6 cinematography lighting moods (`PoseEngine::applyLightingMood()`), and CPU readback for the **6-pass 3D Conditioning Bundle** (`lineart_ssaa`, `depthMap`, `normalMap`, `instanceIdMap`, `openPoseMap`, `composite`) with `LocalAiDock` manifest export.
  - Preserved exact legacy `LtRenderParams` defaults so `#307a` WARP golden SHA-256 stayed bit-identical (`ink=2e82c256fc74a151 comp=7042f6fadc2aaf8a`).
- **Wave 23 — 6 Full Procedural 3D Architectural Manga Stage Sets (`StagePropFactory`, `Panel3DManager`, `Stage3DDock`):**
  - Authored `tokyo_rooftop`, `rainy_alley`, `highschool_classroom`, `shrine_courtyard`, `detective_office` (with 16 real 3D Venetian blind slats), and `dojo_hall` loaded via `builtin://set/<key>`.
  - Caught & fixed a real visual occlusion bug during high-res audit of `18_manga_sets_ssaa_conditioning.png`: disabled `boundsMin.y()` floor-snap for `set/` & `builtin://set/` architectural sets in `Panel3DManager::toRenderInstances()` (and `floorSnap = false` in `Stage3DDock.cpp`) so walking decks always stay at `y = 0.0f` instead of lifting sub-deck foundations/skyscrapers across characters. Fixed showcase 18 pose names to exact `PoseEngine` presets (`Arms Crossed`, `Action Punch`, `Dramatic Guard`, `Katana Draw`).
  - Added tests **`#333`** (2× SSAA pure ink + beta-nuri + weather FX), **`#334`** (2-char 6-pass conditioning bundle), **`#335`** (all 6 sets valid + render), **`G27`** (UI controls), and **`18_manga_sets_ssaa_conditioning.png`**.
- **Wave 24 — MangaMind Persistent World State, Surgical Directives, Continuity Auto-Fix & Opt-In Feedback Ledger (`DocumentModel`, `ProjectStore`, `MangaWorldEngine`, `StudioSession`, `LocalAiDock`, `MainWindow`):**
  - Added `WorldCharacterState`, `WorldLocationState`, `WorldTimelineEvent`, and `WorldStateGraph` (with full JSON round-trip in `ProjectStore.cpp` and backward-compatible loading).
  - Created **`src/ai/MangaWorldEngine.h/.cpp`** (registered in both `CMakeLists.txt` targets):
    - `applySurgicalDirective()`: deterministic offline `"from X to Y"` parser that edits only the targeted field(s) (expression, pose, hand pose, camera, lighting mood, weather, stage set, socketed katana) while preserving every other property and mirroring deltas to `WorldStateGraph`.
    - `auditContinuity()` / `autoFixContinuity()`: 5-invariant long-range scanner & repair engine (`IdentityDrift`, `Spatial180Flip`, `PropDiscontinuity`, `SetWeatherDrift`, `BalloonOverlap`).
    - `recordCreativeFeedbackEvent()`: strictly private by default (`optInFeedbackEnabled = false`), writes structured JSONL only on explicit user consent.
  - Wired Tab 4 **`World & Chapter`** into `LocalAiDock` and `&Assist` actions (`Ctrl+Alt+G` chapter generation & continuity audit) into `MainWindow`.
- **Wave 25 — Autonomous 4-Page Chapter End-to-End Proof (`Crow Noir — 鴉の雨`) & Final Verification Gate:**
  - Synthesized complete 4-page / 15-panel B5 Tankobon manga chapter (`CROW NOIR: Rain Over Shinjuku — 鴉の雨`) with 3 locked Character Forge v3.0 characters, 4 architectural 3D sets, 4 lighting moods/weather FX, 2× SSAA pure ink, HarfBuzz vertical Japanese balloons, kinetic SFX, `0` continuity errors, and 100% Zero-AI Clean-Room Tapas compliance.
  - Polished single-column vertical Japanese narration/dialogue wrapping (`b1-1`, `b2-1`) and `sfx-p4-end` (`第一話・完`) after high-res visual audit of **`19_autonomous_manga_chapter.png`**.
  - Added tests **`#336`** (World State round-trip + surgical directive + privacy gate), **`#337`** (5-defect continuity audit & auto-fix to 0 issues), **`#338`** (full 4-page render + Tapas Clean-Room + PNG/PDF export), **`G28`** (World & Chapter UI tab + default-off privacy + live surgical edit), and **`19_autonomous_manga_chapter.png`**.
- **Verified Waves 21–25 Final Release Gate (`2026-12-25`):**
  - `build-quick.ps1 -Action build`: **`EXIT 0`** (0 errors, 0 `/W4` warnings).
  - `--selftest`: **`342/342` headless assertions PASS (`EXIT 0`)** (`#307a` WARP golden SHA-256 bit-identical: `ink=2e82c256fc74a151 comp=7042f6fadc2aaf8a`; `#316`: `save=92ms, load=24ms, cold5Pages=25ms, cachedVp=2.65ms/frame, hiRes3D=16ms`).
  - `--selftest-gui`: **`34/34` GUI assertions PASS (`EXIT 0`)**.
  - `--export-verify-samples out\final_release_verify` + `python scripts/verify_exports.py out\final_release_verify`: **`ALL EXTERNAL CHECKS PASSED` (`EXIT 0`)**.
  - `--gold-set out\final_release_gold` + `--capture-showcase out\final_release_showcase` (all **19** captures incl. `17`, `18`, `19` visually audited): **`EXIT 0`**.

### Waves 26–31 — Crow Studio v4.0 (Subdiv + `meshoptimizer` · Studio GTAO · 32-Bit Z-Buffer Vector LineArt · Visual Critic · `JoltPhysics 5.7` · Live Smart Fill & Sumi-e · 133-pt Whole-Body · Reverse-Studio Page Importer)
- **Wave 26 — Geometry, Shader & True Geometric Vector Extraction:**
  - Vendored official `zeux/meshoptimizer` (`third_party/meshoptimizer/`, `.git` removed, `meshoptimizer_bundled`) and added 1-pass Loop Subdivision (`subdividePrimitiveLoop()` with radial cloth/sash preservation + normalized 4-bone weights + morph delta subdivision) + vertex cache/overdraw/fetch optimization in `AnimeCharacterBuilder.cpp` and `GlbVrmLoader.cpp`.
  - Added opt-in `enableStudioAo` (`false` default) & `inkWeightModulation` (`0.0` default) with 8-tap Horizon GTAO, `lilToon` warm-to-cool shadow hue shift (Webtoon mode), and lighting/depth-modulated variable pure-`#000` G-Pen ink in `LtMangaRenderer.cpp`, persisted in `ProjectStore.cpp`, wired to `stage3dStudioAoCheck`.
  - Created **`src/render3d/VectorLineArtExtractor.h/.cpp`**: CPU skinning + morph evaluation, welded edge adjacency, silhouette/crease (`50°`)/border classification, **aspect-matched 32-bit float CPU Z-buffer Hidden-Line Removal (HLR)** with 3-sample visibility culling, polyline chaining, RDP simplification, lighting-modulated pressure taper, emitting editable `StrokeNode`s via `StudioSession::extractActivePanel3DToVectorInk()` (`stage3dExtractVectorInkBtn`).
- **Wave 27 — 6-Pass Diffusion, 6-Model ONNX, Photo->Halftone Backdrop & Gap-Closing Smart Fill:**
  - Expanded `LocalDiffusionBridge` with 6-pass conditioning (`depth`, `normal`, `instance_id`, `openpose`), `sd.cpp` `--control-net` CLI flags, and built-in Path C local Mangaka finisher with de-screened structural edge IoU guard.
  - Expanded `OnnxAiEngine` model registry to 6 models (`anime2sketch`, `depth_anything_v2`, `dwpose_wholebody`) and implemented `convertPhotoToMangaBackdrop()` (3×3 DoG + Sobel + 45° halftone screentone + beta-nuri + honest `0.5 * tonalIoU + 0.5 * inkIoU` metric).
  - Implemented `StrokeEngine::smartGapClosingFill()` (morphological closing + 4-connected BFS + anti-halo expansion) and `StrokeEngine::renderOrganicBrushStamp()`.
- **Wave 28 — Closed-Loop Multimodal VLM Visual Self-Critic:**
  - Created **`src/ai/MangaVisualCritic.h/.cpp`**: Layer 1 deterministic CV art critic (ink density, top-edge head clipping, balloon overlap/face occlusion, camera variety, `overallScore >= 85 && minPanelScore >= 80`) + Layer 2 optional local Ollama VLM (`/api/chat`) + `critiqueAndRefinePage()`, wired to `worldVisualCriticBtn` (`LocalAiDock` Tab 4).
- **Wave 29 — Vendored `jrouwe/JoltPhysics` 5.7.0 + Live Interactive Smart Fill & Organic Sumi-e Brush:**
  - Vendored official `jrouwe/JoltPhysics` 5.7.0 (`third_party/joltphysics/`, `.git` removed, MSVC `/MD` dynamic CRT, `Jolt` target `/W0`), created **`src/render3d/JoltClothHairSolver.h/.cpp`** (distance-constrained hair/ribbon chains + narrowphase capsule/sphere anatomy collisions + `SoftBodySharedSettings` dihedral cloth patch simulation via `CreateAndAddSoftBody`), wired opt-in `enableJoltPhysics` (`false` default) across `VrmTypes.h`, `DocumentModel.h`, `ProjectStore.cpp`, `Panel3DManager.cpp`, `PoseEngine.cpp`, and `stage3dJoltPhysicsCheck`.
  - Added `"Organic Dry Brush (Sumi-e)"` (`organic_sumie`) brush preset in `DocumentModel.cpp`, routed `organic_sumie`/`dry_brush` through `renderOrganicBrushStamp` in `StrokeEngine::paintTo`, added `StudioSession::smartFillActivePanelAt()` (2D+3D ink raster -> gap-closing fill -> blob layer placed below `Drawing`), and wired `StudioTool::Fill` in `PageCanvas.cpp`.
- **Wave 30 — DWPose 133-Keypoint Whole-Body/30-Finger/Expression Solver & Photo-to-Backdrop UI:**
  - Expanded `KalidoPoseSolver.h/.cpp` with `WholeBody133Keypoints`, `WholeBodySolveResult`, and `solveWholeBody133()` solving body + all 30 exact VRM finger bones + 68-landmark EAR/MAR/smile/brow expression detection (`happy`, `surprised`, `angry`, `blink`, `neutral`); added `OnnxAiEngine::estimateWholeBodyPose()`; wired `photoToBackdropBtn` into `LocalAiDock` Tab 3.
- **Wave 31 — Reverse-Studio Manga Page Importer:**
  - Created **`src/ai/MangaPageImporter.h/.cpp`**: margin trimming, recursive horizontal/vertical gutter splitting (`lum < 228` content / `< 0.012` gutter threshold), Japanese RTL/LTR sorting, 4-connected BFS enclosed speech balloon detection, and pure-`#000` transparent-background ink extraction; wired `StudioSession::importMangaPageImage()` and `worldImportMangaPageBtn` (`LocalAiDock` Tab 4).
- **Verified Waves 26–31 Release Gate (`2026-12-26`):**
  - `build-quick.ps1 -Action build`: **`EXIT 0`** (0 errors, 0 `/W4` warnings, incl. `meshoptimizer_bundled` & `Jolt` 5.7.0).
  - `--selftest`: **`350/350` headless assertions PASS (`EXIT 0`)** (`#339`–`#346`; `#307a` WARP SHA-256 bit-identical: `ink=2e82c256fc74a151 comp=7042f6fadc2aaf8a`; `#316`: `save=188ms, load=34ms, cold5Pages=33ms, cachedVp=3.90ms/frame, hiRes3D=22ms`; `#344`: `JoltPhysics solved 8 hair/cloth bodies, 2 colliders, 4 contacts, clothVerts=80, contacts=10, smartFill=OK, sumiePx=927`).
  - `--selftest-gui`: **`36/36` GUI assertions PASS (`EXIT 0`)** (`G29` + `G30`).
  - `--export-verify-samples out\final_release_verify` + `python scripts/verify_exports.py out\final_release_verify`: **`ALL EXTERNAL CHECKS PASSED` (`EXIT 0`)**.
  - `--capture-showcase out\final_release_showcase` (all **22** captures incl. high-res visually audited **`20_v4_subdiv_gtao_vector_lineart.png`**, **`21_v4_autonomous_chapter_v2.png`** (`Visual Critic Score: 97/100`), and **`22_v4_jolt_wholebody_importer.png`**): **`EXIT 0`**.

### Waves 32–33 — Model Manager Hub & Flagship 8-Page / 30-Panel Publication Benchmark
- **Wave 32 — Local AI & ONNX Model Manager Hub (`src/app/ModelManagerDialog.h/.cpp`):**
  - Dark-themed modal hub displaying live **DirectML/ONNX Runtime**, **Local Ollama**, and **ComfyUI / `sd.cpp`** status, a 6-row table of all registered ONNX models (`Key`, `Model Name`, `Status`, `Size (MB)`, `File`), **Download All Missing Models**, **Refresh Runtimes**, and **Open Models Folder**.
  - Wired into `MainWindow` `&Assist` menu (`actionModelManagerHub`) and `LocalAiDock` status strip (`localAiModelHubBtn`).
- **Wave 33 — Full 8-Page / 30-Panel Autonomous Issue Across All 6 Architectural 3D Sets (`MangaWorldEngine`, `main.cpp`):**
  - Extended `MangaWorldEngine::generateAutonomousChapter()` for `targetPages == 8` (Pages 1–4 unchanged): **Page 5** (`highschool_classroom`, flashback, Jolt wind), **Page 6** (`rainy_alley`, midnight pursuit), **Page 7** (`dojo_hall`, blade clash, Jolt wind), **Page 8** (`shrine_courtyard`, epilogue + `完結`). Added `"Crow Noir Full Issue (8 Pages · All 6 Sets)"` preset in `LocalAiDock`.
  - Polished Showcase `22` Card 1 framing (`Obstacle Contacts: 12`, unclipped cloth drape).
  - Captured Showcase **`23_v4_flagship_8page_publication.png`**: all 8 rendered Tankobon pages + bottom 3-way pipeline comparison strip (**Clean-Room 3D LT** vs. **Built-In Mangaka Ink Finish** vs. **DirectML ONNX Colorizer GPU**).
- **Verified Waves 26–33 Final Release Gate (`2026-12-26`):**
  - `build-quick.ps1 -Action build`: **`EXIT 0`** (0 errors, 0 `/W4` warnings).
  - `--selftest`: **`351/351` headless assertions PASS (`EXIT 0`)** (`#347`: `pages=8 panels=30 cont=0 avgCritic=98/100 pdf=3915KB time=17481ms OK`; `#307a` WARP SHA-256 bit-identical `ink=2e82c256fc74a151 comp=7042f6fadc2aaf8a`; `#316`: `save=315ms, load=40ms, cold5Pages=37ms, cachedVp=4.00ms/frame, hiRes3D=21ms`).
  - `--selftest-gui`: **`37/37` GUI assertions PASS (`EXIT 0`)** (incl. `G31` verifying `ModelManagerDialog` lists all 6 ONNX models).
  - `python scripts/verify_exports.py out\final_release_verify`: **`ALL EXTERNAL CHECKS PASSED` (`EXIT 0`)**.
  - `--capture-showcase out\final_release_showcase`: **`EXIT 0`** (all **23** captures; `22` and `23` high-res visually audited).

## §70. Waves 33b–38 Progress Log (Crow Studio v5.0 — Character Forge Sculpt & 52-Ch ARKit, Anime NPR v5.0 HLSL, Blend2D AVX2 JIT Canvas, ozz-animation IK/Look-At & fastgltf SIMD Loader)

- **Wave 33b — Mode B Halftone De-Screen Fix (`src/ai/LocalDiffusionBridge.cpp`):**
  - Detects already-halftoned binary B&W inputs (`extremeFrac > 0.78 && flipFrac > 0.14`) and applies a 5×5 box low-pass de-screen before `convertPhotoToMangaBackdrop()`; Showcase `23` Mode B now receives a continuous greyscale pass (`heroGraySc.lt.styleMode = 1`) — room, window blinds, desk, hero, and 45° halftone render crisp with zero black crush (`#348`).
- **Wave 34 — Character Forge v5.0 Sculpt Kernel, 52-Channel ARKit FACS & 4-View Turnaround (`MeshSculptKernel`, `AnimeCharacterBuilder`, `CharacterForgeDialog`):**
  - Upgraded `appendHairLock` to smooth 8-sided crescent geometry (`kSides = 8`) and added secondary star-sparkle iris catchlight inside the existing outer limbal ring in `AnimeCharacterBuilder.cpp`.
  - Created **`src/render3d/MeshSculptKernel.h/.cpp`**: direct 3D mesh sculpt brushes (`Grab`, `Smooth`, `Inflate`, `Pinch`, `Crease`) with cosine-squared falloff, Mirror-X symmetry, smooth normal recompute, and **`ArkitBlendshapeRig`** (`canonical52Channels()` returning all 52 Apple ARKit FACS channels + `mapArkitToVrmExpressions()`).
  - Upgraded `CharacterForgeDialog.h/.cpp` with `exportTurnaroundSheet(1400, 560)` (Front `0°`, 3/4 `35°`, Side `90°`, Back `180°` + 6-expression bar; tuned full-body camera `distance=3.25, fov=34` and expression bar `distance=0.84, fov=30`), `forgeSculptBrushCombo` (5 brushes), `m_sculptSymmetryCheck`, and `forgeExportTurnaroundBtn` (`#349`, `G33`).
- **Wave 35 — Anime NPR v5.0 HLSL Shader (`LtMangaRenderer`, `VrmTypes`, `DocumentModel`, `ProjectStore`, `Panel3DManager`, `Stage3DDock`):**
  - Added opt-in `enableAnimeNprV5` (`false` default; preserves bit-identical `#307a` WARP SHA-256) wired to `stage3dAnimeNprV5Check`.
  - Upgraded `LtMangaRenderer.cpp` (zero CB size change via `animeStyleParams[3]` & `v4StudioParams[2]`): removed duplicate `animeStyleParams[3] = 0.0f` reset so the **dual-lobe Kajiya-Kay anisotropic hair angel ring** activates in `PS_GBuffer`; restricted **screen-space hair-shadow projection onto face** to `faceSuppress in (0.15, 0.55)` with upward light ray `-gV4LightDir.y` and 3 SSAA-scaled taps; added SSAA-scaled **screen-space depth-offset rim lighting** (warm rim in Webtoon Color, crisp white rim knockout in B&W Manga) (`#350`: **`diffPx=6542 impureInk=0 OK`**, `G32`).
- **Wave 36 — Vendored `blend2d` + `asmjit` AVX2 JIT SIMD 2D Vector Canvas (`third_party/blend2d/`, `src/app/drawing/Blend2DCanvasBridge`):**
  - Vendored `blend2d/blend2d` `0.21.3` + `asmjit/asmjit` (`BLEND2D_STATIC=ON`, `/W0`, `.git` stripped) linked via `blend2d::blend2d` (`CROW_HAS_BLEND2D=1`).
  - Built zero-copy `Format_ARGB32_Premultiplied` bridge (`renderStrokesToImage`, `organic_sumie` dry-brush dabs, `paintHalftoneTone`, `paintSpeedlines` radial `Shuchu-sen`, `benchmarkAgainstQPainter`).
  - Verified live benchmark (`#351`): **`Blend2D 0.21.3 · x86_64 AVX2 JIT (16T)` — `1.80 ms` vs `QPainter 26.90 ms` (`14.94×` speedup, `nz=413427`)**; Showcase `25`: `1.65 ms` vs `17.70 ms` (`10.71×`).
- **Wave 37 — Vendored `ozz-animation` IK/Look-At + `fastgltf` v1.0.1 SIMD GLB/VRM Loader (`third_party/ozz-animation/`, `third_party/fastgltf/`, `third_party/simdjson/`, `third_party/simdutf/`):**
  - **37A (`OzzIkSolver`):** Vendored `guillaumeblanc/ozz-animation` (`ozz_build_msvc_rt_dll=ON`, `COMPILE_WARNING_AS_ERROR OFF`, `/W0`, `.git` stripped); built `src/render3d/OzzIkSolver.h/.cpp` wrapping stateless `ozz::animation::IKAimJob` (chest 25% / neck 40% / head 100% look-at tracking) & `ozz::animation::IKTwoBoneJob` (Soften `0.97` limb reach IK). Wired opt-in `enableHeadLookAt` & `lookAtX/Y/Z` across `VrmTypes`, `DocumentModel`, `ProjectStore`, `Panel3DManager`, `PoseEngine`, and `Stage3DDock` (`stage3dOzzLookAtCheck`). Verified live (`#352`, `G34`): **aim error `41.14° -> 0.00°`, limb reach error `1.49e-7 m`**, `fwdDiff=0.700`, `rt=OK` (Showcase `25`: `43.9° -> 0.00°`, `385.2 mm -> 0.00 mm`).
  - **37B (`FastGltfBridge`):** Vendored `spnda/fastgltf` v1.0.1 + offline singleheader `simdjson` & `simdutf` v9.3.3 (`SIMDUTF_FEATURE_BASE64=1`, `/W0 /bigobj`, zero network fetch during CMake configure); built `src/render3d/FastGltfBridge.h/.cpp` (`inspectGlbMemory`, `benchmarkAgainstLegacyLoader`). Verified live (`#353`): **`1,563 KB` VRM 1.0 (`12,142` verts, `60` nodes, `11` materials) — `fastgltf 0.949 ms` vs Legacy Qt JSON `21.125 ms` (`22.25×` speedup, `1,609 MB/s`)**; Showcase `25`: `0.865 ms` vs `18.566 ms` (`21.5×`, `1,766 MB/s`).
- **Wave 38 — v5.0 Showcases, Final Verification Gate & Visual Audits:**
  - `scripts\build-quick.ps1 -Action build`: **`EXIT 0`** (0 errors, 0 `/W4 /permissive-` warnings across all first-party C++20 and 12+ vendored libraries).
  - `--selftest`: **`Self-test PASS (357/357 assertions verified)` (`EXIT 0`)** (`#307a` WARP golden SHA-256 bit-identical: `ink=2e82c256fc74a151 comp=7042f6fadc2aaf8a`; `#316`: `save=176ms, load=46ms, cold5Pages=44ms, cachedVp=5.00ms/frame, hiRes3D=24ms`; `#347`: `pages=8 panels=30 cont=0 avgCritic=98/100 pdf=3914KB time=17152ms OK`).
  - `--selftest-gui`: **`Self-test GUI PASS (40/40 assertions verified)` (`EXIT 0`)** (`G32`–`G34`).
  - `--export-verify-samples out\final_release_verify` + `python scripts/verify_exports.py out\final_release_verify`: **`ALL EXTERNAL CHECKS PASSED` (`EXIT 0`)**.
  - `--capture-showcase out\final_release_showcase`: **`EXIT 0`** (**26** captures); high-res visual audits verified **`23_v4_flagship_8page_publication.png`**, **`24_v5_forge_sculpt_npr_hairshadow.png`**, **`25_v5_blend2d_ozz_ik_fastgltf.png`**, and **`26_v5_flagship_architecture_release.png`** clean after final sculpt-intensity & hero-hair drape polish.

## §71. Waves 39–45 Progress Log (Crow Studio v6.0 — DQS/FXAA/Tinted lilToon, tinybvh RTAO & Live Sculpt, libmypaint + Live Blend2D, DirectML Depth-Anything-V2 & Comic-Text-Detector, Cinematic Sets/Balloons)

- **Wave 39 — Smooth Normals, HLSL Dual Quaternion Skinning, Tinted `lilToon` Outlines & FXAA 3.11 (`VrmTypes`, `MeshSculptKernel`, `LtMangaRenderer`, `Stage3DDock`, `DocumentModel`, `ProjectStore`, `Panel3DManager`):**
  - Added seam-welded angle-weighted `smoothNormal` and `vertexAo` computation (`MeshSculptKernel`), opt-in HLSL **Dual Quaternion Skinning** (`enableDualQuatSkinning`, `stage3dDqsCheck`) eliminating bent-joint volume collapse, `lilToon` tinted outlines gated strictly to `WebtoonColor` (`styleMode == 2`) while enforcing pure `#000000` ink (`impureM0 == 0`) in B&W Manga Screentone (`styleMode == 0`), and single-pass HLSL **`PS_Fxaa`** (FXAA 3.11) inside `kPostLtHlslPart2`.
- **Wave 40 — Vendored `jbikker/tinybvh` AVX2 Raytracer & Live 3D Sculpt Mode (`third_party/tinybvh/`, `MeshRaytracerBvh`, `CharacterForgeDialog`):**
  - Vendored `jbikker/tinybvh` (6 headers, zero `.git`) and implemented `src/render3d/MeshRaytracerBvh.h/.cpp` (`buildFromModel`, `intersectRay`, `raycastViewport`, `bakeRaytracedAo`; `#pragma warning(disable: 4702)` for MSVC backend codegen on `tiny_bvh_base.h`).
  - Wired live interactive 3D sculpting (`forgeSculptModeBtn`, cursor ring, Undo/Reset stack, `applyInteractiveSculptDrag()`) directly into `CharacterForgeDialog`.
- **Wave 41 — Character Forge v6.0 Hero Anatomy & Tailoring (`AnimeCharacterBuilder`):**
  - Upgraded sculpted nose/brow/lip contour, S-curved hair locks, seam-welded smooth normals, and `bakeRaytracedAo`; tailored `DetectiveTrenchcoat` with crisp off-white dress shirt material slot `11` (`Anime_Dress_Shirt`), dark navy notched coat lapels (`prims[5]`), crimson knotted tie + triangular knot (`prims[4]`), belt, and metallic buckle (`7` presets, `minVerts=11405`, `detGlb=1622KB`).
- **Wave 42 — Vendored `mypaint/libmypaint` Natural Media + Live `Blend2D` Canvas (`third_party/libmypaint/`, `third_party/libmypaint_config/`, `MyPaintBrushEngine`, `StrokeEngine`, `DocumentModel`, `PageRenderer`, `PageCanvas`, `MainWindow`):**
  - Vendored pure-C `mypaint/libmypaint` (`.git` stripped) with `third_party/libmypaint_config/{config.h,json.h}` and generated `brushsettings-gen.h` & `mypaint-brush-settings-gen.h` (`CMakeLists.txt` exposes `third_party/libmypaint_config` as `PUBLIC`).
  - Fixed `libmypaint` `alpha_eraser` target-alpha semantics (`effA = aSrc * targetAlpha; outA = effA + da * (1 - aSrc); outC = sC * effA + dC * (1 - aSrc)`, `PAINT_MODE=0`, `OPAQUE_LINEARIZE=0.35`).
  - Added 6 MyPaint presets (`mypaint_gpen_ink`, `mypaint_sumie_bristle`, `mypaint_charcoal_sketch`, `mypaint_watercolor_wash`, `mypaint_soft_airbrush`, `mypaint_smudge_blender`, indices `7..12`) batched onto a shared premul buffer in `PageRenderer`, exposed via a 2×3 button grid (`mypaintPresetBtn_0..5`) in the Brushes Dock.
  - Wired live `Blend2D` AVX2 JIT batching (`>= 4` vector strokes) into `PageRenderer`, `PageCanvas::setUseBlend2DCanvas()`, and `View -> Blend2D AVX2 JIT Canvas` (`actionToggleBlend2D`).
- **Wave 43 — Real DirectML GPU ONNX Models (`OnnxAiEngine`, `MangaPageImporter`, `GlbVrmLoader`):**
  - Registered Model #7 `comic_text_detector` (`comic_text_detector.onnx`) — **5/7** models installed locally in `%APPDATA%\MangaStudio\MangaStudio\models\` (never committed): `movenet_singlepose_thunder.onnx`, `manga-colorize-fp16.onnx`, `realesr-general-x4v3.onnx`, `depth_anything_v2_vits.onnx`, and `comic_text_detector.onnx`.
  - Wired real DirectML GPU ORT inference into `estimateBackdropDepth()` (`pixel_values` `[1,3,392,392]` -> `predicted_depth`) and `detectMangaTextAndBalloons()` (`images` `[1,3,640,640]` + `orig_target_sizes` `[1,2]` -> `labels`/`boxes`/`scores` with IoU NMS + CPU connected-component fallback), hooked into `MangaPageImporter::importFromImage()`. (Resolved Windows `<rpcndr.h>` `#define small char` collision via `smallImg`.)
  - Added `GlbVrmLoader::loadFromMemoryFast()` backed by `fastgltf`.
- **Wave 44 — Cinematic Sets, Expressive Balloons, Double-Stroked SFX & Slanted Panels (`StagePropFactory`, `PageRenderer`, `DocumentModel`, `MangaWorldEngine`):**
  - Thinned `rooftop_fence` & `tokyo_rooftop` chain-link wire to `0.0022f` with parapet handrail, water-tower ladder, and skyscraper antenna spires; added `rainy_alley` vending machine drink rows/pickup slot, izakaya lanterns, and wet pavement reflections; added `detective_office` pendant lamp, desk mug/folder tray, and corkboard photo cards with red strings.
  - Added expressive `Burst` (20-spike double ring), `Caption` (double inner hairline), `Cloud` (3 trailing dots), and bold double-stroked SFX; upgraded `makeCrowStudioStarterDocument()` (Panel 1 balloon top-left, Panel 3 balloon shifted to `QRectF(0.695, 0.37, 0.215, 0.108)` clear of hair/eye, slanted Panel 2/3 via `polygonCorners`, NPR v5/v6 + DQS + SSAA + Studio AO) and `MangaWorldEngine::generateAutonomousChapter()` (NPR v5/v6 + DQS, `enableHeadLookAt` on close-ups, slanted action panels on Pages 2/6/7, varied balloon styles).
- **Wave 45 — Tests, Visual Polish & Final v6.0 Release Gate (`main.cpp`):**
  - Added tests **`#354`–`#359`**, updated `#321` (real Depth-Anything dynamic range), `#350` (Mode 2 tinted ink + Mode 0 pure `#000`), `G31` (`!= 7` models), and added `G35`–`G37`.
  - Captured and visually audited **`27_v6_sculpted_anime_dqs_tinted_fxaa.png`**, **`28_v6_libmypaint_blend2d_live_sculpt.png`**, **`29_v6_cinematic_sets_directml_flagship.png`**, plus re-audited **`01_main_window_single.png`** and **`17_character_forge_studio.png`** after 4 polish fixes (tailored dress shirt/lapels, P3 balloon clearance, Showcase `28` smudge swatch layout + locked `"neutral"` before/after sculpt drag, Showcase `29` `tokyo_rooftop` framing + Verified Metrics card).
  - **Verified Final v6.0 Release Gate (`2026-12-26`, `studio-2026-12-26.log`):**
    - `scripts\build-quick.ps1 -Action build`: **`EXIT 0`** (0 errors, 0 first-party `/W4 /permissive-` warnings).
    - `--selftest`: **`363/363 assertions verified` (`EXIT 0`)**:
      - `#307a`: **`VRM0.0 ink=2e82c256fc74a151 comp=7042f6fadc2aaf8a`** (bit-identical)
      - `#316`: `save=100ms, load=31ms, cold5Pages=28ms, cachedVp=2.95ms/frame, hiRes3D=17ms`
      - `#347`: `pages=8 panels=30 cont=0 avgCritic=98/100 pdf=3983KB time=18907ms`
      - `#350`: `diffPx=26068 tintedM2=14442 impureM0=0 OK`
      - `#351`: `b2d=1.67ms qp=18.29ms speedup=10.98x nz=413427 OK`
      - `#352`: `aim=41.1->0.00deg limbErr=0.0000m fwdDiff=0.700 rt=OK`
      - `#353`: `glb=1563KB verts=12142 meshes=1 nodes=60 fg=0.797ms leg=23.298ms speedup=29.2x (1917MB/s) OK`
      - `#354`: `smooth=12938/12938 impureM0=0 tintedM2=20714 dqsDiff=9814 OK`
      - `#355`: `tris=21730 build=9.11ms hitT=2.010 aoOcc=7546 OK`
      - `#356`: `presets=7 minVerts=11405 detGlb=1622KB roundtrip=OK`
      - `#357`: `6/6 presets smudgeRed=760 myb=Custom MyPaint Brush b2dPx=4987 OK`
      - `#358`: `7 models ready=5 depth=[DirectML GPU (Depth-Anything-V2)] ctd=2 regs [DirectML GPU (Comic-Text-Detector)] fast=OK`
      - `#359`: `sets=3608/918/1260 slant=6 cont=0 avgCritic=98.8/100 OK`
    - `--selftest-gui`: **`43/43 assertions verified` (`EXIT 0`)**.
    - `--export-verify-samples out\final_release_verify` + `python scripts\verify_exports.py out\final_release_verify`: **`ALL EXTERNAL CHECKS PASSED` (`EXIT 0`)**.
    - `--capture-showcase out\final_release_showcase`: **`EXIT 0`, 30 PNGs**.

## §72. Crow Studio v6.1 — Deep Audit, Bug-Fix & Hardening Pass (`2026-12-27`)

Comprehensive pre-v7 code review, deep debugging, security/memory hardening, and regression test expansion across the entire C++20 / Qt 6.10.3 / Direct3D 11 / DirectML codebase (**Batches M1–M7**):

- **Batch M1 — Safety, UAFs, Security & Leaks:**
  - `ColorManager.cpp` (RAII `ScopedContext` ordered before `ScopedTransform`s in `softProofToSrgb`).
  - `AssistGateways.h/.cpp` (`std::shared_ptr<SharedState>` eliminating raw `this` / cross-thread `QPointer` captures, fixed solid-black ink layer, idempotency followers, `sanitizeFileToken`, checked `savePng`/`QSaveFile`, provider schemas for gemini/anthropic/flux_bfl, CRLF sanitization).
  - `LocalHttpClient.cpp` (`x-goog-api-key:` redaction, CRLF strip, `SecureZeroMemory`, 32 MB cap, 64 KB buffer reuse, overall deadline, `Content-Length` check, atomic unique `.part.<pid>.<uuid>` + `MoveFileExW`).
  - `WicImageCodec.cpp` (RAII `ScopedComInit`, fixed `IStream` double-AddRef leak, `IsEqualGUID`, `!out.isNull()`), `GlbVrmLoader.cpp` (scoped WIC `ComPtr`s, `<= 16384` dim guard, confined external relative URIs), `CrowPackManager.cpp` (single-pass ZIP parse/verify, schema & digest verification, disallow `.` in `safeId`, canonical path confinement, checked `QSaveFile::commit()`), `ZipWriter.cpp` (bounded chunked `inflateRaw` 256/512 MB caps, CRC-32 & Stored size checks, EOCD comment match, path-traversal guards in both `buildBytes()` and `readEntriesFromFile()` rejecting `..`, `:`, `\`, and leading `/`), `ScreentonePreview.cpp`, `FastGltfBridge.cpp`, `VrmaLoader.cpp` (bounds checks, cycle guard, lowercase core bone fallback, `CUBICSPLINE`, rest subtraction).
- **Batch M2 — Render3D, HLSL, Skinning, Physics & Raytracer:**
  - `VrmTypes.h` (`BodySkin = 4`), `LtMangaRenderer.cpp` (DQS scale + antipodal pivot, `SafeNormalize`, AO radius scaled by `gBackdropParams.w`, `gSampLinearClamp` in `PS_Fxaa`, HRESULT checks, `ensureRenderTargets` resets + cached `rt1StageTex`, `hullLineThickness` under SSAA, skip `bindBonesForDraw` for `skinIndex < 0`, `skinTint` on `BodySkin`, view-space `v4LightDir`, alpha-weighted `downsample2xBox` & Mode 2 tinted outlines, `instanceIdMap` RGBA byte order & point-sample under SSAA; split oversized HLSL raw string literals `kMeshShaderHlsl` and `kPostLtHlslPart1` to stay cleanly under MSVC's 16 KB chunk limit).
  - `AnimeCharacterBuilder.cpp`, `StagePropFactory.cpp`, `GlbVrmLoader.cpp` (fixed `denseFloatStorage` typo, VRM 1.0 `outlineWidthFactor` meters conversion, `FaceSkin` exclusions, glTF node `"matrix"`), `VrmExporter.cpp`, `JoltClothHairSolver.cpp`, `PoseEngine.cpp`, `OzzIkSolver.cpp`, `MeshRaytracerBvh.cpp`, `MeshSculptKernel.cpp`, `VectorLineArtExtractor.cpp`, `FastGltfBridge.cpp`.
- **Batch M3 — Persistence, SQLite & Session:**
  - `ProjectStore.cpp`, `DocumentModel.cpp`, `CrowCharProfile.cpp`, `CrowProjectDb.cpp`, `StudioSession.cpp` (fixed `oldName` scope on layer rename), `Panel3DManager.cpp`.
- **Batch M4 — Drawing, Live Canvas & Typography:**
  - `VectorEraser.cpp`, `StrokeEngine.cpp`, `Blend2DCanvasBridge.cpp`, `MyPaintBrushEngine.cpp`, `JapaneseTextShaper.cpp` (UTF-16 surrogate pairs, `FT_New_Memory_Face` retaining bytes, deduplicated wrapped inline ruby spans), `PageRenderer.cpp` (UTF-16 surrogate pairs in `tokenizeVerticalCells`, nested/orphan `buildScopeEntries`, `clipBaseImg` clearing across runs, `blobsRootPath` fallback), `PageCanvas.h/.cpp`.
- **Batch M5 — Export Pipeline, IO, Worker Thread Safety & Compliance:**
  - `ExportPipeline.cpp` (relative `outputFileName` resolved inside `outputDirectory` with `_001` suffix for multi-page non-PDF — eliminating stray `crow_noir_p` leak in repo root; `ColorMode::Grayscale` check, exact `1000.0 / 25.4` DPI, `MoveFileExW` atomic replace), `PdfPageBoxPatch.h/.cpp` (`/L2R`, `/Size`, `stripDictKey`, indirect `/Kids`), `scripts/verify_exports.py`, `BookPublisher.cpp`, `TiffWriter.cpp`, `PngMetadata.cpp`, `PsdExporter.cpp` (atomic `QSaveFile`, isolated layer render, orphan groups, `minipsd_bytes` `.data`/`.size` fix for `'lsct'` group blend mode, mask flags), `WebtoonExporter.cpp`, `ScreentoneLibrary.h`/`BalloonStyleLibrary.h`/`TextStyleLibrary.h` (`copyStylesFrom`), `ExportWorker.h/.cpp` (thread-safe owned library snapshots), `CompliancePreflight.cpp` (hashes `materials`/`materialAssets`/`aiProvenanceTag`, flags hidden AI layers, `clean_` prefix exemption, signs disclosures & findings).
- **Batch M6 — UI/UX, Shortcuts, Docks, Dialogs & Theme:**
  - `MainWindow.h/.cpp` (fixed `openStoryAction` -> `openProjectFromCrow`, `matImportAction`, `m_addSfxMaterialAction` -> `Ctrl+Alt+S`, single-key shortcuts switched to `Qt::WindowShortcut`, undo coalescing on opacity slider, HTML-escaped `setHtml`, real style name in text style editor), `Stage3DDock.h/.cpp` (HiDPI preview, wheel undo, `QSignalBlocker`s, removed unused `m_sliderDragActive`), `CharacterForgeDialog.h/.cpp` (`m_sculptRev` + `m_baseModelSha`, lazy undo push, reset on DNA blend/preset), `LocalAiDock.cpp` (`PresetCameraDefaults` 1-arg signature fix, disconnect old `m_session`, `savePng()` checks), `ModelManagerDialog.cpp`, `StudioTheme.cpp`, `PanelTemplateDialog.cpp`, `CastDialog.cpp`, `SfxDialog.cpp`, `TextStyleDialog.cpp`, `ReferenceWindow.cpp`, `AnimaticDialog.cpp`, `ReaderPreviewDialog.cpp`, `PanelTemplatePreview.cpp`, `StoryboardWallWidget.h/.cpp`.
- **Batch M7 — AI Stack, Build, Modular Selftest Split & Regression Tests:**
  - `OnnxAiEngine.h/.cpp` (`shutdown()`, `(path, mtime, size)` session cache, removed unused `outInfo`/`outElem`, tensor/NaN guards, `O(WH)` BFS `inpaintRegion`, `16384` cap), `ByokKeyStore.cpp`, `LocalDiffusionBridge.cpp`, `MockAssistBroker.cpp`, `MangaPageImporter.cpp`, `MangaVisualCritic.cpp`, `LocalStoryDirector.cpp`, `KalidoPoseSolver.cpp`, `MangaWorldEngine.cpp` (`attachPropToActor`, `wrappedYawDeltaDeg`, word-boundary regexes, per-`setKey` `SetAxisState` tracking across 1-character cutaways), `scripts/build-quick.ps1`, `CMakeLists.txt` (`CONFIGURE_DEPENDS` on `CROW_ORT_DLLS`, `/bigobj` on selftest TUs, registered `Theme.h` & `ProviderTypes.h`).
  - **Modular Selftest Split (`SelfTestExtra.h`, `SelfTestPart1b.cpp`, `SelfTestExtra.cpp`):** Split giant `main.cpp` (previously >16,000 lines, hitting MSVC `C1060`/`C1002` heap limits) into `main.cpp` (8,575 lines, `#pragma optimize("", off/on)` scoped strictly around `runSelfTest()`/`runSelfTestGui()`), `SelfTestPart1b.cpp` (3,076 lines: `#271`–`#303`), and `SelfTestExtra.cpp` (4,721 lines: `#304`–`#367` + `G38`–`G40`).
  - **Main Harness Hardening & New Tests:** RAII `OnnxShutdownGuard` at entry of `main()`, isolated `ProjectStore(selfTestStoreDir.path())` in `runSelfTest()` (without calling `QStandardPaths::setTestModeEnabled(true)` so real ONNX models stay visible), `feedback_ledger.jsonl` backup/restore in `#336`, strengthened `#337` (all 5 defect categories), `#338` (assert `!QFile::exists("crow_noir_p")`), `#343` (`scoreAfter > scoreBefore && finalReport.passed`), `#359` (`"crow_noir"`), plus **8 new core tests (`#360`–`#367`)** and **3 new GUI tests (`G38`–`G40`)**. Deleted stray `crow_noir_p` from repo root.
- **Verified Final v6.1 Hardening Release Gate (`2026-12-27`, `studio-2026-12-27.log`):**
  - `scripts\build-quick.ps1 -Action build`: **`EXIT 0`** (0 errors, 0 first-party `/W4 /permissive-` warnings across all 84 targets).
  - `--selftest`: **`371/371 assertions verified` (`EXIT 0`)**; `Test-Path crow_noir_p == False`:
    - `#307a`: **`VRM0.0 ink=2e82c256fc74a151 comp=7042f6fadc2aaf8a`** (bit-identical)
    - `#316`: `save=561ms, load=42ms, cold5Pages=37ms, cachedVp=4.35ms/frame, hiRes3D=23ms`
    - `#347`: `pages=8 panels=30 cont=0 avgCritic=98/100 pdf=4021KB time=18077ms`
    - `#350`: `diffPx=27544 tintedM2=14448 impureM0=0 OK`
    - `#351`: `b2d=1.43ms qp=18.16ms speedup=12.73x nz=413427 OK`
    - `#352`: `aim=41.1->0.00deg limbErr=0.0000m fwdDiff=0.700 rt=OK`
    - `#353`: `glb=1564KB verts=12142 meshes=1 nodes=60 fg=0.687ms leg=36.414ms speedup=53.0x (2224MB/s) OK`
    - `#354`: `smooth=12812/12938 impureM0=0 tintedM2=19224 dqsDiff=9937 OK`
    - `#355`: `tris=21770 build=10.40ms hitT=2.010 aoOcc=7502 OK`
    - `#356`: `presets=7 minVerts=11405 detGlb=1623KB roundtrip=OK`
    - `#357`: `6/6 presets smudgeRed=760 myb=Custom MyPaint Brush b2dPx=4987 OK`
    - `#358`: `7 models ready=5 depth=[DirectML GPU (Depth-Anything-V2)] ctd=2 regs [DirectML GPU (Comic-Text-Detector)] fast=OK`
    - `#359`: `sets=3608/918/1260 slant=6 cont=0 avgCritic=98.8/100 OK`
    - `#360`–`#367`: ColorManager soft-proof RAII, PdfPageBoxPatch `/L2R` + relative multi-page `outputFilePathFor`, ZipWriter traversal/CRC + CrowPackManager dotted `packId`, CompliancePreflight tamper/hidden-AI/`clean_`, Spatial180Flip across cutaway + wrapped yaw + generic prop, OnnxAiEngine BFS inpaint + upscale bounds, VrmaLoader truncated/malformed/cyclic GLB guards, PageRenderer nested/orphan groups & `clipBaseImg` clearing — **all PASS**.
  - `--selftest-gui`: **`46/46 assertions verified` (`EXIT 0`)** (`G38` QLineEdit typing vs single-key shortcuts, `G39` Stage3DDock `syncFromSession()` preserves `enableHeadLookAt` & custom `lightYawDeg`, `G40` CharacterForgeDialog sculpt undo reset on preset change).
  - `--export-verify-samples out\final_release_verify` + `python scripts\verify_exports.py out\final_release_verify`: **`ALL EXTERNAL CHECKS PASSED` (`EXIT 0`)**.
  - `--capture-showcase out\final_release_showcase`: **`EXIT 0`, 30 PNGs**; high-res visual audits verified `01_main_window_single.png`, `17_character_forge_studio.png`, `27_v6_sculpted_anime_dqs_tinted_fxaa.png`, `28_v6_libmypaint_blend2d_live_sculpt.png`, and `29_v6_cinematic_sets_directml_flagship.png` with zero regressions.

## §73. Crow Studio v7.0 — Audit Review Fixes, External `.glb` Props & Inspector, Full 133-pt DWPose + Sidecar UI, Importer 2.0 OCR/Bubble-Cleaning & 7/7 ONNX (`2026-12-27`)

Following the post-`7122194` audit of the user's v6.2 changes (`dw-ll_ucoco_384.onnx` 6/7 models installed, `PoseSidecar`, Gradio 6 Hunyuan3D/TRELLIS prop gateway, legacy brush presets, and `#368`–`#374`), Crow Studio v7.0 resolved all identified bugs/gaps and landed high-impact production upgrades (**Waves 46–49**):

- **Wave 46 — External `.glb` Props, Gradio Gateway Fixes, Prop Inspector & Full 133-pt DWPose + Sidecar UI:**
  - `Panel3DManager.h/.cpp`: Added `resolvePropModelUri()` (handling `builtin://`, `set/`, `file://`, portable `blobs/...`, and absolute/relative `.glb`/`.gltf`/`.vrm` paths without wrapping them in `builtin://prop/`) and `recommendedPropScaleForModel()`, and updated `toRenderInstances()` to skip missing external `.glb` paths gracefully instead of spawning a mannequin fallback.
  - `AssistGateways.h/.cpp`: Added `resolveGradioDownloadUrl()` (fixing Windows drive/UNC `FileData.path` encoding into `/gradio_api/file=...`), guarded empty `blobsRoot`, removed multi-MB `glbBase64` bloat from `offeredRevision.summary` (storing compact `savedGlbPath`, `relativeBlobPath`, `glbSha256`, `glbByteSize`, `autoStage`, `socketBone`, `prompt`).
  - `MainWindow.cpp`: Replaced the prompt-only `Generate 3D Prop` inputs with a full modal dialog (provider, endpoint, prompt, reference image browser + active-panel snapshot capture, socket selector, auto-stage checkbox) and wired `assistJobRevisionOffered` to auto-stage the generated `.glb` into the active 3D panel using portable `blobs/` keys and accept the `AssistJob`.
  - `Stage3DDock.h/.cpp`: Added **`Import .glb Prop...`** (content-addressed copy to `blobs/ext_prop_<sha>.glb` + auto-scale) and an interactive **Staged Props Inspector** (`stage3dStagedPropsCombo`, `Remove`, `Socket`, `Scale`, `Pos X/Y/Z`, `Prop Yaw`).
  - `OnnxAiEngine.cpp`, `KalidoPoseSolver.h/.cpp`, `StudioSession.h/.cpp`, `LocalAiDock.h/.cpp`, `scripts/pose_sidecar.py`: Unlocked DWPose COCO-WholeBody face landmarks `23..90` (verified 1:1 with iBUG/dlib-68), added `drawWholeBodyOverlay()` (21-pt left/right hand skeletons + 68-pt eyes/brows/mouth), forwarded detected expressions into `applyActivePanelBoneRotations()`, added **External 3D Pose Sidecar** UI (`aiPoseSidecarScriptEdit`, `aiRunPoseSidecarBtn`), and safely quoted `{image}`/`{out}` paths in `scripts/pose_sidecar.py`.
- **Wave 47 — Reverse-Studio Manga Page Importer 2.0 (Bubble Cleaning, Orientation Detection & Local OCR):**
  - Created `src/ai/MangaOcrEngine.h/.cpp` + `scripts/manga_ocr_sidecar.py`: Tier 1 local Ollama Vision LLM detection/transcription, Tier 2 Python OCR sidecar (`manga-ocr` or safely-quoted `CROW_OCR_BACKEND_CMD`), Tier 3 clean offline fallback.
  - Upgraded `src/ai/MangaPageImporter.h/.cpp`: Added `MangaImportOptions` (`runLocalOcr = false` on legacy 3-arg overload for fast deterministic `#371`, `true` in UI/session), complementary BFS enclosed-white bubble pass after RT-DETR (so rectangular narration boxes missed by `comic_text_detector.onnx` are never dropped), aspect + ink-projection orientation & narration-box style detection, border-preserving connected-component interior text erasure (`cleanBalloonInteriorOnInk`), and per-balloon OCR population.
- **Wave 48 — Complete 7/7 ONNX (`anime2sketch.onnx`) + Multi-Conditioning Diffusion Controls:**
  - `OnnxAiEngine.cpp`: Wired real DirectML/CPU ONNX inference for `anime2sketch.onnx` inside `convertPhotoToMangaBackdrop()` (falling back cleanly to DoG+Sobel+Halftone when weights are absent).
  - `LocalDiffusionBridge.cpp`, `LocalAiDock.h/.cpp`: Added negative prompt to `sd.cpp`, ComfyUI `ControlNetLoader` + `ControlNetApply` graph splicing when conditioning maps are present, and `LocalAiDock` Diffusion Finish Settings (`aiSdPromptEdit`, `aiSdStyleCombo`, `aiSdStrengthSpin`, `aiSdCondition3dCheck`).
- **Wave 49 — Dedicated `SelfTestV7` (`#375`–`#380`, `G41`–`G43`) & Final Release Gate (`2026-12-27`, `studio-2026-12-27.log`):**
  - `scripts\build-quick.ps1 -Action build`: **`EXIT 0`** (0 errors, 0 first-party `/W4 /permissive-` warnings).
  - `--selftest`: **`383/383 assertions verified` (`EXIT 0`)**:
    - `#307a`: **`VRM0.0 ink=2e82c256fc74a151 comp=7042f6fadc2aaf8a`** (bit-identical)
    - `#372`: `provider=DirectML GPU (DWPose) hands=0`
    - `#375`: **`face=happy/surprised overlayDiff=1020 live=[DirectML GPU (DWPose) hands=0 face=1]`** (live RTX 4070 DirectML face detection confirmed!)
    - `#376`: External `.glb` `StagePropItem` floor + `rightHand` socket loading, D3D11 rendering & `.crow` round-trip **PASS**
    - `#377`: Windows Gradio `FileData.path` URL encoding + `pose_sidecar.py` paths-with-spaces quoting **PASS**
    - `#378`: Importer 2.0 complementary RT-DETR + BFS narration box, orientation V/H detection & border-preserving bubble cleaning **PASS**
    - `#379`: `MangaOcrEngine` JSON contract + Python sidecar OCR round-trip **PASS**
    - `#380`: `convertPhotoToMangaBackdrop` pure B&W + `LocalDiffusionBridge` 6-pass conditioning request **PASS**
  - `--selftest-gui`: **`49/49 assertions verified` (`EXIT 0`)** (`G41` prop inspector, `G42` PoseSidecar UI, `G43` SD Finish controls).
  - `--export-verify-samples out\verify_v7` + `python scripts\verify_exports.py out\verify_v7`: **`ALL EXTERNAL CHECKS PASSED` (`EXIT 0`)**.
  - `--capture-showcase out\showcase_v7`: **`EXIT 0`, 30 PNGs**; visually audited `01_main_window_single.png`, `05_3d_prop_stage.png`, `09_photo_to_3d_pose_vrm.png`, and `29_v6_cinematic_sets_directml_flagship.png`. (Minor layout note: `"Remove"` button in `Stage3DDock`'s `3D Props` row sits close to the right edge at default dock width.)





## §74. Crow Studio v7.1 — Architecture Modularization, Concurrency Safety, Non-Blocking AI UI & Studio Polish (`2026-12-28`)

Maintenance, architectural hardening, concurrency/UI-responsiveness fixes, layout polish, placeholder elimination, and documentation alignment across the live v7.0 codebase:

- **Modularization & Build Deduplication (`src/app/CliCommands.h`, `SelfTestCore.cpp`, `SelfTestGui.cpp`, `ShowcaseCapture.cpp`, `CliAuditCommands.cpp`, `main.cpp`, `CMakeLists.txt`):**
  - Split monolithic `src/app/main.cpp` (8,591 lines / 448.5 KB) into lean `main.cpp` (235 lines), `SelfTestCore.cpp` (3,904 lines), `SelfTestGui.cpp` (1,826 lines), `ShowcaseCapture.cpp` (2,357 lines), and `CliAuditCommands.cpp` (751 lines) behind `CliCommands.h`.
  - Deduplicated `CMakeLists.txt` via a single `CROW_STUDIO_SOURCES` list (849 -> 655 lines) reused across `qt_add_executable()` and `source_group()`, and moved `/bigobj` strictly onto the test/showcase TUs.
  - Fixed a relative-path double-nesting bug in `runExportVerifySamples()` (`CliAuditCommands.cpp`) by resolving `absOut = QDir(outDir).absolutePath()` and passing bare filenames.
- **Concurrency Safety & Non-Blocking AI UI (`ModelManagerDialog`, `LocalAiDock`, `StudioSession`, `Stage3DDock`):**
  - Replaced cross-thread `QPointer` UAF on detached `std::thread` in `ModelManagerDialog::handleDownloadAll()` with mutex-guarded `std::shared_ptr<SharedState>` + `QMetaObject::invokeMethod(..., Qt::QueuedConnection)`, and moved Ollama/Diffusion probes off the UI thread with monotonic `probeSeq` while keeping the 7-row ONNX table synchronous.
  - Added mutex-guarded `std::shared_ptr<AsyncState>` in `LocalAiDock`, converted `refreshRuntimeStatus()`, `handleDownloadModels()`, `handleRunPoseSidecar()` (with RAII temp-file cleanup of `crow_sidecar_in_*.png`), `handleSdFinishPanel()`, and `handleImportMangaPage()` to non-blocking background workers, extracted `StudioSession::commitImportedMangaPage()`, switched photo/page import loaders to `WicImageCodec::loadFromFile()` with `QImage` fallback (`.webp` support), replaced the `Qt::UniqueConnection` lambda in `LocalAiDock::setContext()` with `handleSessionSelectionChanged()` (eliminating all runtime Qt connect warnings), and added `loadScriptAndProposeBeats()`.
  - Updated `Stage3DDock::handleImportGlbProp()` to copy only self-contained `.glb` files (preserving `.gltf` absolute paths so external `.bin`/texture URIs remain intact) using atomic `QSaveFile`.
- **Dock Layout Polish & Placeholder Elimination (`Stage3DDock`, `LocalAiDock`, `CharacterForgeDialog`, `MainWindow`):**
  - Fixed `Stage3DDock` right-edge clipping at default `1600×960` dock width (full-width prop combo, 2-button `Stage Built-In` / `Import .glb...` row, shrinking staged combo + `Maximum` `Remove` button, compact `NoButtons` `Scale`/`Pos X/Y/Z` spinboxes) and removed duplicate `#include <QSignalBlocker>`.
  - Split `LocalAiDock`'s 4-button status strip into two 2-button rows and escaped literal `&` -> `&&` across `Stage3DDock`, `LocalAiDock`, and `CharacterForgeDialog` groupbox/button/tab titles.
  - Replaced the last two placeholder menu dialogs in `MainWindow`: `Edit -> Preferences...` now opens live `studioPreferencesDialog` (Blend2D AVX2 JIT toggle, CMYK soft-proof, gamut warning, reading direction, opt-in feedback ledger, project/logs/models folder openers, Local AI Model Hub), and `Assist -> Parse Story Scene` extracts active page text directly into `LocalAiDock::loadScriptAndProposeBeats()`.
- **Tests & Documentation (`SelfTestV7.cpp`, `README.md`, `DEVELOPMENT.md`, `FINAL_REPORT.md`):**
  - Added `#381` (`commitImportedMangaPage()` undo/redo + `WicImageCodec::loadFromFile()` round-trip), `G44` (5× rapid create/refresh/destroy lifecycle stress on `ModelManagerDialog` & `LocalAiDock`), and `G45` (zero `Stage3DDock` prop button clipping at `1600×960`, real `studioPreferencesDialog` with zero `"coming soon"` text, and live `loadScriptAndProposeBeats()`).
- **Verified Final v7.1 Release Gate (`2026-12-28`, `studio-2026-12-28.log`):**
  - `scripts\build-quick.ps1 -Action build`: **`EXIT 0`** (0 errors, 0 first-party `/W4 /permissive-` warnings).
  - `--selftest`: **`384/384 assertions verified` (`EXIT 0`)**:
    - `#307a`: **`VRM0.0 ink=2e82c256fc74a151 comp=7042f6fadc2aaf8a`** (bit-identical)
    - `#316`: `save=170ms, load=55ms, cold5Pages=44ms, cachedVp=5.55ms/frame, hiRes3D=28ms OK`
    - `#347`: `pages=8 panels=30 cont=0 avgCritic=98/100 pdf=4021KB time=18770ms OK`
    - `#350`–`#359`: NPR/DQS/FXAA/Blend2D (`10.16x`)/ozz IK (`0.00deg`)/fastgltf (`40.8x`, `1182MB/s`)/tinybvh (`11.66ms`)/DirectML 6/7 ready/8-page issue (`98.8/100`) — all **PASS**
    - `#375`: `face=happy/surprised overlayDiff=1020 live=[DirectML GPU (DWPose) hands=0 face=1]`
    - `#381`: `pages=2->3 undo=2 redo=3 OK`
  - `--selftest-gui`: **`51/51 assertions verified` (`EXIT 0`)** (`G44`, `G45` **PASS**; zero `Qt::UniqueConnection` warnings).
  - `--export-verify-samples out\verify_v71` + `python scripts\verify_exports.py out\verify_v71`: **`ALL EXTERNAL CHECKS PASSED` (`EXIT 0`)**.
  - `--capture-showcase out\showcase_v71`: **`EXIT 0`, 30 PNGs**; `01_main_window_single.png` visually audited clean (zero `Stage3DDock` clipping, zero mnemonic underline).

---

## §75. Crow Studio v7.2 — Gesture Delta-Undo Fix, O(1-Page) Undo Expansion, StudioSession Split, Full Async AI Studio, Fast Loopback Probes & Idle Timer Fix (2026-12-28)

Deep maintenance, responsiveness, and architecture hardening pass covering undo correctness, domain modularization, UI-thread responsiveness across ONNX/HTTP paths, idle timer elimination, and showcase capture determinism:

- **Gesture Delta-Undo Overwrite Fix & O(1-Page) Expansion (`StudioSession.h/.cpp`):**
  - Added `upgradeLastDeltaSnapshotToFull()` private helper and fixed the gesture overwrite bug in `pushUndoSnapshot()` and `pushPageDeltaUndo(int pageIndex)`: pure same-page delta gestures now remain O(1-page) and preserve the pre-gesture `deltaPage`, while cross-type upgrades preserve `old.deltaPage` and selection indices inside the upgraded full snapshot.
  - Deduplicated `#include`s (`Panel3DManager.h`, `PoseEngine.h`, `QDir`).
  - Converted 24 pure active-page mutations from full-document `mutateWithUndo` to `mutateActivePageWithDeltaUndo`: `setLayerVisibility`, `setLayerOpacity`, `setLayerBlendMode`, `setLayerLocked`, `moveLayer`, `setLayerClipped`, `setLayerLockTransparency`, `assignLayerToGroup`, `setLayerGroupVisibility`, `setLayerGroupOpacity`, `paintLayerMaskStroke`, `resizeSelectedPanelTo`, `resizeSelectedBalloonTo`, `resizeSelectedObjectTo`, `moveSelectedBalloonTailTo`, `moveSelectedObjectBy`, `moveSelectedBalloonBy`, `adjustStrokeWidth`, `simplifyStroke` (when `pageIndex == m_activePageIndex`), `setActiveObjectDepth`, `setActiveObjectRotation`, `setActiveObjectScale`, `setActiveObjectOpacity`, and `setActivePanelCompositionHint`.
- **3-Way `StudioSession` Domain Split (`CMakeLists.txt`):**
  - Split monolithic `StudioSession.cpp` (6,463 lines) into `StudioSession.cpp` (4,607 lines), `StudioSessionCastAssist.cpp` (934 lines; `attachCastLibrary`..`onGatewayCreditsRefunded`), and `StudioSession3DWorld.cpp` (971 lines; `readingDirection`..EOF) with minimal headers and zero anonymous-namespace leakage.
  - Registered both new TUs in `CROW_STUDIO_SOURCES` (`CMakeLists.txt`: 658 lines, also linking `ws2_32` on `WIN32`).
- **Full Async AI Studio, Fast Loopback Probes & Idle Timer Fix (`LocalAiDock`, `LocalHttpClient`, `PageCanvas`, `ShowcaseCapture`):**
  - Moved the remaining 7 blocking DirectML ONNX handlers in `LocalAiDock` off the UI thread via mutex-guarded `std::shared_ptr<AsyncState>` + `QMetaObject::invokeMethod(..., Qt::QueuedConnection)` (disabling/re-enabling trigger buttons during execution): `runPosePipeline`, `handleColorizePanel`, `handleUpscalePanel`, `handleEstimateDepth`, `handleSmartCutout`, `handleCleanupInpaint`, and `handlePhotoToBackdrop`. Promoted `m_loadPosePhotoBtn`/`m_panelPoseBtn` and exposed `isRuntimeProbePending()`.
  - Fixed Windows TCP loopback SYN-retransmit stalls (~2,014–2,033 ms per closed port even with `timeout=200ms` and `WINHTTP_OPTION_CONNECT_RETRIES=0`) in `LocalHttpClient.cpp` by adding a non-blocking Winsock `WSAPoll` preflight (`isLoopbackPortReachable`, `50–120 ms` budget) for loopback requests with `timeoutMs <= 2000` plus `WINHTTP_OPTION_CONNECT_RETRIES=0`. Linked `ws2_32` in `CMakeLists.txt`. This cut 3-port AI runtime probing from ~6,100 ms down to `400 ms` and dramatically sped up offline tests (`#314`: `4,181 -> 413 ms`, `#315`: `8,022 -> 487 ms`, `#347`: `20,698 -> 5,465 ms`, `#359`: `20.8 -> 3.55 s`).
  - Made `PageCanvas`'s 120 ms marching-ants `QTimer` (`m_antsTimer`) demand-driven via `syncMarchingAntsTimer()` and exposed `isMarchingAntsTimerActive()` — zero timer wakeups when no selection exists.
  - Added bounded `isRuntimeProbePending()` wait (up to 1,500 ms) in `ShowcaseCapture.cpp` before grabbing Panel 4 (`AI Studio Dock`) of `16_elite_dialogs_showcase.png`.
- **Tests & Docs (`SelfTestV7.cpp`, `README.md`, `DEVELOPMENT.md`, `FINAL_REPORT.md`):**
  - Added **`#382`**: 100-page 20-frame delta gesture integrity (`deltaUndoEntryCount() == 1`, restores `10.0°` not `15.0°`), cross-type gesture upgrade (delta + `addPage()` undone atomically), and expanded delta-undo SHA-256 undo/redo parity across 5 representative mutations.
  - Added **`G46`**: `PageCanvas` demand-driven timer (idle off → selection on → cleared off) + `LocalAiDock::isRuntimeProbePending()` resolution timing.
- **Verified Final v7.2 Release Gate (`2026-12-28`, `studio-2026-12-28.log`):**
  - `scripts\build-quick.ps1 -Action build`: **`EXIT 0`** (0 errors, 0 first-party `/W4 /permissive-` warnings).
  - `--selftest`: **`385/385 assertions verified` (`EXIT 0`)**:
    - `#307a`: **`VRM0.0 ink=2e82c256fc74a151 comp=7042f6fadc2aaf8a`** (bit-identical)
    - `#316`: `pages=100 (100 3D panels), save=391ms, load=115ms, cold5Pages=49ms, cachedVp=5.85ms/frame, hiRes3D=27ms OK`
    - `#347`: `pages=8 panels=30 cont=0 avgCritic=98/100 pdf=4021KB time=5465ms OK`
    - `#350`–`#359`: NPR/DQS/FXAA/Blend2D (`11.68x`)/ozz IK (`0.00deg`)/fastgltf (`44.3x`, `1014MB/s`)/tinybvh (`15.69ms`)/DirectML 6/7 ready/8-page issue (`98.8/100`, `3.55s`) — all **PASS**
    - `#375`: `face=happy/surprised overlayDiff=1020 live=[DirectML GPU (DWPose) hands=0 face=1]`
    - `#381`: `pages=2->3 undo=2 redo=3 OK`
    - `#382`: `gesture=1(10deg) upgrade=OK expanded=5/5 SHA256=OK`
  - `--selftest-gui`: **`52/52 assertions verified` (`EXIT 0`)** (`G46`: `idleOff=1 activeOn=1 clearedOff=1 probeMs=400 OK`; GUI thread `49588`: `0` `unique connections require`, `0` `[WARN]`, `0` `[ERROR]`).
  - `--export-verify-samples out\verify_v72` + `python scripts\verify_exports.py out\verify_v72`: **`ALL EXTERNAL CHECKS PASSED` (`EXIT 0`)**.
  - `--capture-showcase out\showcase_v72`: **`EXIT 0`, 30 PNGs**; `16_elite_dialogs_showcase.png` visually audited clean — Panel 4 displays `Story: Clause Director · Diffusion: ONNX Built-In` (zero `"Probing..."`).

---

## §76. Crow Studio v8.0 — Free-Angle Panel Knife, Aspect-Corrected Symmetry Ruler, Native GIF89a/MP4 Animatic 2.0, Command Palette & Shortcuts Editor, Storyboard 2.0 & MainWindow Modularization (2026-12-28)

Major feature & workstation architecture milestone introducing pro-grade interactive authoring tools, native animated export, shell ergonomics, Storyboard 2.0, and 3-way `MainWindow` modularization with MSVC `C1060` heap hardening:

- **Pillar 1 — Free-Angle Panel Knife (`StudioTool::PanelKnife`, `K`):**
  - Added `StudioTool::PanelKnife` (`DocumentModel.h`), 2× vector glyph (`StudioIcons.h/.cpp`), and `deletePage(int)` / `deleteActivePage()` / `knifeSplitPanelsAlongLine(p0, p1, gutterNorm=0.016)` (`StudioSession.h/.cpp`) using aspect-corrected Sutherland-Hodgman polygon clipping, uniform physical gutter spacing, exact edge-crossing intersection interval `[hitMinProj, hitMaxProj]` for finite-segment vs polygon tests, balloon/object/stroke partitioning, fresh UUIDs, cleared baked cache on child B, and O(1-page) delta-undo (removed `m_document.history.append(...)` for exact full-doc SHA-256 undo/redo parity).
  - Wired `DragTarget::PanelKnifeDraft`, Shift 15° angle snap, crimson-gold gutter preview band + dashed cut line, and `Qt::CrossCursor` in `PageCanvas.h/.cpp`. Handled `StudioTool::PanelKnife` **before** the `panelIndex < 0` early return in `mousePressEvent` so slashes can begin in page margins outside panels (fixing `G49`).
- **Pillar 2 — Interactive 5-Mode Symmetry Ruler:**
  - Added `SymmetryRulerConfig` (`enabled`, `mode` 1–5: Vertical / Horizontal / Quad / Radial6 / Radial8, `center`, `axisAngleDeg`) on `PageNode` with JSON round-trip (`DocumentModel.h`, `ProjectStore.cpp`).
  - Added `activePageSymmetryRuler()`, `setActivePageSymmetryRuler()`, `toggleSymmetryRuler(int)`, and static `buildSymmetryStrokes(...)` with aspect-corrected physical circularity (`StudioSession.h/.cpp`). Updated `endStroke()` to commit primary + mirrored strokes in **one** O(1-page) delta-undo step (removed `m_document.history.append(...)` to preserve `#274` undo parity).
  - Wired draggable diamond handle `DragTarget::SymmetryCenter`, violet dashed axes, and live mirrored stroke preview (`PageCanvas.h/.cpp`), plus `View -> Symmetry Ruler` submenu (`MainWindow`).
- **Pillar 3 — Pure-C++ Animated GIF89a & FFmpeg MP4 Animatic Timeline 2.0:**
  - Added `src/app/io/GifEncoder.h/.cpp` (`300` lines): fixed 256-color manga palette (6×6×6 RGB + 40-level grayscale), 4×4 Bayer dithering, Netscape 2.0 loop, variable-width LZW, atomic `QSaveFile`.
  - Upgraded `src/app/AnimaticDialog.h/.cpp`: `exportAnimatedGif()`, `exportMp4ViaFfmpeg()`, per-clip `Zoom Start`/`Zoom End`, `Smooth Ease In/Out`, `Move Up`/`Move Down`, `FPS` (`8`/`12`/`15`/`24`), `Resolution` (`640x360`/`960x540`/`1280x720`), `animaticExportGifBtn`, and `animaticExportMp4Btn`.
- **Pillar 4 — Command Palette (`Ctrl+K`), Keyboard Shortcuts Editor, Workspace Presets, Recent MRU & Dead Action Fix:**
  - Added `src/app/CommandPaletteDialog.h/.cpp` (`245` lines, fuzzy menu indexer + keyboard navigation) and `src/app/ShortcutEditorDialog.h/.cpp` (`155` lines, searchable `ShortcutManager` UI with conflict highlighting & reset).
  - Wired `ShortcutManager m_shortcutManager`, `Window -> Command Palette...` (`Ctrl+K`, `actionCommandPalette`), `Edit -> Keyboard Shortcuts...` (`actionKeyboardShortcuts`), `Window -> Workspace Presets` (`full`/`inking`/`staging3d`/`storyboard`), `File -> Open Recent` (`QSettings("CrowStudio", "MangaStudio")`, up to 8 paths), left-rail `Panel Knife` (`K`, `toolPanelKnifeAction`), and wired `Materials -> Generate Missing Asset` (`actionGenerateMissingAsset`) to `localPropAction->trigger()`.
- **Pillar 5 — `StoryboardWallWidget` 2.0 (`443` lines):**
  - Added SHA-1 content-hash `QPixmap` thumbnail caching (`cachedThumbnailCount()`, `lastCacheHits()`), drag-and-drop page card reordering (`application/x-crow-page-index`) + double-click open, `Delete Page` button (`storyboardDeletePageBtn`), and live chapter stats label (`storyboardStatsLabel`).
- **Pillar 6 — 3-Way `MainWindow.cpp` Modularization & MSVC `C1060` Hardening:**
  - Split `MainWindow.cpp` (`5,616` lines) into `MainWindow.cpp` (`2,704` lines), `MainWindowDocks.cpp` (`2,019` lines), and `MainWindowLibraries.cpp` (`1,110` lines).
  - Added `[int]$Jobs = 4` (`--parallel $Jobs`) to `scripts/build-quick.ps1`; wrapped `#pragma optimize("", off/on)` around `SelfTestPart1b.cpp`, `SelfTestExtra.cpp`, and `ShowcaseCapture.cpp`; split `runSelfTestPart1b()` into `_A`/`_B`/`_C` (flattened 9-level `#303` `QJsonObject` literal, hoisted `mkTestLayer`/`mkTestStroke`); split `runCaptureShowcase()` into `captureShowcasePart2`/`Part3`; registered all new TUs in `CMakeLists.txt`.
- **Pillar 7 — `SelfTestV8` (`src/app/SelfTestV8.h/.cpp`, `511` lines):**
  - Headless `#383`–`#387`: diagonal PanelKnife recursive split + partitioning + delta-undo SHA-256 (`#383`), 5-mode SymmetryRuler physical circularity + single undo + JSON (`#384`), pure-C++ GIF89a export & `QImageReader` decode (`#385`), CommandPalette fuzzy ranking (`#386`, headless-safe), and multi-panel swipe uniform physical gutter (`#387`).
  - GUI `G47`–`G50`: CommandPalette indexing (`124` actions) + `actionGenerateMissingAsset` wired (`G47`), 4 Workspace Presets + `ShortcutManager`/`ShortcutEditorDialog` (`77` rows) + MRU (`G48`), live `PageCanvas` mouse drags for `PanelKnife` (starting in page margin!) & Radial6 SymmetryRuler (`G49`), and Storyboard 2.0 SHA-1 cache & reorder (`G50`).
- **Verified Final v8.0 Release Gate (`2026-12-28`, `studio-2026-12-28.log`):**
  - `scripts\build-quick.ps1 -Action build -Jobs 2`: **`EXIT 0`** (0 errors, 0 first-party `/W4 /permissive-` warnings).
  - `--selftest` (thread `32192`): **`390/390 assertions verified` (`EXIT 0`, `0` `[WARN]`/`[ERROR]`)**:
    - `#307a`: **`VRM0.0 ink=2e82c256fc74a151 comp=7042f6fadc2aaf8a`** (bit-identical)
    - `#316`: `pages=100 (100 3D panels), save=125ms, load=29ms, cold5Pages=30ms, cachedVp=3.30ms/frame, hiRes3D=19ms OK`
    - `#347`: `pages=8 panels=30 cont=0 avgCritic=98/100 pdf=4021KB time=3312ms OK`
    - `#351`: `Blend2D 0.21.3 · x86_64 AVX2 JIT (16T) | b2d=1.78ms qp=17.61ms speedup=9.88x nz=413427 OK`
    - `#353`: `fastgltf SIMD | fg=0.682ms leg=36.581ms speedup=53.6x (2240MB/s) OK`
    - `#355`: `tinybvh Raytracer | tris=21770 build=9.59ms hitT=2.010 aoOcc=7502 OK`
    - `#359`: `sets=3608/918/1260 slant=6 cont=0 avgCritic=98.8/100 OK`
    - `#375`: `face=happy/surprised overlayDiff=1020 live=[DirectML GPU (DWPose) hands=0 face=1]`
    - `#381`: `pages=2->3 undo=2 redo=3 OK`
    - `#382`: `gesture=1(10deg) upgrade=OK expanded=5/5 SHA256=OK`
    - `#383`: `diag 1->2->3 poly=OK part=OK deltaUndo=1 SHA256=OK`
    - `#384`: `5/5 modes radialCirc=OK commit=1+5 undo=1 json=OK`
    - `#385`: `GIF89a 9469B frames=4 decoded=4 size=320x180 OK`
    - `#386`: `fuzzy=779>92>-1 OK`
    - `#387`: `swipe 2->4 hG=0.0200 vG=0.0200 OK`
  - `--selftest-gui` (thread `48316`): **`56/56 assertions verified` (`EXIT 0`, `0` `[WARN]`/`[ERROR]`)**:
    - `G46`: `idleOff=1 activeOn=1 clearedOff=1 probeMs=393 OK`
    - `G47`: `indexed=124 cfTop=1 ssTop=1 genAsset=wired OK`
    - `G48`: `4 presets scRows=77 mru=OK`
    - `G49`: `knife=1->2 radial6=6 undo=0 OK`
    - `G50`: `cached=4 hits=4 reorder=OK`
  - `--export-verify-samples out\verify_v80` + `python scripts\verify_exports.py out\verify_v80`: **`ALL EXTERNAL CHECKS PASSED` (`EXIT 0`)**.
  - `--capture-showcase out\showcase_v80`: **`EXIT 0`, 30 PNGs**; `01_main_window_single.png`, `03_main_window_storyboard.png`, and `16_elite_dialogs_showcase.png` visually audited clean (left-rail Panel Knife icon, Storyboard 2.0 live stats + `Delete Page`, Animatic Timeline 2.0 GIF/MP4/ease/zoom/FPS/res controls, and AI Studio Dock `ONNX: 6/7` / `Story: Clause Director · Diffusion: ONNX Built-In` with zero clipping or overlap).

---

## §77. Crow Studio v9.0 — Direct On-Canvas Balloon Lettering, Slanted Polygon Vertex Editing & Tachikiri Bleed, Chapter Script Editor, Universal CBZ Exporter, Canvas Transform HUD & Monolith Splits (2026-12-28)

High-leverage daily-driver manga workflow release paired with structural modularization across `StudioSession` and `SelfTestExtra`:

- **Pillar 1 — Direct On-Canvas Inline Balloon Lettering (`PageCanvas.h/.cpp`):**
  - Double-click on any speech balloon (`Select` or `Text` tool) or click with `StudioTool::Text` opens an inline `QPlainTextEdit` (`inlineBalloonEditor`) clamped over the balloon rect; `Ctrl+Enter` / focus-out commits as one undoable `updateSelectedText()` edit, `Esc` cancels, and session/page switches cancel cleanly.
- **Pillar 2 — Interactive Slanted Polygon Vertex Editing, Borderless (`Tachikiri`) & Full-Bleed:**
  - Added `PanelNode::borderless` (`false`) and `PanelNode::borderWidthScale` (`1.0`, clamped `0.25..4.0`) with minimal conditional JSON serialization (`DocumentModel.h`, `ProjectStore.cpp`).
  - Updated `PageRenderer.cpp`: scales border stroke by `borderWidthScale`; when `borderless == true`, exports draw **zero** border pixels while editor view draws a crisp dashed guide outline.
  - Added `convertActivePanelToPolygon()`, `moveActivePanelPolygonCorner()`, `setActivePanelBorderless()`, `setActivePanelBorderWidthScale()`, and `toggleActivePanelFullBleed()` (`StudioSessionDrawing.cpp`, all O(1-page) delta-undo).
  - Wired `DragTarget::PanelCorner` draggable cyan-gold diamond handles on polygonal panels in `PageCanvas.h/.cpp`, plus `Convert Panel to Slanted Polygon`, `Toggle Panel Borderless (Tachikiri)`, and `Toggle Panel Full-Bleed` in `&Page` (`MainWindow.cpp`).
- **Pillar 3 — Chapter Script & Lettering Editor (`ScriptEditorDialog.h/.cpp`, `480` lines):**
  - Added `StudioSession::ScriptBalloonEdit` + `applyChapterScriptEdits()` (single undoable batch transaction; resolves by `(pageIndex, panelIndex, balloonIndex)` first with optional `balloonId` fallback because `renumberBalloons()` reuses `balloon-1` across panels/pages — caught by `#389`).
  - Built filterable 6-column table UI (`Page`/`Panel`/`Style`/`Vert`/`Dialogue`/`Chars`), live stats, `Jump to Canvas`, active-page vertical/horizontal batch buttons, and headless-safe `.txt`/`.json` import/export wired to `Edit -> Chapter Script && Lettering Editor...` (`Ctrl+Alt+L`).
- **Pillar 4 — Universal `.cbz` Comic Archive Exporter (`BookPublisher.h/.cpp`):**
  - Added `BookPublisher::exportCbz()` bundling `001.png`..`NNN.png`, standards-compliant `ComicInfo.xml` (RTL `YesAndRightToLeft` / LTR `No` / Webtoon `Yes`, `FrontCover`, `PageCount`, `Notes` with `cert.certificateSha256`), and `CLEAN_ROOM_PROVENANCE.json`, wired to `&File -> Export CBZ Comic Archive (.cbz)...` (`actionExportCbz`).
- **Pillar 5 — Canvas Transform HUD, Shortcut De-Conflict & Ink/Paper Swap:**
  - Updated `ShortcutManager.cpp` defaults `RotateCanvasLeft`/`RotateCanvasRight` to `Alt+Left`/`Alt+Right` (removing `[` / `]` brush-size conflict; `ShortcutAction::Count` unchanged at `77`).
  - Added `&View -> Canvas Transform` submenu (`Flip H`/`Flip V`/`Rotate ±15°`/`Reset`), clickable status bar `View: 0°` pill (`statusCanvasTransformBtn`, amber highlight when transformed), and Brushes dock `Swap Ink / Paper (Shift+X)` + `Custom Color...` (`MainWindow.h/.cpp`, `MainWindowDocks.cpp`).
- **Pillar 6 — Structural Splits & `SelfTestV9` (`435` lines):**
  - Split `StudioSession.cpp` (`5,004` → `3,511` lines + `StudioSessionDrawing.cpp` `1,739` lines) and `SelfTestExtra.cpp` (`5,079` → `3,211` lines + `SelfTestExtraPart2.cpp` `2,039` lines); registered all new TUs in `CMakeLists.txt` (`/bigobj` on `SelfTestExtraPart2.cpp`).
  - Added headless `#388`–`#391` and GUI `G51`–`G54` in `src/app/SelfTestV9.h/.cpp`.
- **Verified Final v9.0 Release Gate (`2026-12-28`, `studio-2026-12-28.log`):**
  - `scripts\build-quick.ps1 -Action build -Jobs 2`: **`EXIT 0`** (0 errors, 0 first-party `/W4 /permissive-` warnings).
  - `--selftest` (thread `34996`): **`394/394 assertions verified` (`EXIT 0`, `0` `[WARN]`/`[ERROR]`)**:
    - `#307a`: **`VRM0.0 ink=2e82c256fc74a151 comp=7042f6fadc2aaf8a`** (bit-identical)
    - `#316`: `pages=100 (100 3D panels), save=210ms, load=32ms, cold5Pages=37ms, cachedVp=4.20ms/frame, hiRes3D=42ms OK`
    - `#347`: `pages=8 panels=30 cont=0 avgCritic=98/100 pdf=4021KB time=3694ms OK`
    - `#351`: `Blend2D 0.21.3 · x86_64 AVX2 JIT (16T) | b2d=2.04ms qp=23.08ms speedup=11.30x nz=413427 OK`
    - `#353`: `fastgltf SIMD | fg=0.854ms leg=37.357ms speedup=43.7x (1789MB/s) OK`
    - `#355`: `tinybvh Raytracer | tris=21770 build=9.58ms hitT=2.010 aoOcc=7502 OK`
    - `#359`: `sets=3608/918/1260 slant=6 cont=0 avgCritic=98.8/100 OK`
    - `#375`: `face=happy/surprised overlayDiff=1020 live=[DirectML GPU (DWPose) hands=0 face=1]`
    - `#388`: `corners=4 undo=SHA256 borderlessEdge=0 fullBleed=OK`
    - `#389`: `text=291B batch=2 undo/redo=SHA256 OK`
    - `#390`: `pages=2 entries=4 xml=OK p1=357x512 RTL/LTR=OK`
    - `#391`: `rot=30 flipHV=1 json=OK reset=OK`
  - `--selftest-gui` (thread `54360`): **`60/60 assertions verified` (`EXIT 0`, `0` `[WARN]`/`[ERROR]`)**:
    - `G46`: `idleOff=1 activeOn=1 clearedOff=1 probeMs=389 OK`
    - `G47`: `indexed=136 cfTop=1 ssTop=1 genAsset=wired OK`
    - `G48`: `4 presets scRows=77 mru=OK`
    - `G49`: `knife=1->2 radial6=6 undo=0 OK`
    - `G50`: `cached=4 hits=4 reorder=OK`
    - `G51`: `dblClick=OK commit=OK undo=OK`
    - `G52`: `drag=OK undo=OK`
    - `G53`: `rows=4 filter=OK edit=OK`
    - `G54`: `hud=OK reset=OK palette=CBZ/Script OK`
  - `--export-verify-samples out\verify_v90` + `python scripts\verify_exports.py out\verify_v90`: **`ALL EXTERNAL CHECKS PASSED` (`EXIT 0`)**.
  - `--capture-showcase out\showcase_v90`: **`EXIT 0`, 30 PNGs**; `01_main_window_single.png` (status bar `View: 0°` pill & clean layout) and `16_elite_dialogs_showcase.png` visually audited clean.

---

## §78. Crow Studio v10.0 — Full-Stack Crow Asset Store (FastAPI + Web Storefront + In-App `CrowStoreDialog`) & Manga Visual Quality Overhaul (2026-12-28)

- **Pillar 1 — Self-Hostable Full-Stack Crow Asset Store (`store/`):**
  - `store/seed_packs.py` (`429` lines): Byte-for-byte Python port of `CrowPackManager::computeManifestDigest()`, `verify_crowpack_bytes()`, `build_signed_crowpack_bytes()` (ZIP_DEFLATED assets/manifest, ZIP_STORED `preview.png`), Pillow 480×300 card renderer, and **8 signed `.crowpack` starter bundles** (`crow-shonen-action-templates`, `crow-seinen-screentones`, `crow-expressive-balloons`, `crow-kinetic-sfx-pack`, `crow-sumie-ink-brushes`, `crow-noir-look-recipes`, `crow-action-pose-bank`, `crow-cinematic-props-starter`).
  - `store/server.py` (`607` lines): FastAPI + Uvicorn + SQLite WAL (`users`, `assets`, `reviews`, `reports`), PBKDF2-HMAC-SHA256 passwords, HMAC-SHA256 Bearer tokens, strict `packId` regex `^[a-z0-9][a-z0-9_-]{1,63}$`, server-side `.crowpack` SHA-256/digest/path-traversal verification (`<= 250 MB`), health/auth/catalog/detail/thumbnail/download/upload/owner-delete/reviews/§40 moderation report APIs, and `/` serving `store/web/index.html` (`303` lines, zero-build dark Fab/Unity-style UI). Auto-seeds the 8 starter packs on startup.
  - Added `store/requirements.txt`, `store/Dockerfile`, `store/README.md`, `store/test_store.py` (`122` lines), and `.gitignore` entry `store/data/`.
- **Pillar 2 — Native In-App Crow Asset Store (`src/app/` & `src/ai/`):**
  - `LocalHttpClient.h/.cpp`: Added `getWithHeaders()` and `postRawWithHeaders()` preserving loopback proxy bypass and `WINHTTP_OPTION_REDIRECT_POLICY_NEVER`.
  - `CrowStoreClient.h/.cpp` (`442` lines): `defaultStoreBaseUrl()`/`saveStoreBaseUrl()` (`http://127.0.0.1:8787`), `storeInstallRoot()` (`%AppData%/MangaStudio/MangaStudio/store_packs`), `parseCatalogJson()`, `listInstalledPacks()`, `installLocalPackToStudio()` (verifies via `CrowPackManager::verifyAndInspectPack()`, writes `store_meta.json`), `uninstallPack()`, and HTTP methods (`fetchCatalog`, `fetchThumbnail`, `downloadAndInstallPack`, `registerAccount`, `loginAccount`, `publishPack`, `submitReview`).
  - `CrowStoreDialog.h/.cpp` (`678` lines): `1180×760` dark 3-tab dialog (`Browse Store`, `Publish Pack (Share)`, `My Installed Packs`), async `std::thread` + `std::shared_ptr<AsyncState>` + queued UI updates.
  - `StudioIcons.h/.cpp`: Added `StudioIconId::Store` 2× HiDPI vector storefront icon; `MainWindow.cpp`: wired `Materials -> Crow Asset Store (Browse && Share)...` (`actionCrowStore`, `Ctrl+Alt+S`) + top-bar `"Crow Store"` button.
- **Pillar 3 — Manga Visual Quality Overhaul (zero edits to `LtMangaRenderer.cpp` or `PoseEngine.cpp`):**
  - `DocumentModel.cpp`: Fine print-grade starter LT settings (`screentonePitchPx=3.2`, `screentoneDensity=0.65`, `betaNuriThreshold=0.24`) on `p1`, `p2`, `p2a`, `p2b`, plus tightened `p2` `speedlinesStrength=0.45`.
  - `PageRenderer.cpp`: Replaced yellow clip-art SFX fills (`#fff3a8`/`#fef08a`/`#ffe066`) with crisp published B&W manga ink SFX (`#ffffff` knockout + `#111111` ink + kinetic speed-streaks / 20-pt impact burst).
  - `MangaWorldEngine.h/.cpp`: Added `ChapterGenerationSpec::castVrmOverrides` so real artist-sculpted `.vrm` avatars replace procedural `builtin://anime/...` dolls when provided.
  - `LocalDiffusionBridge.h/.cpp`: Added `parseComfyObjectInfoChoices()`, `selectBestAnimeCheckpoint()` (prefers `illustrious|noob|animagine|pony|manga|anime|sdxl`), and `buildComfyMultiControlNetWorkflow()` chaining Depth + OpenPose + Lineart ControlNets in `runFinish()` Path B.
- **Pillar 4 — `SelfTestV10` (`184` lines):** Registered `CrowStoreClient`, `CrowStoreDialog`, and `SelfTestV10` in `CMakeLists.txt`; hooked headless `#392`–`#394` (`SelfTestExtraPart2.cpp`) and GUI `G55` (`SelfTestExtra.cpp`).
- **Verified Final v10.0 Release Gate (`2026-12-28`, `studio-2026-12-28.log`):**
  - `scripts\build-quick.ps1 -Action build -Jobs 2`: **`EXIT 0`** (0 errors, 0 first-party `/W4 /permissive-` warnings across 53 rebuilt targets).
  - `python store\test_store.py`: **`ALL 10 CHECKS PASSED` (`EXIT 0`)**.
  - Live `store/server.py` smoke test (`:18787`, temp `CROW_STORE_DATA_DIR`): **`HEALTH status=ok assetCount=8`**, `GET /api/v1/assets` returned `8` starter packs, downloaded `crow-seinen-screentones` (`7304 B`, `X-CrowPack-SHA256=cad8bc06d003d41c...`), verified `verify_crowpack_bytes() == True`, cleaned up cleanly (`SMOKE_EXIT=0`).
  - `--selftest` (thread `9188`): **`397/397 assertions verified` (`EXIT 0`, `0` `[WARN]`/`[ERROR]`)**:
    - `#307a`: **`VRM0.0 ink=2e82c256fc74a151 comp=7042f6fadc2aaf8a`** (bit-identical)
    - `#316`: `pages=100 (100 3D panels), save=251ms, load=51ms, cold5Pages=46ms, cachedVp=5.55ms/frame, hiRes3D=28ms OK`
    - `#347`: `pages=8 panels=30 cont=0 avgCritic=98/100 pdf=4007KB time=5624ms OK`
    - `#351`: `Blend2D 0.21.3 · x86_64 AVX2 JIT (16T) | b2d=2.78ms qp=34.78ms speedup=12.51x nz=413427 OK`
    - `#353`: `fastgltf SIMD | fg=1.376ms leg=62.668ms speedup=45.6x (1111MB/s) OK`
    - `#355`: `tinybvh Raytracer | tris=21770 build=11.93ms hitT=2.010 aoOcc=7502 OK`
    - `#359`: `sets=3608/918/1260 slant=6 cont=0 avgCritic=98.8/100 OK`
    - `#375`: `face=happy/surprised overlayDiff=1020 live=[DirectML GPU (DWPose) hands=0 face=1]`
    - `#392`: `parse=OK install=OK list=OK uninstall=OK`
    - `#393`: `ckpt=illustriousXL_v20.safetensors nodes=14 fineLT=OK vrmOverride=OK`
    - `#394`: `tampered pack rejected OK`
  - `--selftest-gui` (thread `7444`): **`61/61 assertions verified` (`EXIT 0`, `0` `[WARN]`/`[ERROR]`)**:
    - `G46`: `probeMs=390 OK`, `G47`: `indexed=138`, `G48`: `scRows=77`, `G49`–`G54`: OK
    - `G55 [v10.0 CrowStoreDialog]`: `action=OK palette=OK tabs=3 OK`
  - `--export-verify-samples out\verify_v10` + `python scripts\verify_exports.py out\verify_v10`: **`ALL EXTERNAL CHECKS PASSED` (`EXIT 0`)**.
  - `--capture-showcase out\showcase_v10`: **`EXIT 0`, 30 PNGs**; `01_main_window_single.png` (top-bar `Crow Store` button + storefront icon, `View: 0°` pill, fine halftones) and `13_slant_panels_gradient_action.png` (crisp B&W ink `SHING!!` SFX + kinetic streaks, zero yellow clip-art) visually audited clean.

---

## §79. Crow Studio v11.0 — Elite Neural Manga Engine (RTX 4070 Animagine XL 4.0 + Dual ControlNet), Real Manga Lettering & 1-Click Full-Page Renderer (2026-12-28)

- **Pillar 1 — Bundled SIL OFL Manga/Comic Fonts (`assets/fonts/` + `CMakeLists.txt`):**
  - Bundled `ComicNeue-Bold.ttf` (`55,716 B`), `Bangers-Regular.ttf` (`93,148 B`), and `OFL.txt` (`4,479 B`), verified TrueType SFNT header (`00 01 00 00`), embedded via Qt `font_resources` (`PREFIX "/fonts"`).
- **Pillar 2 — Real Manga Lettering, Oval Balloons & Page 1 Visual Unity (`PageRenderer.cpp`, `DocumentModel.cpp`):**
  - Added `ensureMangaFontsLoaded()` (`std::once_flag`, `QFontDatabase::addApplicationFont`), fixed `"Dialogue oval"` resolving to `BalloonShape::Rounded` → now true `BalloonShape::Oval` ellipse in both `resolveBalloonShapeOnly()` and `PageRenderer::renderBalloon()`.
  - Upgraded Western dialogue to `Comic Neue` bold uppercase with slight letter-spacing (`0.35 * scaleFactor`), `Bangers` SFX display font, pure `#111111` ink borders (`min 1.8px`), `Auto` tail clamping (`<= 0.75 * max(w, h)`), and exact `QTextLayout` line-by-line auto-fit measurement (eliminating `ruby` + oval top/bottom clipping).
  - Unified Page 1 starter panels to B&W Screentone (`styleMode=0`, `screentonePitchPx=3.2`, `screentoneDensity=0.65`, `betaNuriThreshold=0.24`) with wider organic oval proportions; Page 2 continues showcasing Greyscale + Webtoon Color.
- **Pillar 3 — 2-Stage Zero-Commit-Spike RTX Neural Manga Sidecar (`scripts/manga_render_sidecar.py`, `791` lines + `scripts/test_manga_sidecar.py`, `132` lines):**
  - FastAPI + Uvicorn sidecar on `127.0.0.1:8788` driving **Animagine XL 4.0** + **`madebyollin/sdxl-vae-fp16-fix`** + **`diffusers/controlnet-depth-sdxl-1.0-small` (`fp16`)** + **`diffusers/controlnet-canny-sdxl-1.0-small` (`fp16`)** across 7 official SDXL aspect buckets (`1344×768` .. `768×1344`) and 4 curated presets (`Shonen Jump B&W`, `Seinen Gritty Ink`, `Webtoon Full Color`, `Cinematic Anime`).
  - Engineered for tight Windows WDDM commit limits: **zero-mmap `f.readinto()` reusable-scratch-buffer `safetensors` streaming** (`transformers 5.x` `text_model.` prefix stripping + meta-buffer materialization), direct HF cache snapshot lookup, **Stage A** (`POST /prepare-prompts`, CLIP batch encode ~`1.6 GB` → CPU embed cache → free CLIPs) separated from **Stage B** (UNet + Dual ControlNet + fp16 VAE warm on CUDA ~`5.8 GB` + `attention_slicing` + `vae_tiling` + `output_type="pt"` direct GPU uint8 conversion), plus front-loaded concise tags preventing CLIP 77-token truncation and anti-silhouette B&W face framing.
- **Pillar 4 — Native C++ Integration, Batch Undo & CLI (`LocalDiffusionBridge`, `StudioSession`, `LocalAiDock`, `CliAuditCommands`, `SelfTestV11`):**
  - `LocalDiffusionBridge`: Added Path A0 (`mangaSidecarReachable`), `defaultMangaSidecarUrl()`, `snapSdxlBucket()`, `buildMangaPromptForPanel()`, and `preparePromptsForSidecar()`.
  - `StudioSession::applyPageAiFinishes()`: Writes SHA-256 content-addressed blobs for all panels on the active page in one undoable transaction.
  - `LocalAiDock`: Added `Render Elite Manga Page (All Panels)` (`aiRenderElitePageBtn`), `Start RTX Manga Renderer (:8788)` (`aiLaunchSidecarBtn`), new style presets, and defaulted `aiProtectCharCheck` to unchecked (`Keep Raw 3D Character (Background Only)`).
  - CLI: Added `--render-elite-page <outDir> [stylePreset]` generating `before_page.png`, `after_page.png`, and `before_after.png`.
  - `SelfTestV11.h/.cpp` (`171` lines): Added headless `#395`–`#397` and GUI `G56`.
- **Verified Final v11.0 Release Gate (`2026-12-28`, `studio-2026-12-28.log`):**
  - `scripts\build-quick.ps1 -Action build -Jobs 2`: **`EXIT 0`** (0 errors, 0 first-party `/W4 /permissive-` warnings).
  - `python scripts\test_manga_sidecar.py`: **`ALL CHECKS PASSED`** (7/7 checks incl. `/prepare-prompts`).
  - Live RTX 4070 `Shonen Jump B&W` (`--render-elite-page out\elite_v11_bw`): **`EXIT 0`, `92.1s`** (`27.7s` / `21.2s` / `21.1s` per panel via `Animagine XL 4.0 + Dual ControlNet`, `offloadMode=two_stage_zero_mmap+vae_tile`, `vramFreeGb=5.21`, `freeCommitGb=11.31`); `before_after.png` & `after_page.png` visually audited clean with crisp readable anime faces & exact 3D pose/katana lock.
  - Live RTX 4070 `Webtoon Full Color` (`--render-elite-page out\elite_v11_color`): **`EXIT 0`, `71.8s`** (`21.3s` / `22.3s` / `22.0s` per panel); `before_after.png` & `after_page.png` visually audited clean with vibrant sunset skyline, glowing katana draw, and cel-shaded heroine.
  - `--selftest` (thread `35232`): **`400/400 assertions verified` (`EXIT 0`, `0` `[WARN]`/`[ERROR]`)**:
    - `#307a`: **`VRM0.0 ink=2e82c256fc74a151 comp=7042f6fadc2aaf8a`** (bit-identical; `LtMangaRenderer.cpp` & `PoseEngine.cpp` untouched)
    - `#316`: `pages=100 (100 3D panels), save=113ms, load=35ms, cold5Pages=40ms, cachedVp=4.65ms/frame, hiRes3D=21ms OK`
    - `#347`: `pages=8 panels=30 cont=0 avgCritic=98/100 pdf=4029KB time=3608ms OK`
    - `#351`: `Blend2D 0.21.3 · x86_64 AVX2 JIT (16T) | b2d=1.85ms qp=20.98ms speedup=11.33x nz=413427 OK`
    - `#353`: `fastgltf SIMD | fg=0.927ms leg=43.055ms speedup=46.4x (1647MB/s) OK`
    - `#355`: `tinybvh Raytracer | tris=21770 build=9.54ms hitT=2.010 aoOcc=7502 OK`
    - `#359`: `sets=3608/918/1260 slant=6 cont=0 avgCritic=98.8/100 OK`
    - `#375`: `face=happy/surprised overlayDiff=1020 live=[DirectML GPU (DWPose) hands=0 face=1]`
    - `#395`: `wide=1344x768 tall=768x1344 prompt=OK`
    - `#396`: `unity=OK ovalDiffRows=122`
    - `#397`: `layers=7->10->7 OK`
  - `--selftest-gui` (thread `15160`): **`62/62 assertions verified` (`EXIT 0`, `0` `[WARN]`/`[ERROR]`)**:
    - `G46`: `probeMs=513 OK`, `G47`: `indexed=141`, `G48`: `scRows=77`, `G49`–`G55`: OK
    - `G56 [v11.0 LocalAiDock EliteControls]`: `buttons=OK presets=OK unchk=OK`
  - `--export-verify-samples out\verify_v11` + `python scripts\verify_exports.py out\verify_v11`: **`ALL EXTERNAL CHECKS PASSED` (`EXIT 0`)**.
  - `--capture-showcase out\showcase_v11`: **`EXIT 0`, 30 PNGs**; `01_main_window_single.png` and `13_slant_panels_gradient_action.png` visually audited clean.

---

## §80. Crow Studio v12.0 — True Manga Intelligence & Full 6-Page One-Shot Generator (`2026-12-28`)

Upgraded Crow Studio from single-page neural proof renders to **complete multi-page Kishōtenketsu one-shot manga generation** with real storytelling, Visual Bible identity anchoring, shot-adaptive Dual ControlNet cinematography, proper SFX layer stacking, Flash/SDPA + zero-truncation 2-chunk CLIP sidecar engineering, and multi-format publishing — proven end-to-end with a complete 6-page B&W one-shot (**`THE VERMILION WATCH`**) rendered locally on the user's RTX 4070:

- **Pillar 1 — Neural Sidecar v12.0 (`scripts/manga_render_sidecar.py`, `scripts/test_manga_sidecar.py`):**
  - Added anti-border negatives (`comic border, panel frame, split screen, multiple views, signature`) to all 4 presets and optional `depth_end`/`canny_end` request overrides.
  - Replaced single-chunk `enc_pipe.encode_prompt()` with **zero-truncation 2-chunk SDXL CLIP encoding (154 tokens)** so Visual Bible tags, sets, props, weather, and style tags never clip.
  - Removed legacy `enable_attention_slicing(1)` (which disabled SDPA and blew up VRAM via `SlicedAttnProcessor` `torch.bmm`), unlocking native **PyTorch Flash/Memory-Efficient SDPA attention** (`flash=True`, `mem_eff=True`).
  - Added `PYTORCH_CUDA_ALLOC_CONF=garbage_collection_threshold:0.6,max_split_size_mb:128`, per-6-step `torch.cuda.empty_cache()` callback, 2-attempt retry loop, latent-split decode, and CPU-offloaded tiled VAE (`free_b > 1.5 GB` CUDA decode, else CPU fp32). Result: **2.5× speedup (`10.5s–11.6s`/panel after cold load)** and zero OOMs across all 23 panels.
- **Pillar 2 — Authentic SFX Compositing & AI Layer Ordering (`PageRenderer.cpp`, `StudioSession`):**
  - `PageRenderer.cpp`: Added `ambientSfx` detection (suppressing starburst behind floating ambient/editorial SFX), strips `ambient:`/`clean:`/`slash:` prefixes prior to rendering and sizing, clamps SFX `fontSizePx` by both height and label width, and widened insets for `Cloud` (`0.17/0.18`), `Whisper` (`0.12/0.13`), and `Burst` (`0.27/0.26`).
  - `StudioSession.h` / `StudioSession3DWorld.cpp`: Added `insertOrReplaceAiFinishLayer()` ensuring `ai-finish-*` layers always sit strictly **before** `Effects` & `Drawing` (so vector SFX render crisp on top of neural art), plus single-undo multi-page `applyChapterAiFinishes()`.
- **Pillar 3 — Visual Bible Prompts & Shot-Adaptive ControlNet (`LocalDiffusionBridge.h/.cpp`):**
  - Added `depthEnd`/`cannyEnd` on `DiffusionFinishRequest`, `ControlNetShotTuning`, and `recommendControlNetTuning()` (`closeup` `{0.38,0.26,0.62,0.45}`, `wide` `{0.44,0.30,0.70,0.52}`, `action` `{0.50,0.38,0.76,0.60}`, `medium` `{0.46,0.34,0.72,0.56}`).
  - Upgraded `buildMangaPromptForPanel()` with locked `CharacterCard::styleAnchors` lookup, `0`-char scenery, `1`-char full DNA, `2+`-char `posX`-sorted left/right prompt ordering, all 6 architectural 3D sets, weather/speedlines, beat nouns, and ~52-word cap.
- **Pillar 4 — Flagship 6-Page Kishōtenketsu One-Shot Engine (`MangaWorldEngine.h/.cpp`):**
  - Added `OneShotSpec` and `generateOneShotManga()` with **`THE VERMILION WATCH`** (6 pages, 23 panels, **6 distinct layouts** incl. slanted diagonal action cuts, **2+ silent `ma` panels**, **5 balloon shapes**, **3 locked Visual Bible cast members** with `Reina` anchors prioritizing `crimson scarf` in concise 2-shots, `0` continuity issues) plus **custom script** synthesis mode.
  - Polished balloon side-margins on `P2.2`, `P4.3`, `P5.2` (and `P1.4` top margin) after live visual audit so character faces remain unobstructed.
- **Pillar 5 — CLI `--render-oneshot`, GUI Controls & `SelfTestV12`:**
  - `CliCommands.h`, `main.cpp`, `CliAuditCommands.cpp`: Added `--render-oneshot <outDir> [stylePreset] [pages] [storyOrScriptPath]` running batch Stage A + shot-adaptive Stage B across all pages, writing `before_page_01.png`, `page_01..06.png`, `oneshot_overview.png`, `oneshot.pdf`, `oneshot.cbz`, interactive dark-mode `reader.html` (Single / Spread / Strip + arrow keys), `oneshot_manifest.json`, and editable `project/` with content-addressed `blobs/`.
  - `LocalAiDock.h/.cpp`: Added `Render Full One-Shot (All Pages)` (`aiRenderOneShotBtn`) and `The Vermilion Watch — Full One-Shot (6 Pages)` (`vermilion_watch_oneshot`, index 1 preserving `G28` index 0 `crow_noir`).
  - `SelfTestV12.h/.cpp`: Added headless `#398`–`#400` and GUI `G57`.
- **Verified Final v12.0 Release Gate (`2026-12-28`, `studio-2026-12-28.log`):**
  - `scripts\build-quick.ps1 -Action build -Jobs 2`: **`EXIT 0`** (0 errors, 0 first-party `/W4 /permissive-` warnings).
  - `python scripts\test_manga_sidecar.py`: **`ALL CHECKS PASSED`** (8/8 checks).
  - Live RTX 4070 6-page one-shot (`--render-oneshot out\oneshot_v12 "Shonen Jump B&W" 6 vermilion_watch`): **`ONESHOT_RC=0`, `279.1s`** (`23` panels across `6` pages, `10.5s–11.6s`/panel after cold load, `continuity=PASS (0 issues)`, `oneshot.pdf` `4.4 MB`, `oneshot.cbz` `7.6 MB`, `reader.html`, `oneshot_overview.png`, `project/` w/ 23 blobs). Visually audited ALL 6 pages + overview + `before_page_01.png` clean. *(Minor disclosed follow-ups: P6.3 curved SFX arc slightly tightens trailing `FIN` glyphs; 2-person global prompt leaks Kaito's glasses onto Reina in P1.4/P5.3 — solvable via regional attention / IP-Adapter.)*
  - `--selftest` (thread `9808`): **`403/403 assertions verified` (`EXIT 0`, `0` `[WARN]`/`[ERROR]`)**:
    - `#307a`: **`VRM0.0 ink=2e82c256fc74a151 comp=7042f6fadc2aaf8a`** (bit-identical; `LtMangaRenderer.cpp` & `PoseEngine.cpp` untouched)
    - `#316`: `pages=100 (100 3D panels), save=104ms, load=29ms, cold5Pages=37ms, cachedVp=3.95ms/frame, hiRes3D=21ms OK`
    - `#398`: `6p/23 panels, 6 layouts, 5 shapes, 4 silent, cont=PASS`
    - `#399`: `anchors=OK words=51 classes=close/wide/action/medium`
    - `#400`: `aiIdx=5 < Effects=7 < Drawing=8 undo=OK`
  - `--selftest-gui` (thread `2848`): **`63/63 assertions verified` (`EXIT 0`, `0` `[WARN]`/`[ERROR]`)**:
    - `G47`: `indexed=141`, `G56`: `OK`, `G57 [v12.0 LocalAiDock OneShotControls]`: `osBtn=OK preset=OK`
  - `--export-verify-samples out\verify_v12` + `python scripts\verify_exports.py out\verify_v12`: **`ALL EXTERNAL CHECKS PASSED` (`EXIT 0`)**.

---

## §81. Crow Studio v12.1 — Root-Cause Visual & Regional Attention Fixes (`2026-12-28`)

Comprehensive audit-driven quality pass resolving every systemic pipeline, composition, and lettering defect found in the v12.0 full-page audit of *THE VERMILION WATCH*:

- **Fix 1 — Transparent RGBA Ink Alpha-Over-White (`scripts/manga_render_sidecar.py`, `src/ai/OnnxAiEngine.cpp`):**
  - `LtMangaRenderer` outputs `inkLayer` as black ink on transparent RGBA. Dropping alpha had turned Canny ControlNet input solid black and produced `edgeIoU = 0.00` on all 23 panels.
  - Sidecar `decode_b64_image()` now alpha-composites RGBA/LA/transparency PNGs onto pure white `(255,255,255,255)`; `OnnxAiEngine::computeStructuralEdgeIoU()` now flattens alpha over white via `flattenAlphaOverWhiteToGray8()`. Real Edge IoU now reads `0.08–0.53` across all 23 panels (`P4.4=0.45`, `P5.3=0.53`, `#401 alphaIoU=1.00`).
- **Fix 2 — Zero-VRAM Spatial Regional Cross-Attention (`scripts/manga_render_sidecar.py`, `LocalDiffusionBridge`, `CliAuditCommands`, `LocalAiDock`):**
  - Added `build_horizontal_region_mask()` (cosine-feathered left mask across all 7 SDXL buckets) and `RegionalSDXLAttnProcessor` installed exclusively on UNet `attn2` cross-attention (leaving `attn1` self-attention and both ControlNets on default `AttnProcessor2_0` for unified lighting/ink).
  - Added `LocalDiffusionBridge::buildRegionalPromptsForPanel()` isolating left/right character traits with zero cross-bleed, `regionalSplitX` on `DiffusionFinishRequest`, and Stage A batching of regional prompts in both CLI (`--render-oneshot`, `--render-elite-page`) and GUI (`LocalAiDock`). Eliminates Kaito/Reina swaps (`P1.4`) and glasses bleed onto Reina (`P1.4`, `P5.3`) at `~0.4s` overhead and zero extra VRAM.
- **Fix 3 — Phantom Mannequin Removal (`src/app/Panel3DManager.cpp`):**
  - Changed `if (scene.characters.isEmpty())` to `if (scene.characters.isEmpty() && scene.props.isEmpty())`, preventing empty architectural establishing shots (`P2.3` rainy alley, `P4.4` rooftop) from injecting a default `builtin://mannequin` robot into conditioning passes (`#401 p44Inst=1`).
- **Fix 4 — Path-Text Auto-Fit, Title SFX & Elliptical Balloon Tails (`JapaneseTextShaper.cpp`, `PageRenderer.cpp`):**
  - `JapaneseTextShaper::layoutTextOnPath()` now auto-fits font size when `totalAdv > pathLen * 0.94` so glyphs never clamp and pile up at `t = 1.0`.
  - `PageRenderer.cpp` detects title/end badges (`fin`/`end`/`one-shot`) for a clean flat non-italic baseline, scales double-stroke widths from `fontSizePx`, and replaces balloon `Auto` tail capping with a direction-aware elliptical edge cap so shallow wide balloons never stab across faces.
- **Fix 5 — Balanced Canny Tuning, `solo` Tag & Story Polish (`LocalDiffusionBridge.cpp`, `MangaWorldEngine.cpp`):**
  - Softened `prepare_canny_condition()` (`GaussianBlur(7,7)`, `Canny(110,220)`) and tuned `recommendControlNetTuning()` (`closeup` `{0.38,0.04,0.60,0.20}`, scenery `realChars==0` `{0.44,0.24,0.70,0.48}`, char `wide` `{0.42,0.08,0.68,0.28}`, 1-person `action` `{0.48,0.10,0.74,0.32}`, 2-person `action` `{0.52,0.34,0.76,0.58}`, `medium` `{0.44,0.06,0.68,0.25}`) — keeping characters organic while locking sets and dual-fighter silhouettes.
  - Prepended `"solo"` on all 1-character prompts (eliminating `P6.2` double-Reina and `P6.3` background smudge).
  - Updated Danbooru-native cast anchors (`Reina`: `white hair, short hair, bob cut, scarf`; `Renji`: `black kimono, black shirt`), fixed `P3.4` planted `Hero Confident` stance (no flying pose, no focus-line splatter), tightened `P3.3` spacing, and cleaned balloon placement across `P1.1`/`P2.2`/`P3.2`/`P3.4`/`P5.1`/`P5.3`/`P6.1`/`P6.2`/`P6.3` (`THE VERMILION WATCH - FIN`).
- **Verified Final v12.1 Release Gate (`2026-12-28`, `studio-2026-12-28.log`):**
  - `scripts\build-quick.ps1 -Action build -Jobs 2`: **`EXIT 0`** (0 errors, 0 first-party `/W4 /permissive-` warnings).
  - `python scripts\test_manga_sidecar.py`: **`ALL CHECKS PASSED`** (10/10 checks incl. Check 9 RGBA alpha-over-white & Check 10 7-bucket `RegionalSDXLAttnProcessor` mask + `regionalMode=True`).
  - Live RTX 4070 6-page one-shot (`--render-oneshot out\oneshot_v12 "Shonen Jump B&W" 6 vermilion_watch`): **`ONESHOT_RC=0`, `257.3s`** (`~10.6s–11.2s`/panel warm, `continuity=PASS (0 issues)`, real Edge IoU `0.08–0.53`), **ALL 6 pages Visual Critic `PASS` (`P1=95`, `P2=92`, `P3=87`, `P4=90`, `P5=100`, `P6=100`)**. Verified `P4.4` zero phantom mannequin, `P6.2` single Reina, `P6.3` sunrise halo + razor-crisp `THE VERMILION WATCH - FIN`, `P5.3` zero glasses on Reina & clean tail, `P1.4` clean Kaito/Reina isolation, `P2.4` Renji clothed, `P3.4` planted stance. *(Minor disclosed seed note: on narrow square `P3.3` `528×509`, SDXL rendered Renji cleanly on right while the tight left half rendered a distorted Kaito face next to the alley wall — wider panel aspect or IP-Adapter face lock recommended in a future pass.)*
  - `--selftest` (thread `4336`): **`404/404 assertions verified` (`EXIT 0`, `0` `[WARN]`/`[ERROR]`)**:
    - `#307a`: **`VRM0.0 ink=2e82c256fc74a151 comp=7042f6fadc2aaf8a`** (bit-identical; `LtMangaRenderer.cpp` & `PoseEngine.cpp` untouched)
    - `#316`: `pages=100 (100 3D panels), save=107ms, load=29ms, cold5Pages=49ms, cachedVp=6.40ms/frame, hiRes3D=31ms OK`
    - `#398`–`#400`: PASS (`words=48`, `aiIdx=5 < Effects=7 < Drawing=8 undo=OK`)
    - `#401 [v12.1 PathFit+AlphaIoU+RegionalPrompts+NoPhantom]`: `glyphs=25 w=275.3 alphaIoU=1.00 reg=OK p44Inst=1`
  - `--selftest-gui` (thread `33844`): **`63/63 assertions verified` (`EXIT 0`, `0` `[WARN]`/`[ERROR]`)**: `G47` `indexed=141`, `G57` `osBtn=OK preset=OK`.
  - `--export-verify-samples out\verify_v12_1` + `python scripts\verify_exports.py out\verify_v12_1`: **`ALL EXTERNAL CHECKS PASSED` (`EXPORT_RC=0`)**.

---

## 82. Crow Studio v13.0 — 3D-Exact Face Detailer, Surgical AI Director, Cast Reference Sheet & Script Director (`2026-12-28`, Complete)

- **Pillar 1 — Zero-VRAM 3D-Exact Per-Character Face Detailer (`Panel3DManager`, `LocalDiffusionBridge`, `scripts/manga_render_sidecar.py`):**
  - Added `ProjectedHeadBox` + `Panel3DManager::projectCharacterHeadBoxes()` projecting 7 points around face center (`ev.headWorldPos + (0, +0.10*s, 0)`) via `PoseEngine::computeCameraMatrices()`, skipping `builtin://prop/`, sorted left-to-right.
  - Added `FaceDetailRegion`, `faceRegions` on `DiffusionFinishRequest`, `facesRefined`/`regionalModeUsed` on `DiffusionFinishResult`, and `LocalDiffusionBridge::buildFaceDetailerTargetsForPanel()` targeting small/medium heads (`0.04 <= h <= (2+ chars ? 0.26 : 0.20)`), tightening crop boxes to face+hair (`2.0×`, `0.20–0.40 * minSide`), calibrating gentle img2img strength (`0.42` for 2P/small, `0.34` medium), and always generating pure `solo` portrait prompts. All CLI and GUI callers pass `bucket.width(), bucket.height()` from `snapSdxlBucket(pw, ph)` so 3D projection matches conditioning/sidecar aspect 1:1.
  - Sidecar (`version="13.0"`) shares UNet/DepthCN/VAE tensors via `self._face_pipe = StableDiffusionXLControlNetImg2ImgPipeline(...)` with zero extra VRAM, injects scheduled Gaussian noise (`scheduler.add_noise(init_lat, f_noise, f_latent_ts)`, 20 steps, `controlnet_conditioning_scale=0.35`, `control_guidance_end=0.60`), disables `_regional_state["active"]` for pure solo cross-attention, returns VAE to CPU fp16 in `finally:`, and blends via cosine-feathered `build_elliptical_feather_mask(cw, ch, 0.58)` before applying monochrome finish once.
- **Pillar 2 — Surgical Per-Panel AI Director & Re-Roll Workspace (`DocumentModel.h`, `ProjectStore.cpp`, `LocalAiDock`):**
  - Added & persisted `aiRenderSeed = -1`, `aiPromptOverride`, `aiEnableFaceDetailer = true`, and `aiEnableRegionalAttention = true` on `PanelScene3D`.
  - Wired `aiRerollPanelBtn`, `aiFaceDetailBtn`, `aiFaceDetailerCheck`, `aiRegionalAttnCheck`, and `aiSeedSpin` in `LocalAiDock` with active-panel selection sync and Stage A prompt batching.
- **Pillar 3 — Visual Bible `3×3` Cast Reference Sheet Generator (`MangaWorldEngine`, `CliCommands.h`, `CliAuditCommands.cpp`, `main.cpp`):**
  - Added `MangaWorldEngine::generateCastReferenceSheetDoc()` creating a 1-page `3×3` turnaround & expression sheet (`FRONT`, `3/4 ACTION`, `EXPRESSION` across Kaito, Reina, Renji with solo prompts and 0 continuity issues) and CLI `--generate-cast-sheet <outDir> [stylePreset]`.
- **Pillar 4 — True Structured Manga Script-to-One-Shot Director (`MangaWorldEngine.cpp`):**
  - Added structured script parsing (`[SCENE: ...]`, `INT.`/`EXT.`, `SPEAKER (emotion):`, `NARRATOR:`, `SFX:`, `[SILENT: ...]`, 2-character staging, action/prop keywords) with canonical `WorldState` weather/location sync (`pageFirstSetKey`), remaining 100% backward-compatible with plain prose scripts. Tightened `P3.3` staging (`posX = ±0.48`, `distance = 3.05`).
- **Root-Cause Audit & Fix Loop:**
  - High-resolution audit of the initial v13.0 render caught two bugs creating dark/gray smudges on `P1.4`, `P3.3`, `P5.3`, and `KAITO — FRONT`: (1) passing un-noised `latents=init_lat` skipped `Img2ImgPipeline.prepare_latents()` -> fixed by explicit `scheduler.add_noise`; (2) `ev.headWorldPos` neck pivot & `(pw, ph)` projection mismatch -> fixed by `+0.10*s` Y offset & SDXL bucket projection. Re-rendering eliminated 100% of smudges and raised `P1.4` (`0.29 -> 0.31`), `P3.3` (`0.33 -> 0.37`), and `P5.3` (`0.49 -> 0.53`).
- **Verified Final v13.0 Release Gate (`2026-12-28`, `studio-2026-12-28.log`):**
  - `scripts\build-quick.ps1 -Action build -Jobs 2`: **`EXIT 0`** (0 errors, 0 first-party `/W4 /permissive-` warnings).
  - `python scripts\test_manga_sidecar.py`: **`ALL CHECKS PASSED`** (12/12 checks incl. Check 11 elliptical feather mask & Check 12 `face_regions -> facesRefined=1`).
  - Live RTX 4070 6-page one-shot (`--render-oneshot out\oneshot_v13 "Shonen Jump B&W" 6 vermilion_watch`): **`EXIT 0`, `300.6s`**, `totalPrompts=39`, `facesRefined=10`, `pdf=1 cbz=1 project=1`, `continuity=PASS (0 issues)`, **6/6 Visual Critic `PASS` (`P1=95`, `P2=92`, `P3=87`, `P4=90`, `P5=100`, `P6=100`)**, Edge IoU `0.08–0.53` (`P1.4=0.31`, `P3.3=0.37`, `P5.3=0.53`).
  - Live RTX 4070 cast reference sheet (`--generate-cast-sheet out\cast_sheet_v13 "Shonen Jump B&W"`): **`EXIT 0`, `103.7s`**, `9` panels, `facesRefined=2`, `out/cast_sheet_v13/cast_reference_sheet.png`.
  - `--selftest` (thread `38076`): **`407/407 assertions verified` (`EXIT 0`, `0` `[WARN]`/`[ERROR]`)**:
    - `#307a`: **`VRM0.0 ink=2e82c256fc74a151 comp=7042f6fadc2aaf8a`** (bit-identical; `LtMangaRenderer.cpp` & `PoseEngine.cpp` untouched)
    - `#402 [v13.0 3DFaceDetailer]`: `p44=0 p12=1 p14=2 p33=2 tP33=2(solo) closeSkipped=OK`
    - `#403 [v13.0 ScriptDirector+AiRoundTrip]`: `styles=5 silent=4 sfx=2 sets=3 cont=PASS aiRT=OK`
    - `#404 [v13.0 CastReferenceSheet]`: `1p/9 panels, solo anchors=OK, cont=PASS`
  - `--selftest-gui` (thread `45996`): **`64/64 assertions verified` (`EXIT 0`, `0` `[WARN]`/`[ERROR]`)**: `G58 [v13.0 LocalAiDock SurgicalControls]`: `reroll/face/fd/reg/seed=OK`.
  - `--export-verify-samples out\verify_v13` + `python scripts\verify_exports.py out\verify_v13`: **`ALL EXTERNAL CHECKS PASSED` (`EXPORT_RC=0`)**.
