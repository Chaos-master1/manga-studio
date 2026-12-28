# Starred-Full Technical Scan — Repos Useful for Crow Studio

**Date:** 2026-12-27
**Source vault:** `C:\starred-full` (catalog: `_state/catalog.csv`, 8,053 rows)
**Scope:** technical usefulness only, grouped by Crow Studio subsystem. Paths are vault worktree paths (`C:\starred-full\<domain>\<owner>\<repo>`) unless noted.

## Method and honest limits

- Catalog scanned completely: 8,053 rows; 4,922 resolved to a worktree path at the expected location; 1,359 pending (not cloned), 33 gone, ~2,133 bare `.git` objects (not filesystem-readable — catalog entry only).
- Pass 1: 4,900 worktree READMEs (first ~14–80k chars) + root/depth-1 filenames, 22 subsystem term groups, word-boundary matching for short tokens. 388 candidates at any hit, 184 at score ≥5.
- Pass 2: broad single-term re-scan for sparse groups (NPR, mesh, export, vector, drawing, text, gizmo, avatar, IK, raytrace, cloth, speedlines, sculpt). 79 further candidates ≥5.
- Every survivor below was verified by reading its actual README head / matched-term snippets on disk. False positives (substring accidents: `markitdown`, `jvarkit`, `toon-format/toon`, `stylus` JS packages, medical SAM forks, satellite/datascience lists) were dropped, not listed.
- Reader/downloader manga repos (~124 catalog hits: mihon, Kotatsu, Aniyomi, Komga, HakuNeko, KCC, nhentai-helper, etc.) carry zero creation value and are summarized in the Ignore section, not enumerated.

Route key: **adopt** = C++ usable as-is · **sidecar** = external process Crow calls · **model swap** = ONNX weights into existing `OnnxAiEngine` · **oracle** = read patterns/architecture, reimplement · **competitor** = study UX/positioning, adopt nothing.

---

## 1. Photo-to-Pose and motion capture

| Repo | Lang ★ | Status | Path | Use for Crow |
|---|---|---|---|---|
| `squall01337/mixamo-llm-mocap` | Python 373★ | cloned | `ml-ai\squall01337\mixamo-llm-mocap` | **Tier 1, #1 new find.** Locked-camera video (filmed or AI-generated) → clean FK animation via GVHMR estimator, spec-driven retarget to any rig, agent-scriptable. Route: **sidecar** true-3D mocap upgrade for Photo-to-3D-Pose (today Crow is MoveNet 2D 17-point + kalidokit foreshortening depth). |
| `nv-tlabs/kimodo` | Python | cloned | `languages\nv-tlabs\kimodo` | NVIDIA kinematic motion diffusion model, 700h mocap, text-to-motion + kinematic keyframe controls, SMPL-X variants, retargeting via GMR. Route: **sidecar** text/keyframe → motion generator feeding a `.vrma` pose library — a whole new pose source Crow does not have. |
| `CMU-Perceptual-Computing-Lab/openpose` | C++ 34,496★ | cloned | `ml-ai\CMU-Perceptual-Computing-Lab\openpose` | Body/face/hand/foot keypoints. Route: pose-estimator benchmark oracle vs MoveNet (do not vendor wholesale; use as accuracy reference). |
| `ultralytics/ultralytics` | Python 62,577★ | cloned | `ml-ai\ultralytics\ultralytics` | YOLO pose/segmentation family. Route: pose + segmentation oracle; weights drop history for Crow ONNX registry comparisons. |
| `eth-siplab/EgoExoMoCap` | Python 155★ | cloned | `ml-ai\eth-siplab\EgoExoMoCap` | ECCV2026 distributed ego-exo human mocap from head-mounted devices. Reference only (needs HMD hardware). |
| `ChenFengYe/SportsCap` | Python 151★ | cloned | `ml-ai\ChenFengYe\SportsCap` | IJCV2021 monocular 3D human mocap. Old; superseded by GVHMR/mixamo pattern. Reference only. |
| `freemocap/freemocap` | TS 10,783★ | pending | not cloned | Browser mocap system. Technically usable as pose oracle once cloned; not read this session. |

## 2. Hands, face, expression

| Repo | Lang ★ | Status | Path | Use for Crow |
|---|---|---|---|---|
| `harlanhong/awesome-talking-head-generation` | list 1,939★ | cloned | `misc\harlanhong\awesome-talking-head-generation` | Curated talking-head / face-animation list (blendshape, facial animation, lip sync). Pointer list for expression-blendshape work. |
| `yfeng95/PRNet` | Python 5,020★ | cloned | `languages\yfeng95\PRNet` | 3D face reconstruction + dense alignment (ECCV2018). Oracle for face-landmark → expression mapping vs Crow kalidokit solver. |
| `bytedance/LatentSync` | Python 6,145★ | cloned | `languages\bytedance\LatentSync` | Lip-sync diffusion. Borderline: lip/expression reference only. |

## 3. VRM / glTF loading

| Repo | Lang ★ | Status | Path | Use for Crow |
|---|---|---|---|---|
| `jkuhlmann/cgltf` | C 2,012★ | cloned | `languages\jkuhlmann\cgltf` | Single-file glTF loader. Oracle/fallback comparator vs Crow `GlbVrmLoader` (fastgltf bridge already covers the fast path; cgltf is the tiny-footprint reference). |
| `donmccurdy/glTF-Transform` | TS 1,988★ | cloned | `languages\donmccurdy\glTF-Transform` | Mesh dedup/compression/optimization patterns for VRM asset preprocessing. Oracle. |
| `pixiv/three-vrm` | TS 2,220★ | cloned (worktree path unreliable) | `languages\pixiv\three-vrm` | Canonical VRM 0.0/1.0 semantics (MToon, expressions, humanoid bones) in TypeScript. Semantic oracle for Crow `NormalizedBoneRig` — TS, not embeddable in C++. |

## 4. Anime NPR, halftone, line art

| Repo | Lang ★ | Status | Path | Use for Crow |
|---|---|---|---|---|
| `Mukosame/Anime2Sketch` | Python 2,134★ | cloned | `ml-ai\Mukosame\Anime2Sketch` | Sketch/line extraction from anime illustration. Already in CLAUDE §43 plan; vault copy cloned and readable. Route: lineart-extraction candidate alongside AniLines/MangaLineExtraction. |
| `agmmnn/awesome-blender` | list 7,444★ | cloned | `docs\agmmnn\awesome-blender` | Blender addons list mentioning toon shader, spring bone, sculpt brush, cutout. Pointer list only. |
| `michidk/Unity-Script-Collection` | C# 6,379★ | cloned | `games\michidk\Unity-Script-Collection` | Unity scripts incl. outline shader / IK solver / transform gizmo patterns. HLSL/C# oracle notes only. |
| `pyang5166/gbro-collage-broll` | Python 1,411★ | cloned | `languages\pyang5166\gbro-collage-broll` | Halftone B-roll skill. Marginal — halftone placement reference at most. |

## 5. Diffusion, control, AI finish

| Repo | Lang ★ | Status | Path | Use for Crow |
|---|---|---|---|---|
| `leejet/stable-diffusion.cpp` | C++ 7,708★ | cloned | `ml-ai\leejet\stable-diffusion.cpp` | **Tier 1.** Only C++ diffusion engine in the vault (GGML SD/FLUX/ControlNet, ≤4GB VRAM class). Route: **adopt** as Crow Path B/C local bridge target (Crow already has the CLI bridge pattern; this is the engine). |
| `Comfy-Org/ComfyUI` | Python 137,945★ | cloned | `ml-ai\Comfy-Org\ComfyUI` | Backend Crow already reaches via `LocalGatewayClient`. Keep as the local-workflow backend. |
| `artokun/comfyui-mcp` | TS 830★ | cloned (catalog says pending; worktree readable) | `os-infra\artokun\comfyui-mcp` | Drives ComfyUI with any LLM via MCP, ControlNet + IP-Adapter workflows. Route: agent/MCP control pattern for Crow assist gateway. |
| `ShmuelRonen/FluxKontextCreator` | Python 83★ | cloned | `languages\ShmuelRonen\FluxKontextCreator` | ComfyUI nodes for FLUX Kontext text editing + multi-image fusion via BFL API. Route: reference workflow for Crow BYOK FLUX finish pass. |
| `Acly/krita-ai-diffusion` | Python 10,728★ | cloned | `languages\Acly\krita-ai-diffusion` | Krita + ComfyUI inpaint/outpaint UX. Route: UX patterns for Crow AI finish inpaint flow (read patterns, reimplement in Qt). |
| `TencentARC/PhotoMaker` | Python 10,090★ | cloned | `languages\TencentARC\PhotoMaker` | Stacked ID-embedding human photo customization. Identity-guidance reference for AI finish. |
| `bytedance/InfiniteYou` | Python 2,685★ | cloned | `ml-ai\bytedance\InfiniteYou` | Identity-preserved recrafting on FLUX DiT. Identity-guidance reference; competitor-adjacent tech. |
| `lllyasviel/Fooocus` | Python 53,548★ | cloned | `languages\lllyasviel\Fooocus` | Gradio SD GUI. Reference only — Crow backend is ComfyUI/stable-diffusion.cpp. |

## 6. Depth, segmentation, matting

| Repo | Lang ★ | Status | Path | Use for Crow |
|---|---|---|---|---|
| `DepthAnything/Depth-Anything-V2` | Python 9,225★ | pending | not cloned (weights already in Crow ONNX registry) | Monocular depth estimator; Crow already runs `depth_anything_v2_vits.onnx` via DirectML. Vault copy not needed. |
| `DepthAnything/Video-Depth-Anything` | Python 2,366★ | pending | not cloned | Temporally consistent depth. Animatic/backdrop-depth reference if cloned. |
| `facebookresearch/sam2` | Python 20,237★ | pending | not cloned | Segment Anything 2. Upgrade oracle for Crow cutout/magic-wand masking. |
| `facebookresearch/segment-anything` | Python 55,030★ | cloned | `languages\facebookresearch\segment-anything` | SAM v1. Cutout reference (Crow already has ONNX foreground cutout). |
| `ultralytics/yolov5` | Python 58,181★ | cloned | `ml-ai\ultralytics\yolov5` | Detection/segmentation reference family. |
| `PeterL1n/RobustVideoMatting` | Python 9,561★ | cloned | `ml-ai\PeterL1n\RobustVideoMatting` | ONNX video matting. Foreground-cutout oracle for reference-image backdrops. |

## 7. Manga import, OCR, bubble detection

Crow `MangaPageImporter` today segments by naive luminance/gutter thresholds (word "bubble": 0 mentions in file). This group is the direct upgrade path.

| Repo | Lang ★ | Status | Path | Use for Crow |
|---|---|---|---|---|
| `koharu-rs/koharu` | Rust 6,356★ | cloned | `ml-ai\koharu-rs\koharu` | **Tier 1.** ML-powered manga translator in Rust (detection + OCR + inpaint pipeline). Route: detector/OCR oracle; adopt detector as ONNX model into Crow (Crow already runs a comic-text-detector ONNX as its 7th model). |
| `kha-white/manga-ocr` | Python 2,809★ | cloned | `ml-ai\kha-white\manga-ocr` | Japanese manga OCR model. Route: **model swap** candidate for importer OCR. |
| `VoxelCubes/PanelCleaner` | Python 486★ | cloned | `ml-ai\VoxelCubes\PanelCleaner` | ML text detection + mask generation to clean speech bubbles. Directly relevant to importer bubble handling. |
| `ciddwd/overlay-translator` | Kotlin 1,025★ | cloned | `apps\ciddwd\overlay-translator` | Bundled bubble detector erases source text + repairs background + fits horizontal/vertical translation; orientation detection routes horizontal/vertical/rotated text; furigana ruby filtered. Strong vertical-bubble importer reference. |
| `dominostars/playtranslate` | Kotlin 1,285★ | cloned | `apps\dominostars\playtranslate` | Android screen/manga translator: furigana mode, Japanese OCR refinement for stylized and **vertical** text, manga-ocr pack. Vertical-text OCR + furigana reference. |
| `dmMaze/BallonsTranslator` | Python 5,213★ | cloned | `ml-ai\dmMaze\BallonsTranslator` | Text detection/OCR/inpainting pipeline. Reference pipeline for importer stages. |
| `ogkalu2/comic-translate` | Python 2,974★ | cloned | `languages\ogkalu2\comic-translate` | Bubble detection noted in README. Importer-stage reference. |
| `DCY1117/MangaQuick` | Jupyter 87★ | cloned | `languages\DCY1117\MangaQuick` | Streamlit manga auto-translator (small degree project). Importer reference. |
| `marco0antonio0/translate-manga-br` | TS 32★ | cloned | `languages\marco0antonio0\translate-manga-br` | Local-first bubble detection + OCR + editable web editor. Importer UX reference. |
| `jedzqer/manga-translator-android` | Kotlin 485★ | cloned | `languages\jedzqer\manga-translator-android` | Android manga translator. Mobile OCR reference. |
| `meangrinch/MangaTranslator` | Python 345★ | cloned | `languages\meangrinch\MangaTranslator` | Manga translator (small). Reference only. |
| `taingph2502/MangaTrans-CLI` | Python 0★ | cloned | `languages\taingph2502\MangaTrans-CLI` | Tiny CLI translator. Reference only. |

## 8. Text/image-to-3D props

| Repo | Lang ★ | Status | Path | Use for Crow |
|---|---|---|---|---|
| `Tencent-Hunyuan/Hunyuan3D-2` | Python 15,142★ | cloned | `languages\Tencent-Hunyuan\Hunyuan3D-2` | **Tier 1.** Text/image → `.glb` backend for Crow `prop_to_3d_glb` assist job (already CLAUDE §43 plan; vault copy readable). |
| `Tencent-Hunyuan/Hunyuan3D-1` | Python 3,493★ | cloned | `languages\Tencent-Hunyuan\Hunyuan3D-1` | v1 sibling; weaker, superseded by v2. |
| `microsoft/TRELLIS` | Python 13,979★ | cloned (worktree not at expected path) | `languages\microsoft\TRELLIS` (catalog-cloned, not reliably readable) | Image → 3D (TRELLIS.2 line). Treat as catalog-only until located; v2 reference. |
| `One-2-3-45/One-2-3-45` | Python 1,716★ | cloned | `languages\One-2-3-45\One-2-3-45` | Single image → 3D mesh. Prop-generation reference. |
| `img2threejs/img2threejs` | Python 18,254★ | cloned | `languages\img2threejs\img2threejs` | Rebuilds a reference-image object as code-only procedural model. Route: procedural-prop pattern vs Crow `StagePropFactory`. |
| `lightningpixel/modly` | TS 8,218★ | cloned | `os-infra\lightningpixel\modly` | Local AI image-to-3D mesh tool mentioning Hunyuan3D/TripoSG. UX reference for prop generation flow. |
| `speridlabs/idol-sdk` | Python 1,051★ | pending | not cloned | Image → 3D Gaussians SDK. Catalog-only. |

## 9. Gizmo, viewport, mesh tools

| Repo | Lang ★ | Status | Path | Use for Crow |
|---|---|---|---|---|
| `john-chapman/im3d` | C++ 1,296★ | cloned | `languages\john-chapman\im3d` | **Verified real C++.** Small self-contained immediate-mode 3D gizmo library (`im3d.h/.cpp`, API-agnostic). Direct comparator/alternative to Crow's vendored tinygizmo — read source, steal patterns or A/B against tinygizmo. |
| `r-lyeh/single_file_libs` | list 10,028★ | cloned | `misc\r-lyeh\single_file_libs` | Single-file C/C++ library index mentioning polygon clipping/triangulation, cgltf, tinygizmo. Pointer list for vector-geo/gizmo dependencies. |
| `stevinz/awesome-game-engine-dev` | list 1,431★ | cloned | `docs\stevinz\awesome-game-engine-dev` | Engine-dev curated list (sculpt, mesh optimization/simplification entries). Pointer list. |
| `ssloy/tinyraytracer` | C++ 5,385★ | bare `.git` | `learning\ssloy\tinyraytracer.git` | Tutorial raytracer. Not filesystem-readable in vault; catalog-only. |
| `RayTracing/raytracing.github.io` | HTML 10,699★ | cloned | `learning\RayTracing\raytracing.github.io` | Ray Tracing in One Weekend book repo. Tutorial reference for BVH/AO basics vs Crow `MeshRaytracerBvh`. |

## 10. Physics, cloth, spring bones

| Repo | Lang ★ | Status | Path | Use for Crow |
|---|---|---|---|---|
| `jrouwe/JoltPhysics` | C++ 11,745★ | cloned | `games\jrouwe\JoltPhysics` | Already vendored by Crow (`third_party/joltphysics`). Vault copy redundant. |
| `godot-jolt/godot-jolt` | C++ 2,577★ | cloned | `games\godot-jolt\godot-jolt` | Godot Jolt integration patterns. Redundant given Crow vendors Jolt directly. |
| `gszauer/GamePhysicsCookbook` | C++ 1,089★ | cloned | `languages\gszauer\GamePhysicsCookbook` | C++ linear algebra + collision cookbook (book code, incl. verlet/soft-body recipes). Reference vs Crow `JoltClothHairSolver`. |
| `jasonwebb/morphogenesis-resources` | list 2,295★ | cloned | catalog domain (verify path) | Resources list mentioning verlet/cloth. Pointer list. |

## 11. Drawing, vector, text, export references

| Repo | Lang ★ | Status | Path | Use for Crow |
|---|---|---|---|---|
| `aseprite/aseprite` | C++ 40,167★ | cloned | `languages\aseprite\aseprite` | Pixel-art editor in C++. Tile/brush UX oracle only (different domain: raster pixels vs Crow vector ink). |
| `storytold/photocraft` | Rust 65,222★ | cloned | `languages\storytold\photocraft` | Clean-room Photoshop reimplementation in Rust: real PSD/layers/masks/brushes. PSD-spec oracle vs Crow `PsdExporter` (zero code reuse). |
| `storytold/vectorcraft` | Rust 9,496★ | cloned | `languages\storytold\vectorcraft` | Clean-room vector editor in Rust (bezier/curve editing). Vector-tool architecture oracle. |
| `storytold/designcraft` | Rust 4,237★ | cloned | `languages\storytold\designcraft` | Clean-room InDesign in Rust: page layout/publishing, PDF/X-4 + PDF/A-2b + EPUB export, CMYK swatches, SIMD rendering, COW undo. **Page/publishing architecture oracle** vs Crow PageSpec/export pipeline — strongest publishing reference in the vault. |
| `storytold/filmcraft` | Rust 14,265★ | cloned | `languages\storytold\filmcraft` | Clean-room Premiere Pro in Rust (bezier/curve editor signals). Animatic-timeline UX oracle. |
| `openscad/openscad` | C++ 10,459★ | cloned | `os-infra\openscad\openscad` | C++ CAD application using HarfBuzz + FreeType. Integration reference for Crow's vendored harfbuzz/freetype shaping. |
| `vercel/satori` | TS 14,094★ | cloned | `web\vercel\satori` | HTML/CSS → SVG using HarfBuzz text shaping. Shaping oracle (JS, reference only). |
| `lovell/sharp` | JS 32,768★ | cloned | `media\lovell\sharp` | Node image pipeline with ICC profile + TIFF handling. JS pipeline reference (Crow is C++ lcms2/TiffWriter already). |
| `KDE/krita` | C++ 10,565★ | pending | not cloned | Painting application, GPL-3.0. Oracle only — the reference implementation for brush/layer behavior; never fork for Crow architecture (CLAUDE §6 rejected-alternatives rationale stands). |
| `fffaraz/awesome-cpp` | list 73,850★ | cloned | `docs\fffaraz\awesome-cpp` | C++ library list mentioning harfbuzz/freetype/text shaping. Pointer list only. |

## 12. Avatar / VTuber runtime

| Repo | Lang ★ | Status | Path | Use for Crow |
|---|---|---|---|---|
| `Open-LLM-VTuber/Open-LLM-VTuber` | Python 14,140★ | cloned | `ml-ai\Open-LLM-VTuber\Open-LLM-VTuber` | VRM VTuber runtime (v2 rewrite in progress). VRM display/expression runtime reference. |
| `SugarcaneDefender/z-waif` | Python 603★ | cloned | `languages\SugarcaneDefender\z-waif` | Local AI waifu with VTube Studio integration + RAG memory. Marginal: expression/avatar runtime patterns. |
| `jofizcd/Soul-of-Waifu` | Python 1,400★ | cloned | `languages\jofizcd\Soul-of-Waifu` | VRM avatar AI companion. VRM loading/expression reference. |
| `shinyflvre/Mate-Engine` | ShaderLab 3,774★ | pending | not cloned | Unity VRM desktop-mate app. Catalog-only; VRM-on-desktop UX reference if cloned. |
| `duixcom/Duix-Mobile` | C++ 8,279★ | bare `.git` | `languages\duixcom\Duix-Mobile.git` | Real-time digital-human/avatar (C++). Not filesystem-readable in vault; catalog-only. |

## 13. Competitor and research intel (study, adopt nothing)

| Repo | Lang ★ | Status | Path | Why it matters |
|---|---|---|---|---|
| `jianzongwu/DiffSensei` | Python 940★ | pending | not cloned | CVPR2025 customized manga generation (MLLM + diffusion, MangaZero). The brainstorm's hero project; 24GB-class research prototype, no productized long-series tool. Intel only. |
| `UllrAI/CineGen-ShortDrama` | TS 554★ | cloned | `languages\UllrAI\CineGen-ShortDrama` | Browser AI manga videos / motion comics / animatics workbench. Actual competitor UX. |
| `HBAI-Ltd/Toonflow-app` | TS 17,992★ | cloned | domain per catalog | AI short-drama/motion comic, script → storyboard. Competitor. |
| `ArcReel/ArcReel` | Python 5,539★ | cloned | domain per catalog | Novel → character/scene/prop AI video workbench. Competitor-adjacent. |
| `LingyiChen-AI/AIComicBuilder` | TS 1,919★ | cloned | domain per catalog | Script → animated comic video. Competitor. |
| `xeronsh/KomaSlate` | TS 414★ | cloned (worktree not at expected path) | `ml-ai\xeronsh\KomaSlate` | "Local-first non-destructive AI storyboard workbench" — closest positioning match to Crow's thesis. Study UX/positioning. |
| `ahmet360/manga-studio` | Python 11★ | pending | not cloned | FastAPI + ComfyUI + local LLM script → lettered pipeline. Same-name project; catalog-only intel. |
| `BotTony329/mangaharness` | TS 6★ | pending | not cloned | Local-first AI manga harness, reusable characters, non-destructive editor (the brainstorm's "Kumanga" pattern). Catalog-only intel. |

## 14. Curated lists worth keeping open

| Repo | Lang ★ | Status | Path | Use |
|---|---|---|---|---|
| `SerialLain3170/AwesomeAnimeResearch` | list 1,254★ | cloned | `docs\SerialLain3170\AwesomeAnimeResearch` | Anime/comics research list; points onward to `emanuelevivoli/awesome-comics-understanding`. |
| `devanshutak25/3d-resources` | list 992★ | cloned | domain per catalog | 3D resources list (mocap entries noted in scan). |
| `timzhang642/3D-Machine-Learning` | list 10,205★ | cloned | domain per catalog | 3D ML paper/code list. |
| `amusi/CVPR2026-Papers-with-Code` | list | cloned | domain per catalog | Paper index; skim for pose/depth additions. |

## Negative results (verified absences)

- **No IK-solver repo** in the vault beyond Crow's already-vendored `ozz-animation`. IK groups scored zero in both passes.
- **No speedline/focus-line repo.** Zero hits.
- **No drawing/brush/stylus engine repo** usable for Crow's vector ink (aseprite is a pixel editor; libmypaint is not in the vault). Drawing-forever = Crow's own `StrokeEngine` + vendored libmypaint.
- **The vault does not contain Crow's actual C++ stack.** Confirmed absent from catalog: `spnda/fastgltf`, `microsoft/DirectXTex`, `SRombauts/SQLiteCpp`, `wolfpld/tracy`, `harfbuzz/harfbuzz`, `freetype/freetype`, `mm2/Little-CMS`, `AngusJohnson/Clipper2`, `ddiakopoulos/tinygizmo`, `vrm-c/UniVRM`, `lilxyzw/lilToon`, `open-mmlab/mmpose`, `Tau-J/rtmlib`, `yeemachine/kalidokit`, `facebookresearch/wilor`, `IDEA-Research/DWPose`, `Stability-AI/stable-fast-3d`, `VAST-AI-Research/TripoSG`, `zeux/meshoptimizer`, `jbikker/tinybvh`, `blend2d/blend2d`, `mypaint/libmypaint`. Crow's stack came from `docs/research/2026-12-25-github-repo-deep-research.md` (CLAUDE §43), which remains the superior curated source. The vault (`C:\starred-full\PLAN.md` is the StarMind agent plan) was built as search evidence for a different project.
- **Zero README hits** across 4,900 worktrees for: `mtoon`, `dwpose`, `spring bone`, `tinybvh`, `blend2d`, `littlecms`, `psd sdk`, `vector eraser`, `stroke stabilizer`, `one-euro`, `balloon detection`, `toon shader`, `autorigger`. The vault simply does not index Crow's niche.

## Ignore summary

~124 manga/comic catalog hits are dominated by readers, downloaders, converters, and translators-for-consumption (mihonapp/mihon, Kotatsu, aniyomi, komga, hakuneko, KCC, nhentai-helper, OpenComic, etc.) — zero manga-*creation* value. Medical SAM2 forks (`SOTA-MedSeg`, `Medical-SAM2`), satellite-imagery lists, and datascience link-lists matched segmentation terms and were dropped at verification.

## Bottom line for Crow

1. **Tier 1 adopt/sidecar:** `leejet/stable-diffusion.cpp` (C++ engine), `squall01337/mixamo-llm-mocap` + GVHMR (true-3D pose sidecar), `nv-tlabs/kimodo` (text→motion pose source), `koharu-rs/koharu` + `kha-white/manga-ocr` (importer upgrade), `Tencent-Hunyuan/Hunyuan3D-2` (prop backend, already planned).
2. **Tier 1 patterns to steal:** `john-chapman/im3d` (C++ gizmo comparator vs tinygizmo), `artokun/comfyui-mcp` (agent control), `ShmuelRonen/FluxKontextCreator` (FLUX finish workflow), `storytold/designcraft` (page/publishing architecture), `Acly/krita-ai-diffusion` (inpaint UX).
3. **Everything else is oracle or competitor intel.** The vault's real value to Crow is pose/mocap sidecars and importer ML — not new C++ dependencies. Crow's core stack is already vendored from better sources.

## 15. Deeper pass 2026-12-27 (full-README + filename)

Method: Pass A re-read **4,810 worktree READMEs at full length (300k-char cap**, vs 14k in passes 1–2) with expanded subsystem term groups, catalog name+description scored for all 8,053 rows (so pending/bare rows were covered at catalog level), then deduped against §§1–14. Raw result: **236 new candidates scoring ≥6**; most were substring false positives (`matting` inside `formatting`, `epub` in generic lists, medical/satellite segmentation) dropped at verification. Pass C: filename-token scan (gizmo/brush/stroke/halftone/speedline/storyboard/balloon/bubble/blendshape/retarget/mocap/lineart/…), depth ≤3, skipping `node_modules/.git/target/build/vendor`, over 4,816 cloned repos → 144 hits ≥6, of which the **only new real find is `darkly-art/darkly`** (score 98, stroke-replay test files); the rest are false positives (`instagram/iglistkit` iOS storyboards, `ionic-team/ionicons` balloon/brush icons, chart `stroke` assets, bubble-UI articles).

| Repo | Lang ★ | Status | Path | Use |
|---|---|---|---|---|
| `darkly-art/darkly` | Rust 378★ | cloned | `design\darkly-art\darkly` | **First real drawing-editor repo in the vault** (supersedes the drawing negative above as an oracle, not adoptable C++): brush engine, magic wand, clipping/layer masks, blend modes; ships stroke-replay matrix fixtures (`recorded_curvy_stroke`, dry/smudge) — direct comparator/test oracle for Crow `StrokeEngine`/`VectorEraser`. |
| `zyddnys/manga-image-translator` | Python 10,508★ | cloned | cloned under `zyddnys` (catalog domain) | One-click manga/image translation pipeline: text detection, OCR incl. vertical text, inpainting, typesetting. Importer Tier-1 oracle/pipeline vs Crow's threshold importer (`MangaPageImporter`). |
| `P4ST4S/AutoScanlate-AI` | Go 35★ | cloned | `ml-ai\P4ST4S\AutoScanlate-AI` | Fully local GPU manga auto-translate: YOLO detection + MangaOCR + Qwen translation + smart typesetting, no external APIs. Importer comparator (sidecar only). |
| `storytold/lightcraft` | Rust 13,253★ | cloned | `media\storytold\lightcraft` | Non-destructive photo editor in pure Rust (PSD/layers/segmentation) — new storytold sibling; non-destructive-stack oracle. |
| `storytold/pdfcraft` | Rust 15,086★ | cloned | `languages\storytold\pdfcraft` | PDF reader/editor from scratch (blend modes, PDF/X) — oracle vs Crow `PdfPageBoxPatch`/`BookPublisher`. |
| `storytold/effectcraft` | Rust 7,037★ | cloned | `languages\storytold\effectcraft` | Motion graphics/compositing, bezier curve editor, face tracking — `AnimaticDialog` compositing oracle (Tier 2). |
| `lettier/3d-game-shaders-for-beginners` | C++ 19,964★ | cloned | `games\lettier\3d-game-shaders-for-beginners` | Step-by-step SSAO/DOF/lighting/normal-mapping tutorial (cel-shading section surfaced in catalog pass) — generic HLSL oracle vs `LtMangaRenderer` (Tier 2). |
| `soruly/awesome-acg` | list 1,479★ | cloned | domain per catalog | Curated Anime/Comic/Game tech list (image generation/processing/recognition sections; sketch-extract + furigana entries) — pointer list. |
| `walterlow/freecut` | TS 2,270★ | cloned | `web\walterlow\freecut` | Browser multi-track video editor, local-first, bezier/blend — timeline UX oracle vs `AnimaticDialog` (Tier 2). |
| `StefanoCecere/awesome-opensource-unity` | list 2,280★ | cloned | domain per catalog | Pointer list: transform-gizmo, outline-shader, AO, mesh-decimation entries. |
| `livliv-dev/player` | TS 1,503★ | pending (catalog only) | — | Lightweight 2.5D character player: lip sync + webcam face tracking. Not on disk; catalog note only. |

Dropped after README-head verification (no concrete Crow route): `JimLiu/baoyu-skills` (agent-skills collection; Crow relevance unproven), `Blizaine/Maestro` + `generalizingai/OpenStudio` (generic AI video/image studios), `alexgreensh/anidoodle` (code-art toy), `davidakpele/wifi-densepose` (WiFi pose novelty), `storytold/cadcraft` (verified AutoCAD clone — hatching/dimensions only), `storytold/deckcraft`/`soundcraft` (slides/audio siblings). Updated negatives: still **no IK-solver and no speedline repo** anywhere in the vault; the drawing-engine negative is softened only by `darkly-art/darkly` above (Rust, oracle-only).

## 16. Integration log 2026-12-27 (from starred-full finds → Crow code)

What was actually wired into the codebase after the scan (all five items requested):

| # | Item | Where | What it does now |
|---|---|---|---|
| 1 | DWPose whole-body 133 runtime | `src/ai/OnnxAiEngine.h/.cpp` | Registry entry `dwpose_wholebody` → `dw-ll_ucoco_384.onnx` (installed locally, 6/7 models ready; downloadable from Model Manager). Real contract: `[1,3,384,288]` input + dual SimCC outputs `simcc_x [1,133,576]` / `simcc_y [1,133,768]`. `estimateWholeBodyKeypoints()` runs 288×384 letterbox + NCHW ImageNet-normalised inference on DirectML/CPU, decodes SimCC argmax/2, maps COCO-WholeBody 133 → `WholeBody133Keypoints` (body 0–16, hands 91–111 / 112–132, `hasHands` gate, face deliberately not fed to solver). `estimateWholeBodyPose()` prefers DWPose over MoveNet when the weight file is present. RTMW3D reuses the same 133 contract (no fabricated URL). |
| 2 | WiLoR / HaMeR-ready hands | `src/ai/KalidoPoseSolver.cpp` (pre-existing) + DWPose/sidecar sources | 21-point hand solver already emits 30 finger bones (`solveWholeBody133` → `left/right{Thumb..Little}{Proximal,Intermediate,Distal}`); previously dead because MoveNet supplied no hands. Now fed by DWPose 133 output or sidecar JSON. No MANO/SMPL weights bundled. |
| 3 | Bubble detector in importer | `src/app/io/MangaPageImporter.cpp` (verified pre-existing, no change) | `detectMangaTextAndBalloons(src, 0.40f)` already wired: class 0 outer bubbles → `SpeechBalloonNode` (page-normalized rect, IoU>0.35 dedup), class 1 text bubbles filtered, BFS enclosed-white fallback kept. Balloon **text is still the placeholder `…`** (no OCR in importer). |
| 4 | GVHMR / kimodo sidecar (true 3D mocap) | `src/ai/PoseSidecar.h/.cpp`, `scripts/pose_sidecar.py` | `parseWholeBodyJson()` pure parser (`{body[17], left_hand[21], right_hand[21], face[68]}` optional); `runPoseSidecar()` spawns `python`/`py -3 scripts/pose_sidecar.py --image … --out …` with explicit errors. Bridge accepts a user-supplied `--backend-cmd` (or `CROW_POSE_BACKEND_CMD`) writing the contract JSON, or thin user adapters `crow_gvhmr_adapter.py` / `crow_kimodo_adapter.py` / `crow_wilor_adapter.py` exposing `estimate(image_path, text="")`; SMPL-24→COCO-17 mapping and projection guidance are in the script docstring. No weights/backends bundled; absent backends fail with a clear `{error}` message. |
| 5 | Hunyuan3D / TRELLIS local gateway | `src/ai/AssistGateways.h/.cpp` | `estimateAssistCost()` treats `hunyuan3d`/`trellis` as local-free ($0). `LocalGatewayClient` prop branch speaks Gradio queue API: client-generated `session_hash` in POST `/gradio_api/queue/join` → poll `/gradio_api/queue/data?session_hash=…` SSE (up to two 180 s reads) → parse every `data:` line for `.glb` `url`/`path` (with Gradio `/gradio_api/file=` resolution) → download `.glb` → `blobs/ai_prop_<sha16>.glb` + `resultPayload{glbBase64, savedGlbPath, provenanceKind:art_ai, provenanceTag:local_<provider>}`. Defaults `http://127.0.0.1:7860` (hunyuan3d) / `:7861` (trellis); `payload.endpointUrl` / `fnIndex` / `gradioData` override. Pure helpers `buildGradioQueueJoinPayload()` / `extractGradioGlbUrls()` are unit-tested. Note: no production UI code currently instantiates `LocalGatewayClient`/`HttpByokGatewayClient` (only tests call `setGatewayClient`), a pre-existing architectural gap — this branch is reachable through the gateway API/tests, not yet from a dock button. |

Pre-existing bug found and fixed while verifying: `ProjectStore::deserializeDocument()` returned empty `toolState.brushPresets` for legacy project files without a `toolState` block; loading such a project wiped the session's default brush presets, making the brush dynamics sliders (`analogGrain`/`smoothing`) no-ops (surfaced by GUI test `G25`). Fixed once at ingestion in `deserializeDocument()` by falling back to `makeDefaultProjectDocument()` presets.

Regression tests added: `#368` (DWPose 133 decode straight vs curled finger → 30 finger bones, 0° vs ≥80°), `#369` (sidecar JSON parser valid/invalid), `#370` (hunyuan3d/trellis local-free cost + Gradio payload/GLB-url helpers), `#371` (importer 4-panel synthetic page: balloons page-normalized, centers inside owning panels), `#372` (optional live DWPose ONNX inference smoke test when weights are installed), `#373` (`PoseSidecar::runPoseSidecar` end-to-end QProcess bridge with a fake backend script + missing-script rejection), `#374` (optional live Gradio prop gateway test gated on `CROW_TEST_GRADIO_ENDPOINT`).

Observed verification (2026-12-27, `scripts/build-quick.ps1`):
- `-Action build` → `EXIT 0`, zero first-party warnings.
- `-Action selftest` → `EXIT 0`; log `studio-2026-12-27.log`: `Self-test 358 ... 7 models ready=6`, `Self-test 372 [DWPose live]: provider=DirectML GPU (DWPose) hands=0`, `Self-test PASS (377/377 assertions verified)` and `Self-test GUI PASS (46/46 assertions verified)`. With `gradio 6.34.0` installed and a local Gradio 6 server serving a `.glb`, setting `CROW_TEST_GRADIO_ENDPOINT=http://127.0.0.1:7860` runs `#374`: `Self-test 374 [Gradio prop live]: saved=.../blobs/ai_prop_8511ff2534f22105.glb`, `Self-test PASS (378/378 assertions verified)`.
- Note: `-Action selftest` does not rebuild; run `-Action build` first after edits.

Post-review hardening (same day): DWPose model path now resolved from the `kModelSpecs` registry instead of a hardcoded filename; Gradio join sends a client-generated `session_hash` and polls SSE with 180 s reads parsing all `data:` lines; `extractGradioGlbUrls()` accepts both `url` and `path` values; `scripts/pose_sidecar.py` rewritten to remove speculative backend imports/skeleton stretching in favour of the explicit command/adapter contract. Rebuilt and re-ran `-Action selftest` after these fixes: log shows `Self-test PASS (375/375 assertions verified)` at 18:57:20 and `Self-test GUI PASS (46/46 assertions verified)` at 18:59:47.

DWPose weights installed + real contract verified (2026-12-27): `dw-ll_ucoco_384.onnx` (134,399,116 bytes) downloaded into `%APPDATA%/MangaStudio/MangaStudio/models/` (now 6/7 models ready). Probed with Python `onnxruntime`: input `[batch, 3, 384, 288]` float NCHW, outputs `simcc_x [1,133,576]` + `simcc_y [1,133,768]`. `estimateWholeBodyKeypoints()` now reads dynamic input dims from the graph, letterboxes 288×384, decodes SimCC argmax/2 with confidence = min peak, and keeps the single-tensor `[133,3]` path for other exports. `LocalAiDock` Photo-to-3D-Pose prefers DWPose whole-body (body + 30 fingers) over MoveNet. Live GPU inference verified in `Self-test 372`.

Not verified in this session (honest limits): GVHMR/kimodo/WiLoR backends (not installed; sidecar command/adapter contract and error paths only), live Hunyuan3D/TRELLIS Gradio server (protocol implemented, not exercised against a running server), importer balloon OCR text. Production wiring (done same day): `MainWindow` now owns a default `LocalGatewayClient` (`setGatewayClient`, blobs root synced on project save/open/load), `LocalGatewayClient` emits reserve/dispatch/reconcile/cancel/refund directly when already on its owning thread (worker result still queued), and the Assist menu exposes “Generate 3D Prop (Local Hunyuan3D / TRELLIS)...” which dispatches `prop_to_3d_glb` and reports the saved `ai_prop_*.glb` path/failure in the status bar; `G11` now pumps events for the off-thread beat job. Gradio 6 protocol verified live (real `gradio 6.34.0` server): join response carries only `event_id` (client-generated `session_hash` works), SSE `process_completed` exposes FileData `{path,url}`. Found and fixed a real bug in that path: `downloadFile()` failed with win32 error 5 when moving over a pre-created `QTemporaryFile`; the gateway now downloads to a fresh unique temp path then removes it. Still untested: an actual Hunyuan3D/TRELLIS model server (protocol stub served a static `.glb`).

### Live Hunyuan3D-2mini-turbo verification (2026-12-27)

- Launched `scripts/hunyuan3d_server.py` against cached `tencent/Hunyuan3D-2mini` (`hunyuan3d-dit-v2-mini-turbo`) using a dedicated venv (`transformers 4.48.3`, `huggingface_hub 0.36.2`, `diffusers 0.32.2`) because global `transformers 5.27.1` changes DINOv2 attention module names and breaks `hy3dgen` state_dict loading.
- Gradio 6 `gr.Image` requires the image input value as `{"path": null, "url": "<data:image/png;base64,...>", "meta": {"_type": "gradio.FileData"}}`; a raw data-URI string is rejected by pydantic `ImageData`. Fixed `buildGradioQueueJoinPayload()` accordingly (live-verified).
- Probe inference on RTX 4070 produced a 960,976-byte `.glb` in 41.7 s.
- Crow live test `#374` with `CROW_TEST_GRADIO_ENDPOINT=http://127.0.0.1:7860` passed: `blobs/ai_prop_aece14b959ffd2d8.glb` saved. Observed log: `Self-test PASS (384/384 assertions verified)` and `Self-test GUI PASS (49/49 assertions verified)`.
- Not finished at time of writing: full-quality `hunyuan3d-dit-v2-0-turbo` weights download, GVHMR/TRELLIS/Kimodo downloads, manual SMPL/SMPLX/MANO body models, TRELLIS CUDA toolkit requirement.


### Full-quality Hunyuan3D-2 turbo validation (2026-12-28)

- Detached server: scripts/hunyuan3d_server.py via Start-Process (PID 57284, http://127.0.0.1:7860), hunyuan_venv Python (transformers 4.48.3, huggingface_hub 0.36.2, diffusers 0.32.2), --model_path tencent/Hunyuan3D-2 --subfolder hunyuan3d-dit-v2-0-turbo --steps 5 --octree 256 on RTX 4070 12 GB (~8.2 GB VRAM), stdout/stderr redirected to hunyuan_full2.out.log/.err.log.
- Root cause of earlier hang: server was started through a cancellable background shell wrapper; cancelling the wrapper broke its stdout pipe, so the Gradio worker blocked writing progress (port still answered HTTP 200, GPU idle 6%, probe got process_starts then heartbeats only). Detaching with Start-Process fixed it.
- Python probe gr_image_probe.py: process_completed at 47.6 s, duration 45.51 s, output .glb 395,376 bytes.
- Crow live test: mangastudio_native.exe --selftest with CROW_TEST_GRADIO_ENDPOINT=http://127.0.0.1:7860 CROW_TEST_GRADIO_TIMEOUT_MS=180000 -> EXIT=0, Self-test 374 [Gradio prop live]: saved=.../blobs/ai_prop_d59a80c1492d1bd1.glb, Self-test PASS (386/386 assertions verified) at 04:18:39.
- Earlier mini-turbo validation: 41.7 s, 960,976-byte .glb.
