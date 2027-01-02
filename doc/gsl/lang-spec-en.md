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

---

## Appendix A: Backend Compatibility Matrix

GSL aims to "write once, compile to many backends", but the **capability floor differs wildly** between backends. This appendix maps "GSL feature → earliest backend version that supports it". A `—` means the backend can **never** support it (an architectural gap, not a version issue).

> How to read: if a shader uses `[[stage(geometry)]]`, it cannot be lowered to GLSL 1.20 (OpenGL 2.1), cannot target SM1.x/2.0/3.0 (vs/ps only), and cannot target the earliest Metal. The compiler should reject the combination during capability checking (see the `[[require]]` mechanism in Section 3) rather than silently emitting broken code.

### A.1 GLSL / OpenGL (including the extreme floor: OpenGL 2.0 / GLSL 1.10)

OpenGL-to-GLSL version mapping: GL 2.0→GLSL 1.10, 2.1→1.20, 3.0→1.30, 3.1→1.40, 3.2→1.50, 3.3→3.30; from 4.x onward the GLSL version equals the GL version (4.1→4.10). **OpenGL 2.0 (GLSL 1.10) is the absolute floor for usable shaders** — below it (ARB assembly, or GL 1.x with no shaders at all) GSL has nothing to target.

| GSL feature / syntax | Earliest GLSL | OpenGL | Notes |
|---|---|---|---|
| Vertex/fragment shaders, `gl_Position`, `gl_FragColor` | 1.10 | 2.0 | Floor. Integers are "a programming aid" only — no hardware integer guarantee (16-bit + sign, may fall back to float, no portable overflow) |
| `in` / `out` / `inout` parameter qualifiers | 1.10 | 2.0 | Supported |
| Base types `mat2/3/4`, `vec2/3/4` | 1.10 | 2.0 | Supported |
| `[[location(n)]]` explicit binding | 1.30 (in/out) / 3.30 (layout) | 3.0 / 3.3 | GLSL 1.20 has no `layout(location=)`; must use `glBindAttribLocation` / `gl_FragData[]` |
| `[[binding(n)]]` UBO (uniform block) | 1.40 | 3.1 | **GLSL 1.20 has no uniform blocks** — only loose `uniform`s |
| Texture arrays `sampler2DArray` | 1.30 | 3.0 | 1.20 has no texture arrays / sampler objects |
| Real integers (bitwise ops, `uint`) | 1.30 (limited) / 4.00 (full) | 3.0 / 4.0 | 1.10–1.20 integers are not portable |
| `[[stage(geometry)]]` | 1.40 (core) / 1.20 (ext) | 3.2 / 2.1+ext | Absent in 1.10 |
| `[[stage(tessellation)]]` | 4.00 | 4.0 | Absent earlier |
| `[[stage(compute)]]` | 4.30 | 4.3 | **No compute before GLSL 4.30** |
| SSBO (`RWStructuredBuffer` equivalent) | 4.30 | 4.3 | 4.1 lacks it — must emulate via texture/UBO |
| 32-bit atomics | 4.30 | 4.3 | Absent earlier |
| Explicit `layout(binding=)` | 4.20 | 4.2 | 4.1 needs `GL_ARB_shading_language_420pack` |
| `[[stage(mesh/task)]]` | — (extension only) | needs `GL_NV_mesh_shader` etc. | No portable core support in OpenGL |
| `[[stage(raygen/closest_hit/...)]]` | — | none | OpenGL has no ray-tracing pipeline; use Vulkan |
| `RWTexture2D` / image load-store | 4.20 | 4.2 | Absent earlier |

> ⚠️ **OpenGL 2.0 / GLSL 1.10 hard limits** (a GSL shader lowered here is rejected or needs heavy fallback): no UBO, no integer guarantee, no texture arrays, no geometry/tessellation/compute stages, no layout binding, no core FBO (extension only), max texture size not guaranteed above 64×64. **On GL 2.0, GSL is effectively limited to vertex + fragment + a single texture sample.** Recommend targeting at least GL 3.3 (GLSL 3.30), or 4.1 (the macOS ceiling).

### A.2 DirectX / HLSL (back to Shader Model 1.0)

| GSL feature / syntax | Earliest SM | DirectX | Notes |
|---|---|---|---|
| Vertex shader | vs_1_1 (SM1.0) | 8.0 | Absolute floor. ~128 instructions max, no flow control, no integers |
| Pixel shader | ps_1_1 ~ ps_1_4 (SM1.x) | 8.0 / 8.1 | Severe limits: few instructions, no dynamic branching |
| Static flow control, 256 instructions | SM2.0 | 9.0 | vs_2_0/ps_2_0. Still no real integers, no dynamic branch |
| Dynamic branching, vertex texture fetch, 32-bit float | SM3.0 | 9.0c | vs_3_0/ps_3_0. Ceiling of "feature level 9_3" |
| Geometry shader, unified core, full integer/bitops, `ConstantBuffer`, 128 resource binds | SM4.0 | 10.0 | **GSL's `[[binding]]` UBO and geometry stage become usable here** |
| SM4.1 | 4.1 | 10.1 | Minor extensions |
| Tessellation (Hull/Domain), compute shader, structured/byte-address buffers | SM5.0 | 11.0 | `StructuredBuffer`, compute, tessellation from here |
| Descriptor array indexing | SM5.1 | 11.3 / 12 | More flexible resource binding |
| Wave intrinsics, geometry instancing | SM6.0 | 12 | Wave ops from 6.0 |
| Ray tracing (raygen/closest_hit/any_hit/miss/intersection) | SM6.3 / 6.5 | 12 | Full DXR 1.1 needs SM6.5 |
| Mesh / Amplification (Task) shaders | SM6.5 | 12 | `[[stage(mesh/task)]]` needs SM6.5 + mesh-shader hardware |

> Note: feature levels 9_x compile via `*_4_0_level_9_x` profiles but actually target SM2.x-class hardware — much weaker than native SM4. A GSL shader marked `[[require(sm_4_0)]]` will be rejected on a 9_3 device.

### A.3 Metal / MSL (back to Metal 1.0)

Metal shipped at WWDC 2014 with iOS 8 / A7; MSL was C++11-based (later C++14 for Metal 2, C++17 for Metal 4). **The earliest compilable target is Metal 1.0 (iOS 8); in practice 1.1 (iOS 9 / macOS 10.11) is the real floor since 1.0 is deprecated.** Core graphics was complete from day one; Metal's main gaps are **no ray tracing and no mesh in early versions**.

Version/OS mapping (iOS + macOS):

| Metal | iOS | macOS | Notes |
|---|---|---|---|
| 1.0 | iOS 8 | — | iOS-only; never shipped on macOS |
| 1.1 | iOS 9 | macOS 10.11 (El Capitan) | First cross-platform Metal; the practical floor |
| 1.2 | iOS 10 | macOS 10.12 | — |
| 2.0 | iOS 11 | macOS 10.13 | MSL based on C++14 |
| 2.1 | iOS 12 | macOS 10.14 | — |
| 2.2 | iOS 13 | macOS 10.15 | — |
| 2.3 | iOS 14 | macOS 11.0 | — |
| 2.4 | iOS 14 / 15 | macOS 11 / 12 | — |
| 3.0 | iOS 16 | macOS 13 (Ventura) | Unified versioning; mesh + ray tracing |
| 3.1 | iOS 17 | macOS 14 | — |
| 3.2 | iOS 18 | macOS 15 | Apple Silicon only |
| 4.0 | iOS 26 | macOS 26 | MSL based on C++17 |

| GSL feature / syntax | Earliest MSL | iOS | macOS | Notes |
|---|---|---|---|---|
| Vertex/fragment/compute, threadgroups, `sample()` | 1.0 / 1.1 | iOS 8 / 9 | macOS 10.11 | Floor. Core rendering + compute present from the start |
| `[[vposition]]` (`[[position]]`), `[[location(n)]]` (`[[user(locn)]]`) | 1.0 | iOS 8 | — (macOS starts at 1.1 / 10.11) | Supported |
| `[[binding(n)]]` (`[[buffer]]`/`[[texture]]`/`[[sampler]]`) | 1.0 | iOS 8 | macOS 10.11 | Explicit binding from day one |
| Geometry / tessellation stages | — | — | — | **Metal has no geometry shader and no standalone tessellation stage** — `[[stage(geometry)]]` has no 1:1 mapping |
| `RWTexture2D` (`texture2d<T, access::write>` + `write()`) | 1.0 | iOS 8 | macOS 10.11 | Supported |
| Mesh / Task (`[[stage(mesh/task)]]`) | 3.0 | iOS 16 | macOS 13 | Mesh shading from Metal 3 |
| Ray tracing (acceleration structures, intersection/anyhit/closesthit/raygen) | 3.0 (Apple Silicon) | iOS 16 | macOS 13 | **RT only on Apple GPUs (A13+/Apple Silicon), Metal 3+** |

> ⚠️ Two inherent Metal gaps: ① **no geometry shader, no traditional tessellation stage** — `[[stage(geometry)]]` must be lowered via mesh shaders or expansion, not mapped directly; ② **ray tracing and mesh require Metal 3 + specific Apple Silicon** — older devices (A7–A14 etc.) have no hardware RT even after OS upgrade.

### A.4 Vulkan / SPIR-V (essentially no impact)

Vulkan is GSL's **primary native backend** — Slang's SPIR-V backend is the most mature and complete. Using core Vulkan 1.0 plus standard extensions, nearly every GSL feature has a counterpart: ray tracing (`SPV_KHR_ray_tracing` / Vulkan 1.2+), mesh (`VK_EXT_mesh_shader`), and geometry/tessellation/compute are all supported. The only version constraints come from the SPIR-V version and device extensions, not the language itself.

| GSL feature | Vulkan / SPIR-V requirement | Notes |
|---|---|---|
| Vertex/fragment/geometry/tessellation/compute | Vulkan 1.0 + SPIR-V 1.0 | All native, no barrier |
| `[[binding]]` / descriptor set | Vulkan 1.0 | Native mapping |
| Integer / 64-bit / atomics / SSBO | Vulkan 1.0 (some need 1.1/1.2 or extensions) | Essentially available |
| Ray tracing | Vulkan 1.2 + `VK_KHR_ray_tracing_pipeline` + `VK_KHR_acceleration_structure` | Needs device extensions |
| Mesh / Task | `VK_EXT_mesh_shader` (or `VK_NV_mesh_shader`) | Needs extension |
| `RWTexture2D` → storage image | Vulkan 1.0 | Requires a format qualifier (e.g. `rgba32f`), which GSL abstracts away |

> Conclusion: **the Vulkan backend exerts almost no version-downgrade pressure on GSL.** The only things needing `[[require]]` are device extensions (ray tracing, mesh), not the "stage doesn't exist at all" hard gaps seen in GLSL/SM/MSL. This is why Vulkan/SPIR-V is the recommended golden backend, with others lowered from it (e.g. SPIR-V → GLSL 410 via SPIRV-Cross).

### A.5 Lowest-common-denominator cheat sheet

If one GSL shader must run at **every backend's own floor** (GL 2.0 / SM1.x / Metal 1.0), the usable intersection is tiny:

- ✅ Available: vertex + fragment, basic `vec/mat` types, 2D texture sampling, simple branching, `gl_Position`/`gl_FragColor`-level I/O
- ❌ Unavailable: UBO/`[[binding]]` (absent in GL 2.0, SM1.x), integer guarantee (GL 1.x, SM1/2), any modern stage (geometry/tessellation/compute/raytracing/mesh), explicit layout binding, SSBO, atomics

> Practical advice: don't chase "one shader runs on GL 2.0 + SM1 + Metal 1.0" — that regresses to the fixed-function era. **A sane floor is GL 3.3 / SM4.0 / Metal 1.1**, where UBOs, geometry shaders, integers and explicit bindings are all present. For compute/SSBO, raise to GL 4.3 / SM5.0 / Metal 1.1. For ray tracing and mesh, require Vulkan 1.2+ / SM6.5 / Metal 3.0 across the board.

---

## Appendix B: OpenGL / OpenGL ES Version → OS Support Matrix

This appendix maps **OpenGL and OpenGL ES versions to the minimum OS that first exposed them natively** — no compatibility layers, no translation (no ANGLE, no Metal-to-MoltenVK-style shims, no Mesa-on-Windows, no software rasterizers). "Support" means the OS shipped a native driver/framework exposing that version on at least some of its hardware; a specific old GPU may still cap out lower.

> Reading note: an OS can expose a given GL version *only if the GPU driver supports it*. The tables below give the **OS-level floor**; actual availability also depends on vendor driver support (see the per-row GPU caveats). Apple's deprecation policy is the sharpest edge: macOS froze OpenGL at **4.1** (never 4.2+) and deprecated it since 10.14 Mojave (still present, last / highest = 4.1).

### B.1 OpenGL (desktop) → minimum OS

| OpenGL | GLSL | Windows (native WGL/ICD) | macOS (native) | Linux (Mesa / proprietary) | Notes |
|---|---|---|---|---|---|
| 1.1 | — | Win95 OSR2 / NT 4.0 (via GPU driver) | 10.0 (via driver) | X11 + Mesa | Pre-shader; no GSL target |
| 1.2 | — | via driver | 10.0 | Mesa | Pre-shader |
| 1.3 | — | via driver | 10.0 (10.3+ more complete) | Mesa | Pre-shader |
| 1.4 / 1.5 | — | via driver | 10.3 / 10.4 | Mesa | 1.5 adds buffer objects |
| 2.0 | 1.10 | WinXP (driver; Vista has better ICD) | 10.5 (Leopard) | Mesa 6.x+ | **GSL floor**: vertex+fragment shaders |
| 2.1 | 1.20 | WinXP / Vista | 10.5 / 10.6 | Mesa | Adds `layout`-free shading niceties |
| 3.0 | 1.30 | WinXP/Vista/7 (driver) | — (never native) | Mesa 10.x (core) | Removes fixed-function |
| 3.1 | 1.40 | Win7+ (driver) | — | Mesa | UBO (uniform blocks) |
| 3.2 | 1.50 | Win7+ (driver) | — (Apple never exposed 3.2+ core) | Mesa | Geometry shader core |
| 3.3 | 3.30 | Win7+ (driver) | — | Mesa | **Recommended GSL floor** |
| 4.0 | 4.00 | Win7+ (driver) | — | Mesa | Tessellation |
| 4.1 | 4.10 | Win7+ (driver) | **10.7 (Lion) — macOS ceiling** | Mesa | **macOS max; deprecated since 10.14** |
| 4.2 | 4.20 | Win7+ (driver) | — (never on macOS) | Mesa | `layout(binding=)`, image load-store, atomics |
| 4.3 | 4.30 | Win7+ (driver) | — | Mesa | Compute shader, SSBO |
| 4.4 | 4.40 | Win7+ / Win8+ | — | Mesa | — |
| 4.5 | 4.50 | Win7+ / Win8.1+ / Win10 | — | Mesa | **Recommended modern desktop floor** |
| 4.6 | 4.60 | Win10+ (driver) | — | Mesa 18+ | SPIR-V intake, latest |

> ⚠️ macOS specifics: native OpenGL tops out at **4.1 on macOS 10.7+**, and Apple **deprecated OpenGL and OpenCL as of macOS 10.14 (Mojave)** — the framework still ships, but is frozen at 4.1 and receives no new features. There is **no native OpenGL 4.2+ on any macOS version**. For modern GPU work on Apple platforms, use **Metal** (or MoltenVK/Vulkan via translation, excluded here per scope).

### B.2 OpenGL ES → minimum OS (mobile + embedded)

OpenGL ES versions map to an API level (Android) or OS version (iOS). **ANGLE excluded** (that would let ES run atop D3D on Windows — out of scope).

| OpenGL ES | GLSL ES | iOS (native) | Android (native) | Notes |
|---|---|---|---|---|
| 1.0 / 1.1 | — (fixed-function) | — (iOS never shipped ES 1.x) | Android 1.0+ (ES 1.0), 1.6+ (ES 1.1) | Pre-shader ES; not a GSL target |
| 2.0 | 1.00 | **iOS 5.0** (ES 2.0 on A5+) | **Android 2.1 (API 7)** | **GSL mobile floor**: vertex+fragment shaders, no UBO/integers-in-core |
| 3.0 | 3.00 | **iOS 7.0** (64-bit devices; A7+) | **Android 4.3 (API 18)** | UBO, integer ops, texture arrays, transform feedback, multiple render targets |
| 3.1 | 3.10 | **iOS 8.0** (ES 3.1 on A7+) | **Android 5.0 (API 21)** | Compute shader, SSBO, atomics, draw indirect |
| 3.2 | 3.20 | **iOS 9.0** (A8+/selected) | **Android 8.0 (API 26)** | Geometry/tessellation shaders, ASTC, multisample |
| — | — | iOS 13+ deprecates **OpenGL ES** | Android 9 (API 28) deprecates ES; Android 15 (API 35) removes non-ANGLE ES | **ES is deprecated on both mobile OSes**; use Metal (iOS) / Vulkan (Android) |

> ⚠️ Mobile specifics:
> - **Apple**: OpenGL ES is **deprecated since iOS 12 / fully discouraged from iOS 13**; ES 3.0 requires 64-bit (A7+, iOS 7); ES 3.1/3.2 available only on newer A-series GPUs. New apps must use **Metal**.
> - **Android**: ES 2.0 (API 7) is the historical floor, ES 3.0 (API 18) the practical floor, ES 3.1 (API 21) for compute. Since **Android 7 (API 24)** Vulkan is available; **Android 15 (API 35)** drops non-ANGLE OpenGL ES for new platform use.
> - **GSL lowering**: targeting ES 2.0 (GLSL ES 1.00) hits the same wall as desktop GL 2.0 — no UBO, no integer guarantee, no layout binding. Prefer **ES 3.0 (GLSL ES 3.00)** or higher.

### B.3 Quick mapping: GSL stage → minimum ES / GL version

| GSL feature | Min OpenGL (GLSL) | Min OpenGL ES (GLSL ES) |
|---|---|---|
| vertex + fragment | 2.0 (1.10) | 2.0 (1.00) |
| `[[binding]]` UBO | 3.1 (1.40) | 3.0 (3.00) |
| `[[location]]` layout | 3.3 (3.30) | 3.0 (3.00) |
| integer/bitwise ops | 4.0 (4.00, full) | 3.0 (3.00) |
| `[[stage(geometry)]]` | 3.2 (1.50) | 3.2 (3.20) |
| `[[stage(tessellation)]]` | 4.0 (4.00) | 3.2 (3.20) |
| `[[stage(compute)]]` | 4.3 (4.30) | 3.1 (3.10) |
| SSBO / `RWTexture2D` image | 4.3 / 4.2 | 3.1 / 3.1 |
| mesh / task | extension only | extension only |
| ray tracing | — (use Vulkan) | — (use Vulkan) |

> Bottom line for GSL backends: the **desktop floor is GL 3.3 (GLSL 3.30)** and the **mobile floor is ES 3.0 (GLSL ES 3.00)** for a featureful shader; GL 2.0 / ES 2.0 only buys vertex+fragment+single-texture. On Apple platforms, **desktop GL is frozen at 4.1 and ES is deprecated** — Metal is the only forward-looking path.
