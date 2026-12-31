# GSL Shading Language Specification

> GSL is a multi-backend (Vulkan / Metal / D3D / WebGPU, etc.) intermediate shading language.
> Design goal: **author once, annotate stages and bindings with attributes, and cross-compile to many shader formats**.
> The syntax deliberately stays close to GLSL/HLSL expression habits, but a unified `[[...]]` attribute system replaces each vendor's scattered qualifiers and semantic annotations.

---

## 1. Language Overview

The core idea of GSL comes down to three rules:

1. **Types and expressions** follow GLSL conventions (`vec3`, `mat4`, `dot()`, `normalize()`, etc.).
2. **Stage, binding, interpolation, and I/O** — all "metadata for the compiler" — are expressed uniformly with `[[...]]` attributes.
3. **Resources (UBO / texture / sampler / acceleration structure)** are declared as global variables with `[[binding(n)]]`, which the compiler maps to the target backend's descriptors / bindings.

### 1.1 A Minimal Example (vertex + fragment)

```gsl
#include "basics/structs/camera.gsl"

struct ObjectInfo {
    mat4 model;
};

[[vertex_struct]] struct ObjectVertex;

[[location(0), transfer]] vec2 objTexCoord;
[[vposition, out]] vec4 vertexPos;
[[location(0), out]] vec4 outColor;

[[binding(0)]] ObjectInfo ubo;
[[binding(1)]] Camera camera;

[[stage(vertex)]]
void vertMain(ObjectVertex v)
{
    vertexPos = camera.viewProj * ubo.model * vec4(v.inPosition, 1.0);
    objTexCoord = v.inTexCoord;
}

[[stage(fragment)]]
void fragMain()
{
    outColor = vec4(objTexCoord, 0.0, 1.0);
}
```

---

## 2. Lexical Structure and Basic Types

### 2.1 Scalar Types

| Type | Meaning |
|------|---------|
| `void` | void |
| `bool` | boolean |
| `int` | 32-bit signed integer |
| `uint` | 32-bit unsigned integer |
| `float` | 32-bit floating point |
| `double` | 64-bit floating point (not supported by some backends) |

### 2.2 Vectors and Matrices

```gsl
vec2 vec3 vec4          // floating-point vectors
ivec2 ivec3 ivec4       // integer vectors
uvec2 uvec3 uvec4       // unsigned integer vectors
bvec2 bvec3 bvec4       // boolean vectors
dvec2 dvec3 dvec4       // double-precision vectors
mat2 mat3 mat4          // square matrices
mat2x3 mat3x4 ...       // non-square matrices (mat{C}x{R})
```

### 2.3 Textures and Samplers

```gsl
sampler2D  sampler3D  samplerCube
sampler2DArray  samplerCubeArray
texture2D  texture2DArray  textureCube
image2D  image2DArray
sampler  samplerShadow
```

Textures are always accessed through the `.sample(coord)` method rather than a free function:

```gsl
vec4 c = inTexture.sample(vec3(uv, 0));
```

### 2.4 Preprocessor

Supports `#include`, `#if / #ifdef / #ifndef / #elif / #else / #endif`, `#define`, `#undef`, `#error`, `#warning`, `#pragma`, and `#line`.

Backend macros enable conditional compilation:

```gsl
#if GSL_BACKEND_VULKAN
    // Vulkan-specific path
#elif GSL_BACKEND_METAL
    // Metal-specific path
#endif
```

---

## 3. The Attribute System (`[[...]]`)

Attributes are the core mechanism that sets GSL apart from traditional shading languages. All attributes are written inside `[[ ]]`; multiple attributes may be listed comma-separated.

### 3.1 Stage Attributes

| Attribute | Description |
|-----------|-------------|
| `[[stage(vertex)]]` | vertex shader entry |
| `[[stage(fragment)]]` | fragment shader entry |
| `[[stage(geometry)]]` | geometry shader entry (see §5) |
| `[[stage(task)]]` | task (amplification) shader entry (see §6) |
| `[[stage(mesh)]]` | mesh shader entry (see §6) |
| `[[stage(raygen)]]` | ray generation entry (see §7) |
| `[[stage(closest_hit)]]` | closest-hit entry (see §7) |
| `[[stage(any_hit)]]` | any-hit entry (see §7) |
| `[[stage(miss)]]` | miss entry (see §7) |
| `[[stage(intersection)]]` | custom intersection entry (see §7) |
| `[[stage(compute)]]` | compute shader entry |

### 3.2 Binding Attributes

```gsl
[[binding(0)]] ObjectInfo ubo;      // UBO / uniform buffer
[[binding(1)]] Camera camera;       // another UBO
[[binding(2)]] sampler2D inTexture; // sampler
[[binding(3)]] AccelerationStructure tlas; // acceleration structure (ray tracing)
```

### 3.3 Vertex Struct and I/O Qualifiers

```gsl
[[vertex_struct]] struct ObjectVertex;   // mark this struct as the vertex input layout

[[location(0), transfer]] vec2 objTexCoord;  // passed to the next stage, interpolated
[[location(1), transfer]] vec3 objNormal;
[[vposition, out]] vec4 vertexPos;           // vertex output position
[[location(0), out]] vec4 outColor;          // fragment output color
```

**I/O and interpolation qualifiers**

| Qualifier | Effect |
|-----------|--------|
| `in` | stage input |
| `out` | stage output |
| `inout` | readable and writable input |
| `transfer` | passed across stages (vertex → next stage, auto-interpolated) |
| `vposition` | marks the stage output position (equivalent to `gl_Position`) |
| `flat` / `smooth` / `noperspective` | interpolation mode |
| `centroid` | centroid interpolation |

### 3.4 Other Qualifiers

`const`, `uniform`, `shared`, `highp` / `mediump` / `lowp`, `row_major` / `column_major`, `location`, `binding`, `set`, `push_constant`, and more.

---

## 4. Built-in Functions and Constants

### 4.1 Math and Vector Built-ins

```gsl
normalize dot cross length distance reflect refract faceforward
max min clamp mix step smoothstep abs sign floor ceil fract mod
pow exp exp2 log log2 sqrt inversesqrt
sin cos tan asin acos atan radians degrees
transpose inverse determinant
fma mad lerp saturate
```

### 4.2 Texture Built-ins

```gsl
texture textureLod texelFetch sample
```

### 4.3 Constants

```gsl
true false
gl_Position gl_PointSize gl_VertexID gl_InstanceID
gl_FragCoord gl_FrontFacing gl_FragDepth
gl_WorkGroupID gl_LocalInvocationID gl_GlobalInvocationID
```

---

## 5. Geometry Shader Extensions

The geometry shader runs per primitive (point / line / triangle); it can **add or remove vertices, change primitive topology, and process an entire primitive at once**. It needs extra declarations for primitive topology and maximum output vertex count — all expressed as attributes, without introducing new keywords.

### 5.1 Primitive Type Enumeration

| Attribute | Meaning |
|-----------|---------|
| `[[input_primitive(points)]]` | input is points |
| `[[input_primitive(lines)]]` | input is line segments |
| `[[input_primitive(triangles)]]` | input is triangles |
| `[[input_primitive(lines_adjacency)]]` | lines with adjacency |
| `[[input_primitive(triangles_adjacency)]]` | triangles with adjacency |
| `[[output_primitive(points)]]` | output points |
| `[[output_primitive(line_strip)]]` | output line strip |
| `[[output_primitive(triangle_strip)]]` | output triangle strip |

### 5.2 Maximum Vertex Count

```
[[max_vertices(n)]]   // max number of vertices this geometry shader can emit
```

### 5.3 Input Primitive Struct (function-parameter style)

The geometry shader's input is "all vertices of one primitive". Consistent with mesh outputs and ray-tracing payloads, GSL passes the **entire input primitive as a stage-function parameter**: a struct marked `[[primitive_in]]` describes the per-vertex input layout (the position field is annotated with `[[vposition]]`, equivalent to `gl_in[i].gl_Position`), and that struct is passed as an **array** parameter to `geomMain`. The array length is implied by `[[input_primitive]]` (triangle = 3, triangle-with-adjacency = 6, line = 2).

```gsl
[[primitive_in]] struct TriangleIn {
    [[vposition]] vec4 position;      // equivalent to gl_in[i].gl_Position
    [[location(0)]] vec3 normal;      // transfer value from the vertex stage
    [[location(1)]] vec2 texCoord;
};

[[input_primitive(triangles)]]
[[output_primitive(line_strip)]]
[[max_vertices(2)]]
[[stage(geometry)]]
void geomMain(TriangleIn tri[])       // array length = primitive vertex count (3 for a triangle)
{
    vec3 center = (tri[0].position.xyz
                 + tri[1].position.xyz
                 + tri[2].position.xyz) / 3.0;
    // ...
}
```

In other words, all geometry-stage inputs collapse onto the function signature — `tri[i].position` for the built-in position and `tri[i].normal` for custom per-vertex data — with no reliance on any global built-in array. The current primitive index is still available through the built-in variable `gl_PrimitiveIDIn`. This style is fully unified with `[[task_payload]]`, `[[ray_payload]]`, and the mesh `out` output parameters: **all cross-stage data flows through function parameters, while globals are reserved for bound resources**.

### 5.4 Geometry-stage Built-in Variables

| Built-in | Meaning |
|----------|---------|
| `gl_PrimitiveIDIn` | ID of the current input primitive |
| `gl_InvocationID` | current invocation instance (for geometry instancing) |
| `gl_Layer` | render-to-texture-array layer (writable) |
| `gl_ViewportIndex` | viewport index (writable) |

### 5.5 Geometry-stage Built-in Functions

| Function | Effect |
|----------|--------|
| `EmitVertex()` | push one vertex into the current output primitive |
| `EndPrimitive()` | finish the current primitive and start the next |
| `EmitStreamVertex(stream)` | emit a vertex to a given stream (multiple output streams) |
| `EndStreamPrimitive(stream)` | finish the primitive of a given stream |

### 5.6 Full example: see §8.1

---

## 6. Mesh / Task Shader Extensions (AMPL Mesh Shading)

Mesh / Task is the modern mesh-shading pipeline (AMPL, a.k.a. Mesh Shading) that replaces "input assembler + vertex + geometry". It splits a mesh into fixed-size **meshlets**; GPU thread groups cooperatively produce vertices and primitives, which is naturally suited to GPU-driven culling and procedural geometry. GSL describes this pipeline with two attributes: `[[stage(task)]]` and `[[stage(mesh)]]`.

### 6.1 Pipeline Model

```
Task (amplification) stage  ──>  Mesh stage  ──>  Rasterization
   [optional] decides how many meshlets to dispatch   produces vertices + primitives
```

- **Task Shader (amplification)**: optional. Runs per thread group; decides how many downstream Mesh workgroups to launch and passes a payload to each. Ideal for meshlet-level frustum/occlusion culling and LOD selection.
- **Mesh Shader (mesh)**: mandatory. Runs cooperatively per thread group; directly outputs a **vertex array** and a **primitive (triangle/line/point) index array**, bypassing the classic input assembler.

### 6.2 Thread-group Size Attribute

Both Mesh and Task must declare the 1D size of the thread group (max thread count):

```
[[threads(n)]]   // number of threads per thread group for this stage (compile-time constant)
```

### 6.3 Output Declaration Attributes (Mesh stage)

| Attribute | Description |
|-----------|-------------|
| `[[output_vertices(n)]]` | max vertices this Mesh stage can output |
| `[[output_primitives(n)]]` | max primitives (triangles/lines/points) it can output |
| `[[output_primitive(triangle)]]` | output primitive type: `triangle` / `line` / `point` |
| `[[output(indices)]]` | marks an array as the mesh's output primitive index buffer |

### 6.4 Task → Mesh Payload

Data passed from the Task stage to the Mesh stage is a struct marked with `[[task_payload]]`, consistent with the ray-tracing payload design language:

```gsl
[[task_payload]] struct MeshTask {
    uint meshletIndex;   // which meshlet to process
    uint lodLevel;       // selected LOD
};
```

The Task stage launches downstream Mesh workgroups through the built-in function `DispatchMesh(groups, payload)`.

### 6.5 Output Vertex Struct

Per-vertex data produced by the Mesh stage is described by a struct marked `[[mesh_output]]`, where the position field is annotated with `[[vposition]]`:

```gsl
[[mesh_output]] struct MeshVertex {
    [[vposition]] vec4 position;
    [[location(0)]] vec2 uv;
    [[location(1)]] vec3 normal;
};
```

Consistent with ray-tracing payloads, Mesh-stage outputs are **not** declared as global arrays; instead they are passed as **output parameters** of the stage function — the vertex array is marked with `[[output(vertices)]]` and the primitive index array with `[[output(indices)]]`, both carrying the `out` qualifier. Thus all inputs (payload) and outputs (vertices, indices) of the stage are concentrated on the function signature, making dependencies obvious:

```gsl
[[stage(mesh)]]
void meshMain(
    MeshTask payload,                                   // payload from Task (input)
    [[output(vertices)]] out MeshVertex outVertices[],  // length <= output_vertices(n)
    [[output(indices)]]   out uint outIndices[]         // length <= output_primitives(n) * 3
);
```

### 6.6 Mesh-stage Built-in Variables

| Built-in | Meaning |
|----------|---------|
| `gl_WorkGroupID` (uvec3) | current thread group ID |
| `gl_LocalInvocationID` (uvec3) | thread ID within the group |
| `gl_GlobalInvocationID` (uvec3) | global thread ID |
| `gl_PrimitiveID` (int) | ID of the current output primitive (write) |
| `gl_MeshViewCountNV`, etc. | vendor-extension variables (available after `[[require]]`) |

### 6.7 Mesh / Task Built-in Functions

| Function | Effect | Stage |
|----------|--------|-------|
| `SetMeshOutputs(vertexCount, primitiveCount)` | declare the actual number of vertices/primitives output this time (may be less than the cap) | mesh |
| `DispatchMesh(groupCountX, payload)` | launch downstream mesh workgroups | task |

### 6.8 Full example: see §8.2

---

## 7. Raytracing Shader Extensions

Ray tracing is a multi-stage, recursive shading model. GSL describes its special data structures (acceleration structure, ray, payload, hit attributes) by **annotating stages with attributes + marking struct purposes**, keeping consistency with the overall attribute system.

### 7.1 Built-in Types

| Type | Meaning |
|------|---------|
| `AccelerationStructure` | acceleration-structure handle (TLAS / BLAS), bound via `[[binding]]` |
| `RayDesc` | ray descriptor with `Origin`, `Direction`, `TMin`, `TMax` |

```gsl
// Equivalent layout of RayDesc (built-in, fixed fields)
// vec3 Origin;
// vec3 Direction;
// float TMin;
// float TMax;
```

### 7.2 Payload and Hit Attributes

Ray-tracing stages pass data through a **payload**; the `intersection` stage passes data to `any_hit` / `closest_hit` through **hit attributes**. GSL marks the purpose of a struct with attributes:

```gsl
[[ray_payload]] struct RayPayload {
    vec3 color;
    float distance;
    uint recursionDepth;
};

[[hit_attributes]] struct HitAttributes {
    vec2 barycentric;   // barycentric coordinates
};
```

> Design note: the payload uses the "mark a struct + pass it as the first parameter of the stage function" approach (close to Slang/DXC semantics) rather than a global declaration. This supports multiple payloads and makes cross-stage passing explicit and readable.

### 7.3 Raytracing Stage Attributes

| Attribute | Description | Main responsibility |
|-----------|-------------|---------------------|
| `[[stage(raygen)]]` | ray generation | emit initial rays, write the output image |
| `[[stage(closest_hit)]]` | closest hit | shade the hit point, may trace secondary rays |
| `[[stage(any_hit)]]` | any hit | transparency/shadow test, may end the search early |
| `[[stage(miss)]]` | miss | handle rays that hit nothing (e.g. skybox) |
| `[[stage(intersection)]]` | intersection | intersection test for procedural geometry |

### 7.4 Raytracing-stage Built-in Variables

| Built-in | Meaning | Stages |
|----------|---------|--------|
| `gl_LaunchID` (uvec3) | 3D ID of the current pixel/thread within the dispatch | raygen |
| `gl_LaunchSize` (uvec3) | 3D size of the dispatch | raygen |
| `gl_PrimitiveID` (int) | hit primitive ID | closest_hit / any_hit |
| `gl_InstanceID` (int) | hit instance ID | closest_hit / any_hit |
| `gl_InstanceCustomIndex` (int) | instance custom index | closest_hit / any_hit |
| `gl_HitKind` (int) | hit kind (front/back face) | closest_hit |
| `gl_THit` (float) | ray parameter t at the hit | closest_hit / any_hit |

### 7.5 Raytracing Built-in Functions

```
TraceRay(tlas, rayFlags, mask, missIndex, payload)  // trace a ray
DispatchRays(x, y, z)                                // start tracing from raygen (implicit, usually called by the API)
ReportHit(tHit, hitKind, attributes)                 // intersection reports one hit
IgnoreHit()                                           // any_hit ignores this hit
AcceptHitAndEndSearch()                               // any_hit accepts and ends the search
WorldRayOrigin() / WorldRayDirection()                // ray in world space
ObjectRayOrigin() / ObjectRayDirection()              // ray in object space
ObjectToWorld() / WorldToObject()                     // space transform matrices
```

### 7.6 `TraceRay` Signature

```gsl
void TraceRay(
    AccelerationStructure tlas,  // top-level acceleration structure
    uint rayFlags,               // ray flags (e.g. RAY_FLAG_NONE)
    uint cullMask,               // instance cull mask
    uint missIndex,              // miss shader index
    inout RayPayload payload     // payload (accumulates across recursion)
);
```

### 7.7 Full example: see §8.3

---

## 8. Demo Walkthroughs

### 8.1 Demo A: Geometry Shader — Triangle Normal Visualization

**Effect**: for an input triangle mesh, the geometry stage additionally emits a short segment along each triangle's normal, useful for debugging normals. Input primitive = triangles, output topology = line strip, and each input triangle emits one normal segment (2 vertices).

```gsl
#include "basics/structs/camera.gsl"

// ---- vertex struct (from the vertex stage) ----
[[vertex_struct]] struct VertexIn {
    vec3 inPosition;
    vec3 inNormal;
};

// ---- interpolated values passed to the fragment stage ----
[[location(0), transfer]] vec3 normalColor;
[[vposition, out]] vec4 vertexPos;
[[location(0), out]] vec4 outColor;

// ---- global resources ----
[[binding(0)]] Camera camera;
[[binding(1)]] NormalDebugInfo {
    float normalLength;
    vec4  lineColor;
} debug;

// ================= geometry stage =================
// input primitive struct: position + per-vertex data from the vertex stage
[[primitive_in]] struct TriangleIn {
    [[vposition]] vec4 position;   // equivalent to gl_in[i].gl_Position
    [[location(0)]] vec3 inNormal;
};

[[input_primitive(triangles)]]
[[output_primitive(line_strip)]]
[[max_vertices(2)]]
[[stage(geometry)]]
void geomMain(TriangleIn tri[])    // array length = primitive vertex count (3 for a triangle)
{
    // take the three vertices of the triangle from tri[], compute the center
    vec3 p0 = tri[0].position.xyz;
    vec3 p1 = tri[1].position.xyz;
    vec3 p2 = tri[2].position.xyz;
    vec3 center = (p0 + p1 + p2) / 3.0;
    vec3 n = normalize(tri[0].inNormal + tri[1].inNormal + tri[2].inNormal);

    // segment start: triangle center
    vertexPos = camera.viewProj * vec4(center, 1.0);
    normalColor = n;
    EmitVertex();

    // segment end: pushed out along the normal
    vec3 tip = center + n * debug.normalLength;
    vertexPos = camera.viewProj * vec4(tip, 1.0);
    normalColor = n;
    EmitVertex();

    EndPrimitive();   // two vertices form one line segment
}

// ================= fragment stage =================
[[stage(fragment)]]
void fragMain()
{
    // map the normal direction to a visible color
    vec3 c = normalize(normalColor) * 0.5 + 0.5;
    outColor = vec4(c, 1.0);
}
```

**Key points**
- `[[input_primitive(triangles)]]` + `[[output_primitive(line_strip)]]` declare the topology conversion.
- Input flows through function parameters: `[[primitive_in]] struct TriangleIn` describes the per-vertex layout, and `geomMain(TriangleIn tri[])` receives the whole primitive — `tri[i].position` for the position and `tri[i].inNormal` for per-vertex data, unified with the mesh / ray-tracing passing style.
- `EmitVertex()` twice + `EndPrimitive()` forms one line segment; `gl_PrimitiveIDIn` can differentiate each normal.
- To draw a normal into a layer of a texture array, write `gl_Layer = instanceId;`.

---

### 8.2 Demo B: Mesh / Task Shader — GPU-driven Meshlet Culling and Drawing

**Effect**: a Task stage performs frustum culling over a batch of meshlets and dispatches Mesh workgroups only for visible meshlets; the Mesh stage then cooperatively produces the vertices and triangle indices of each meshlet. Demonstrates the collaboration of `task_payload`, `DispatchMesh`, `SetMeshOutputs`, and the mesh output struct.

```gsl
#include "basics/structs/camera.gsl"

// ---- meshlet descriptor (read-only buffer, from the scene) ----
struct Meshlet {
    uint vertexOffset;
    uint vertexCount;
    uint indexOffset;
    uint indexCount;
    vec3 boundsCenter;   // for frustum culling
    float boundsRadius;
};

[[binding(0)]] Camera camera;
[[binding(1)]] Meshlet meshlets[];      // all meshlets
[[binding(2)]] vec3   meshVertices[];   // global vertex pool (position)
[[binding(3)]] uint   meshIndices[];    // global index pool

// ---- Task → Mesh payload ----
[[task_payload]] struct MeshTask {
    uint meshletIndex;
};

// ---- Mesh output vertex ----
[[mesh_output]] struct MeshVertex {
    [[vposition]] vec4 position;
    [[location(0)]] vec3 normal;
};

// ================= Task stage (culling) =================
[[threads(32)]]
[[stage(task)]]
void taskMain()
{
    uint id = gl_LocalInvocationID.x;
    uint meshletIdx = gl_WorkGroupID.x;

    Meshlet m = meshlets[meshletIdx];

    // simple frustum cull: test whether the bounding sphere is in front of the camera
    vec4 viewCenter = camera.viewProj * vec4(m.boundsCenter, 1.0);
    bool visible = viewCenter.z > -viewCenter.w; // simplified near-plane test

    // only one thread dispatches, to avoid duplication
    if (id == 0 && visible) {
        MeshTask payload;
        payload.meshletIndex = meshletIdx;
        DispatchMesh(1, payload);   // dispatch 1 mesh workgroup for this meshlet
    }
}

// ================= Mesh stage (produce primitives) =================
[[threads(128)]]
[[output_vertices(64)]]
[[output_primitives(126)]]
[[output_primitive(triangle)]]
[[stage(mesh)]]
void meshMain(
    MeshTask payload,                                  // payload from Task
    [[output(vertices)]] out MeshVertex outVertices[], // output vertex array (written)
    [[output(indices)]]   out uint outIndices[]        // output primitive index array
)
{
    Meshlet m = meshlets[payload.meshletIndex];
    uint tid = gl_LocalInvocationID.x;

    // each thread copies one vertex (if vertices > threads a loop is needed; shown 1:1)
    if (tid < m.vertexCount) {
        uint vIdx = meshIndices[m.indexOffset + tid];
        vec3 p = meshVertices[m.vertexOffset + tid];
        outVertices[tid].position = camera.viewProj * vec4(p, 1.0);
        outVertices[tid].normal = vec3(0.0, 1.0, 0.0); // placeholder
    }

    // a single thread assembles triangle indices (every 3 indices = one triangle)
    if (tid == 0) {
        uint primCount = m.indexCount / 3;
        for (uint i = 0; i < primCount; i++) {
            outIndices[i * 3 + 0] = meshIndices[m.indexOffset + i * 3 + 0];
            outIndices[i * 3 + 1] = meshIndices[m.indexOffset + i * 3 + 1];
            outIndices[i * 3 + 2] = meshIndices[m.indexOffset + i * 3 + 2];
        }
        // declare the actual output size (may be smaller than the attribute caps)
        SetMeshOutputs(m.vertexCount, primCount);
    }
}

// ================= fragment stage =================
[[location(0), transfer]] vec3 objNormal;
[[location(0), out]] vec4 outColor;

[[stage(fragment)]]
void fragMain()
{
    vec3 c = normalize(objNormal) * 0.5 + 0.5;
    outColor = vec4(c, 1.0);
}
```

**Key points**
- `[[stage(task)]]` runs first, `[[stage(mesh)]]` second; Task is optional and is used here for frustum culling.
- `[[threads(n)]]` declares the thread-group size of each; `[[output_vertices]]` / `[[output_primitives]]` / `[[output_primitive(triangle)]]` bound the Mesh-stage output caps.
- `[[task_payload]] struct MeshTask` carries the meshlet index between stages; `DispatchMesh` launches the downstream stage.
- Output vertices and primitive indices are no longer global arrays but `out` parameters of `meshMain`, marked with `[[output(vertices)]]` / `[[output(indices)]]` — the same style as the ray-tracing payload passed via function parameters, so all inputs (payload) and outputs (vertices, indices) collapse onto the function signature.
- `SetMeshOutputs(vertexCount, primitiveCount)` fixes the real output count at runtime, allowing it to be smaller than the compile-time cap — the key efficiency advantage of mesh shading over geometry shaders.

---

### 8.3 Demo C: Raytracing — Hard-surface Ray Tracing with Shadows

**Effect**: cast a ray from the camera per pixel; on hit, trace one shadow ray toward the light; on miss, show the sky color. Demonstrates the collaboration of the raygen / closest_hit / miss stages and the payload.

```gsl
#include "basics/structs/camera.gsl"

// ---- output image ----
[[binding(0)]] RWTexture2D outputImage;
// ---- top-level acceleration structure ----
[[binding(1)]] AccelerationStructure tlas;

// ---- scene constants ----
[[binding(2)]] SceneInfo {
    vec3 lightPos;
    vec3 lightColor;
    vec3 skyColor;
    uint maxDepth;
} scene;

// ---- ray payload ----
[[ray_payload]] struct RayPayload {
    vec3 color;
    float distance;        // hit distance, -1 if missed
    uint depth;            // recursion depth so far
};

// ---- barycentric hit attributes (triangle) ----
[[hit_attributes]] struct HitAttr {
    vec2 bary;
};

// ================= ray generation =================
[[stage(raygen)]]
void rayGenMain()
{
    uvec3 id = gl_LaunchID;
    uvec3 size = gl_LaunchSize;
    vec2 uv = (vec2(id.xy) + 0.5) / vec2(size.xy);

    // build a ray from the camera
    RayDesc ray;
    ray.Origin = camera.position;
    ray.Direction = computeRayDir(uv, camera);  // user function: unproject uv
    ray.TMin = 0.001;
    ray.TMax = 1000.0;

    RayPayload payload;
    payload.color = vec3(0.0);
    payload.distance = -1.0;
    payload.depth = 0;

    // trace the primary ray; miss index 0 maps to missMain below
    TraceRay(tlas, RAY_FLAG_NONE, 0xFF, 0, payload);

    outputImage.write(id.xy, vec4(payload.color, 1.0));
}

// ================= miss (skybox) =================
[[stage(miss)]]
void missMain(inout RayPayload payload)
{
    payload.color = scene.skyColor;
    payload.distance = -1.0;
}

// ================= closest hit =================
[[stage(closest_hit)]]
void closestHitMain(inout RayPayload payload, HitAttr attr)
{
    // hit position in world space
    vec3 hitPos = WorldRayOrigin() + WorldRayDirection() * gl_THit;

    // simple: fake the normal from barycentrics (real code should interpolate vertex normals)
    vec3 normal = normalize(vec3(attr.bary, 1.0 - attr.bary.x - attr.bary.y));
    vec3 baseColor = vec3(0.8, 0.8, 0.8);

    // direct lighting
    vec3 toLight = scene.lightPos - hitPos;
    float dist = length(toLight);
    vec3 L = toLight / dist;
    float diff = max(dot(normal, L), 0.0);

    // ---- shadow ray ----
    RayDesc shadowRay;
    shadowRay.Origin = hitPos;
    shadowRay.Direction = L;
    shadowRay.TMin = 0.001;
    shadowRay.TMax = dist;      // test only up to the light

    RayPayload shadowPayload;
    shadowPayload.distance = 1.0;   // 1 = assume hit (occluded)
    TraceRay(tlas, RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH, 0xFF, 1, shadowPayload);

    float shadow = shadowPayload.distance > 0.0 ? 0.0 : 1.0; // miss = unoccluded
    vec3 lit = baseColor * diff * shadow * scene.lightColor;

    payload.color = lit + baseColor * 0.05;   // add a small ambient term
    payload.distance = gl_THit;
}

// ================= any hit (early-out for shadow rays) =================
[[stage(any_hit)]]
void anyHitMain(inout RayPayload payload, HitAttr attr)
{
    // a shadow ray marks "occluded" and ends the search on any opaque hit
    payload.distance = 1.0;
    AcceptHitAndEndSearch();
}
```

**Key points**
- `[[ray_payload]] struct RayPayload` marks the payload and is passed as the `inout` first parameter of each stage function.
- `TraceRay`'s `missIndex` selects which miss function runs on a miss; shadow rays and lighting rays can use different indices.
- `RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH` makes a shadow ray stop after the first any-hit — more efficient.
- `gl_LaunchID` / `gl_LaunchSize` compute the pixel coordinate; `gl_THit` gives the hit distance; `WorldRayOrigin()` / `WorldRayDirection()` reconstruct the ray.
- `RWTexture2D` is bound as the output image via `[[binding(0)]]`; raygen writes the result back with `.write()`.

---

## 9. Design-cheatsheet

| Need | GSL idiom |
|------|-----------|
| Declare an entry stage | `[[stage(vertex/fragment/geometry/task/mesh/raygen/closest_hit/miss/any_hit/intersection/compute)]]` |
| Bind a resource | `[[binding(n)]] Type name;` |
| Cross-stage interpolation | `[[location(n), transfer]]` |
| Vertex input layout | `[[vertex_struct]] struct X;` |
| Primitive topology (geometry) | `[[input_primitive(...)]]` / `[[output_primitive(...)]]` |
| Max output vertices (geometry) | `[[max_vertices(n)]]` |
| Geometry per-vertex input (function-parameter style) | `[[primitive_in]] struct X { [[vposition]] vec4 position; ... };` + stage parameter `X in[]` |
| Thread-group size (Mesh/Task) | `[[threads(n)]]` |
| Mesh output size | `[[output_vertices(n)]]` / `[[output_primitives(n)]]` / `[[output_primitive(triangle)]]` |
| Task→Mesh payload | `[[task_payload]] struct X;` |
| Mesh output vertices | `[[mesh_output]] struct X;` + stage `out` params `[[output(vertices)]] out X[]` / `[[output(indices)]] out uint[]` |
| Raytracing payload | `[[ray_payload]] struct X;` |
| Hit attributes | `[[hit_attributes]] struct X;` |
| Acceleration structure | `[[binding(n)]] AccelerationStructure name;` |
| Backend conditional | `#if GSL_BACKEND_VULKAN / METAL / ...` |

> Principle: **no new keywords — all metadata flows through `[[...]]` attributes**. This keeps the language core small while allowing smooth extension to future stages (such as mesh / task shaders).
