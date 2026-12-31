<div align="center">

<br />

<img src="./Griddy%20logo.png" alt="Griddy — Native Adobe After Effects Effect Plugin" width="640" />

<h3>Native Windows x64 Adobe After Effects Focus Grid, Directional Blur &amp; Matte Fill Plugin</h3>

<p>
  <a href="https://github.com/Maztrrr/Griddy-Plugin/releases/tag/v1.0.0">
    <img src="https://img.shields.io/badge/release-v1.0.0-dc2626?style=for-the-badge" alt="Release v1.0.0" />
  </a>
  <img src="https://img.shields.io/badge/platform-Windows%20x64-1f2937?style=for-the-badge&logo=windows" alt="Platform Windows x64" />
  <img src="https://img.shields.io/badge/After%20Effects-2020%20--%202026-4f46e5?style=for-the-badge&logo=adobeaftereffects" alt="After Effects 2020 - 2026" />
  <img src="https://img.shields.io/badge/C%2B%2B17-CUDA%20%7C%20OpenCL%20%7C%20CPU-0f766e?style=for-the-badge&logo=nvidia" alt="C++17 CUDA OpenCL CPU" />
  <img src="https://img.shields.io/badge/category-Maztrae-374151?style=for-the-badge" alt="Category Maztrae" />
</p>

<p>
  <a href="#-features">Features</a> &bull;
  <a href="#-parameter-reference">Parameters</a> &bull;
  <a href="#-benchmarks--verification">Benchmarks</a> &bull;
  <a href="#-compatibility">Compatibility</a> &bull;
  <a href="#-installation">Installation</a> &bull;
  <a href="#-building-from-source">Build from Source</a>
</p>

</div>

<hr />

**Griddy** (`Griddy.aex`) is a native C++ / CUDA / OpenCL effect plugin for Adobe After Effects under the **`Maztrae`** category. Built directly on the native After Effects SDK (SmartFX, Multi-Frame Rendering, `8`/`16`/`32bpc` color pipelines, and `PF_OutFlag_CUSTOM_UI`), it turns two animatable corner points (`P1` and `P2`) into a rotated, uniformly scaled focus rectangle with composition-spanning grid lines, customizable corner markers, outside-only Gaussian blur with an inward-only feather, and an outside-region matte fill.

---

## ✨ Features

<table>
  <tr>
    <td width="50%" valign="top">
      <h4>📐 Unified Geometry Engine</h4>
      <ul>
        <li>Automatic <code>min/max</code> normalization of <code>P1</code> &amp; <code>P2</code> so swapped, crossed, or zero-area rectangles never invert or fail.</li>
        <li>Center-locked uniform <code>Size</code> scaling and unlimited <code>+/-</code> <code>Rotation</code> shared identically across grid lines, corner icons, blur masks, and fill mattes.</li>
        <li>Accounts for non-square pixel aspect ratios, downsampling, SmartFX origins, and layer transforms.</li>
      </ul>
    </td>
    <td width="50%" valign="top">
      <h4>🖱️ Interactive Viewport Overlay UI</h4>
      <ul>
        <li>Sapphire-style Composition panel handles via <code>PF_OutFlag_CUSTOM_UI</code> and Drawbot suites.</li>
        <li>Drag <code>P1</code>, <code>P2</code>, or the rectangle center directly inside the After Effects viewport, with full rotation-aware inverse coordinate solving.</li>
        <li>Fully keyframeable across every visual and geometric property.</li>
      </ul>
    </td>
  </tr>
  <tr>
    <td width="50%" valign="top">
      <h4>📏 Precision Dashed &amp; Tapered Grid</h4>
      <ul>
        <li>Four antialiased lines passing through <code>P1</code> and <code>P2</code> axes across the full composition extent.</li>
        <li>Consistent dash/gap spacing unaffected by rotation or line length, plus stroke <code>Outline</code> and directional <code>Taper</code> toward composition boundaries.</li>
        <li><code>Corner Points</code> mode supporting proportional <code>+</code> crosshairs with custom color or any layer via <code>Corner Icon</code>.</li>
      </ul>
    </td>
    <td width="50%" valign="top">
      <h4>🌫️ Outside Blur, Inside Feather &amp; Fill</h4>
      <ul>
        <li><strong>Outside-Only Blur:</strong> Image inside the rectangle remains tack-sharp while exterior pixels receive Gaussian blur.</li>
        <li><strong>Inside-Only Feather:</strong> Transitions smoothly inward from the blurred edge without bleeding outside the rectangle.</li>
        <li><strong>Independent Matte Fill:</strong> Composite an animated fill color and opacity strictly outside the focus box—compatible with footage and Adjustment Layers.</li>
      </ul>
    </td>
  </tr>
</table>

---

## 🎛️ Parameter Reference

Every parameter is a native After Effects control supporting keyframes, expressions, and SmartFX / Multi-Frame Rendering (`MFR`).

<details open>
<summary><strong>Expand / Collapse Full Control List (<code>Effect &rarr; Maztrae &rarr; Griddy</code>)</strong></summary>

<br />

| Group | Parameter | Type | Default | Notes / Range |
| :--- | :--- | :--- | :--- | :--- |
| **Top-Level** | `GPU Acceleration` | Checkbox | `ON` | Uses `CUDA` / `OpenCL` when available; safely falls back to CPU |
| **Transform** | `P1` | Point | `(25%, 25%)` | Unclamped corner point (normalized automatically with `P2`) |
| **Transform** | `P2` | Point | `(75%, 75%)` | Unclamped opposite corner point |
| **Transform** | `Size` | Slider (`%`) | `100.00%` | `0% – 10000%` uniform scale around geometric center |
| **Transform** | `Rotation` | Angle (`°`) | `0x+0.0°` | Unlimited positive/negative rotation around geometric center |
| **Grid Settings** | `Lines` | Checkbox | `ON` | Toggles composition-spanning grid lines |
| **Grid Settings** | `Line Size` | Slider | `5.0` | Line thickness in pixels (`0 – 500`) |
| **Grid Settings** | `Line Color` | Color | White `(255,255,255)` | Grid line color |
| **Grid Settings** | `Gap` | Slider | `12.0` | Dash gap spacing (`>= 0`, `0 – 5000`) |
| **Grid Settings** | `Outline` | Checkbox | `OFF` | Enables stroke outline around grid dashes |
| **Grid Settings** | `Thiccness` | Slider | `0.0` | Outline stroke width (`0 – 500`) |
| **Grid Settings** | `Outline Color` | Color | Black `(0,0,0)` | Outline stroke color |
| **Grid Settings** | `Taper` | Checkbox | `OFF` | Fades line thickness toward composition boundaries |
| **Grid Settings** | `Taper Value` | Slider (`%`) | `0.0%` | `0% – 100%` taper span along each line direction |
| **Grid Settings** | `Corner Points` | Checkbox | `OFF` | Renders markers at the 4 transformed rectangle corners |
| **Grid Settings** | `Corner Size` | Slider | `20.0` | Uniform corner marker scale (`1 – 500`) |
| **Grid Settings** | `Corner Color` | Color | Black `(0,0,0)` | Default `+` crosshair color |
| **Grid Settings** | `Corner Icon` | Layer | `None` | Optional custom layer sprite for corner markers |
| **Pixel Processing** | `Blurrr` | Slider | `5.0` | Outside-region Gaussian blur (`0 – 500`) |
| **Pixel Processing** | `Inside Feather` | Slider | `0.0` | Inward-only feather width (`0 – 500`) |
| **Fill** | `Fill` | Checkbox | `OFF` | Enables outside-region color matte |
| **Fill** | `Fill Color` | Color | White `(255,255,255)` | Outside matte fill color |
| **Fill** | `Fill Opacity` | Slider (`%`) | `100.0%` | `0% – 100%` outside matte opacity |

</details>

---

## ⚡ Benchmarks & Verification

Measured on **Windows x64 (Release build)** with an **NVIDIA GeForce RTX 3060**:

### 1920&times;1080 Frame Processing (`GriddyBenchmarks.exe`)

| Backend | Frame Time | Notes |
| :--- | :---: | :--- |
| **CUDA** (`PF_PixelFormat_GPU_BGRA128`) | **`1.033 ms/frame`** | Native CUDA device-resident separable Gaussian + composite kernel |
| **OpenCL** (`PF_PixelFormat_GPU_BGRA128`) | **`0.996 ms/frame`** | Native OpenCL 1.2 device-resident separable Gaussian + composite kernel |
| **CPU** (`32bpc` float, persistent `ThreadPool`) | **`93.308 ms/frame`** | Multi-threaded 3-pass box Gaussian approximation + single-buffer blur optimization |

> **Note:** CPU benchmarks time `PixelProcessor::RenderFloat4Buffer`; GPU benchmarks measure kernel/command-queue execution across device-resident buffers without host-to-device PCIe copies, matching After Effects `PF_Cmd_SMART_RENDER_GPU`.

### Automated Test Suite (`ctest -C Release -V` &mdash; 4/4 Passed in `1.00s`)

- **`GeometryTests`** (`0.10s`): Normalization, swapped/crossed points, zero-area handling, center scaling, rotation, and viewport drag solving.
- **`GridTests`** (`0.08s`): Four-line axis alignment, dash/gap consistency, outline stroke, and directional taper.
- **`PixelProcessorTests`** (`0.07s`): Outside blur, hard boundary, inward-only feather, fill/opacity compositing, and `8/16/32bpc` alpha behavior.
- **`GPUTests`** (`0.55s`): Empty-input Adjustment Layer safety and CPU vs. GPU parity at `128x128`:
  - **CUDA:** `meanDiff = 0.000100942`, `maxDiff = 0.0369864`
  - **OpenCL:** `meanDiff = 0.00010094`, `maxDiff = 0.0369864`

---

## 🧩 Compatibility

| Target | Status | Details |
| :--- | :--- | :--- |
| **Operating System** | **Supported** | Windows x64 (`MSVC v143` / Windows SDK `10.0.26100.0`) |
| **After Effects 2026** | **Live Tested** | Verified in Adobe After Effects 2026 (CPU, CUDA, OpenCL, Custom UI, keyframes, Adjustment Layers) |
| **After Effects 2020 &ndash; 2025** | **API Targeted** | Built against `13.18` PiPL minimum spec, `SuiteVersion1` iterators, and dual entry points (`not locally host-tested on AE 2020-2025`) |
| **NVIDIA GPUs** | **CUDA + OpenCL** | CUDA compiled for `sm_75;86;89` (Turing / Ampere / Ada); older GPUs fall back to OpenCL or CPU |
| **AMD / Intel GPUs** | **OpenCL + CPU** | Delay-loaded `OpenCL.dll`; AMD ROCm is not supported by After Effects `PF_GPU_Framework` |
| **No-GPU / Disabled** | **CPU Fallback** | Safe automatic fallback without altering global After Effects GPU settings |

---

## 📥 Installation

1. Download or build the release binary: **`Build/bin/Release/Griddy.aex`**.
2. Copy `Griddy.aex` into Adobe's shared plug-ins directory:
   ```text
   C:\Program Files\Adobe\Common\Plug-ins\7.0\MediaCore\Griddy.aex
   ```
   *(Alternatively, create an elevated symbolic link with `mklink` pointing to `Build\bin\Release\Griddy.aex`.)*
3. Restart Adobe After Effects.
4. Apply **`Effect -> Maztrae -> Griddy`** to any footage, solid, precomp, or Adjustment Layer.

---

## 🛠️ Building from Source

### Prerequisites

- **CMake** `3.20+` (verified with `4.5.2`)
- **Visual Studio 2022** (`v143`, C++17) &amp; **Windows SDK** (`10.0.26100.0`)
- **Adobe After Effects SDK** extracted to `./AfterEffectsSDK/` (for `Examples/Headers`, `Examples/Util`, and `PiPLTool.exe`)
- **NVIDIA CUDA Toolkit** (`13.5+` recommended for `sm_75;86;89`)
- **OpenCL SDK** extracted to `./OpenCL-SDK-v2026.12.21-Win-x64/` *(or pass `-DGRIDDY_OPENCL_INCLUDE_DIR=...` and `-DGRIDDY_OPENCL_LIBRARY=...`)*

### Configure, Build &amp; Test

```powershell
cmake -S . -B Build
cmake --build Build --config Debug --parallel
cmake --build Build --config Release --parallel
ctest --test-dir Build -C Release --output-on-failure -V
```

<details>
<summary><strong>Repository Structure</strong></summary>

```text
Griddy/
├── CMakeLists.txt                  # Multi-target CMake + CUDA + PiPL build configuration
├── Griddy logo.png                 # Project banner / logo
├── README.md                       # GitHub landing page documentation
├── Documentation/
│   └── README.md                   # Release & compatibility notes
├── Resources/
│   ├── GriddyPiPL.r                # After Effects PiPL resource definition (Category: Maztrae)
│   └── CompilePiPL.cmake           # PiPL compilation wrapper
├── Source/
│   ├── Plugin/                     # EntryPoint, Registration, VersionInfo
│   ├── Parameters/                 # Parameter definitions, setup, and keyframe evaluation
│   ├── Geometry/                   # GeometryEngine, Rectangle, Transformations, CoordinateMapping
│   ├── Rendering/                  # GridRenderer, CornerIconRenderer, PixelProcessor, MaskGenerator
│   ├── Blur/                       # BlurInterface & multi-threaded CPUBlur
│   ├── GPU/                        # GPUManager, Capabilities, ResourceManager, CUDA (.cu) & OpenCL (.cl.h)
│   ├── CPU/                        # CPURenderer (8/16/32bpc SmartFX & legacy render paths)
│   ├── UI/                         # Sapphire-style interactive CustomOverlayUI
│   └── Utilities/                  # PixelFormatUtils & GlobalSetup/Setdown ThreadPool
└── Tests/
    ├── GeometryTests.cpp
    ├── GridTests.cpp
    ├── PixelProcessorTests.cpp
    ├── GPUTests.cpp
    └── BenchmarkTests.cpp
```

</details>

---

<div align="center">
  <sub>Built natively for Adobe After Effects &bull; <a href="https://github.com/Maztrrr/Griddy-Plugin">Maztrrr/Griddy-Plugin</a></sub>
</div>
