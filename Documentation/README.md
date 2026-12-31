# Griddy v1.0.0 — Native Adobe After Effects Effect Plugin

**Griddy** is a native Windows x64 C++/CUDA/OpenCL Adobe After Effects effect plugin (`Griddy.aex`, effect category **`Maztrae`**) that renders an animatable focus rectangle with composition-spanning dashed/outlined/tapered grid lines, corner crosshairs or custom layer icons, outside-region Gaussian blur with an exclusive inside-only feather transition, and outside-region color fill.

---

## Features

- **GPU Acceleration Toggle (Top-Level):** Enables/disables GPU execution (`CUDA` or `OpenCL`) with automatic safe fallback to CPU rendering without modifying global After Effects GPU preferences.
- **Transform Group (`P1`, `P2`, `Size`, `Rotation`):**
  - Automatic coordinate normalization (`Left = min(P1.x, P2.x)`, `Right = max(...)`, `Top = min(...)`, `Bottom = max(...)`) so swapping or crossing vertices never inverts or breaks the rectangle, including zero-area rectangles.
  - `Size` (`%`) scales uniformly around the geometric center (`100%` = original bounds).
  - `Rotation` (`°`, unlimited `+/-`) rotates around the geometric center and drives both grid geometry and blur/fill masks from a single source of truth (`GeometryEngine`).
- **Interactive Sapphire-Style Overlay UI:** Direct viewport drag handles in the Composition panel for `P1`, `P2`, and center dragging/rotation-aware dragging.
- **Grid Settings Group:**
  - `Lines`, `Line Size`, `Line Color`, `Gap` (clamped `>= 0`).
  - `Outline`, `Thiccness`, `Outline Color`.
  - `Taper`, `Taper Value` (`%` fade along actual rotated line directions toward composition boundaries without distorting dash spacing).
  - `Corner Points`, `Corner Size`, `Corner Color` (default black, proportional `+` crosshair), and `Corner Icon` (`PF_Param_LAYER` custom layer icon).
- **Pixel Processing & Fill:**
  - `Blurrr` (default `5.0`, outside-only blur).
  - `Inside Feather` (default `0.0`, `0..500`, transitions strictly inside the rectangle from blurred boundary to sharp interior).
  - `Fill`, `Fill Color`, `Fill Opacity` (`%`, independent outside-region matte fill).
- **Bit Depths & Alpha:** 8-bit (`ARGB32`), 16-bit (`ARGB64`), and 32-bit float (`ARGB128` CPU / `BGRA128` GPU) with straight/premultiplied alpha awareness and Adjustment Layer / zero-extent input safety.

---

## Supported Environments & Compatibility

| Component | Target / Verified Environment | Notes |
|---|---|---|
| **Operating System** | Windows x64 | MSVC / Visual Studio 2022 (`v143`), Windows SDK `10.0.26100.0` |
| **After Effects (Tested)** | **Adobe After Effects 2026** | Live host verification completed in AE 2026 |
| **After Effects (API Target)** | **After Effects 2020 (`13.18`) – 2026** | API/PiPL level compatibility (`13.18` PiPL spec, `SuiteVersion1` iterators, dual `PluginDataEntryFunction` + `PluginDataEntryFunction2`); **not host-tested locally on AE 2020–2025** |
| **GPU Backends** | **CUDA** (`13.5`, `sm_75;86;89`), **OpenCL** (`1.2+` delay-loaded) | Automatically falls back to multi-threaded CPU if GPU is disabled or unavailable |
| **AMD ROCm** | Not supported | Omitted because the After Effects SDK `PF_GPU_Framework` exposes OpenCL, Metal, CUDA, and DirectX only; AMD GPUs run via OpenCL or CPU fallback |

---

## Build Instructions (Windows x64)

### Prerequisites

1. **CMake** (`3.20+`, verified with `4.5.2`).
2. **Visual Studio 2022** (`v143` toolset, C++17) + Windows SDK (`10.0.26100.0`).
3. **Adobe After Effects SDK** placed at `./AfterEffectsSDK/` (containing `Examples/Headers`, `Examples/Util`, `Examples/Resources/PiPLTool.exe`).
4. **NVIDIA CUDA Toolkit** (`13.5+` recommended; `CMakeLists.txt` compiles `compute_75;86;89` architectures).
5. **OpenCL SDK** placed at `./OpenCL-SDK-v2026.12.21-Win-x64/` (or pass `-DGRIDDY_OPENCL_INCLUDE_DIR=... -DGRIDDY_OPENCL_LIBRARY=...`). `OpenCL.dll` is `/DELAYLOAD`ed so the plugin loads safely on systems without an OpenCL ICD runtime.

### Configure, Build, and Test

```powershell
cmake -S . -B Build
cmake --build Build --config Debug --parallel
cmake --build Build --config Release --parallel
ctest --test-dir Build -C Release --output-on-failure -V
```

Output binaries:
- **Release:** `Build/bin/Release/Griddy.aex`
- **Debug:** `Build/bin/Debug/Griddy.aex`
- **Benchmarks:** `Build/Release/GriddyBenchmarks.exe`

---

## Installation Instructions

1. Copy `Build/bin/Release/Griddy.aex` to After Effects' Common Plug-ins folder:
   ```text
   C:\Program Files\Adobe\Common\Plug-ins\7.0\MediaCore\Griddy.aex
   ```
   *(Or create an Administrator symlink `mklink` pointing to `Build\bin\Release\Griddy.aex`.)*
2. Restart Adobe After Effects.
3. Apply the effect via **Effect -> Maztrae -> Griddy**.

---

## Verification & Benchmark Results (`v1.0.0`, Release x64)

### Unit & GPU Parity Tests (`ctest -C Release -V`)

- `GeometryTests` — **Passed** (`0.10 sec`)
- `GridTests` — **Passed** (`0.08 sec`)
- `PixelProcessorTests` — **Passed** (`0.07 sec`)
- `GPUTests` — **Passed** (`0.55 sec`)
  - CUDA vs. CPU parity (128x128): `meanDiff = 0.000100942`, `maxDiff = 0.0369864`
  - OpenCL vs. CPU parity (128x128): `meanDiff = 0.00010094`, `maxDiff = 0.0369864`
- **Total:** `4/4` tests passed (`1.00 sec`).

### 1920x1080 Kernel / Pixel-Processing Benchmark (`GriddyBenchmarks.exe`, RTX 3060)

| Backend | Frame Time (ms/frame) | Notes |
|---|---|---|
| **CPU (32bpc, persistent `ThreadPool`)** | `93.308 ms/frame` | Multi-threaded 3-pass box Gaussian approximation + single-buffer blur optimization |
| **CUDA (`PF_PixelFormat_GPU_BGRA128`)** | `1.033 ms/frame` | Compute kernel execution on device buffers |
| **OpenCL (`PF_PixelFormat_GPU_BGRA128`)** | `0.996 ms/frame` | Compute kernel execution on device buffers |

*(Note: CPU benchmark measures `PixelProcessor::RenderFloat4Buffer`; GPU benchmarks measure kernel/command-queue execution across device buffers without host-to-device PCIe transfers, matching After Effects `SMART_RENDER_GPU` device-resident execution.)*

---

## Known Limitations

- **AE 2020–2025 Host Verification:** This build was live-tested in Adobe After Effects 2026 only; AE 2020 (`13.18`) compatibility is verified at the SDK API and PiPL binary specification level.
- **CPU vs. GPU Blur Difference:** CPU rendering uses a 3-pass separable box filter to approximate Gaussian blur (`maxDiff ~ 0.037` on high-contrast checker edges), whereas CUDA and OpenCL execute an exact separable Gaussian blur.
- **GPU Architecture Floor:** Compiled CUDA architectures are `75;86;89` (Turing / Ampere / Ada); older Maxwell/Pascal GPUs fall back cleanly to OpenCL or CPU unless `CMAKE_CUDA_ARCHITECTURES` is extended on an older CUDA toolkit (`< 13.0`).
