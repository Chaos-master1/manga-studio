# MangaStudio Master Plan v7.1

## Summary

MangaStudio is a **Windows-first native manga construction studio** for both **pros** and **non-pros**.

It combines four equal pillars:

1. **Real professional manga workstation**
2. **Character Lock** as the product moat
3. **Large drag/drop materials library**
4. **Cloud AI assist behind a hard boundary**

This is not a prompt-to-image site. The user builds the page through structure, objects, text, tones, and staging. AI only creates missing pieces, reusable variants, or bounded revisions.

## The Product

### Core promise

Three things must be simultaneously true:

1. The app is a **real manga studio**:
   - panels
   - rulers
   - screentones
   - balloons
   - vertical text
   - stylus drawing
   - print export
2. A character is a **persistent identity**, not just pixels on a layer.
3. A user can make manga through **construction**, not by praying to one giant prompt.

### Core user journey

1. Open app and land on a real page immediately
2. Create or load Cast
3. Describe a character, review candidates, approve, then lock
4. Generate and search pose / expression / hand variants
5. Drag characters, props, effects, and backgrounds into panels
6. Adjust composition directly on the page
7. Ask AI only for missing assets, pose naturalization, or bounded polish
8. Export print-ready manga

### V1 scope

V1 ships **one elite lane**:

- black-and-white print manga

V1 does **not** ship:

- webtoon-first tooling
- color-first pipelines
- animation
- broad genre breadth

Future breadth comes through `StyleFormPack`.

## System Pillars

### 1. Page Studio

The native workstation must support:

- raster and vector layers
- panels and gutters
- speech balloons and narration boxes
- vertical text and SFX
- screentones
- rulers and guides
- transform tools
- trim, bleed, and safe area overlays
- print export

### 2. Cast System

Characters are first-class objects.

Required workflow:

`Concept -> Draft -> Approved -> Locked`

Rules:

- no character appears in a page before approval
- no full pose bank is generated before approval
- locked characters cannot silently drift
- updates use explicit re-approval and versioning

### 3. Materials Library

The materials library is a product pillar, not a side feature.

It must support:

- official built-in library
- personal imported library
- generated reusable library
- search, tags, filters, thumbnails
- drag/drop into panels as positioned objects
- object depth, layering, transforms, and snapping

Required categories:

- characters
- poses
- expressions
- hands
- props / objects
- weapons
- furniture
- interiors
- exteriors
- nature
- effects
- balloon styles
- SFX presets
- screentone presets
- panel templates

Exact launch counts live in `CONTENT_PLAN.md`, not in this architecture contract.

### 4. Assist System

AI is first-class, but never the document owner.

AI does:

- character candidate generation
- pose / hand / expression bank generation
- missing prop / effect / background generation
- pose naturalization
- bounded panel polish
- script parsing and panel breakdown

AI never does:

- whole-page generation from one prompt as the main workflow
- silent overwrites
- irreversible changes
- direct writes to the document model

Every AI result arrives as a candidate asset or reviewable revision.

## Technical Architecture

### Native desktop stack

- `C++20`
- `Qt 6 Widgets`
- `Skia`
- `Direct3D 11` primary backend
- software fallback renderer
- `Windows Ink` primary stylus input
- `Wintab` fallback
- `HarfBuzz + FreeType`
- `LittleCMS`
- `SQLite (WAL mode)` for metadata only
- filesystem blob store for large binary assets
- `CMake + Ninja + vcpkg`

### Workstation shell

Permanent docked workspace:

- top: menu + context toolbar
- left dock: `Pages`, `Cast`, `Materials`, `Project`, `Story`
- center: always-visible page canvas
- right dock: `Inspector`, `Layers`, `Text`, `Polish`, `Queue`
- bottom tray: `Pages`, `Snapshots`, `History`

No route-style creator flow.

### Document model

Document geometry is stored in **1/1200-inch document units**.

Rules:

- preview zoom never mutates stored geometry
- exports are rebuilt from document state, not viewport pixels
- panel objects are persistent structured objects, not just flattened raster composites

### Project format

Project layout:

```text
Story Project/
  project.sqlite
  blobs/
  cache/
  snapshots/
  exports/
  backups/
```

`project.sqlite` stores:

- pages, panels, layers, and object graphs
- cast indexes
- material indexes
- undo/redo metadata
- settings
- snapshot catalogs
- export profiles
- local assist-job mirror state
- revision manifests

Blob storage holds:

- reference images
- approved character assets
- pose banks
- generated materials
- raster tiles
- previews
- caches
- exports

## Character Lock Contract

### CharacterDefinition

Public character data stores only user-facing truth:

- concept text
- structured prompt text
- negative prompt text
- reference image refs
- approval state
- approved asset ref
- style anchors
- version tag

### Provider artifact isolation

Do **not** store provider-shaped embedding internals in permanent public types.

Use:

- `CharacterLockRecord`
- `ProviderArtifactRef`

`ProviderArtifactRef` stores:

- `id`
- `provider_family`
- `artifact_kind`
- `schema_id`
- `blob_id`
- `provider_version`
- `created_at`

Interpretation of these provider artifacts lives only inside provider adapters and backend services.

### Re-approval

Character updates use explicit re-approval:

1. user confirms re-approval
2. new version is generated and approved
3. old version remains in history
4. old placed objects are flagged for review, not auto-mutated

## AssistGateway Contract

### Design principle

The studio talks only to `AssistGatewayClient`.

Cloud backend responsibilities are split into:

- `AssistBrokerService`
- `CreditLedgerService`
- provider adapters
- reconciliation + idempotency
- signed revision/result persistence

Provider choice is **current implementation**, not permanent product law.

### Core types

Required public types:

- `StudioSession`
- `ProjectStore`
- `DocumentModel`
- `PageNode`
- `PanelNode`
- `LayerNode`
- `StageObject`
- `CanvasRenderer`
- `StrokeEngine`
- `TextEngine`
- `ToolController`
- `CharacterDefinition`
- `CharacterLockRecord`
- `ProviderArtifactRef`
- `PoseVariant`
- `MaterialAsset`
- `GeneratedAssetRequest`
- `AssistJob`
- `AssistJobState`
- `AssistRevision`
- `CreditReservation`
- `CreditTransaction`
- `SnapshotManifest`
- `ExportProfile`
- `StyleFormPack`

### Assist job state machine

`AssistJobState`:

- `Draft`
- `CreditReservePending`
- `CreditReserved`
- `DispatchPending`
- `Dispatched`
- `Running`
- `ReconcilePending`
- `Succeeded`
- `Offered`
- `Accepted`
- `Rejected`
- `Reverted`
- `CancelRequested`
- `Cancelled`
- `FailedRetryable`
- `FailedTerminal`
- `RefundPending`
- `Refunded`

### Required transition rules

- user-confirmed request:
  - `Draft -> CreditReservePending -> CreditReserved`
- dispatch:
  - `CreditReserved -> DispatchPending -> Dispatched -> Running`
- durable local persistence must happen before billing confirmation
- success path:
  - `Running -> Succeeded -> Offered`
- accept path:
  - `Offered -> Accepted`
- reject path:
  - `Offered -> Rejected`
- revert path:
  - `Accepted -> Reverted`

### Failure and reconnect rules

- if network dies after dispatch:
  - `Running -> ReconcilePending`
- unresolved jobs are reconciled on reopen or reconnect
- if provider succeeded during disconnect:
  - `ReconcilePending -> Succeeded -> Offered`
- if provider failed before billable output:
  - `ReconcilePending -> RefundPending -> Refunded -> FailedRetryable`
- unknown timeout status stays in `ReconcilePending` until backend confirms truth
- retries reuse the same idempotency key
- duplicate dispatch must never double-charge

### Cancel rules

- cancel before dispatch:
  - `CreditReserved -> Cancelled -> Refunded`
- cancel after dispatch:
  - `CancelRequested`
  - backend attempts best-effort provider cancel
  - if provider already completed:
    - `Succeeded -> Offered`
  - if provider cancels before output:
    - `Cancelled -> Refunded`

### Charging rules

- reserve on dispatch
- confirm only on successful durable result
- refund on provider failure or successful cancellation before output
- rejection of a valid offered revision does **not** refund

## Privacy and network rules

The desktop client must not make direct provider calls.

Network path:

- client -> backend proxy/broker -> provider

Rules:

- no background generation without user action
- no hidden telemetry
- no direct provider keys in the client
- only structured, minimal, user-triggered payloads leave the machine
- panel polish and character generation may upload minimal image/context payloads when explicitly triggered
- privacy language must describe exactly what leaves the machine, not marketing shorthand

## Build Order

### Phase 1 — Foundation

- new repo bootstrap
- planning docs split
- logging, crash handling, profiling
- shell skeleton

### Phase 2 — Native Studio Shell

- docked workstation
- project bootstrap
- always-on page canvas
- layer stack
- undo/redo skeleton

### Phase 3 — Manga Page Tools

- panels and gutters
- rulers and guides
- screentones
- balloons, narration, SFX
- vertical text
- print overlays

### Phase 4 — Drawing and Editing

- stylus path
- brush engine
- transforms
- raster/vector support

### Phase 5 — Assist Platform Foundation

- backend broker
- credit ledger
- provider adapters
- idempotency
- reconciliation
- full job state machine
- revision manager

### Phase 6 — Cast System

- character create / approve / lock
- pose / expression / hand bank generation
- drag/drop character placement
- pose naturalization

### Phase 7 — Materials System

- official built-in library
- personal imports
- generated reusable assets
- drag/drop object placement

### Phase 8 — Story and Polish

- Story Tab
- panel notes
- composition suggestions
- bounded panel polish

### Phase 9 — Export and Recovery

- export pipeline
- preflight
- autosave
- snapshots
- crash recovery
- installer

## Hard release gates

V1 is not done until all are true:

1. character lock holds across a full chapter test
2. non-artist workflow can produce a finished page
3. working artist can use the studio without relying on AI
4. assist jobs survive disconnect, timeout, restart, and refund correctly
5. print exports are correct regardless of zoom or display DPI

## Assumptions

- Windows first is locked
- work starts in a new repo
- v1 is black-and-white print manga only
- cloud AI is v1 default
- materials library ambition remains high
- pricing and unit economics live in `BUSINESS.md`
- launch asset counts live in `CONTENT_PLAN.md`
- provider choices are replaceable implementations, not permanent product law
