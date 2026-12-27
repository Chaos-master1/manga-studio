# Crow Studio Wave 11: Anime-Grade LT & 3D Moat Truth — Implementation Plan

**Goal:** Elevate the 3D VRM → 2D Manga LT pipeline and Stage 3D workflow to print-grade anime ink/tone separation, crash-proof cache/bake safety, full 1024-bone / multi-morph / capsule SpringBone physics, multi-prop socket staging, and §53 WARP golden determinism.

**Spec:** `docs/superpowers/specs/2026-12-24-crow-studio-waves-10-13-design.md` (Wave 11) + `CLAUDE.md` Master Plan v3.0.

## Global Constraints
- C++20, Qt 6.10.3 (`QT_NO_KEYWORDS`: `Q_EMIT`/`Q_SIGNALS`/`Q_SLOTS`), zero `/W4` warnings, MSVC 2022 via `scripts/build-quick.ps1 -Action build`.
- TDD Red → Green per task using in-process `--selftest` and `--selftest-gui` (real exit codes, fresh `StudioLog` PASS lines).
- Never `git commit` or `git push` without explicit per-action user instruction; never commit local third-party `.vrm` files.

## Tasks
1. **Task 1 (HLSL LT Shader & Pass 1.5 Truth):** Separate `instanceId` + `materialId` in RT2, integer `Load()` Sobel/dilation edge pass, pure `#000` ink & halftone dots, lit paper-white skin calibration, dedicated `effectLayer` (`SV_TARGET4`) for bone-selectable speedlines, depth-sorted Pass 1.5 with PCF shadows, per-material `outlineWidthFactor` hull scaling, and cached morph vertex buffers. Tests: `#300`.
2. **Task 2 (Cache Safety, Native Export-Res LT, Live/Baked Safety & StyleFormPack):** `shared_ptr<const VrmModel>` cache ownership, byte-budgeted (`<=256 MB`) render cache, 4096px export LT ceiling, Baked stays Baked with stale-bake detection/badge on edits, AI finish baked onto provenance-tagged layer, `StyleFormPack` live binding + per-panel override + preflight divergence check. Tests: `#301`, `#302`.
3. **Task 3 (GLB/VRM Loader & Expressions):** Full 16-bit `JOINTS_0` (up to 1023), `EXT_texture_webp`, external/data `uri` textures with loud warnings, VRM 1.0 `expressions.custom`, and weighted multi-morph `expressionWeights`. Tests: `#303`.
4. **Task 4 (Multi-Prop Sockets, StageSets, Dutch Roll & True SRS):** `StagePropItem` list with floor snap and hand/head/back bone socket attachment + grip offsets, non-black prop material calibration, reusable `StageSet` presets, camera `rollDeg` Dutch angles, and true 180°-rule SRS reflection flip. Tests: `#304`.
5. **Task 5 (Stage3DDock Selector, Quaternion Gizmo & Persistent Capsule SpringBone):** Character/prop selector in `Stage3DDock`, unclamped quaternion-delta bone gizmo rotation with undo gesture coalescing, VRM 1.0 capsule `tail` colliders, persistent cross-frame Verlet SpringBone simulation + deterministic settle-and-freeze tested on mannequin + optional local real `.vrm`. Tests: `#305`, `G20`.
6. **Task 6 (`.crowchar` Lossless Load & §17 Look Versioning):** Fix `.crowchar` field loss on load (`QSaveFile` atomic), `CharacterLookVersion` snapshots + pinned `characterVersionTag` + `"Update Look Available"` badge + explicit per-panel migration + preflight advisory. Tests: `#306`, `G21`.
7. **Task 7 (§53 WARP Golden SHA-256, VRM Gold Set & Wave 11 Sync):** Bit-identical D3D11 WARP golden hash regression (`#307`), VRM-native multi-angle Gold Set audit (`#308`), visual inspection of rendered PNGs, and `CLAUDE.md` (`§51` + `§64`) update & master copy sync.
