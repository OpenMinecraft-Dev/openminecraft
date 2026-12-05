Minecraft block model rotation.rescale support
## Voxel renderer: face/instance based -> vertex based

### Goal

Replace the per-face instance formats (`OMVoxel`, `OMVoxelComplex`, `OMVoxelFluid`) with one
vertex format shared by all voxel geometry:

- one quad = 4 vertices + shared index buffer, no instance attributes;
- the compiler bakes model rotation, scale, UV rotation and fluid corner heights;
- the vertex shader only adds the chunk offset from `chunkMetadata`;
- voxel, voxelcomplex and fluid all emit the same vertex struct.

### Target vertex format (32 bytes)

```cpp
struct OMVoxelVertex
{
    float    position[3];        // 12  block-local, already rotated/scaled
    uint32_t chunkId;            // 4   index into chunkMetadata
    uint32_t lightAoNormalFlags; // 4   see bit layout below
    uint16_t u, v;               // 4   normalized UV
    uint16_t layer;              // 2   texture-array layer
    uint8_t  tint[3];            // 3   RGB8 tint
    uint8_t  pad[3];             // 3   alignment
};
static_assert(sizeof(OMVoxelVertex) == 32);
```

`lightAoNormalFlags`:

```text
bits 0..7    skyLight    0..255
bits 8..15   blockLight  0..255
bits 16..17  ao          0..3
bits 18..20  normal      0..5
bits 21..28  flags       8 bits
bits 29..31  reserved
```

`flags`:

```cpp
VVF_Translucent    = 1 << 0,
VVF_SecondaryAtlas = 1 << 1, // layer indexes inTextureSec instead of inTexture
VVF_Fluid          = 1 << 2,
VVF_FluidFlowing   = 1 << 3,
VVF_Shade          = 1 << 4,
VVF_DoubleSided    = 1 << 5,
VVF_Cutout         = 1 << 6,
```

`layer` and `layer2` are merged: each vertex has exactly one texture layer. A model part that
needs the secondary atlas sets `VVF_SecondaryAtlas`; if a face needs both a base and an overlay,
the compiler emits two quads (one per texture), not a second layer attribute.

### Index buffer

- Always emit 4 vertices per quad.
- Use one shared index pattern: `4i+0, 4i+1, 4i+2, 4i+0, 4i+2, 4i+3`.
- Per-chunk draw uses `baseVertex`; GL: `glDrawElementsBaseVertex`, Vulkan: `drawIndexed` with
  `vertexOffset`.
- Opaque/cutout and translucent ranges share the same index buffer.

### Chunk metadata

```cpp
struct OMChunkMetadata
{
    float offset[3];
    float pad;
};
```

Bound as the existing chunk-position texture buffer / storage buffer. The vertex shader does:

```glsl
vec3 worldPos = aPosition + texelFetch(inChunkPos, int(aChunkId)).xyz;
gl_Position = camera.viewProj * vec4(worldPos, 1.0);
```

### Compiler output

Replace the three output arrays with:

```cpp
struct OMVoxelGeometry
{
    std::vector<OMVoxelVertex> opaque;
    std::vector<OMVoxelVertex> translucent;
};
```

- `voxel` -> opaque or translucent depending on material;
- `voxelcomplex` -> opaque/translucent, rotation/scale/UV baked;
- `fluid` -> translucent, corner heights baked into `position`;
- secondary-atlas parts -> separate quads with `VVF_SecondaryAtlas`;
- AO/light sampled per corner and stored as 0..255;
- tint written per vertex;
- normal and flags written per quad.

### Shader changes

- Keep one `voxel.vert.glsl`; remove `voxelcomplex.vert.glsl` and `voxelfluid.vert.glsl`.
- Vertex shader reads vertex attributes directly, adds chunk offset, forwards:
  - smooth `light`, `ao`, `tint`;
  - `flat` `layer`, `normal`, `flags`.
- Fragment shader selects `inTexture` / `inTextureSec` from `VVF_SecondaryAtlas`, applies fluid
  tint/flow, cutout discard and OIT/alpha as before.

### Migration phases

1. Add `OMVoxelVertex`, flags and bit helpers; register the new vertex format in both backends.
2. Implement `emitQuad` plus shared index buffer; keep the old path available behind a switch.
3. Migrate plain `voxel` (opaque + cutout) and verify faces/AO/light against the old path.
4. Migrate `voxelcomplex` (rotation/scale/UV baking, secondary atlas flag).
5. Migrate `fluid` (corner heights baked) and water/lava flags.
6. Merge opaque/cutout/translucent buffers and delete `OMVoxel`, `OMVoxelComplex`,
   `OMVoxelFluid`, their layers and the old shaders.
7. Optional: compress positions/UVs (uint16 fixed point) if vertex bandwidth becomes a problem.

### Acceptance criteria

- No missing/extra faces versus the old renderer on the same camera and chunks.
- AO and smooth light are at least as smooth as the old path (8-bit light, no banding).
- Fluid surfaces, waterlogged blocks, complex rotations and secondary textures render correctly.
- Opaque, cutout and translucent passes remain correct; transparency ordering unchanged.
- Vertex/index memory and per-frame upload measured against the current path.

### Risks

- Vertex bandwidth grows substantially (4 vertices/face); measure before render-distance changes.
- UV must be normalized and atlas-layer aware; secondary atlas selection is a flag branch.
- Winding/normal must be correct at emission time; no shader-side flipping.
- chunkId width/packing and metadata buffer lifetime must be defined before batching chunks.
