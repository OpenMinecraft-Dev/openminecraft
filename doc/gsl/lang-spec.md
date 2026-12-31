# GSL 着色语言规范（GSL Specification）

> GSL 是一门面向多后端（Vulkan / Metal / D3D / WebGPU 等）的中间着色语言。
> 设计目标：**一份源码，通过属性（attribute）标注阶段与绑定，交叉编译到多种着色器格式**。
> 语法刻意贴近 GLSL/HLSL 的表达式习惯，但用统一的 `[[...]]` 属性系统取代各家分散的限定符与语义标注。

---

## 1. 语言总览

GSL 的核心思想可以概括为三句话：

1. **类型与表达式**沿用 GLSL 习惯（`vec3`、`mat4`、`dot()`、`normalize()` 等）。
2. **阶段、绑定、插值、I/O** 等"给编译器的元信息"统一用 `[[...]]` 属性表达。
3. **资源（UBO / 纹理 / 采样器 / 加速结构）** 用 `[[binding(n)]]` 声明为全局变量，由编译器映射到目标后端的 descriptor / binding。

### 1.1 一个最小示例（顶点 + 片元）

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

## 2. 词法与基础类型

### 2.1 标量类型

| 类型 | 含义 |
|------|------|
| `void` | 空 |
| `bool` | 布尔 |
| `int` | 32 位有符号整数 |
| `uint` | 32 位无符号整数 |
| `float` | 32 位浮点 |
| `double` | 64 位浮点（部分后端不支持） |

### 2.2 向量与矩阵

```gsl
vec2 vec3 vec4          // 浮点向量
ivec2 ivec3 ivec4       // 整数向量
uvec2 uvec3 uvec4       // 无符号整数向量
bvec2 bvec3 bvec4       // 布尔向量
dvec2 dvec3 dvec4       // 双精度向量
mat2 mat3 mat4          // 方阵
mat2x3 mat3x4 ...       // 非方阵（mat{C}x{R}）
```

### 2.3 纹理与采样器

```gsl
sampler2D  sampler3D  samplerCube
sampler2DArray  samplerCubeArray
texture2D  texture2DArray  textureCube
image2D  image2DArray
sampler  samplerShadow
```

纹理统一通过 `.sample(coord)` 方法调用，而非自由函数：

```gsl
vec4 c = inTexture.sample(vec3(uv, 0));
```

### 2.4 预处理

支持 `#include`、`#if / #ifdef / #ifndef / #elif / #else / #endif`、`#define`、`#undef`、`#error`、`#warning`、`#pragma`、`#line`。

编译期可通过后端宏做条件分支：

```gsl
#if GSL_BACKEND_VULKAN
    // Vulkan 专有路径
#elif GSL_BACKEND_METAL
    // Metal 专有路径
#endif
```

---

## 3. 属性系统（`[[...]]`）

属性是 GSL 区分于传统着色语言的核心机制。所有属性写在 `[[ ]]` 内，多个属性可用逗号并列。

### 3.1 阶段属性

| 属性 | 说明 |
|------|------|
| `[[stage(vertex)]]` | 顶点着色器入口 |
| `[[stage(fragment)]]` | 片元着色器入口 |
| `[[stage(geometry)]]` | 几何着色器入口（见第 5 节） |
| `[[stage(task)]]` | 任务（amplification）着色器入口（见第 6 节） |
| `[[stage(mesh)]]` | 网格着色器入口（见第 6 节） |
| `[[stage(raygen)]]` | 光线生成入口（见第 7 节） |
| `[[stage(closest_hit)]]` | 最近命中入口（见第 7 节） |
| `[[stage(any_hit)]]` | 任意命中入口（见第 7 节） |
| `[[stage(miss)]]` | 未命中入口（见第 7 节） |
| `[[stage(intersection)]]` | 自定义相交入口（见第 7 节） |
| `[[stage(compute)]]` | 计算着色器入口 |

### 3.2 绑定属性

```gsl
[[binding(0)]] ObjectInfo ubo;      // UBO / 统一缓冲
[[binding(1)]] Camera camera;       // 另一个 UBO
[[binding(2)]] sampler2D inTexture; // 采样器
[[binding(3)]] AccelerationStructure tlas; // 加速结构（光追）
```

### 3.3 顶点结构与 I/O 限定符

```gsl
[[vertex_struct]] struct ObjectVertex;   // 标记该 struct 为顶点输入布局

[[location(0), transfer]] vec2 objTexCoord;  // 从顶点传递到片元，插值
[[location(1), transfer]] vec3 objNormal;
[[vposition, out]] vec4 vertexPos;           // 顶点输出位置
[[location(0), out]] vec4 outColor;          // 片元输出颜色
```

**I/O 与插值限定符一览**

| 限定符 | 作用 |
|--------|------|
| `in` | 阶段输入 |
| `out` | 阶段输出 |
| `inout` | 既可读写输入 |
| `transfer` | 跨阶段传递（顶点 → 下一阶段，自动插值） |
| `vposition` | 标记为该阶段的输出位置（等价 `gl_Position`） |
| `flat` / `smooth` / `noperspective` | 插值方式 |
| `centroid` | 质心插值 |

### 3.4 其他限定符

`const`、`uniform`、`shared`、`highp` / `mediump` / `lowp`、`row_major` / `column_major`、`location`、`binding`、`set`、`push_constant` 等。

---

## 4. 内建函数与常量

### 4.1 数学与向量内建

```gsl
normalize dot cross length distance reflect refract faceforward
max min clamp mix step smoothstep abs sign floor ceil fract mod
pow exp exp2 log log2 sqrt inversesqrt
sin cos tan asin acos atan radians degrees
transpose inverse determinant
fma mad lerp saturate
```

### 4.2 纹理内建

```gsl
texture textureLod texelFetch sample
```

### 4.3 常量

```gsl
true false
gl_Position gl_PointSize gl_VertexID gl_InstanceID
gl_FragCoord gl_FrontFacing gl_FragDepth
gl_WorkGroupID gl_LocalInvocationID gl_GlobalInvocationID
```

---

## 5. Geometry Shader 扩展

几何着色器运行在图元（点/线/三角形）级别，能**增删顶点、改变图元拓扑、一次处理整个图元**。它需要额外的图元拓扑与输出顶点数声明——这些全部用属性表达，不引入新关键字。

### 5.1 图元类型枚举

| 属性 | 含义 |
|------|------|
| `[[input_primitive(points)]]` | 输入为点 |
| `[[input_primitive(lines)]]` | 输入为线段 |
| `[[input_primitive(triangles)]]` | 输入为三角形 |
| `[[input_primitive(lines_adjacency)]]` | 带邻接的线 |
| `[[input_primitive(triangles_adjacency)]]` | 带邻接的三角形 |
| `[[output_primitive(points)]]` | 输出点 |
| `[[output_primitive(line_strip)]]` | 输出线带 |
| `[[output_primitive(triangle_strip)]]` | 输出三角形带 |

### 5.2 顶点数上限

```
[[max_vertices(n)]]   // 该几何着色器最多可输出的顶点数
```

### 5.3 输入图元结构（函数参数风格）

几何着色器的输入是"一个图元的全部顶点"。与 mesh 输出、光追 payload 一致，GSL 把整个输入图元**作为阶段函数的参数传入**：先用一个 `[[primitive_in]]` 标记的 struct 描述单个顶点的输入布局（位置字段用 `[[vposition]]` 标注，等价 `gl_in[i].gl_Position`），再把该结构以**数组**形式作为 `geomMain` 的参数，数组长度由 `[[input_primitive]]` 隐式决定（三角形=3，带邻接三角形=6，线=2）。

```gsl
[[primitive_in]] struct TriangleIn {
    [[vposition]] vec4 position;      // 等价 gl_in[i].gl_Position
    [[location(0)]] vec3 normal;      // 顶点阶段传来的 transfer 量
    [[location(1)]] vec2 texCoord;
};

[[input_primitive(triangles)]]
[[output_primitive(line_strip)]]
[[max_vertices(2)]]
[[stage(geometry)]]
void geomMain(TriangleIn tri[])       // 数组长度 = 图元顶点数（三角形为 3）
{
    vec3 center = (tri[0].position.xyz
                 + tri[1].position.xyz
                 + tri[2].position.xyz) / 3.0;
    // ...
}
```

即：几何阶段的输入全部收敛到函数签名上——`tri[i].position` 取内建位置、`tri[i].normal` 取自定义逐顶点量，无需依赖任何全局内置数组。当前图元序号仍可用内置变量 `gl_PrimitiveIDIn` 获取。这种风格与 `[[task_payload]]`、`[[ray_payload]]`、mesh 的 `out` 输出参数完全统一：**所有跨阶段数据都走函数参数，全局只留绑定型资源**。

### 5.4 几何阶段内置变量

| 内置变量 | 含义 |
|----------|------|
| `gl_PrimitiveIDIn` | 当前输入图元的 ID |
| `gl_InvocationID` | 当前调用实例（用于几何实例化） |
| `gl_Layer` | 渲染到纹理数组的层（可写） |
| `gl_ViewportIndex` | 视口索引（可写） |

### 5.5 几何阶段内建函数

| 函数 | 作用 |
|------|------|
| `EmitVertex()` | 把一个顶点推入当前输出图元 |
| `EndPrimitive()` | 结束当前图元，开始下一个 |
| `EmitStreamVertex(stream)` | 向指定流发射顶点（多流输出） |
| `EndStreamPrimitive(stream)` | 结束指定流的图元 |

### 5.6 完整示例见第 8.1 节

---

## 6. Mesh / Task Shader 扩展（AMPL 网格着色管线）

Mesh / Task 是替代"输入装配 + 顶点 + 几何"的现代网格着色管线（AMPL，又称 Mesh Shading）。它把网格拆成固定大小的 **meshlet（网格小块）**，由 GPU 线程组协作产出顶点与图元，天然适合 GPU 驱动剔除与程序化几何。GSL 用 `[[stage(task)]]` 与 `[[stage(mesh)]]` 两个属性描述这一管线。

### 6.1 管线模型

```
Task（amplification）阶段  ──>  Mesh 阶段  ──>  光栅化
   [可选] 决定派发几个 meshlet        产出顶点 + 图元
```

- **Task Shader（放大/任务）**：可选。以线程组为单位运行，决定后续启动多少个 Mesh 工作组，并向每个组传递载荷。适合做 meshlet 级的视锥/遮挡剔除与 LOD 选择。
- **Mesh Shader（网格）**：必选。以线程组为单位协作，直接输出**顶点数组**和**图元（三角形/线/点）索引数组**，跳过传统输入装配器。

### 6.2 线程组规模属性

Mesh 与 Task 都必须声明线程组的一维大小（最大线程数）：

```
[[threads(n)]]   // 该阶段单个线程组的线程数（编译期常量）
```

### 6.3 输出声明属性（Mesh 阶段）

| 属性 | 说明 |
|------|------|
| `[[output_vertices(n)]]` | 该 Mesh 阶段最多输出的顶点数 |
| `[[output_primitives(n)]]` | 最多输出的图元（三角形/线/点）数 |
| `[[output_primitive(triangle)]]` | 输出图元类型：`triangle` / `line` / `point` |
| `[[output(indices)]]` | 标记某数组为该 mesh 的输出图元索引缓冲 |

### 6.4 Task → Mesh 载荷

Task 阶段向 Mesh 阶段传递的数据用 `[[task_payload]]` 标记 struct，与光追 payload 的设计语言一致：

```gsl
[[task_payload]] struct MeshTask {
    uint meshletIndex;   // 要处理的 meshlet 编号
    uint lodLevel;       // 选中的 LOD
};
```

Task 阶段通过内建函数 `DispatchMesh(groups, payload)` 启动下游 Mesh 工作组。

### 6.5 输出顶点结构

Mesh 阶段输出的逐顶点数据用一个 `[[mesh_output]]` 标记的 struct 描述，其中位置字段用 `[[vposition]]` 标注：

```gsl
[[mesh_output]] struct MeshVertex {
    [[vposition]] vec4 position;
    [[location(0)]] vec2 uv;
    [[location(1)]] vec3 normal;
};
```

与光追 payload 一致，Mesh 阶段的输出**不作为全局数组声明，而是作为阶段函数的输出参数传入**——顶点数组用 `[[output(vertices)]]` 标注、图元索引数组用 `[[output(indices)]]` 标注，均带 `out` 限定符。这样阶段的所有输入（payload）与输出（顶点、索引）都集中在函数签名上，依赖关系一目了然：

```gsl
[[stage(mesh)]]
void meshMain(
    MeshTask payload,                                   // Task 传入的载荷（输入）
    [[output(vertices)]] out MeshVertex outVertices[],  // 长度 <= output_vertices(n)
    [[output(indices)]]   out uint outIndices[]         // 长度 <= output_primitives(n) * 3
);
```

### 6.6 Mesh 阶段内置变量

| 内置变量 | 含义 |
|----------|------|
| `gl_WorkGroupID` (uvec3) | 当前线程组 ID |
| `gl_LocalInvocationID` (uvec3) | 组内线程 ID |
| `gl_GlobalInvocationID` (uvec3) | 全局线程 ID |
| `gl_PrimitiveID` (int) | 当前输出图元的 ID（写） |
| `gl_MeshViewCountNV` 等 | 厂商扩展变量（经 `[[require]]` 声明后可用） |

### 6.7 Mesh / Task 内建函数

| 函数 | 作用 | 阶段 |
|------|------|------|
| `SetMeshOutputs(vertexCount, primitiveCount)` | 声明本次实际输出的顶点数与图元数（可小于上限） | mesh |
| `DispatchMesh(groupCountX, payload)` | 启动下游 mesh 工作组 | task |

### 6.8 完整示例见第 8.2 节

---

## 7. Raytracing Shader 扩展

光线追踪是多阶段、带递归的着色模型。GSL 用**属性标注阶段 + 标记 struct 用途**的方式描述光追特有的数据结构（加速结构、光线、payload、命中属性），保持与整体属性系统一致。

### 7.1 内置类型

| 类型 | 含义 |
|------|------|
| `AccelerationStructure` | 加速结构句柄（TLAS / BLAS），通过 `[[binding]]` 绑定 |
| `RayDesc` | 光线描述符，含 `Origin`、`Direction`、`TMin`、`TMax` |

```gsl
// RayDesc 的等价结构（语言内置，字段固定）
// vec3 Origin;
// vec3 Direction;
// float TMin;
// float TMax;
```

### 7.2 Payload 与 Hit Attributes

光追阶段之间通过 **payload（载荷）** 传递数据，`intersection` 阶段通过 **hit attributes（命中属性）** 向 `any_hit` / `closest_hit` 传递数据。GSL 用属性标记 struct 的用途：

```gsl
[[ray_payload]] struct RayPayload {
    vec3 color;
    float distance;
    uint recursionDepth;
};

[[hit_attributes]] struct HitAttributes {
    vec2 barycentric;   // 重心坐标
};
```

> 设计说明：payload 采用"标记 struct + 作为阶段函数首参传入"的方式（贴近 Slang/DXC 语义），
> 而非全局声明。这样支持多个 payload、并且跨阶段传递关系清晰、可读性强。

### 7.3 光追阶段属性

| 属性 | 说明 | 主要职责 |
|------|------|----------|
| `[[stage(raygen)]]` | 光线生成 | 发射初始光线、写结果图 |
| `[[stage(closest_hit)]]` | 最近命中 | 着色命中点、可继续追踪次级光线 |
| `[[stage(any_hit)]]` | 任意命中 | 透明度/阴影判断，可提前结束搜索 |
| `[[stage(miss)]]` | 未命中 | 处理射向空场景的光线（如天空盒） |
| `[[stage(intersection)]]` | 自定义相交 | 程序化几何（过程式图元）的相交测试 |

### 7.4 光追阶段内置变量

| 内置变量 | 含义 | 可用阶段 |
|----------|------|----------|
| `gl_LaunchID` (uvec3) | 当前像素/线程在 dispatch 中的三维 ID | raygen |
| `gl_LaunchSize` (uvec3) | dispatch 的三维尺寸 | raygen |
| `gl_PrimitiveID` (int) | 命中图元 ID | closest_hit / any_hit |
| `gl_InstanceID` (int) | 命中的实例 ID | closest_hit / any_hit |
| `gl_InstanceCustomIndex` (int) | 实例自定义索引 | closest_hit / any_hit |
| `gl_HitKind` (int) | 命中类型（正面/背面） | closest_hit |
| `gl_THit` (float) | 命中处的光线参数 t | closest_hit / any_hit |

### 7.5 光追内建函数

```
TraceRay(tlas, rayFlags, mask, missIndex, payload)  // 发射光线
DispatchRays(x, y, z)                                // raygen 中启动追踪（隐式，通常由 API 侧调用）
ReportHit(tHit, hitKind, attributes)                 // intersection 上报一次命中
IgnoreHit()                                           // any_hit 忽略本次命中
AcceptHitAndEndSearch()                               // any_hit 接受并终止搜索
WorldRayOrigin() / WorldRayDirection()                // 世界空间光线
ObjectRayOrigin() / ObjectRayDirection()              // 物体空间光线
ObjectToWorld() / WorldToObject()                     // 空间变换矩阵
```

### 7.6 `TraceRay` 签名

```gsl
void TraceRay(
    AccelerationStructure tlas,  // 顶层加速结构
    uint rayFlags,               // 光线标志（如 RAY_FLAG_NONE）
    uint cullMask,               // 实例剔除掩码
    uint missIndex,              // 未命中所索引
    inout RayPayload payload     // 载荷（可跨递归累积）
);
```

### 7.7 完整示例见第 8.2 节

---

## 8. 演示 Demo

### 8.1 Demo A：Geometry Shader —— 三角形法线可视化

**效果**：把输入的三角形网格，在几何阶段额外生成"沿法线方向的小线段"，用于调试法线。输入三角形（`triangles`），输出线带（`line_strip`），每个输入三角形输出一条法线线段（2 个顶点）。

```gsl
#include "basics/structs/camera.gsl"

// ---- 顶点结构（来自顶点阶段）----
[[vertex_struct]] struct VertexIn {
    vec3 inPosition;
    vec3 inNormal;
};

// ---- 传递到片元的插值量 ----
[[location(0), transfer]] vec3 normalColor;
[[vposition, out]] vec4 vertexPos;
[[location(0), out]] vec4 outColor;

// ---- 全局资源 ----
[[binding(0)]] Camera camera;
[[binding(1)]] NormalDebugInfo {
    float normalLength;
    vec4  lineColor;
} debug;

// ================= 几何阶段 =================
// 输入图元结构：位置 + 顶点阶段传来的逐顶点量
[[primitive_in]] struct TriangleIn {
    [[vposition]] vec4 position;   // 等价 gl_in[i].gl_Position
    [[location(0)]] vec3 inNormal;
};

[[input_primitive(triangles)]]
[[output_primitive(line_strip)]]
[[max_vertices(2)]]
[[stage(geometry)]]
void geomMain(TriangleIn tri[])    // 数组长度 = 图元顶点数（三角形为 3）
{
    // 从 tri[] 取三角形三个顶点位置，算中心
    vec3 p0 = tri[0].position.xyz;
    vec3 p1 = tri[1].position.xyz;
    vec3 p2 = tri[2].position.xyz;
    vec3 center = (p0 + p1 + p2) / 3.0;
    vec3 n = normalize(tri[0].inNormal + tri[1].inNormal + tri[2].inNormal);

    // 线段起点：三角形中心
    vertexPos = camera.viewProj * vec4(center, 1.0);
    normalColor = n;
    EmitVertex();

    // 线段终点：沿法线外推
    vec3 tip = center + n * debug.normalLength;
    vertexPos = camera.viewProj * vec4(tip, 1.0);
    normalColor = n;
    EmitVertex();

    EndPrimitive();   // 两个顶点组成一条线段
}

// ================= 片元阶段 =================
[[stage(fragment)]]
void fragMain()
{
    // 把法线方向映射成可视颜色
    vec3 c = normalize(normalColor) * 0.5 + 0.5;
    outColor = vec4(c, 1.0);
}
```

**要点讲解**
- `[[input_primitive(triangles)]]` + `[[output_primitive(line_strip)]]` 声明拓扑转换。
- 输入走函数参数：`[[primitive_in]] struct TriangleIn` 描述单顶点布局，`geomMain(TriangleIn tri[])` 接收整个图元，`tri[i].position` 取位置、`tri[i].inNormal` 取逐顶点量，与 mesh / 光追的传参风格统一。
- `EmitVertex()` 调用两次 + `EndPrimitive()` 组成一条线段；`gl_PrimitiveIDIn` 可用来给每条法线做区分。
- 若要把法线画到纹理数组某一层，可写 `gl_Layer = instanceId;`。

---

### 8.2 Demo B：Mesh / Task Shader —— GPU 驱动的 meshlet 剔除与绘制

**效果**：用一个 Task 阶段对一批 meshlet 做视锥剔除，只为可见的 meshlet 派发 Mesh 工作组；Mesh 阶段再协作产出每个 meshlet 的顶点与三角形索引。展示 `task_payload`、`DispatchMesh`、`SetMeshOutputs` 与 mesh 输出结构的协作。

```gsl
#include "basics/structs/camera.gsl"

// ---- meshlet 描述（只读缓冲，来自场景）----
struct Meshlet {
    uint vertexOffset;
    uint vertexCount;
    uint indexOffset;
    uint indexCount;
    vec3 boundsCenter;   // 用于视锥剔除
    float boundsRadius;
};

[[binding(0)]] Camera camera;
[[binding(1)]] Meshlet meshlets[];      // 全部 meshlet
[[binding(2)]] vec3   meshVertices[];   // 全局顶点池（位置）
[[binding(3)]] uint   meshIndices[];    // 全局索引池

// ---- Task → Mesh 载荷 ----
[[task_payload]] struct MeshTask {
    uint meshletIndex;
};

// ---- Mesh 输出顶点 ----
[[mesh_output]] struct MeshVertex {
    [[vposition]] vec4 position;
    [[location(0)]] vec3 normal;
};

// ================= Task 阶段（剔除）=================
[[threads(32)]]
[[stage(task)]]
void taskMain()
{
    uint id = gl_LocalInvocationID.x;
    uint meshletIdx = gl_WorkGroupID.x;

    Meshlet m = meshlets[meshletIdx];

    // 简单视锥剔除：判断包围球是否在相机前方（示意）
    vec4 viewCenter = camera.viewProj * vec4(m.boundsCenter, 1.0);
    bool visible = viewCenter.z > -viewCenter.w; // 简化近裁剪面测试

    // 仅一个线程负责派发，避免重复
    if (id == 0 && visible) {
        MeshTask payload;
        payload.meshletIndex = meshletIdx;
        DispatchMesh(1, payload);   // 为这个 meshlet 派发 1 个 mesh 工作组
    }
}

// ================= Mesh 阶段（产出图元）=================
[[threads(128)]]
[[output_vertices(64)]]
[[output_primitives(126)]]
[[output_primitive(triangle)]]
[[stage(mesh)]]
void meshMain(
    MeshTask payload,                                  // Task 传入的载荷
    [[output(vertices)]] out MeshVertex outVertices[], // 输出顶点数组（写入对象）
    [[output(indices)]]   out uint outIndices[]        // 输出图元索引数组
)
{
    Meshlet m = meshlets[payload.meshletIndex];
    uint tid = gl_LocalInvocationID.x;

    // 每个线程搬运一个顶点（若顶点数超过线程数需循环，这里示意 1:1）
    if (tid < m.vertexCount) {
        uint vIdx = meshIndices[m.indexOffset + tid]; // 简化：直接用索引池
        vec3 p = meshVertices[m.vertexOffset + tid];
        outVertices[tid].position = camera.viewProj * vec4(p, 1.0);
        outVertices[tid].normal = vec3(0.0, 1.0, 0.0); // 示意
    }

    // 由单线程组装三角形索引（每 3 个索引一个三角形）
    if (tid == 0) {
        uint primCount = m.indexCount / 3;
        for (uint i = 0; i < primCount; i++) {
            outIndices[i * 3 + 0] = meshIndices[m.indexOffset + i * 3 + 0];
            outIndices[i * 3 + 1] = meshIndices[m.indexOffset + i * 3 + 1];
            outIndices[i * 3 + 2] = meshIndices[m.indexOffset + i * 3 + 2];
        }
        // 声明实际输出规模（可小于属性里的上限）
        SetMeshOutputs(m.vertexCount, primCount);
    }
}

// ================= 片元阶段 =================
[[location(0), transfer]] vec3 objNormal;
[[location(0), out]] vec4 outColor;

[[stage(fragment)]]
void fragMain()
{
    vec3 c = normalize(objNormal) * 0.5 + 0.5;
    outColor = vec4(c, 1.0);
}
```

**要点讲解**
- `[[stage(task)]]` 先跑、`[[stage(mesh)]]` 后跑；Task 可选，本例用它做视锥剔除。
- `[[threads(n)]]` 声明两者各自的线程组大小；`[[output_vertices]]` / `[[output_primitives]]` / `[[output_primitive(triangle)]]` 界定 Mesh 阶段的产出上限。
- `[[task_payload]] struct MeshTask` 在阶段间传递 meshlet 编号，`DispatchMesh` 启动下游。
- 输出顶点与图元索引不再是全局数组，而是 `meshMain` 的 `out` 输出参数，用 `[[output(vertices)]]` / `[[output(indices)]]` 标注——与光追 payload 走函数参数同一套风格，输入（payload）与输出（顶点、索引）全部收敛到函数签名上。
- `SetMeshOutputs(vertexCount, primitiveCount)` 在运行时确定真实产出量，允许小于编译期上限，这是 mesh shading 相比几何着色器的关键效率优势。

---

### 8.3 Demo C：Raytracing —— 带阴影的硬表面光线追踪

**效果**：从相机发射光线，命中场景后做一次到光源的阴影光线（shadow ray），未命中则显示天空色。展示 raygen / closest_hit / miss 三个阶段与 payload 的协作。

```gsl
#include "basics/structs/camera.gsl"

// ---- 输出图 ----
[[binding(0)]] RWTexture2D outputImage;
// ---- 顶层加速结构 ----
[[binding(1)]] AccelerationStructure tlas;

// ---- 场景常量 ----
[[binding(2)]] SceneInfo {
    vec3 lightPos;
    vec3 lightColor;
    vec3 skyColor;
    uint maxDepth;
} scene;

// ---- 光线载荷 ----
[[ray_payload]] struct RayPayload {
    vec3 color;
    float distance;        // 命中距离，未命中为 -1
    uint depth;            // 已递归深度
};

// ---- 重心坐标命中属性（三角形）----
[[hit_attributes]] struct HitAttr {
    vec2 bary;
};

// ================= 光线生成 =================
[[stage(raygen)]]
void rayGenMain()
{
    uvec3 id = gl_LaunchID;
    uvec3 size = gl_LaunchSize;
    vec2 uv = (vec2(id.xy) + 0.5) / vec2(size.xy);

    // 由相机构造光线
    RayDesc ray;
    ray.Origin = camera.position;
    ray.Direction = computeRayDir(uv, camera);  // 用户函数：由 uv 反投影
    ray.TMin = 0.001;
    ray.TMax = 1000.0;

    RayPayload payload;
    payload.color = vec3(0.0);
    payload.distance = -1.0;
    payload.depth = 0;

    // 发射主光线；miss 索引 0 对应下面的 missMain
    TraceRay(tlas, RAY_FLAG_NONE, 0xFF, 0, payload);

    outputImage.write(id.xy, vec4(payload.color, 1.0));
}

// ================= 未命中（天空盒）=================
[[stage(miss)]]
void missMain(inout RayPayload payload)
{
    payload.color = scene.skyColor;
    payload.distance = -1.0;
}

// ================= 最近命中 =================
[[stage(closest_hit)]]
void closestHitMain(inout RayPayload payload, HitAttr attr)
{
    // 命中点世界坐标
    vec3 hitPos = WorldRayOrigin() + WorldRayDirection() * gl_THit;

    // 简单：法线由重心坐标伪造（真实场景应取顶点法线插值）
    vec3 normal = normalize(vec3(attr.bary, 1.0 - attr.bary.x - attr.bary.y));
    vec3 baseColor = vec3(0.8, 0.8, 0.8);

    // 直接光照
    vec3 toLight = scene.lightPos - hitPos;
    float dist = length(toLight);
    vec3 L = toLight / dist;
    float diff = max(dot(normal, L), 0.0);

    // ---- 阴影光线 ----
    RayDesc shadowRay;
    shadowRay.Origin = hitPos;
    shadowRay.Direction = L;
    shadowRay.TMin = 0.001;
    shadowRay.TMax = dist;      // 只测到光源为止

    RayPayload shadowPayload;
    shadowPayload.distance = 1.0;   // 1 = 假设命中（有遮挡）
    TraceRay(tlas, RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH, 0xFF, 1, shadowPayload);

    float shadow = shadowPayload.distance > 0.0 ? 0.0 : 1.0; // 未命中=无遮挡
    vec3 lit = baseColor * diff * shadow * scene.lightColor;

    payload.color = lit + baseColor * 0.05;   // 加一点环境项
    payload.distance = gl_THit;
}

// ================= 任意命中（用于阴影光线提前终止）=================
[[stage(any_hit)]]
void anyHitMain(inout RayPayload payload, HitAttr attr)
{
    // 阴影光线只要碰到任何非透明物体，就标记"被遮挡"并终止搜索
    payload.distance = 1.0;
    AcceptHitAndEndSearch();
}
```

**要点讲解**
- `[[ray_payload]] struct RayPayload` 用属性标记载荷，作为每个阶段函数的 `inout` 首参传递。
- `TraceRay` 的 `missIndex` 参数决定未命中时调用哪个 miss 函数；阴影光线与照明光线可用不同索引区分。
- `RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH` 让阴影光线在第一次任何命中后就停止，效率更高。
- `gl_LaunchID` / `gl_LaunchSize` 计算像素坐标；`gl_THit` 取命中距离；`WorldRayOrigin()` / `WorldRayDirection()` 还原光线。
- `RWTexture2D` 通过 `[[binding(0)]]` 绑定为输出图，raygen 里 `.write()` 写回结果。

---

## 9. 设计原则速查

| 需求 | GSL 写法 |
|------|----------|
| 声明入口阶段 | `[[stage(vertex/fragment/geometry/task/mesh/raygen/closest_hit/miss/any_hit/intersection/compute)]]` |
| 绑定资源 | `[[binding(n)]] 类型 名称;` |
| 跨阶段插值 | `[[location(n), transfer]]` |
| 顶点输入布局 | `[[vertex_struct]] struct X;` |
| 图元拓扑（几何） | `[[input_primitive(...)]]` / `[[output_primitive(...)]]` |
| 输出顶点上限（几何） | `[[max_vertices(n)]]` |
| 几何逐顶点输入（函数参数风格） | `[[primitive_in]] struct X { [[vposition]] vec4 position; ... };` + 阶段函数参数 `X in[]` |
| 线程组大小（Mesh/Task） | `[[threads(n)]]` |
| Mesh 输出规模 | `[[output_vertices(n)]]` / `[[output_primitives(n)]]` / `[[output_primitive(triangle)]]` |
| Task→Mesh 载荷 | `[[task_payload]] struct X;` |
| Mesh 输出顶点 | `[[mesh_output]] struct X;` + 阶段函数 `out` 参数 `[[output(vertices)]] out X[]` / `[[output(indices)]] out uint[]` |
| 光追载荷 | `[[ray_payload]] struct X;` |
| 命中属性 | `[[hit_attributes]] struct X;` |
| 加速结构 | `[[binding(n)]] AccelerationStructure 名称;` |
| 后端条件分支 | `#if GSL_BACKEND_VULKAN / METAL / ...` |

> 原则：**不新增关键字，一切元信息走 `[[...]]` 属性**。这保证了语言核心小巧，同时具备向未来阶段（如 mesh / task shader）平滑扩展的能力。
