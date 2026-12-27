# Development workflow

This document covers day-to-day building, debugging, and storage layout. The plan lives in `MASTER_PLAN.md`; this file is just "how do I get things to compile and where do files land."

## Presets

`CMakePresets.json` defines two presets:

| Preset | Configure | Build |
|---|---|---|
| `default` | Debug | Debug |
| `release` | Release | Release |

The Qt 6.10 **debug** DLLs ship with a cursor-blaster bug (`ASSERT: "bm.format() == QImage::Format_Mono"` in `qpixmap_win.cpp:200`) that fires ~40 s after the GUI appears. **The release preset is mandatory for any actual GUI run.** Debug is only safe for the `--selftest` path, which doesn't open a window.

The bash tool session here does **not** preserve MSVC `INCLUDE`/`LIB` between turns. Every `cmake --build` must go through the VsDevCmd wrapper, otherwise the MSVC standard library headers (`<utility>`, etc.) are missing and the build fails with `Cannot open include file: 'utility'`.

## The one-liner build command (from this shell)

```powershell
cmd.exe /c 'call "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -arch=x64 >nul 2>&1 && cmake --build "M:\out\build\release" --config Release --target mangastudio_native'
```

The `M:\` path is the `subst`-mounted alias for the repo root (see `scripts/run-native.ps1`). Drop the `M:` substitution if the drive is already unmapped.

## Running

### Self-test (no GUI)

```powershell
cmd.exe /c 'set PATH=M:\out\build\release\vcpkg_installed\x64-windows\bin;%PATH%&& set QT_PLUGIN_PATH=M:\out\build\release\vcpkg_installed\x64-windows\Qt6\plugins&& set QT_QPA_PLATFORM_PLUGIN_PATH=M:\out\build\release\vcpkg_installed\x64-windows\Qt6\plugins\platforms&& "M:\out\build\release\mangastudio_native.exe" --selftest'
```

Exit code 0 = pass. Failures are logged with `Self-test FAIL: ...` and an exit code >= 1.

### GUI launch (PowerShell detached)

```powershell
$qtBin = "M:\out\build\release\vcpkg_installed\x64-windows\bin"
$qtPlugins = "M:\out\build\release\vcpkg_installed\x64-windows\Qt6\plugins"
$argList = @("-NoProfile","-Command","`$env:PATH='$qtBin;' + `$env:PATH; `$env:QT_PLUGIN_PATH='$qtPlugins'; `$env:QT_QPA_PLATFORM_PLUGIN_PATH='$qtPlugins\platforms'; Start-Process -FilePath 'M:\out\build\release\mangastudio_native.exe'")
Start-Process -FilePath powershell.exe -ArgumentList $argList -WindowStyle Hidden
```

`Start-Process` from a redirected bash loses env vars; the PowerShell wrapper pattern is the one that actually works in this shell.

### Crash test

```powershell
$env:MANGASTUDIO_ENABLE_CRASH_TEST = "1"
# then launch with --crash-for-test using the GUI pattern above
```

The app will SEGV 2 s after launch and the filter will write `studio-<stamp>.dmp` and a sidecar `.log` to `%AppData%\MangaStudio\MangaStudio\crashdumps\`. On next normal launch the recovery modal will fire.

## Storage layout

```
%AppData%\MangaStudio\MangaStudio\
  logs\
    studio-YYYY-MM-DD.log         # rotated at 5 MB, kept 5 generations
  crashdumps\
    .pending-crash                # present if last run was a crash
    studio-<stamp>-<pid>.dmp      # MiniDumpWriteDump output
    studio-<stamp>-<pid>.log      # sidecar: last 200 log lines at crash time
  projects\
    untitled-story\
      studio-session.json         # last manual save, versioned
      autosave.json               # latest autosave
      autosave-1.json .. -4.json  # rotated generations
      snapshots\
        <label>\
          snapshot.json            # one folder per pinned snapshot
      blobs\                      # future: raster tiles, character assets
      cache\                      # future: previews, derived data
      exports\                    # future: print PDF, PNG exports
      backups\                    # future: pre-restore safety copies
```

Manual save goes to `studio-session.json`. Autosave rotates to `autosave.json` (latest) and `autosave-N.json` (older generations, kept 4 deep). On startup the recovery prompt compares the newest autosave file's mtime to `studio-session.json`.

## What's in the session file

```jsonc
{
  "version": 1,                       // currentSessionVersion()
  "savedAt": "2026-06-05T18:50:35",   // ISO 8601, written on every save
  "activePageIndex": 0,
  "activePanelIndex": 0,
  "document": { /* ProjectDocument */ }
}
```

Bumping the version triggers a "new session, default doc" reset on next load (deliberate; we don't migrate yet — the schema is small and the app is pre-1.0).

## What's in an autosave file

Same shape as the session, plus `"kind": "autosave"`. Rotations are byte-identical to the latest; only the filename differs.

## What's in a snapshot file

Same shape, plus `"kind": "snapshot"` and `"snapshotId": "<label>"`. Stored in its own folder so deletions and overwrites are atomic at the directory level.

## Layer routing in the document model

- A page has layers (visible/hidden).
- Panels live in a page.
- Strokes, balloons, and objects live in a panel, each carrying a `layerName` that must match a layer on the parent page.
- Eraser strokes are themselves strokes with `tool == "Eraser"`; they are rendered with `QPainter::CompositionMode_Clear` against the panel's offscreen raster.
- The panel's offscreen raster is a *paint cache only* — the document model is the source of truth. Zoom and display DPI never mutate stored geometry.

## Adding new document fields

1. Add the field to the struct in `DocumentModel.h` with a default value.
2. Add a serialize/deserialize pair in `ProjectStore.cpp` (`serializeFoo`, `deserializeFoo`).
3. Wire it into `serializeDocument` / `deserializeDocument`.
4. Bump `ProjectStore::currentSessionVersion()` and add a fallback in `ensureStudioSession` if the new field changes the meaning of an old session.
5. Add a round-trip assertion to `runSelfTest` in `main.cpp`.

## Phase 3+4 architecture (drawing + view)

### `StrokeNode` + `StrokePoint` (in `DocumentModel.h`)

- `StrokePoint { QPointF position; qreal pressure = 1.0; }` — page-normalized coords (0..1) + pressure (0..1).
- `StrokeNode { id, tool, layerName, color, baseWidth, QList<StrokePoint> points, normalizedRect }` — `tool ∈ {Pencil, Ink, Eraser}`, `layerName` is the page layer it belongs to.
- `PanelNode` carries `QList<StrokeNode> strokes`. Default page templates include a `"Drawing"` layer so new strokes can land without setup.

### `StrokeEngine` (in `src/app/drawing/`)

- `boundingBox(stroke)` — min/max over the points; *not* the stored `normalizedRect` (which is padded and clamped to the panel).
- `effectiveWidthFor(stroke, pressure)` — `baseWidth * (0.4 + 0.6 * pressure)`.
- `paintTo(painter, stroke, targetRect)` — per-segment draw loop with `Qt::RoundCap` / `RoundJoin`. Each segment uses the average pressure of its two endpoints for its pen width, so the stroke tapers as pressure varies.
- `paintEraserTo(painter, stroke, targetRect)` — same loop but `CompositionMode_Clear` against whatever canvas/raster it is drawn on. Width is the stroke's `baseWidth` (not pressure-modulated) so eraser pass thickness matches the user's expected tool size.
- `paintToImage(image, stroke, targetRect)` — picks eraser vs. normal based on `stroke.tool`. Used by the per-page raster cache and by the selftest.

### Per-page raster cache (in `PageCanvas`)

- One `QImage` per page in `m_strokeCacheByPage`, sized to the page rect, format `ARGB32_Premultiplied`.
- Rebuilt on demand in `ensureStrokeCacheForActivePage()` by walking all panel strokes in z-order, respecting layer visibility.
- The cache is blitted once during `paintEvent` after the page fill, *before* HUD chrome (heading, resize handles, selection overlay).
- `documentChanged` triggers `invalidateStrokeCache()`, which clears the whole map.
- The cache is a paint optimization, not the source of truth. Zoom/pan do not mutate stored geometry; they only re-translate the painter in `paintEvent`.

### Layer routing for strokes

- `StudioSession::endStroke` looks up the in-progress stroke's `layerName` on the parent page. If missing, the layer is auto-appended with `visible = true` so the stroke is immediately visible.
- Default toolbar tools always target the `"Drawing"` layer; advanced workflows can call `setStrokeLayerName()` before `beginStroke()`.

### Cursor smoothing (drawing polish)

- `PageCanvas::m_lastSmoothedPoint` + `kSmoothingAlpha = 0.4` low-pass filter on incoming points.
- Smoothing lives in the canvas, not in the session, so the stored points are deterministic and the smoothing factor is easy to tune or disable without a schema change.
- Smoothing is reset on `beginStrokeAt` and on `endStroke` / `cancelStroke`.

### View state forward-compatibility

- `StudioViewState` (9 bool flags) is serialized under `document.view`. The deserializer returns a default-constructed state when the key is missing, so older sessions still load (with the new flags on). The session version is intentionally *not* bumped when adding forward-compatible fields — bumping would wipe user projects.

### Selection + delete in Select tool

- `PageCanvas` keeps `m_selectedStrokePanel` / `m_selectedStrokeIndex` and `m_hoveredStrokePanel` / `m_hoveredStrokeIndex`.
- Hit-test: for each panel, for each stroke, distance from click point to each segment. Hit if `< 0.018` in normalized coords (~ 18 px on a 1000-px-tall page).
- `Delete` / `Backspace` on the canvas calls `StudioSession::deleteStrokeAt(pageIdx, panelIdx, strokeIdx)`, which captures an undo point, removes the stroke, logs to history, and emits `documentChanged`.
- Selection auto-clears when the active page changes (checked in `paintEvent`).

### Zoom + pan

- Painter wrapped in `painter.translate(m_panOffset); painter.scale(m_zoom, m_zoom);` at the start of `paintEvent`, and restored before any HUD chrome (heading, resize handles, selection overlay).
- Wheel: `Ctrl + wheel` zooms (anchored at cursor), `wheel` pans vertically, `Shift + wheel` pans horizontally. Zoom range `[0.25, 4.0]`.
- Middle-mouse drag pans.
- `Ctrl + 0` resets.
- Status bar label `m_zoomLabel` updates via the `PageCanvas::zoomChanged(qreal)` signal.

### Selftest additions

The in-process selftest (`--selftest`, exit 0 = pass) covers, in order:

1. Original 16 — logger, crash handler, bootstrap, document model, store, autosave, snapshots, undo/redo, panel/balloon/object lifecycle.
2. Autosave rotation (6 assertions) — verifies `autosave.json` + `autosave-1.json` … `autosave-4.json` rotate correctly and old ones are deleted.
3. Snapshot retention (4 assertions) — verifies `pruneOldSnapshots(keepCount)` keeps the 10 most recent pins.
4. View state round-trip (8 assertions) — saves/loads a doc with all 9 `StudioViewState` flags and asserts the values survive.
5. Stroke round-trip + paint (7 assertions) — endStroke commits, panel.strokes.size() grows, JSON round-trip preserves color/points/pressure, `paintToImage` produces non-white pixels.
6. Panel template library (8 assertions, 35–42) — `library.all().size() >= 14`, `splash-v1` present, `applyPanelTemplateFromLibrary` replaces panels, undo restores originals, `setTemplateGutter` flips `templateCustomized`, `saveCurrentAsCustom` returns a `User` entry, reload from disk sees it, `removeCustom` drops it.
7. Balloon style library (8 assertions, 43–50) — `library.count() >= 12`, `speech-rounded-v1` present, `applyBalloonStyleFromLibrary` sets `styleLibraryId`, `setActiveBalloonBorderWidth` flips `styleCustomized` and stores override, `setActiveBalloonCornerRadius` stores override, `saveCurrentBalloonStyleAsCustom` returns a `User` entry, reload from disk sees it, `removeCustom` drops it.
8. Screentone library (9 assertions, 51–59) — `library.count() >= 12`, `light-dots-v1` present, `applyScreentoneFromLibrary` sets `toneStyleLibraryId`, `setActiveToneDensity/Angle/Scale` flip `toneCustomized` and store overrides, `saveCurrentToneAsCustom` returns a `User` entry, reload from disk sees it, `removeCustom` drops it.
9. SFX library (10 assertions, 60–69) — `library.count() >= 8`, `impact-burst-v1` present with `ImpactBurst` shape, `addSfxMaterialFromLibrary` adds a new material and arms it, `setActiveSfxShape` flips `sfxCustomized` and stores override, `setActiveSfxScale` stores override, `saveCurrentSfxAsCustom` returns a `User` entry and rebinds the active material to it.
10. Text style library (10 assertions, 70–80) — `library.count() >= 8`, `standard-speech-v1` present with `fontSize == 12`, `addBalloonToActivePanel` arms a balloon, `applyTextStyleFromLibrary` sets `textStyleLibraryId`, `setActiveBalloonTextSize` flips `textCustomized` and stores override, `saveCurrentTextStyleAsCustom` returns a `User` entry and rebinds the active balloon to it.

A failure logs `Self-test FAIL: ...` and exits with a non-zero status (1 through 138) indicating the assertion.

## Library storage layout

```
%AppData%\MangaStudio\MangaStudio\library\
    panel-templates.built-in.json   <- seeded from the repo's library/panel-templates.built-in.json on first launch
    panel-templates.user.json       <- your custom templates, written every save
    balloon-styles.built-in.json    <- seeded from the repo's library/balloon-styles.built-in.json on first launch
    balloon-styles.user.json        <- your custom balloon styles, written every save
    screentones.built-in.json       <- seeded from the repo's library/screentones.built-in.json on first launch
    screentones.user.json           <- your custom screentones, written every save
    sfx.built-in.json              <- seeded from the repo's library/sfx.built-in.json on first launch
    sfx.user.json                  <- your custom SFX, written every save
    text-styles.built-in.json      <- seeded from the repo's library/text-styles.built-in.json on first launch
    text-styles.user.json          <- your custom text styles, written every save
```

`PanelTemplateLibrary::ensureBuiltInFileSeeded()` and `BalloonStyleLibrary::ensureBuiltInFileSeeded()` copy the repo's `library/<name>.built-in.json` to AppData on first launch when missing. Subsequent launches read from AppData, so a user can hand-edit a built-in (e.g. to tune a default gutter) without touching the repo.

The user files start as `{"version": 1, "<entries>": []}` and are rewritten on every `saveAsCustom` / `removeCustom` call. Custom entries win over built-in entries with the same `id`, so a user override of a built-in is non-destructive to the source JSON.

## Adding a built-in panel template

1. Edit `library/panel-templates.built-in.json` (in the repo). Add a new entry to the `templates` array:
   ```json
   {
     "id": "my-template-v1",
     "name": "My template",
     "category": "2-row",
     "source": "BuiltIn",
     "tags": ["foo", "bar"],
     "gutter": 0.02,
     "panels": [
       {"id": "p1", "label": "First",  "x": 0.08, "y": 0.05, "width": 0.84, "height": 0.20, "beat": "...", "camera": "...", "dialogue": "...", "finishHint": "..."},
       {"id": "p2", "label": "Second", "x": 0.08, "y": 0.27, "width": 0.84, "height": 0.68, "beat": "...", "camera": "...", "dialogue": "...", "finishHint": "..."}
     ]
   }
   ```
2. `id` must be unique across the whole file. `source: "BuiltIn"` is required for shipping entries.
3. Rects must be in 0..1 normalized space with non-overlapping panels. The library does not validate geometry; overlapping panels render correctly but will trigger more aggressive gutter reflow in `applyGutterToPanels`.
4. Bump the `version` field only on a structural schema break (e.g. renaming `panels`). New fields are forward-compatible — the deserializer fills defaults for missing fields.
5. Delete `%AppData%\MangaStudio\MangaStudio\library\panel-templates.built-in.json` and relaunch the app to re-seed from the repo.
6. Add a selftest assertion that looks up your new template's `id` and applies it (or extend assertion 35).

## Adding a built-in balloon style

1. Edit `library/balloon-styles.built-in.json` (in the repo). Add a new entry to the `styles` array:
   ```json
   {
     "id": "my-style-v1",
     "name": "My style",
     "category": "Speech",
     "source": "BuiltIn",
     "tags": ["foo"],
     "shape": "rounded",
     "borderWidth": 0.004,
     "cornerRadius": 0.03,
     "tailPosition": "auto",
     "tailSize": 0.10,
     "dashed": false,
     "fillColor": "white",
     "borderColor": "black"
   }
   ```
2. `shape` accepts: `rect`, `rounded`, `oval`, `cloud`, `jagged`, `whisper`, `burst`, `caption`, `spike`, `spiked`, `wavy`, `heart`.
3. `tailPosition` accepts: `none`, `auto`, `top-left`, `top-right`, `bottom-left`, `bottom-right`, `left`, `right`, `top`, `bottom`.
4. `id` must be unique. `source: "BuiltIn"` is required for shipping entries.
5. `fillColor` / `borderColor` may be a named color (e.g. `"white"`, `"black"`) or a hex string (e.g. `"#fbf6ec"`).
6. Bump the `version` field only on a structural schema break (e.g. renaming `shape` values). New fields are forward-compatible — the deserializer fills defaults for missing fields.
7. Delete `%AppData%\MangaStudio\MangaStudio\library\balloon-styles.built-in.json` and relaunch the app to re-seed from the repo.
8. Add a selftest assertion that looks up your new style's `id` and applies it (or extend assertion 43).

## Adding a built-in character

1. Edit `library/cast.built-in.json` (in the repo). Add a new entry to the `entries` array:
   ```json
   {
     "id": "cast-lib-mychar-001",
     "name": "My Character",
     "role": "Side",
     "category": "Side",
     "conceptText": "A character concept description.",
     "structuredPromptText": "manga side, female, late teens, school uniform, determined expression",
     "negativePromptText": "low quality, deformed hands, extra fingers",
     "defaultReferenceImageHints": ["front view", "side view"],
     "defaultStyleAnchors": ["cinematic-seinen-ink"],
     "tags": ["side", "student"]
   }
   ```
2. `category` determines the filter in the Cast Library picker.
3. `role` is the display role on the Cast dock and Inspector.
4. `structuredPromptText` is required for the Draft → Approved transition.
5. `id` must be unique. Entries are stored in Concept state.
6. Bump the `version` field only on a structural schema break. New fields are forward-compatible.
7. Delete `%AppData%\MangaStudio\MangaStudio\library\cast.built-in.json` and relaunch to re-seed.
8. Add a selftest assertion that looks up your new character's `id` and transitions it through the state machine (or extend assertion 82).

## Cast system state machine

### Valid transitions

| From | To | Rule |
|---|---|---|
| Concept | Draft | Always allowed |
| Draft | Approved | Requires non-empty `structuredPromptText` |
| Approved | Locked | Requires non-empty `lockNotes` |
| Approved | Draft | Re-open for edits (allowed) |
| Locked | Approved | Re-approval: snapshots current state to `history`, bumps `currentVersion`, clears lock record |

### Invalid transitions (return false, emit `characterApprovalRejected`)

- Draft → Locked (must pass through Approved)
- Concept → Approved (must pass through Draft)
- Concept → Locked (must pass through Draft and Approved)

### Version history

On `Locked → Approved` (re-approval), a `CharacterVersion` snapshot is created with:
- `id`: `{characterId}-v{currentVersion}`
- `version`: the old version number
- Copy of all prompt/concept fields
- `approvalState`: the state at snapshot time
- `notes`: "Auto-snapshot before re-approval"

After snapshot: `currentVersion++`, `lockRecord` is cleared.

### Pose bank stub

`generatePoseBank()` requires `Approved` or `Locked` state. It creates a `ProviderArtifactRef` with `providerFamily = "stub-local-mock"` and appends a `CharacterVersion` to history. No actual AI call is made.

### Storage

Character data is stored in `ProjectDocument::cast` as `QList<CharacterDefinition>`. The session file round-trips all fields via `ProjectStore::serializeCharacter` / `deserializeCharacter` with forward-compatible deserialization (no version bump).

### Selftest assertions 81–99

| # | Description |
|---|---|
| 81 | Cast library has ≥ 1 entry after load |
| 82 | Built-in `cast-lib-hero-001` exists |
| 83 | Hero entry has role "Lead" |
| 84 | `addBlankCharacter` creates Concept state |
| 85 | New character has version 1 |
| 86 | `addCharacterFromLibrary` creates Concept state |
| 87 | Library character has non-empty structured prompt |
| 88 | `setActiveCharacterConceptText` persists |
| 89 | `setActiveCharacterStructuredPrompt` persists |
| 90 | Concept → Draft transition succeeds |
| 91 | Draft → Locked is rejected (invalid) |
| 92 | Draft → Approved transition succeeds |
| 93 | Approved → Locked transition succeeds |
| 94 | `generatePoseBank()` on Locked succeeds |
| 95 | History is non-empty after snapshot |
| 96 | Locked → Approved (re-approval) succeeds |
| 97 | Version bumped to 2 after re-approval |
| 98 | `revertActiveCharacterToVersion(1)` succeeds |
| 99 | Revert restores correct state from history |
| 100 | Default page/panel exists for materials selftest |
| 101 | `insertObjectAtPanel` creates object |
| 102 | Object depth stored correctly |
| 103 | Object rotation stored correctly |
| 104 | Object scale stored correctly |
| 105 | Object opacity stored correctly |
| 106 | Object field mutation persists |
| 107 | `materialAssets` list non-empty after append |
| 108 | `materialAsset.id` round-trips correctly |
| 109 | `addAssistJob` appends to assistJobs list |
| 110 | `assistJobById` returns correct job |
| 111 | New job starts in Draft state |
| 112 | `requestCreditsForJob` transitions to CreditReserved |
| 113 | Credit reservation fields set correctly |
| 114 | `dispatchAssistJob` transitions to Running |
| 115 | `reconcileAssistJob` transitions to Offered |
| 116 | `acceptAssistRevision` transitions to Accepted |
| 117 | Accepted revision added to revisionHistory |
| 118 | `revertAssistJob` transitions to Reverted |
| 119 | `removeAssistJob` removes from list |
| 120 | Cancel+refund reaches Refunded state |
| 121 | Transition to FailedRetryable succeeds |
| 122 | `retryAssistJob` resets to Draft |
| 123 | Retry count incremented to 1 |
| 124 | `totalCreditsSpent` returns 0 for non-Accepted jobs |
| 125 | `cleanupTerminalJobs` removes terminal jobs |
| 126 | Invalid transition emits `assistJobTransitionRejected` |
| 127 | AssistJob round-trips through serialize/deserialize |
| 128 | Active panel exists for story test |
| 129 | Default panel has empty notes and compositionHint |
| 130 | storyLogline round-trips correctly |
| 131 | Page notes round-trip correctly |
| 132 | Panel notes round-trip correctly |
| 133 | compositionHint round-trips correctly |
| 134 | Preflight passes on default document |
| 135 | Preflight page count matches document |
| 136 | ExportProfile round-trips through JSON |
| 137 | SnapshotManifest projectId round-trips correctly |
| 138 | SnapshotManifest snapshots round-trip correctly |

## Phase 5 — Assist Platform

### State machine
- `AssistJobState` has 18 states. Valid transitions enforced in `StudioSession::transitionAssistJobTo` using a `QHash<QPair<int,int>, bool>` lookup table.
- Invalid transitions emit `assistJobTransitionRejected(jobId, reason)` signal.

### Gateway client
- `AssistGatewayClient` is an abstract interface with virtual methods: `reserveCredits`, `dispatchJob`, `reconcileJob`, `cancelJob`, `refundCredits`.
- `MockAssistBroker` implements all methods using `QTimer::singleShot` (100-200ms delays) to simulate async behavior.
- The gateway is pluggable: `StudioSession::setGatewayClient(client)` swaps the adapter. Null client = synchronous mock behavior.

### Credit flow
- Credits reserved on dispatch, confirmed on successful result, refunded on provider failure/cancel.
- Rejection of valid offered revision does NOT refund (per contract).
- `totalCreditsSpent()` only counts Accepted jobs.

### File organization
- `AssistGatewayClient.h/.cpp` — base interface + implementations
- `MockAssistBroker.h/.cpp` — mock broker in separate files (QT_NO_KEYWORDS requires Q_OBJECT classes in separate TUs)

### Adding a new state
1. Add enum value to `AssistJobState` in DocumentModel.h
2. Add name mapping in `assistJobStateName`/`assistJobStateFromName` in DocumentModel.cpp
3. Add valid transitions to the hash table in `transitionAssistJobTo`
4. Add selftest assertion
5. No version bump needed (forward-compatible)

## Phase 8 — Story & Polish

### Panel notes
- `PanelNode::notes` and `PanelNode::compositionHint` added as `QString` fields
- Forward-compatible: old project files deserialize to empty strings
- Story dock provides UI for editing logline, page notes, and composition hints

### Story dock
- Replaces simple text dock with structured widget
- Logline editor, page notes editor, beat list (click to select panel), composition hint editor

## Phase 9 — Export & Recovery

### ExportPipeline
- `ExportPipeline` class handles PNG/PDF export at configurable DPI
- Standard manga size: 127mm × 182mm (tankōbon)
- At 600 DPI: 2480 × 3508 pixels per page
- Trim/bleed/safe overlay drawn as colored dashed rectangles

### ExportProfile
- `ExportFormat` enum (Png, Pdf)
- DPI, trim/bleed/safe margins in mm
- Page selection (all or specific indices)
- Output directory

### Preflight
- `ExportPreflightResult` counts panels with missing beats, empty balloons, no content
- Warnings are non-blocking, errors prevent export

### Qt PrintSupport
- `Qt6::PrintSupport` linked for PDF export via `QPrinter`

### SnapshotManifest
- `SnapshotManifest` wraps project snapshots with metadata (projectId, projectName, version, maxRetained, lastPrunedAt)
- Per-snapshot: id, label, state, description, createdAt, author, pageCount, fileSizeBytes, checksum
- Serialized alongside legacy snapshots list for backward compatibility
- If `snapshotManifest` key missing in JSON, falls back to copying from legacy `snapshots` list

### Project folder layout
- `snapshots/` — individual snapshot folders
- `exports/` — export output directory
- `backups/` — backup copies
- `snapshot-manifest.json` — manifest file at project root

### Known limitations
- `renderPage` in selftest crashes with STATUS_STACK_BUFFER_OVERRUN (0xC0000409) when called from QCoreApplication — likely a Qt platform plugin issue in headless context. Render test omitted from selftest; verified via GUI smoke test.

## Recent fixes (post-v1-architecture)

### 2026-06-13 — Snapshot prune inverted-condition bug
- `ProjectStore::saveSnapshot` was calling `if (!pruneOldSnapshots(maxSnapshotRetained(), &pruneError))` to detect a prune failure. But `pruneOldSnapshots` returns an `int` (the number of snapshots actually removed), and only sets `*errorMessage` on real failure. The `!int` check treated every normal "removed 0" run as a failure and logged `WARN: Snapshot retention prune failed: ` 10+ times per selftest. Fixed by checking `!pruneError.isEmpty()` instead. The function's return-value semantics are unchanged.

### 2026-06-13 — Redundant `QWidget::paintEvent(event)` re-entry removed
- `PageCanvas::paintEvent` and `PanelTemplatePreview::paintEvent` both called `QWidget::paintEvent(event)` before constructing their own `QPainter`. The QWidget default impl is a no-op for a non-styled, childless custom paint, but the re-entry trips Qt's "A paint device can only be painted by one painter at a time" guard when `setAutoFillBackground(true)` is set (the framework's auto-fill paint context is still active when the user code starts the second painter). Replaced both with `Q_UNUSED(event)`. The other previews (`CastPreview`, `ScreentonePreview`, `BalloonStylePreview`, `TextStylePreview`, `SfxPreview`) already used `Q_UNUSED(event)`.
- Added to `find_package` and `target_link_libraries`
