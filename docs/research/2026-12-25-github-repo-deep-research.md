# Crow Studio — Deep GitHub Repository & Open-Model Research Catalog

**Date:** 2026-12-25  
**Scope:** Native Windows C++20 / Qt 6.10.3 / Direct3D 11 / ONNX Runtime DirectML (RTX 4070 + WARP fallback)  
**Evaluation Criterion (`CLAUDE.md §56`):** Pure technical leverage, visual output quality, build/dependency ergonomics, and creator speed for both non-artists and working mangaka. Licensing constraints are intentionally excluded from technical evaluation per user directive.

---

## Executive Summary & Priority Action Matrix

Your core C++ infrastructure (`Clipper2`, `SQLiteCpp`, `tinygizmo`, `minipsd`, `onnxruntime`, `zlib`) plus the planned Wave 12 trio (`lcms2`, `harfbuzz`, `freetype`) is **already sufficient for engine plumbing**. Adding heavyweight C++ dependencies now slows builds without helping users draw or direct better pages.

Where GitHub / open weights give **immediate 10x leverage** next are **ONNX weight/model upgrades (zero new C++ build graph)** and **targeted 3D/shader/IK upgrades**:

| Priority | Problem in Crow Studio Today | Exact Repo / Model Fix | Plug-In Target | Integration Cost |
|---|---|---|---|---|
| **P0 (Highest Visual ROI)** | `MoveNet Thunder` (Wave 7) only predicts 17 2D body points with guessed depth & zero hand fingers (`CLAUDE.md §62`) | **`open-mmlab/mmpose` (`RTMW3D`) + `Tau-J/rtmlib` SimCC math**, or **`IDEA-Research/DWPose` (`onnx`)** + **`facebookresearch/wilor`** (3D hands) | `src/ai/OnnxAiEngine.cpp` + `KalidoPoseSolver.cpp` | **Low–Med** (same `onnxruntime` DML session) |
| **P0 (Highest UI Ergonomics)** | Posing requires FK bone-by-bone sliders/gizmo rotation; dragging a hand doesn't pull the arm naturally | **`guillaumeblanc/ozz-animation`** (`IKTwoBoneJob`) or two-bone/FABRIK IK in `PoseEngine` | `src/render3d/PoseEngine.cpp` + `Stage3DDock.cpp` | **Med** |
| **P1 (Non-Artist Magic)** | Any 2D photo/backdrop dropped in has no 3D depth/occlusion, no 1-click smart cutout, and crude edge extraction | **`fabio-sim/Depth-Anything-ONNX`** (Depth Anything V2) + **`Yummy198913/MobileSAM-ONNXRuntime` / `zz990099/sam2_cpp`** + **`Acly/vision.cpp`** (`BiRefNet`) | `src/ai/OnnxAiEngine.cpp` + `PageCanvas` Magic Wand 2.0 | **Low–Med** (pure ONNX / C++) |
| **P1 (Anime Lineart & AI Finish)** | `MangaColorizationV2` produces muted chroma (`CLAUDE.md §62`); photos lack crisp manga ink extraction | **`zhenglinpan/AniLines-Anime-Lineart-Extractor`** (ONNX), **`ljsabc/MangaLineExtraction_PyTorch`**, **`leejet/stable-diffusion.cpp`** (pure C++ GGML FLUX/SD/ControlNet), **`Acly/krita-ai-diffusion`** (ComfyUI workflow patterns) | `src/ai/OnnxAiEngine.cpp` + `LocalDiffusionBridge.cpp` (Wave 13) | **Low–Med** |
| **P1 (First-60s Starter Look & MToon Fidelity)** | Built-in mannequin looks blocky (`01_pose_lt_matrix.png`); VRM `AlphaMode::Blend` / mouth morph rendering still needs strict MToon alignment | **`vrm-c/UniVRM`** (MToon ref) + **`JSandusky/HLSL-Toon-Shader`** + **`nvpro-samples/vk_toon_shader`**; **`ffunch/vrm-avatar-maker` / `ANonABento/lochara` / `M3-org/CharacterStudio`** (CC0 modular VRM asset builders) | `src/render3d/LtMangaRenderer.cpp` + `assets/` | **Med** |
| **P2 (Background / Scan Clean & Inpaint)** | Imported sketches/photos with text, screentones, or clutter need fast local cleanup | **`hmohlberg/ImageEditor`** (Qt6 C++ + LaMa ONNX reference), **`advimman/lama`**, **`k-omiq/Bear`** (`lama-manga.onnx`), **`natethegreate/Screentone-Remover`**, **`dmMaze/comic-text-detector`** | `src/ai/` Wave 13 Cleanup tool | **Low** |
| **P2 (Local 3D Prop Drops)** | Fixed 10 procedural `builtin://prop/*` primitives limit scene variety | **`Stability-AI/stable-fast-3d`** (`SF3D`, sub-second UV mesh), **`Tencent-Hunyuan/Hunyuan3D-2` (`2.1`)**, **`microsoft/TRELLIS` (`TRELLIS.2`)**, **`VAST-AI-Research/TripoSG`** | Wave 13 `prop_to_3d_glb` + `StagePropItem` | **Med** (local Python/ONNX worker) |

---

## 1. Currently Vendored & Active Libraries (`third_party/` & `vcpkg`)

| Repo / Package | Local Folder | Subsystems Served | Current Status |
|---|---|---|---|
| **`AngusJohnson/Clipper2`** | `third_party/clipper2` | `src/app/drawing/VectorEraser.cpp` | **Active (`clipper2_bundled`)** — 2D polyline/polygon trim-to-intersection. |
| **`SRombauts/SQLiteCpp`** + SQLite3 | `third_party/SQLiteCpp` | `src/app/CrowProjectDb.cpp` | **Active (`sqlitecpp_bundled`)** — WAL `.crow` primary database & `assist_jobs` persistence. |
| **`ddiakopoulos/tinygizmo`** | `third_party/tinygizmo` | `src/render3d/GizmoController.cpp` | **Active (`tinygizmo_bundled`)** — 3D bone/prop viewport gizmos without ImGui. |
| **`ShadobaDev/minipsd`** | `third_party/minipsd` | `src/app/PsdExporter.cpp` | **Active (`minipsd.h`)** — minimal RLE export now; full ZIP/groups/masks/import in Wave 12. |
| **`microsoft/onnxruntime`** (DirectML 1.22.1) | `third_party/onnxruntime` | `src/ai/OnnxAiEngine.cpp` | **Active** — RTX 4070 DirectML GPU inference (`MoveNet`, `MangaColorizationV2`, `Real-ESRGAN x4`). |
| **`madler/zlib`** (`ZLIB::ZLIB`) | `vcpkg_installed` | `src/app/io/TiffWriter.cpp`, `src/app/main.cpp` | **Active** — TIFF Deflate strips; queued for PSD ZIP + EPUB/Booth ZIP in Wave 12. |
| **`qt/qtbase`** (`Qt 6.10.3` `QRhiWidget`) | `vcpkg_installed` | `src/render3d/Stage3DRhiViewport.h`, UI/Canvas/PDF | **Active** — zero-copy D3D11 Qt viewport (`Stage3DRhiViewport`) + `QPdfWriter`. |

### Runtime Local AI Weights Currently Wired (`OnnxAiEngine.cpp`)
- `Xenova/movenet-singlepose-thunder` (`movenet_singlepose_thunder.onnx`)
- `Faridzar/manga-colorization-v2-onnx` (`manga-colorize-fp16.onnx`)
- `Heliosoph/realesrgan-onnx` (`realesr-general-x4v3.onnx`)

---

## 2. 3D Photo-to-Pose, Hand Capture & Body Recovery (Wave 11/13 AI Moat)

Upgrading MoveNet Thunder is essential for beating "wooden 3D posing":

| Repo | Technique / Model | Integration Path | Notes for Crow Studio |
|---|---|---|---|
| **`open-mmlab/mmpose`** (`RTMW3D` / `RTMPose3D`) | Whole-body **3D** keypoint estimation (body + face + hands + root-relative Z depth) | Export `.onnx` -> `OnnxAiEngine` + SimCC decoding | Solves MoveNet's flattened Z-depth & missing fingers in one pass. |
| **`Tau-J/rtmlib`** | Zero-MMCV ONNX inference wrapper with `rtmpose3d.py` & `wholebody3d.py` | Reference blueprint to port SimCC 2D/3D decoding + `bbox_xyxy2cs` to C++20 | Eliminates Python/MMDeploy bloat; pure C++ `Ort::Session`. |
| **`hexiangdong2020/human_onnx_deploy`** | Pure C++ ONNX Runtime deployment of RTMDet + RTMPose + matting | Code reference for C++ affine crop/pad & `Ort::Value` tensor setup | Directly shows native C++ tensor preprocessing. |
| **`IDEA-Research/DWPose`** (`onnx` branch) | Whole-body 133-keypoint pose (body + 42 hand + face landmarks) distilled from DWPose | Drop-in `.onnx` whole-body detector for ControlNet & photo-to-pose | Great companion when generating ControlNet pose guides or hand presets. |
| **`facebookresearch/wilor`** | End-to-end 3D hand localization & mesh/joint reconstruction in-the-wild | High-precision 30-bone finger solver from reference photos | Feeds directly into `NormalizedBoneRig`'s 30 hand finger bones (§61). |
| **`geopavlakos/hamer`** | Transformer-based 3D hand mesh recovery | Reference / optional offline hand-pose extractor | Alternative to WiLoR when focusing purely on expressive hand crops. |
| **`isarandi/metrabs`** | Absolute metric 3D human poses from RGB | Metric Z-depth scale estimation for multi-person two-shot staging | Solves relative scale & distance between 2 characters in a single reference photo. |
| **`AmmarkoV/SAM3DBody-cpp`** / **`shubham-goel/4D-Humans`** / **PromptHMR** | Pure C++ ONNX skeleton/SMPL-X mesh recovery & video-consistent tracking | Reference / high-accuracy single-image 3D proportion & pose fit | Useful if expanding to reference proportion fitting in v1.5+. |

---

## 3. 3D VRM Loading, Skeletal IK, Mesh Perf & Starter Assets

| Repo | Subsystem | Role / Tier | Concrete Value |
|---|---|---|---|
| **`guillaumeblanc/ozz-animation`** | `PoseEngine` / `Stage3DDock` | **High-ROI Candidate (Phase 2/3)** | Provides **`IKTwoBoneJob`** (dragging wrist/ankle solves elbow/knee + shoulder/hip bend cleanly) & fast SIMD joint matrix evaluation. Minimal dependency footprint. |
| **`vrm-c/UniVRM`** | `GlbVrmLoader` / `LtMangaRenderer` | **Authoritative Spec Reference** | Reference source for VRM 0.0 `MToon` material/outline math, `ShadeColor`/`ShadeShift`, expression blendshape semantics, and alpha/cutout conventions (critical for local `.vrm` mouth/eye parity). |
| **`spnda/fastgltf`** | `GlbVrmLoader` | **Optional Upgrade** | C++20 SIMD glTF 2.0 parser; swap in if `GlbVrmLoader` hits load-time bottlenecks on huge 50MB+ VRM scenes. (Currently our custom parser handles VRM 0/1, 16-bit `JOINTS_0`, sparse accessors, and WebP). |
| **`infosia/VRM.h`** | `GlbVrmLoader` | **Reference** | Header-only VRM 0.x/1.0 extension structs (`VRMC_vrm`) matching glTF parsers. |
| **`zeux/meshoptimizer`** | `LtMangaRenderer` / `GlbVrmLoader` | **Optional Performance** | Vertex-cache optimization, overdraw reduction & mesh simplification for heavy third-party VRMs / generated `.glb` props (huge speedup on D3D11 WARP). |
| **`microsoft/DirectXTex`** | `src/render3d/` | **Optional Upgrade** | BC/DDS texture compression + mipmap generation if panel VRAM cache grows beyond 256 MB on multi-character 4K scenes. |
| **`ffunch/vrm-avatar-maker`** | Starter Cast / v1.5 Customizer | **CC0 Asset & Recipe Reference** | Client-side modular VRM 1.0 builder using CC0 bodies/faces/hair/clothes + MediaPipe photo alignment. Useful for bundling non-blocky CC0 anime base models. |
| **`ANonABento/lochara`** / **`M3-org/CharacterStudio`** / **`AbyszOne/Img2ass_3D-Cloth-Generator`** | `CrowCharProfile` / Starter Assets | **Reference** | Recipe-driven modular VRM composition (`lochara`), interactive VRM wardrobe mixing (`CharacterStudio`), and image-to-VRoid garment workflows (`Img2ass`). |
| **`pixiv/three-vrm`** / **`V-Sekai/godot-vrm`** / **`ruyo/VRM4U`** | `NormalizedBoneRig` | **Reference** | Battle-tested non-Unity VRM bone axis twist, `SpringBone` collider, and `LookAt` test suites. |

---

## 4. Anime NPR Shaders, Hatching & Manga Screen-Space Line Art

| Repo | Focus | Actionable Technique for `LtMangaRenderer.cpp` |
|---|---|---|
| **`lilxyzw/lilToon`** | Production VRChat/VRM anime shader | Rim-light masking, matcap reflections, shadow ramp transitions, outline thickness texture masking (`outlineWidthFactor`), eye/face shadow suppression. |
| **`JSandusky/HLSL-Toon-Shader`** *(GitHub Gist)* | Raw HLSL toon + MSDF + outlines | Shows vertical model-space shadow controls (hat/bang cast shadows), MSDF crisp linework, and geometry-shader outline (`TOON_GS_OUTLINE`) directly in HLSL. |
| **`nvpro-samples/vk_toon_shader`** | C++ NPR silhouette/depth/ID edge pipeline | Reference architecture for screen-space normal/depth + object-ID contour compositing cleanly separated from tone/albedo. |
| **`ColinLeung-NiloCat/UnityURPToonLitShaderExample`** | Anime head shadow & view extrusion | Face shadow inversion & camera Z-offset techniques for clean overlapping bangs/brows over eyes. |
| **`akasaki1211/sdf_shadow_threshold_map`** | Smooth anime face SDF generation | Procedural/baked face threshold textures eliminating noisy cheek/nose polygon shadows at any light azimuth. |
| **`mochiya-labs/three-liltoon`** / **`Santarh/MToon`** | MToon/lilToon buffer layouts | Maps exact uniform structures from Unity shaders into D3D11 constant buffers. |
| **`johnisking/godot-manga-screentone`** & **`Joy-less/MangaShader`** | Stylized 3D → comic page shaders | Flat-tone step quantization paired with crisp dot, line, and crosshatch screentones calibrated for B&W readability. |
| **`libretro/glsl-shaders`** (`cmyk-halftone-dot.glsl`) & **`genekogan/Processing-Shader-Examples`** (`halftone.glsl`) | Rotated halftone screen math | Reference for phase-locked 45° rotated CMYK / LPI halftone cells without moiré aliasing. |
| **`blender/blender`** (Grease Pencil Line Art) | Geometric crease/silhouette/occlusion rules | Algorithmic benchmark for clean crease angles vs mesh seams (prevents spurious lines across rigged joint caps). |

---

## 5. Local AI Creation, Depth, Matting, Diffusion & Inpainting (RTX 4070 Ready)

### 5A. Zero-Dependency C++ Inference Engines & Qt/AI Architecture
- **`leejet/stable-diffusion.cpp`** — Pure C/C++ GGML diffusion engine supporting **SD 1.5, SDXL, FLUX, ControlNet, Wan, Qwen-Image** right down to **<=4 GB VRAM**. Calling this C++/CLI engine alongside ComfyUI gives Wave 13 true zero-Python offline image finishing (`image_finish_conditioned`) inside Crow Studio!
- **`Acly/vision.cpp`** — Compact C++ inference wrapper for **`BiRefNet`** (foreground cutout), **`SAM`**, and **`ESRGAN`** with tiny memory overhead — directly aligned with `src/ai/`.
- **`Acly/krita-ai-diffusion`** — The gold-standard desktop digital-art AI UX pattern (live canvas syncing, ControlNet depth/lineart/pose conditioning, masked local inpaint, IP-Adapter style lock, non-destructive layer insertion) running in Qt over ComfyUI.
- **`hmohlberg/ImageEditor`** — A **Qt6 C++** desktop image editor integrating **`LaMa` ONNX** inpainting directly; ideal copy-paste architecture check for Qt6 QImage ↔ ONNX tensor wiring.

### 5B. Single-Purpose ONNX Models (`OnnxAiEngine.cpp` Drop-In Upgrades)
- **Depth & Occlusion:** **`fabio-sim/Depth-Anything-ONNX`** (Depth Anything V1/V2 TorchDynamo ONNX export) + **`spacewalk01/depth-anything-tensorrt`** (C++ TensorRT/ONNX wrapper) -> extracts dense depth maps from ANY photo background so 2D backdrops get depth-fog, distance-scaled ink lines, and 3D character occlusion masks.
- **Smart Selection & Background Removal ("Magic Wand 2.0"):** **`Yummy198913/MobileSAM-ONNXRuntime`** (pure C++ ONNX Runtime MobileSAM, no Python), **`zz990099/sam2_cpp`** (pure C++ SAM 2 ONNX/TRT), **`vietanhdev/samexporter`** (exports MobileSAM / SAM2.1 to clean ONNX), and **`Zeyi-Lin/HivisionIDPhotos`** (`birefnet-v1-lite.onnx` high-precision character/hair segmentation).
- **Manga Lineart Extraction & Ink Cleanup:** **`zhenglinpan/AniLines-Anime-Lineart-Extractor`** (explicit ONNX/TRT anime line extractor with basic & detail modes), **`ljsabc/MangaLineExtraction_PyTorch`** (*Deep Extraction of Manga Structural Lines* — ignores screentone dots cleanly!), **`Mukosame/Anime2Sketch`**, **`hepesu/LineDistiller`**, and **`carolineec/informative-drawings`**.
- **Screentone Removal, Inpaint & Text/Bubble Awareness:** **`advimman/lama`**, **`k-omiq/Bear`** (`lama-manga.onnx`), **`natethegreate/Screentone-Remover`**, **`dmMaze/comic-text-detector`** (`comic-text-detector.pt.onnx`), **`kha-white/manga-ocr`**, **`zyddnys/manga-image-translator`**, **`BalloonsTranslator/BalloonsTranslator`**.
- **Harmonized Lighting & Drawing Process / Style Assist:** **`lllyasviel/IC-Light`** (foreground relighting & lighting harmonization for compositing characters cleanly into backgrounds), **`lllyasviel/Paints-UNDO`** (sketch → ink → base color → shade sequence reference), **`ashukae/ComfyUI-MangaScreen`** (preserves 45° screentone dots & flat tone values during ComfyUI generation).

### 5C. Local Text/Image-to-3D `.glb` Props (`Wave 13 prop_to_3d_glb`)
- **`Stability-AI/stable-fast-3d`** (`SF3D`) — sub-second single-image feedforward mesh reconstruction with UV unwrapping and delighting (ideal for fast stage props).
- **`VAST-AI-Research/TripoSG`** — high-fidelity rectified-flow image-to-3D suited for 8–12 GB GPUs (RTX 4070).
- **`Tencent-Hunyuan/Hunyuan3D-2`** (and **`2.1`**) — `Hunyuan3D-DiT` + `Hunyuan3D-Paint` PBR textured meshes.
- **`microsoft/TRELLIS`** (and **`TRELLIS.2`**) — SLAT structured 3D latent generation for complex organic/anime props.

---

## 6. 2D Ink, Typography, Color Management, Export & Performance Tooling

| Repo | Wave / Target | Role & Technical Value |
|---|---|---|
| **`harfbuzz/harfbuzz`** + **`freetype/freetype`** | **Wave 12 (Approved)** | True `HB_DIRECTION_TTB` OpenType shaping (`vert`, `vrt2`, `vhal`, `halt`, `kern`) + `hb-directwrite.h` Windows face lookup + `FT_Outline_Decompose` exact vector outlines into `QPainterPath`. |
| **`mm2/Little-CMS`** (`lcms2`) | **Wave 12 (Approved)** | Pure-C static ICC profile engine for real `Format_CMYK8888` PDF/TIFF output intents + live soft-proofing gamut warnings. |
| **`aseprite/laf`** | `PageCanvas` / Text / Windowing | Reference C++ native creative-app abstraction layer (`laf/ft`, `laf/os`, Win32 stylus/tablet & font helpers). |
| **`Auburn/FastNoiseLite`** | `PageRenderer` / `StrokeEngine` | Header-only procedural Simplex/Perlin/Value noise for organic paper fibers, dry-brush texture gaps, and analog hand-inked line wobble. |
| **`mypaint/libmypaint`** | Post-v1.0 Raster Brush Pack | Battle-tested C brush engine for textured pencil, charcoal, and watercolor washes if raster brush depth grows beyond vector ribbons. |
| **`google/ink-stroke-modeler`** | `StrokeEngine` *(Algorithm Ref)* | One-Euro & spring prediction math already ported cleanly in-house (~250 LOC C++20 without `abseil-cpp`). |
| **`Blend2D/blend2d`** | Deferred 2D Compositor | Multi-threaded JIT SIMD 2D engine reserved in case extreme 4K/8K canvas filter layering later outgrows `QPainter`. |
| **`richgel999/miniz`** | Wave 12 Export Fallback | Single-file ZIP/Deflate alternative alongside linked `ZLIB::ZLIB` for EPUB 3 & Booth.pm ZIP archives. |
| **`wolfpld/tracy`** | Wave 12–13 Benchmarks | Nanosecond frame/zone profiler to validate the §11 100-page + live 3D benchmark on hardware and WARP. |
| **`KDE/krita`** | Threading Architecture | Asynchronous stroke queue & worker snapshot design patterns (`CLAUDE.md §10`). |
| **`manga109/manga109api`** & **`w3c/jlreq`** | Layout & Rules QA | Manga109 empirical panel/balloon heuristics and W3C Japanese vertical layout specification (`Kinsoku`, `Tate-chu-yoko`, ruby spacing). |

---

## 7. Explicitly Rejected / Superseded Repositories (Engineering Hygiene)

Keeping these documented prevents future sessions from re-introducing build bloat:

1. **`EmilDohne/PhotoshopAPI`** — Root `CMakeLists.txt` pulls OpenImageIO, libdeflate, Eigen3, fmt, stduuid, mio, and simdutf. **Replaced by `ShadobaDev/minipsd` + `zlib` + `lcms2`.**
2. **`HOST-Oman/libraqm`** — Extra FriBidi/wrapper layer unnecessary for Japanese/CJK/Latin shaping. **Replaced by direct `harfbuzz` + `freetype`.**
3. **`google/ink-stroke-modeler` (Direct Link)** — Forces `abseil-cpp` multi-hundred-target transitive build graph. **Ported directly in C++20.**
4. **`MolecularMatters/psd_sdk`** — Read-focused and redundant once `minipsd` + `zlib` handles both read and write.
5. **`githubuser0xFFFF/Qt-Advanced-Docking-System`** — Large UI rewrite with low product moat ROI compared to styled `QDockWidget` + `QRhiWidget`.
