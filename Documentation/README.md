# Griddy v1.0.0 — Build & Installation Guide

## Installation

1. Copy `Griddy.aex` to:
   ```text
   C:\Program Files\Adobe\Common\Plug-ins\7.0\MediaCore\Griddy.aex
   ```
2. Restart Adobe After Effects.
3. Apply via **Effect -> Maztrae -> Griddy**.

## Requirements

- **OS:** Windows x64
- **Host:** Adobe After Effects 2020 or newer (verified on After Effects 2026)
- **GPU (Optional):** NVIDIA CUDA or OpenCL 1.2+ compatible hardware with automatic CPU fallback

## Building from Source

Prerequisites:
- CMake `3.20+`
- Visual Studio 2022 (`v143` toolset, C++17) & Windows SDK
- Adobe After Effects SDK in `./AfterEffectsSDK/`
- NVIDIA CUDA Toolkit (`13.5+`)
- OpenCL SDK in `./OpenCL-SDK-v2026.12.21-Win-x64/`

```powershell
cmake -S . -B Build
cmake --build Build --config Release --parallel
ctest --test-dir Build -C Release --output-on-failure
```

Output binary: `Build/bin/Release/Griddy.aex`
