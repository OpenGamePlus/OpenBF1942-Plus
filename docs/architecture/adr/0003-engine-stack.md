# 0003 — Engine stack: C++17, CMake, SDL2, OpenGL 3.3 via epoxy

- Status: Accepted
- Date: 2026-11-09

## Context

The map viewer is the first part that needs real-time rendering. ADR 0002 fixed C++ and CMake. The development machine runs Linux under WSL2 (WSLg display); targets are modern desktop OSes.

## Decision

- C++17, CMake ≥ 3.20, one static library `obf` (engine modules) plus executables.
- SDL2 for window, input and GL context; OpenGL 3.3 core; libepoxy as GL loader.
- Textures decoded on the CPU (DXT1) and uploaded as RGB, so no dependency on S3TC driver support.
- Tests: plain `assert` executables registered with CTest, synthetic data only.

## Consequences

- All three libraries are cross-platform and packaged on Linux; no vendored code yet.
- More GPU memory than compressed upload (16 tiles × 3 MB per 2048 m map); acceptable until it is not.
- Little-endian hosts assumed (`memcpy` of file integers).
- Amended 2026-12-20: the renderer also runs on OpenGL ES 3.0 (`obf_mapview --gles`), the API of phones, with the same shaders (an ES header is swapped in when they compile); desktop GL 3.3 core stays the default.
- Amended 2026-12-20: textures are now decoded on the CPU from DXT1, DXT3 and DXT5 and uploaded as RGBA (alpha for foliage, decals and the HUD); the reason, no dependency on S3TC driver support, is unchanged.
- Amended 2026-12-31: on Android (`android/`, a trial) SDL2 is built from source with the engine and the system's OpenGL ES is used directly, without epoxy; the package is made by a script with the SDK's own tools, without Gradle.
