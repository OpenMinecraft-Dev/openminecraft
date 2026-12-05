# Changelog

All notable changes to this project.

## v0.0.0.5 - 2026-12-05

**Commit:** `cf4fe30f`

### Added

- [Renderer] Added shader binding groups.
- [Debug] Added chunk compiler queue, worker busy, and chunks-per-second debug information.
- [Chunk] Chunk compile priority now uses 3D distance so surface chunks compile first.
- [Assets] Added texture atlas adjustments and registrations for several missing blocks.

### Changed

- [Renderer] Optimized shader structure.
- [Renderer] Adjusted the depth system.
- [Infrastructure] Buffer updates are now deferred to reduce synchronization waits.
- [Build] Updated the asset bundle build process.

### Removed

- [Renderer] Removed the voxel index path.

### Fixed

- [Renderer] Fixed multiple Vulkan rendering issues.
- [Renderer] Fixed transparent leaves caused by invalid mipmap image layouts.
- [Renderer] Fixed several skybox, sun, moon, cloud, and OIT display issues.
- [Chunk] Fixed a dirty-state race at chunk boundaries that could skip recompilation after neighbors loaded.
- [Chunk] Fixed model lookup, neighbor caching, and packing performance in the chunk compiler.
- [Chunk] Fixed unregistered blocks falling back to stone; unknown blocks now become air.

---

## v0.0.0.4 - 2026-11-27

**Commit:** `36ae57cf`

### Added

- [UI] Added Demiurge dialog, tooltip, text input, and progress bar widgets.
- [UI] Added the clip system.
- [Renderer] Added the frame context.
- [Renderer] Added water and lava fog.
- [Infrastructure] Added the preprocessor framework.
- [Ports] Added OpenBSD platform support.
- [UI] Added UI scale support.

### Changed

- [Renderer] Large-scale refactor of the voxel renderer.
- [Renderer] Reimplemented fluid rendering.
- [Chunk] Added voxel culling and optimized chunk rendering.
- [Infrastructure] Consolidated and reorganized rendering code paths, naming, and directory structure.
- [UI] Optimized textsdf.
- [Build] Updated Vulkan build scripts and build workflows.

### Fixed

- [Renderer] Fixed numerous voxel rendering, chunk culling, and visibility issues.
- [UI] Fixed UI scrolling, text, progress bar, and bar status issues.
- [Build] Fixed several platform build issues.

---

## v0.0.0.3 - 2026-11-06

**Commit:** `a5aaa421`

### Added

- [Network] Added chunk receive packets and several network protocol packets.
- [Data] Added NBT reading and writing.
- [Chunk] Added the chunk palette.
- [Data] Added the blockstate registry.
- [Worldgen] Added biome, colormap, and timeline data.
- [Infrastructure] Added data components and caching mechanisms.
- [Data] Added zlib deflate and image reading.
- [UI] Added Demiurge scene shaders, backgrounds, and layers.
- [Debug] Added FPS statistics and queue status.
- [Ports] Added the HarmonyOS SDL port.
- [Ports] Added macOS arm64 build support.

### Changed

- [Worldgen] Improved terrain generation and chunk loading.
- [Chunk] Adjusted chunk data format and loading flow.
- [UI] Updated UI, text, and bar rendering paths.
- [Build] Updated build workflows.

### Fixed

- [Network] Fixed multiple network packet, chunk loading, and caching issues.
- [UI] Fixed several UI and text rendering issues.
- [Build] Fixed macOS and HarmonyOS build issues.

---

## v0.0.0.2 - 2026-10-07

**Commit:** `6ae6698b`

### Added

- [Renderer] Added flowing clouds.
- [Renderer] Added MRT (multiple render target) support.
- [Renderer] Added the OIT test pipeline.
- [Renderer] Added frustum culling and task recording optimizations.
- [Debug] Added debug information.
- [Infrastructure] Added key events and Shell input handling.

### Changed

- [Renderer] Reworked culling and task recording.
- [Renderer] Adjusted depth comparison.
- [UI] Updated the base UI.
- [Renderer] Adjusted cloud shading and cloud display.

### Removed

- [Renderer] Removed reverse-Z.

### Fixed

- [Renderer] Fixed cloud display and shading issues.
- [Renderer] Fixed depth issues after removing reverse-Z.

---

## v0.0.0.1 - 2026-10-03

**Commit:** `2c4dca06`

Initial release.

### Added

- [Renderer] OpenGL / Vulkan dual renderer backend skeleton.
- [UI] Base Demiurge UI nodes, elements, and style system.
- [Renderer] Camera, position, and vertex formats.
- [Renderer] Buffer / Texture / Pipeline abstractions.
- [Infrastructure] Animation easing, timeline, and value.
- [Chunk] Voxel renderer and chunk management interfaces.
- [Infrastructure] SDL3 window, event bus, and application entry point.
- [Data] Minecraft data and resource loading framework.
- [Assets] Initial shaders, fonts, textures, and startup assets.
