# RunParticlesPlus

**RunParticlesPlus** is an Apple Silicon / macOS-friendly fork of Doug Letterman's open-source C++, Qt 6, and OpenGL GPS track animator, [`dal/RunParticles`](https://github.com/dal/RunParticles).

It is designed to load and smoothly animate large personal GPS archives (thousands of `.gpx` and `.fit` tracks) in real time for exploration and screen-captured visualisations, with selectable web basemaps, analytical track colouring, dynamic view-area percentiles, a live draggable in-map legend, GPS gap filtering, and customisable markers.

---

## Key Features

### 1. Selectable XYZ Basemaps (`Basemap` menu)
- Modern HTTPS tile fetching with proper `User-Agent` headers, redirect support, and format-agnostic decoding (`PNG`, `JPEG`, `WebP`) via `QImage::loadFromData`.
- Built-in presets:
  - `No Basemap (Black Background)` / `No Basemap (White Background)`
  - `OpenStreetMap (Dark Inverted)` / `OpenStreetMap (Colour)`
  - `Google Aerial (XYZ)` / `Google Aerial + Labels (XYZ)`
  - `Esri World Imagery (Satellite)`
  - `OpenTopoMap`
  - `CARTO Dark Matter (API Key)`
  - `Google Aerial (Official Map Tiles API + Key)`
  - `Custom XYZ URL`
- Shader controls in `osmTile.frag` for natural colour vs. dark inverted greyscale (`uColorMode`) and adjustable tile brightness (`25%–100%`).

### 2. Analytical & Automatic Track Colouring (`Colouring` menu)
- **Modes:**
  - `By Activity Type`
  - `One Colour per Track` (`Most Visually Distinct`, `All RGB Colours Randomly`, `Pastels`, `Neon`, `Warm Sunset`, `Cool Ocean`, `Earth & Forest`, plus `Consistent Colour per Track Name` & `Reshuffle`)
  - `By Speed (km/h)`
  - `By Slope / Grade (%)`
  - `By Elevation (m)`
- **Scaling Options:**
  - `Whole Dataset Percentiles (P10–P90)` — calculated across all loaded GPS samples
  - `Current View Area Percentiles (Dynamic Zoom)` — dynamically recalculated (`180 ms` debounced) from only the GPS points inside the visible map viewport
  - `Absolute Range` — manual min/max bounds
- **Colour Ramps:**
  - `6-Band Discrete` vs. `Smooth Gradient`
  - `Classic Rainbow` vs. `Rocket Pop Mode (Blue-White-Red)` (median anchored at pure white)

### 3. Live Legend Dialog & In-Map Legend Overlay
- **Legend Dialog:** Explicitly states whether thresholds reflect `Whole dataset percentiles` or `Current view area percentiles`, shows selectable legend rows, and provides a one-click `Copy Legend Text` box formatted safely for YouTube descriptions (using `under`, `over`, `–`, and `→` with no `<` or `>` characters).
- **In-Map Legend Overlay:** Optional live legend card rendered directly inside the map viewport with corner presets (`Top-Left`, `Top-Right`, `Bottom-Left`, `Bottom-Right`), automatic dark/light card styling based on the active basemap, and click-and-drag custom placement.

### 4. GPS Gap Filter (`Colouring` / GPX Import)
- Suppresses straight jump lines larger than a configurable threshold (default `300 m`) using raw GPS step distances—cleaning up signal-loss teleports without breaking legitimate straight roads when zoomed out.
- Optional `<trkseg>` break handling and `Hide Dots During GPS Gaps` toggle.
- `GpxHandler` parses `<ele>` (elevation), `<type>` (activity type), and `<trkseg>` breaks.

### 5. High-Speed Batched OpenGL Rendering
- **Merged Line Batch:** Visible unselected tracks are merged into a single `GL_TRIANGLES` buffer sorted by `timeStart` and extruded in a vertex shader (avoiding Apple M1's slow Geometry Shader emulation), with smooth per-fragment clipping at `uTimeSeconds` right behind each moving particle.
- **Instanced Marker Batch:** All active particle markers render in a single `glDrawArraysInstanced` draw call, keeping animation fluid even with 2,358+ simultaneous tracks.

### 6. Customisable Markers (`Markers` menu)
- Marker styles:
  - `Classic Dot (With Rim)`
  - `Soft Glowing Spark`
  - `Diamond`
  - `Union Flow Dutch Bike (Cobalt Blue)` — custom 128×128 `QPainter` sprite featuring a step-through cobalt frame, silver front rack, and orange rear pannier that flips horizontally with travel direction
  - `Walker`
  - `None (Trails Only)`
- Adjustable `Marker Size` (`0.7x–3.0x`).

### 7. Framing & Window Management
- Default startup view centred on Toronto from the Lakeshore to the Beltline Trail, plus `View → Centre on Toronto`.
- Non-overlapping 3-window startup layout (`Window → Arrange Windows`) tailored for live screen capture.

---

## Running on macOS (Prebuilt via GitHub Actions)

1. Open the **Actions** tab in this repository and select the latest successful **Build macOS** workflow run.
2. Download the **`RunParticlesPlus-macOS.zip`** artifact and unzip it to extract `RunParticlesPlus.app`.
3. On first launch, if macOS Gatekeeper warns about an ad-hoc signed app, **Control-click (or right-click)** `RunParticlesPlus.app` and choose **Open**.

---

## Building from Source

RunParticlesPlus depends only on **Qt 6** (`widgets`, `opengl`, `openglwidgets`, `network`, `xml`, `core5compat`) and header-only **`glm`** (Cinder is not required). Automated Apple Silicon (`arm64`) builds are configured in `.github/workflows/build-mac.yml` using Homebrew `qt` and `glm`, `qmake`, `make`, and `macdeployqt`.

---

## Project Continuity & AI Handoff Documentation

Development conventions, feature design rationales, urban GPS lessons from published visualisations, technical gotchas, and the step-by-step **Gemini Instance Handoff Procedure** are maintained in [`HANDOFF.md`](HANDOFF.md).

---

## Credits & Licence

- Upstream project: [`dal/RunParticles`](https://github.com/dal/RunParticles) by **Doug Letterman**.
- Licensed under the **GNU General Public License v3.0 (GPLv3)** — see `LICENSE` for details.
- Map tiles and imagery remain subject to the terms and attribution requirements of their respective providers (OpenStreetMap contributors, Esri, Google, CARTO, and OpenTopoMap).
