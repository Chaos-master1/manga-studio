# MangaStudio Native — Professional Quality Iteration Plan

**Date:** 2026-06-16  
**Current State:** 80 source files, 146 self-test assertions, all passing. Phases 1-9 implemented per MASTER_PLAN.md.  
**Target:** Professional manga production tool quality (Clip Studio Paint / Manga Studio EX class)

## Architecture Analysis

**Strengths:**
- Clean document model with 1/1200-inch precision
- Undo/redo with snapshot-based system
- Per-page raster cache for stroke rendering
- Complete library system (templates, styles, tones, SFX, text, cast)
- Assist job state machine with credit flow
- Print overlays (bleed, safe, trim)
- Export pipeline (PNG/PDF at configurable DPI)
- Dark theme, docked workspace, tablet support

**Critical Gaps for Professional Quality:**
1. **Brush engine is primitive** — 3 tools only, no presets, no dynamics, no texture
2. **No selection tools** — No lasso, no magic wand, no transform selection
3. **No clipboard** — Cannot copy/paste between panels, pages, or projects
4. **No advanced transforms** — No free transform, perspective, rotate canvas, flip
5. **No fill tools** — No bucket, no gradient, no area selection fill
6. **No grid/snap** — No layout precision aids
7. **No keyboard shortcut system** — Fixed shortcuts only, no customization
8. **No custom cursors** — Generic pointer for all tools
9. **No vertical text** — Listed in requirements but not implemented
10. **No layer groups/blending** — Flat layer list, no masks, no blend modes
11. **Export is basic** — No batch queue, no CMYK, no TIFF, no print profiles
12. **No performance optimization** — No threading for export, no lazy loading
13. **No custom panel shapes** — Rectangles only
14. **No pen calibration** — No pressure curve editor
15. **No reference window** — No floating reference panel

## Phased Implementation Plan

### Phase 1: Core Infrastructure (Turn 1–3)
- [ ] **Keyboard Shortcut System** — Configurable shortcuts, action mapping, JSON persistence, default manga shortcuts
- [ ] **Custom Cursor System** — Per-tool cursors (crosshair, pen, I-beam, eyedropper), hot/cold zones
- [ ] **Eyedropper Tool** — Color sampling from canvas
- [ ] **Performance: Threaded Export** — Background thread for rendering/export
- [ ] **Performance: Cache Invalidation Optimization** — Smart cache invalidation per-layer instead of full clear
- [ ] **Test Expansion** — Add self-test coverage for new systems

### Phase 2: Drawing Tools (Turn 4–6)
- [ ] **Brush Engine v2** — Brush presets, texture support, spacing, opacity dynamics, size dynamics
- [ ] **Brush Preset Library** — Built-in presets + user custom, with preview
- [ ] **Pressure Curve Editor** — Customizable pressure mapping (linear, ease-in, ease-out, custom bezier)
- [ ] **Fill Tool** — Flood fill with tolerance, edge detection, anti-aliased fill
- [ ] **Gradient Tool** — Linear and radial gradients for tones
- [ ] **Lasso Selection** — Freehand selection for copy/paste/move operations
- [ ] **Rectangular Selection** — Marquee selection
- [ ] **Copy/Paste System** — Clipboard for strokes, balloons, objects, panels

### Phase 3: Layer System & Workflow (Turn 7–9)
- [ ] **Layer Groups** — Hierarchical layer folders with collapse/expand
- [ ] **Layer Blending Modes** — Multiply, Screen, Overlay, Soft Light, Hard Light (manga-essential)
- [ ] **Clipping Masks** — Clip content to underlying layer
- [ ] **Layer Opacity** — Per-layer opacity control
- [ ] **Layer Lock** — Lock position, lock pixels, lock transparency
- [ ] **Grid System** — Configurable grid with snap, perspective grid, isometric grid
- [ ] **Snap System** — Snap to grid, snap to panels, snap to guides, snap to objects
- [ ] **Custom Panel Shapes** — Polygon panels, rounded panel corners, custom paths

### Phase 4: Text & Typography (Turn 10–12)
- [ ] **Vertical Text Layout** — Top-to-bottom, right-to-left for Japanese manga
- [ ] **Ruby Text / Furigana** — Small annotations above/beside text
- [ ] **Text on Path** — Curved text for SFX and special balloons
- [ ] **Advanced Text Engine** — Font fallback, kerning, line spacing controls
- [ ] **Balloon Text Auto-fit** — Shrink-to-fit, auto-break for long lines
- [ ] **Text Search/Replace** — Find and replace across all pages

### Phase 5: Advanced Canvas & Navigation (Turn 13–15)
- [ ] **Free Transform** — Corner handles, rotation, shear, perspective on selections
- [ ] **Canvas Rotation** — Rotate canvas for comfortable drawing angles
- [ ] **Canvas Flip** — Horizontal/vertical flip for checking composition
- [ ] **Mirror/Ruler Tools** — Symmetry drawing, perspective rulers, parallel rulers
- [ ] **Navigator Panel** — Mini-map with viewport rectangle, click to jump
- [ ] **Reference Window** — Floating window for reference images, always on top
- [ ] **Page Spread View** — Two-page facing view for book layout

### Phase 6: Export & Production Pipeline (Turn 16–18)
- [ ] **Batch Export Queue** — Export all pages with progress, background processing
- [ ] **CMYK Export** — Color profile conversion for print (using LittleCMS)
- [ ] **TIFF Export** — Lossless export with alpha channels
- [ ] **Export Profiles** — Presets for web, print, draft, final
- [ ] **Preflight Enhancements** — Check for low-res images, missing fonts, color space issues
- [ ] **Export Preview** — Live preview of export output before saving
- [ ] **Page Numbering** — Auto page numbers, chapter headers, running headers

### Phase 7: Polish & Professional UX (Turn 19–21)
- [ ] **Tool Presets** — Saveable tool configurations
- [ ] **Workspace Layouts** — Save/restore dock arrangements
- [ ] **Pen Tablet Calibration** — Per-tablet settings, Wacom support
- [ ] **Auto-save Interval** — Configurable auto-save timer
- [ ] **Crash Recovery Enhancements** — Session restore, crash report generation
- [ ] **Welcome Screen** — Recent projects, templates, tutorial links
- [ ] **Status Bar Enhancements** — Coordinates, dimensions, tool hints, memory usage
- [ ] **Tool Options Bar** — Contextual options above canvas (like Photoshop/Clip Studio)

### Phase 8: Final Review & Integration (Turn 22–24)
- [ ] **Comprehensive Self-test** — 200+ assertions covering all new features
- [ ] **Performance Benchmark** — Load test with 50-page chapter
- [ ] **Memory Audit** — Valgrind-like analysis, leak detection
- [ ] **Documentation** — API docs, user manual, keyboard shortcut reference
- [ ] **Final Report** — Limitations, trade-offs, future recommendations

## Quality Gates (per phase)

Each phase must pass:
1. **Compilation** — Zero warnings, clean build on release preset
2. **Self-test** — All existing + new assertions pass
3. **Code Review** — No memory leaks, no raw pointers where smart pointers fit, const-correctness
4. **Performance** — No regressions in canvas frame time (measured via profiler)
5. **UX Review** — Feature must genuinely help manga creators work faster

## Risk Mitigation

- **Build breaks:** Test compilation after every edit, use incremental builds
- **Self-test failures:** Fix immediately, never batch breaks
- **Scope creep:** Cut features that don't directly help manga creation
- **Qt bugs:** Avoid Qt 6.10 debug build, use release preset exclusively

## Stopping Criteria

Stop when:
- All 8 phases complete and passing
- Self-test ≥ 200 assertions, all green
- No known high-impact gaps in core manga workflow
- Export pipeline supports print-ready output
- Artist can complete a professional chapter without leaving the app
- Performance is acceptable for 50+ page documents

## Final Deliverable

A `FINAL_REPORT.md` covering:
- What was implemented
- What was intentionally deferred (with rationale)
- Remaining limitations
- Trade-offs made
- Recommendations for future development
- Performance characteristics
- Security considerations
