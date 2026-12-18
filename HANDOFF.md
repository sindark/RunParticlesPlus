# RunParticlesPlus — Project Handoff & Continuity Guide

This document preserves project conventions, architectural gotchas, design rationales, media lessons, and the exact procedure for handing off **RunParticlesPlus** (`https://github.com/sindark/RunParticlesPlus`) to a fresh Gemini instance when an active chat approaches its maximum token count.

---

## 1. Gemini Instance Handoff Procedure

When an active Gemini conversation nears its maximum token limit (or context begins degrading after a long session):

### Step 1 — Update Current State Before Leaving the Old Chat
1. Ask the outgoing Gemini instance to summarise the exact current state for Section 7 below (or edit Section 7 directly on GitHub.com with `[skip ci]`):
   - Which files were most recently modified
   - Whether the latest GitHub Actions build succeeded or failed (including any `error:` lines)
   - The immediate next task or test to perform
2. Remind yourself (or the outgoing instance) to keep this file current whenever major features land.

### Step 2 — Start the Fresh Gemini Instance
1. Open a new Gemini chat and paste the **contents of `HANDOFF.md`** as your first prompt (or paste its raw URL if your environment supports reading user-pasted URLs, though pasting the text guarantees immediate full context).
2. In that first prompt—or as soon as you begin editing code—also paste the **`https://raw.githubusercontent.com/sindark/RunParticlesPlus/master/...`** URLs for the specific source files involved in the next task.

### Step 3 — Enforce the Live Repo Inspection Rule
- Playground Gemini chats can **only** inspect live repository files via `https://raw.githubusercontent.com/sindark/RunParticlesPlus/master/...` URLs explicitly pasted into a user prompt.
- **Never** let a new Gemini instance guess private member names, untouched method signatures, or header layouts from memory. If it needs another file (`ViewCtx.h`, `Settings.h`, `MainWindow.cpp`, etc.), ask it which raw URLs to paste next.

---

## 2. User Workflow & Project-Wide Conventions

- **Owner & Environment:** Milan Ilnyckyj, **M1 MacBook Pro** running **macOS 26.7.3**. Not a C++ programmer.
- **No Command Line / Terminal:** All edits are made exclusively in **GitHub.com's web editor**, and compiled `.app.zip` builds are downloaded from the GitHub **Actions** tab. **Never** give Terminal or `git` CLI instructions.
- **Always Provide Complete Replacement Files:** Give full-file `Cmd + A` → `Delete` → `Paste` replacements (never partial Find/Replace snippets for large files), except for tiny 1–2 line `.pro` edits.
- **Use `[skip ci]` Wisely:**
  - In a multi-file code batch, put `[skip ci]` in the commit message for every file **except the last one**, so GitHub Actions compiles only once.
  - On **documentation-only** commits (`README.md`, `HANDOFF.md`, etc.), put `[skip ci]` on **every** commit so you don't queue unnecessary macOS builds.
- **Canadian English Everywhere:** Use Canadian spellings (`colour`, `colours`, `colouring`, `coloured`, `customise`, `customised`, `customisable`, `metres`, `centred`, `behaviours`, `visualisations`) in all UI text, comments, legends, and documentation. (C++/Qt/GLSL API identifiers such as `QColor` or `uColorMode` naturally remain unchanged.)
- **YouTube Description Rules:** Copyable legend text must **never** contain `<` or `>` characters (YouTube rejects them). Always use `under`, `over`, `–`, and `→`.
- **Dataset & Primary Use Case:** ~200 MB / **2,358+ `.gpx` tracks** (~1M+ GPS samples across Toronto bike rides on a cobalt-blue step-through Union Flow Dutch bike, plus walks), updated almost daily. The app is **screen-captured live** for YouTube videos. `Export images...` and `.rpm` saved map files are **not** used in this workflow.

---

## 3. Purposes Behind the Features & Lessons from Generated Media

Understanding *why* each feature exists prevents well-meaning refactors from breaking the storytelling goals of the videos:

### A. Live Screen-Capture Ergonomics Come First
- Because videos are captured directly from the running desktop app rather than exported frame-by-frame:
  - **Window Arrangement (`Window → Arrange Windows`):** Opens a clean, non-overlapping 3-window startup layout so the map canvas stays unobstructed and reproducible across recording sessions.
  - **Toronto Framing (`View → Centre on Toronto`):** Defaults to the core riding/walking corridor (`LonLatBox(-79.465, 43.712, -79.325, 43.628)`, Lakeshore to Beltline Trail) instead of zooming out to the whole planet.
  - **In-Map Legend Overlay:** Renders a live, auto-styled (light/dark card) legend directly inside `_glWidget` with corner presets and click-and-drag placement, avoiding manual legend overlays in video editing software and staying accurate during live zooms.

### B. Selectable Basemaps & Dark/Light Contrast
- Different YouTube videos call for different geographic context:
  - `OpenStreetMap (Dark Inverted)` and `CARTO Dark Matter` push map streets into low-contrast dark greyscale so bright track colours and sparks pop cleanly.
  - `Google Aerial` and `Esri World Imagery` reveal physical urban geometry (tall towers, parks, tree canopy, rail corridors) that helps explain GPS signal behaviour and route choices.
  - `No Basemap (Black / White)` support clean minimalist overlays or figure-style comparisons.

### C. Analytical Colouring, Dynamic Zoom (`Current View Area Percentiles`), & Rocket Pop Mode
- **Lesson from ~14-hour U of T walking video (944,659 GPS samples at 256× speed):**
  - Pure walking datasets cluster tightly in a narrow speed band (e.g., `P10 = 2.3 km/h`, `P25 = 3.7 km/h`, `P50 = 4.9 km/h`, `P75 = 5.7 km/h`, `P90 = 6.3 km/h`).
  - Conversely, when walking and cycling tracks are combined—or when zooming from city-wide Toronto down to a single campus, park, or street—**Whole Dataset Percentiles** can flatten local differences into one or two colours.
  - **Current View Area Percentiles (Dynamic Zoom)** solves this by recomputing percentiles (`180 ms` debounced via `GLWidget::signalViewChanged()`) using only GPS samples visible in the current viewport.
  - **Explicit Legend Scope:** Both the Legend Dialog and In-Map Legend Overlay explicitly label whether thresholds come from `Whole dataset percentiles` or `Current view area percentiles` (with sample counts), keeping analytical claims transparent for viewers.
- **Rocket Pop Mode (Blue-White-Red):** Anchors the median (`P50`) at pure white so slower/lower values shift blue and faster/higher values shift red—making contrast around the median immediately legible on dark maps.

### D. Urban GPS Peculiarities & the GPS Gap Filter
- **Lesson 1 — Indoor GPS "porcupines":** Inside large buildings (e.g., McLennan Physical Laboratories, Massey College, Robarts Library at U of T), GPS receivers keep logging points every second or two with wandering position errors, producing dense, spiky "porcupines" around the building's approximate footprint—mostly coloured in the lowest speed bands (e.g., Indigo `under 2.3 km/h` and Blue `2.3–3.7 km/h`). **Do not** aggressively smooth or delete these jitter clusters by default: in analytical videos, showing the raw porcupines is genuinely informative.
- **Lesson 2 — Urban canyon multipath:** Among tall downtown towers (e.g., south and east of U of T), obstructed sky views and reflected signals produce noticeably cruder, more angular tracks than open-sky areas like the U of T campus.
- **Lesson 3 — Why a `300 m` raw-step GPS Gap Filter works best:** Evaluating gaps on raw GPS step distances (rather than screen-space pixel lengths) removes distracting cross-city teleport lines from lost/reacquired signal or tunnel exits without breaking genuine straight roads when zoomed out or erasing short urban canyon multipath steps. Optional `<trkseg>` break respect and `Hide Dots During GPS Gaps` (default off) provide extra control when needed.

### E. Batched OpenGL Performance & Personalised Markers
- **2,358+ simultaneous tracks at high speed (`256×`, etc.):** Merging all visible unselected tracks into a single vertex-extruded `GL_TRIANGLES` batch (sorted by `timeStart`) and rendering all particles in **1 `glDrawArraysInstanced` call** keeps frame rates smooth on Apple M1 without Geometry Shader emulation bottlenecks.
- **Union Flow Dutch Bike Marker:** Custom 128×128 `QPainter` vector sprite (cobalt-blue step-through frame, silver front rack, orange rear pannier) flipping horizontally with travel direction to match the real bike used across the Toronto dataset.

---

## 4. Build System & Architecture

- **Dependencies:** Pure **Qt 6** (`widgets`, `opengl`, `openglwidgets`, `network`, `xml`, `core5compat`) + header-only **`glm`** (Cinder is *not* used).
- **Project File:** `xcode/RunParticles.pro` (`TARGET = RunParticlesPlus`, `CONFIG += c++17`).
- **Cloud Build (`.github/workflows/build-mac.yml`):** Runs on `macos-latest` (`arm64`), uses `actions/checkout@v6` and `actions/upload-artifact@v6` (Node.js 24 compatible), installs `qt` and `glm` via Homebrew, runs `qmake` + `make`, bundles with `macdeployqt RunParticlesPlus.app`, ad-hoc signs, and uploads `RunParticlesPlus-macOS.zip`.
- **Versioning & Branding:** `v0.1.0-alpha`, `com.sindark.RunParticlesPlus` (`src/main.cpp`, `xcode/Info.plist`, `resources/about.html`, `README.md`).

---

## 5. Critical Technical Gotchas (Do Not Re-Introduce!)

1. **Quit Crash (`__cxa_finalize_ranges`):** Never declare `QOpenGLVertexArrayObject`, `QOpenGLBuffer`, `QOpenGLShaderProgram`, or `QOpenGLTexture` as by-value `static` objects—always heap-allocate with `new` pointers so their destructors do not run after `QGuiApplication` shuts down.
2. **Apple OpenGL 4.1 GLSL Strictness:** Avoid `?:` ternary operators on `vec2`/`vec3`/`vec4` in shaders; always guard `normalize()` against zero-length vectors.
3. **Qt 6 `qsizetype`:** Cast `int(qvec.size())` inside `std::min` / `std::max`.
4. **Performance:** Never read `QSettings()` inside per-frame or per-track draw loops (cache/throttle preference reads if needed).
5. **`Types.h` Invariants:** `LonLat` inherits `Vec2d` with `.lat()`/`.lon()`; `Track` needs `static const quint16 classVersion;` and `QString sourceFilePath;`; `TrackPoint::time` must be `qint64` (not `time_t`) for `QDataStream`; `Path` is `QVector<PathPoint>`; `DeferredRequest` has `DeferredRequest();` (in `Types.cpp`), inline `~DeferredRequest() {}`, `QString error;`, and `inline` `Vec2d` stream operators.

---

## 6. Useful Raw URLs for a New Gemini Instance

Paste only the URLs relevant to the task into your new chat:

- `https://raw.githubusercontent.com/sindark/RunParticlesPlus/master/README.md`
- `https://raw.githubusercontent.com/sindark/RunParticlesPlus/master/HANDOFF.md`
- `https://raw.githubusercontent.com/sindark/RunParticlesPlus/master/xcode/RunParticles.pro`
- `https://raw.githubusercontent.com/sindark/RunParticlesPlus/master/src/GLWidget.h`
- `https://raw.githubusercontent.com/sindark/RunParticlesPlus/master/src/GLWidget.cpp`
- `https://raw.githubusercontent.com/sindark/RunParticlesPlus/master/src/MainWindow.h`
- `https://raw.githubusercontent.com/sindark/RunParticlesPlus/master/src/MainWindow.cpp`
- `https://raw.githubusercontent.com/sindark/RunParticlesPlus/master/src/TrackColourEngine.h`
- `https://raw.githubusercontent.com/sindark/RunParticlesPlus/master/src/TrackLayer.h`
- `https://raw.githubusercontent.com/sindark/RunParticlesPlus/master/src/TrackLayer.cpp`
- `https://raw.githubusercontent.com/sindark/RunParticlesPlus/master/src/Map.h`
- `https://raw.githubusercontent.com/sindark/RunParticlesPlus/master/src/Map.cpp`
- `https://raw.githubusercontent.com/sindark/RunParticlesPlus/master/src/GLUtil.h`
- `https://raw.githubusercontent.com/sindark/RunParticlesPlus/master/src/GLUtil.cpp`
- `https://raw.githubusercontent.com/sindark/RunParticlesPlus/master/src/Types.h`
- `https://raw.githubusercontent.com/sindark/RunParticlesPlus/master/src/ViewCtx.h`
- `https://raw.githubusercontent.com/sindark/RunParticlesPlus/master/src/TimeCtx.h`
- `https://raw.githubusercontent.com/sindark/RunParticlesPlus/master/src/Settings.h`

---

## 7. Current State (Update Before Each Handoff)

- **Latest Code Changes:** Rewrote `src/GLWidget.h` and `src/GLWidget.cpp` against exact `ViewCtx`, `TimeCtx`, `Map`, `Layer`, `Projection`, and `Settings` signatures, preserving `getMapSeconds()`, `signalViewChanged()`, `getViewArea()`, particle-locked camera tracking, and cursor-anchored zoom.
- **Latest Docs Changes:** Updated `README.md` (Canadian English + all current features) and separated full project continuity / AI handoff documentation into `HANDOFF.md`.
- **Build & Test Status:** Waiting on GitHub Actions compile of the updated `GLWidget.h` / `GLWidget.cpp`.
- **Immediate Next Steps:**
  1. Confirm the `GLWidget.h` / `GLWidget.cpp` GitHub Actions build passes ✅.
  2. Download `RunParticlesPlus-macOS.zip` and test **Current View Area Percentiles** (dynamic zoom/pan updates) and the **draggable In-Map Legend Overlay** across dark/light/aerial basemaps.
