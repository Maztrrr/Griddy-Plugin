<div align="center">

<br />

<img src="./Griddy%20logo.png" alt="Griddy" width="540" />

<p><strong>Native focus grid, directional blur, and matte fill plugin for Adobe After Effects.</strong></p>

<p>
  <a href="https://github.com/Maztrrr/Griddy-Plugin/releases">
    <img src="https://img.shields.io/badge/release-v1.0.0-dc2626?style=for-the-badge" alt="Release v1.0.0" />
  </a>
  <img src="https://img.shields.io/badge/Windows-x64-1f2937?style=for-the-badge&logo=windows" alt="Windows x64" />
  <img src="https://img.shields.io/badge/After%20Effects-2020%2B-4f46e5?style=for-the-badge&logo=adobeaftereffects" alt="After Effects 2020+" />
  <img src="https://img.shields.io/badge/GPU-CUDA%20%7C%20OpenCL-0f766e?style=for-the-badge&logo=nvidia" alt="CUDA and OpenCL" />
</p>

</div>

---

## Overview

**Griddy** (`Griddy.aex`) is a native C++ / GPU-accelerated Adobe After Effects plugin under **`Effect → Maztrae → Griddy`**.

- **Focus Grid & Viewport Handles** — Define a focus region using two corner points with center-based scaling, rotation, and interactive Composition panel handles.
- **Dashed & Tapered Lines** — Render composition-wide dashed grid lines with optional stroke outlines, boundary tapering, and corner markers or custom layer icons.
- **Outside Blur & Inward Feather** — Apply Gaussian blur outside the selected region with an inward-only feather transition.
- **Outside Matte Fill** — Composite a customizable color fill and opacity outside the focus region.
- **8 / 16 / 32-bit & GPU Accelerated** — Supports CUDA and OpenCL GPU rendering with automatic CPU fallback.

---

## Installation

1. Download **`Griddy.aex`** from the [Releases](https://github.com/Maztrrr/Griddy-Plugin/releases) page.
2. Copy it to:
   ```text
   C:\Program Files\Adobe\Common\Plug-ins\7.0\MediaCore\Griddy.aex
   ```
3. Restart After Effects and apply **`Effect → Maztrae → Griddy`**.

---

## Requirements

- **OS:** Windows x64
- **Host:** Adobe After Effects 2020 or newer *(verified on After Effects 2026)*
- **GPU (Optional):** NVIDIA CUDA or OpenCL 1.2+ capable GPU *(falls back to CPU automatically)*

---

<details>
<summary><strong>Building from Source</strong></summary>

<br />

Requires **CMake 3.20+**, **Visual Studio 2022 (x64)**, **Adobe After Effects SDK**, **NVIDIA CUDA Toolkit**, and **OpenCL SDK**:

```powershell
cmake -S . -B Build
cmake --build Build --config Release --parallel
ctest --test-dir Build -C Release --output-on-failure
```

The compiled plugin is written to `Build/bin/Release/Griddy.aex`.

</details>
