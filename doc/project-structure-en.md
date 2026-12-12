[中文](project-structure.md)

# OpenMinecraft Project Structure

> Scope: directory responsibilities and module boundaries of `src/`, `include/`, `extlibs/`, `scripts/` and `tools/`.
> This document describes the **actual structure of the current codebase** and does not go into single-API details:
> see [demiurge/README-en.md](demiurge/README-en.md) for the UI, [elysiavm/Instructions.md](elysiavm/Instructions.md)
> for the VM, and [naming-conventions-en.md](naming-conventions-en.md) for naming rules.

## 1. Overview

OpenMinecraft is a Minecraft-style **engine + client demo**: C++17, built with xmake, SDL3 for windowing/input,
switchable Vulkan 1.2 / OpenGL 4.0 Core rendering backends, a home-grown Demiurge UI (Yoga layout + instanced
batching), and the Elysia virtual machine, which executes JVM bytecode directly to host Minecraft data and logic.

Startup path:

```text
src/openminecraft/om_launcher.cpp   main()
  ├─ vfs::fsmountZipArchive("boot.bundle",     "/bootassets")
  ├─ vfs::fsmountZipArchive("external.bundle", "/external")
  └─ shell::OMApplication::entry()            SDL init, argument parsing, backend selection
       └─ OMApplication::mainLoop(backend)    window + renderer + handlers
            └─ OMWindow                       creates the SDL window and the backend renderer
                 └─ OMRendererVk / OMRendererOpenGL (task graph and resource registry live in OMRenderer)
```

## 2. Top-level directories

| Path | Responsibility |
| --- | --- |
| `include/openminecraft/` | Public headers of the core library (`openminecraft-core`), largely mirroring `src/openminecraft-core/` (plus header-only `binary/` and `plat/`) |
| `include/openminecraft-shell/` | Public headers of the shell layer (`openminecraft` executable) |
| `src/openminecraft-core/` | Engine modules, each built as a static library (renderer, VM, world, parsers, ...) |
| `src/openminecraft/` | Shell layer and demo: entry point, window, UI, world rendering, protocol, block/biome data |
| `extlibs/` | Custom xmake package descriptions (Vulkan, SDL3 port, libffi, ...) |
| `tools/elysiavis/` | Elysia VM inspector (loads classes, dumps bytecode/descriptor info) |
| `scripts/` | Asset packing, code generation, helper scripts |
| `bootassets/` | Boot-time assets: renderer shaders, fonts, built-in language files |
| `externalassets/` | Game assets and data: Minecraft assets, block model/biome JSON, etc. |
| `misc/` | Misc: iOS `Info.plist`, network packet test, Windows compatibility manifest |
| `doc/` | Project documentation (this file lives here) |
| `vmstd/` | Java class library sources/classes (`vmstd/out/*.class`), the runtime library for Elysia; **not tracked** |
| `build/`, `vsxmake2026/` | xmake build output and generated VS projects; **not tracked** |
| `chunks/`, `chunks_mapped/`, `exports/` | Runtime-generated chunk caches and data exports; **not tracked** |

> `boot.bundle` / `external.bundle` are zip archives of `bootassets/` and `externalassets/`. They are linked into
> the executable as binary blobs by the xmake `utils.bin2obj` rule and mounted at runtime by `fsmountZipArchive`.

## 3. Layers and build targets

The code is split into two layers: the core library (several static targets aggregated into `openminecraft-core`)
and the `openminecraft` executable.

```text
openminecraft (exe)
  └─ openminecraft-core (aggregate static library)
       ├─ openminecraft-log        (no dependencies)
       ├─ openminecraft-util       (no dependencies)
       ├─ openminecraft-compiler   (no dependencies; JSON / GSL front end)
       ├─ openminecraft-mem        → log
       ├─ openminecraft-specs      → log, mem
       ├─ openminecraft-vfs        → specs
       ├─ openminecraft-i18n       → vfs, compiler
       ├─ openminecraft-geom       → compiler, log
       ├─ openminecraft-world      → mem, log
       ├─ openminecraft-network    → log
       ├─ openminecraft-vm         → mem, log, specs, vfs
       └─ openminecraft-renderer   → mem, geom, world
```

Every module has its own `xmake.lua`, aggregated by the parent `includes()`. Platform/architecture-specific
sources live in `plat/` and `arch/` subdirectories and are selected by `addExtFiles` in `utils.lua`.

## 4. Core modules (`src/openminecraft-core/`)

| Module | Responsibility | Key headers |
| --- | --- | --- |
| `log` | Leveled logging, ANSI colors, thread names, stack traces | `om_log_common.hpp` |
| `mem` | Tracing allocator, STL allocator, safe reads, preallocation | `om_mem_allocator.hpp`, `om_mem_record.hpp` |
| `util` | Ticker, `OMResult`, bit buffers, CRC, UTF encoding, memory streams | `om_util_ticker*.hpp`, `om_util_result.hpp` |
| `binary` | String hashing, endian conversion (header-only, no separate target) | `om_bin_hash.hpp`, `om_bin_endians.hpp` |
| `compiler` | Lexer/parser front end, JSON parser, GSL compiler (WIP) | `om_compiler_parser.hpp`, `json/` |
| `specs` | File formats: PNG, JFIF (JPEG), ZIP, zlib, NBT, Java class, bundles | `om_png.hpp`, `om_zip.hpp`, `om_classfile.hpp` |
| `vfs` | Virtual filesystem: real directory, zip, bundle, TCP, virtual mounts | `om_vfs_base.hpp`, `om_vfs_zipfs.hpp` |
| `i18n` | Locale handling, resource tables, `translate()` | `om_i18n_res.hpp` |
| `geom` | HarfBuzz font shaping wrapper, glyph outlines, SVG structures | `om_fontset.hpp`, `om_svg_structure.hpp` |
| `world` | Chunk data, chunk manager, registries | `om_world_chunkmanager.hpp` |
| `network` | DNS, packet streams, protocol primitives (WIP) | `om_network_packetstream.hpp` |
| `vm` | Elysia VM: bytecode, class loading, heap, interpreter, OS abstraction | `vm/elysia/*`, `vm/bytecode/*` |
| `renderer` | Backend abstraction, Demiurge UI, voxel renderer, composition and blur | `renderer/om_renderer_layer.hpp` |

## 5. Renderer

### 5.1 Layers

```text
renderer/
├─ om_renderer_layer.hpp       OMRenderer: object registry, task graph, handler list, frame entry
├─ om_renderer_window.cpp      OMWindow: SDL window + backend renderer selection
├─ common/                     backend-neutral layer
│   ├─ om_renderer_*.hpp       object model: buffer / texture / pipeline / resource set / task /
│   │                          render target / frame context / sync point / lifecycle
│   ├─ basics/                 camera, vertex formats
│   ├─ shader/ shadercompiler  shaderc backend, shader management
│   ├─ model/                  OBJ models
│   ├─ animation/ event/       animation values and events
│   ├─ demiurge/               UI framework (node / element / control)
│   └─ wrap/                   voxel manager (voxel/) and blur composition (blur)
├─ vk/                         Vulkan backend: swapchain, frame contexts, validation layer, task recording
└─ opengl/                     OpenGL backend: function table, command list recording and replay
```

### 5.2 Object model

- Every GPU resource implements `OMRendererObject` and is classified as buffer / texture / pipeline / task /
  render target, etc.
- `OMRenderer` exposes **string-tag** registries (`registerBuffer/registerTexture/registerRenderTarget`);
  user code no longer holds raw pointers.
- Resource lifetime is managed by `OMRendererLifeCycle`: after unregistering, resources are retired according to
  `OMRendererResourceTag{frameIndex, frameSerial}`, so nothing is destroyed while an in-flight frame still uses it.
- `OMRendererFrameContext` owns the per-frame-slot synchronization objects and resources; `OMRendererSyncPoint` /
  `OMRendererGpuCpuBridge` provide GPU→CPU completion notification.
- `OMRendererResourceSet` separates pipeline state (shaders, vertex layout) from bound resources, which keeps
  pipelines reusable and hot-reload friendly.

### 5.3 Task graph and frame flow

Rendering is split into `OMRendererTask` objects; each task records a sequence of commands
(target / pipeline / resourceSet / draw). Tasks declare ordering with `dependOn()`; `buildTaskGraph()` turns the
dependencies into `layeredTasks`, one `vkQueueSubmit` per layer.

```text
init / rebuild:
  handlers[i]->submitTasks()      create and record tasks
  buildTaskGraph()                dependencies → layers
  updateSyncObjects()             prepare one semaphore per layer
  rebuildDefaults()               command buffers for the default render target

per frame:
  handlers[i]->beforeFrame()      update animations / instance data / re-record changed tasks
  wait fence → acquire image
  for layer in layeredTasks:      submit layer by layer (chained by semaphores)
  present
  resize detected → rebuild      recreate swapchain + resources, reset sync objects
```

### 5.4 Demiurge UI

`common/demiurge/` is an immediate-mode UI: an `OMDemiurgeNode` tree plus style keys → Yoga layout → element
channels (rect / roundedrect / image / sector / svg / textsdf / shaderscene / cliprect) write instance data into
buffers, which are then recorded into tasks ordered by layer depth. See [demiurge/README-en.md](demiurge/README-en.md).

### 5.5 Voxels and composition

- `common/wrap/voxel/` contains `OMVoxelManager`, which owns chunk instance data, a compiler thread pool
  (`OMVoxelCompilerPool`), several MSAA render targets (cutout / translucent / cloud) and sky/sun/moon/star
  drawing. Depth is carried between targets with `copyDepthTo()`, colors are resolved to single-sample targets
  with `resolveTo()`.
- `src/openminecraft/renderer/` contains the four demo handlers: `OMSurfaceRenderer` (main-menu UI),
  `OMDebugRenderer` (debug HUD), `OMWorldRenderer` (world) and `OMComposeRenderer` (layer composition + blur).

## 6. Shell layer (`src/openminecraft/`)

| Path | Responsibility |
| --- | --- |
| `om_launcher.cpp` | `main()`: mounts bundles, creates `OMApplication`, installs crash handlers |
| `om_application.cpp/.hpp` | SDL init, argument parsing, backend selection, event bus, main loop, shutdown |
| `application/` | Window creation and icon (`om_application_window.cpp`), terrain generation, network client |
| `renderer/` | The four render handlers (surface / debug / world / compose) |
| `data/` | Identifiers, block/blockstate/biome registries, texture atlas, model precompiler |
| `network/` | Minecraft protocol codecs, split by protocol version (e.g. 777) |
| `supplements/` | Small helpers such as ARGB interpolation |

## 7. Virtual machine (Elysia)

- `vm/` implements a JVM: `bytecode/` (instruction set), `elysia/` (class loading, heap, method/field descriptors,
  monitors, interpreter), `os/` (hardware info, IO), `err/`, `atomic/`.
- Two interpreters exist: the **zero interpreter** (fully supported) and the **x86_64 template interpreter**
  (WIP, `vm/arch/x86_64/`).
- Java classes are parsed by `specs/classfile/`; at runtime classes are loaded from `vmstd/out/<name>.class`
  (`vmstd/` is not tracked).
- `tools/elysiavis/` is the companion inspector: it loads classes and prints bytecode/descriptor information.
- Instruction coverage is tracked in [elysiavm/Instructions.md](elysiavm/Instructions.md).

## 8. Assets and VFS

```text
bootassets/            ──pack──▶ boot.bundle     ──bin2obj──▶ executable ──mount──▶ /bootassets
openminecraft-boot/    (boot module: language, icons, ...)
openminecraft-renderer/(shaders, fonts, language)

externalassets/        ──pack──▶ external.bundle ──bin2obj──▶ executable ──mount──▶ /external
assets/                (Minecraft textures, models, language)
data/                  (block/biome data JSON)
```

- Packing script: `scripts/updateassets.sh` (Linux/macOS); on Windows use `zip -9 -r` manually.
- Mount points: `/bootassets` and `/external`; during development `fsmountReal` can mount directories directly.
- Runtime data: `chunks/`, `chunks_mapped/` (chunk caches and mapping) and `exports/` (reports and datapacks).

## 9. Build and run

```bash
xmake                                   # build
xmake run openminecraft                 # run (Vulkan by default)
xmake run openminecraft gl              # OpenGL backend
xmake run openminecraft vk              # Vulkan backend
xmake f -m releasedbg                   # select build mode (debug/release/releasedbg/minsizerel)
```

- Packages are managed by xmake: `vulkan-loader`, `vulkan-headers`, `vulkan-hpp`, `shaderc`, `glm`, `bullet3`,
  `libffi`, `libsdl3`, `yoga`, `harfbuzz`, `zlib`, `fmt`, `boost`, `tinyobjloader`, `opengl-headers`,
  `nlohmann_json`; Apple platforms additionally use `moltenvk`.
- The `.lua` files under `extlibs/` describe custom packages/ports (Vulkan loading, SDL3 port, libffi
  architecture tweaks).
- Platform/architecture differences are expressed through source directories:
  `src/openminecraft-core/{log,mem,network,vm}/plat/<platform>/` and `src/openminecraft-core/vm/arch/<arch>/`.

## 10. Platform support

| Platform | Notes |
| --- | --- |
| Windows / MinGW | Primary development platform, MSVC toolchain |
| Linux / BSD | Vulkan loaded dynamically via `dlopen` (`OM_VULKAN_DYNAMIC`) |
| macOS / iOS | Apple platforms, MoltenVK and Metal views |
| Android / HarmonyOS | Mobile builds, Vulkan / GLES backends |

## 11. Document index

| Document | Content |
| --- | --- |
| [project-structure-en.md](project-structure-en.md) | This document: project structure and module boundaries |
| [naming-conventions-en.md](naming-conventions-en.md) | Naming rules, directory and include-guard conventions |
| [demiurge/README-en.md](demiurge/README-en.md) | Demiurge UI framework API and style keys |
| [elysiavm/Instructions.md](elysiavm/Instructions.md) | Elysia bytecode coverage |
| [changelog-en.md](changelog-en.md) | Release changelog |
| [todo.md](todo.md) | TODO list |

## 12. Quick start

1. Run `xmake` to build (the first run fetches and compiles dependencies).
2. After editing `bootassets/` or `externalassets/`, repack the `*.bundle` files first, otherwise the old assets
   are used at runtime.
3. Use `xmake run openminecraft gl|vk` to switch backends; Vulkan enables the validation layer by default
   (Vulkan SDK required).
4. To add a core module: create `src/openminecraft-core/<module>/` with an `xmake.lua`, add the matching
   `include/openminecraft/<module>/` headers, then `includes()` it and add it to the `add_deps` of
   `openminecraft-core`.