# RunParticlesPlus

**RunParticlesPlus** is a macOS-friendly fork of Doug Letterman's [RunParticles](https://github.com/dal/RunParticles), created by **Milan Ilnyckyj** using **Gemini 4 Hydrogen**, that animates large collections of GPS tracks (`.gpx`, `.tcx`, and `.fit`) simultaneously over slippy map tiles.

---

## What's New in RunParticlesPlus

### 1. Working, Selectable Basemaps (`Basemap` menu)
* **Restored HTTPS tile loading** with proper `User-Agent` headers, redirect handling, per-provider zoom limits, and format-agnostic image decoding (PNG, JPEG, and WebP).
* **Built-in XYZ presets:**
  * **OpenStreetMap (Dark Inverted)** — restores the classic dark monochrome backdrop
  * **OpenStreetMap (Colour)** — natural full-colour street map
  * **Google Aerial (XYZ)** & **Google Aerial + Labels (XYZ)**
  * **Esri World Imagery (Satellite)**
  * **OpenTopoMap**
  * **CARTO Dark Matter** *(requires a CARTO API key)*
  * **Google Aerial (Official Map Tiles API)** *(requires a Google Cloud API key)*
  * **Custom XYZ URL** — enter any `{z}/{x}/{y}` (plus optional `{s}` and `{apiKey}`) template
* **Map Brightness & Dark-Invert Controls:** Toggle the dark-inversion shader on or off for any basemap, and dim bright imagery (`25%`–`100%`) so coloured GPS tracks stand out clearly.

### 2. Automatic & Analytical Track Colouring (`Colouring` menu)
* **By Activity Type (Original):** Uses the sport/type colour rules configured in Preferences.
* **One Colour per Track (Automatic):** Automatically assigns every loaded track its own colour without manually tagging GPX files or configuring individual colour names:
  * *Most Visually Distinct (Golden-Angle)*
  * *All RGB Colours Randomly*
  * *Pastels*
  * *Neon / Vivid*
  * *Warm Sunset*
  * *Cool Ocean*
  * *Earth & Forest*
  * Includes **Consistent Colour per Track Name** and **Reshuffle Automatic Colours**.
* **By Speed (`km/h`) & By Slope / Grade (`%`):** Shades individual track segments along each ride or run using smoothed ground speed or elevation grade:
  * **Collection Percentiles:** Automatically computes `P10`, `P25`, `P50`, `P75`, and `P90` across all loaded tracks together (with slate grey for missing speed/elevation data).
  * **Absolute Range:** Set manual `Min` / `Max` `km/h` or `%` bounds.
  * **6-Band Legend Colours** *(Indigo → Blue → Green → Yellow → Orange → Red)* or **Smooth Colour Gradient**, plus a live **Show Speed / Slope Legend…** window.

### 3. GPS Gap Straight-Line Filter (`Colouring` menu)
* **Filter GPS Straight-Line Gaps:** Suppresses straight jump lines across GPS coordinate gaps larger than a customisable distance threshold (**50 metres** by default), evaluated against raw GPS steps so real straight roads remain intact when zoomed out.
* **Break on GPX Track Segments (`<trkseg>`):** Optionally breaks lines and hides floating particles across GPX segment boundaries, and excludes filtered gaps from speed/slope statistics.

### 4. Toronto Default View (`View` menu)
* Opens centred on **Toronto** by default (`43.625°–43.715° N, 79.295°–79.485° W`), with a **View → Centre on Toronto** menu shortcut.

---

## Downloading & Running on macOS (Apple Silicon)

Automated macOS builds are compiled on GitHub Actions:
1. Open the **Actions** tab and click the newest successful **Build macOS App** run.
2. Under **Artifacts**, download **`RunParticlesPlus-macOS`** and unzip it to get `RunParticles.app`.
3. On first launch, if macOS displays a security prompt because the app is ad-hoc signed, click **Done**, open **System Settings → Privacy & Security**, scroll down, and click **Open Anyway**.

---

## Building from Source

RunParticlesPlus requires **Qt 6** (`widgets`, `opengl`, `openglwidgets`, `network`, `xml`, and `core5compat`) and **glm** headers. See `xcode/RunParticles.pro` and `.github/workflows/build-mac.yml` for the exact build steps.

---

## Credits & Tile Terms

* Original application by Doug Letterman ([`dal/RunParticles`](https://github.com/dal/RunParticles)).
* **RunParticlesPlus** fork created by **Milan Ilnyckyj** using **Gemini 4 Hydrogen**.
* Please respect the usage policies and attribution requirements of any basemap provider you enable (OpenStreetMap, Esri, OpenTopoMap, CARTO, or Google Maps Platform).
