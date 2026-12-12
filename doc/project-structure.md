[English](project-structure-en.md)

# OpenMinecraft 项目结构

> 适用范围：`src/`、`include/`、`extlibs/`、`scripts/`、`tools/` 的目录职责与模块边界。
> 本文描述的是**当前代码库的实际结构**，不涉及单个 API 的细节：UI 见 [demiurge/README.md](demiurge/README.md)，
> 虚拟机见 [elysiavm/Instructions.md](elysiavm/Instructions.md)，命名见 [naming-conventions.md](naming-conventions.md)。

## 1. 总览

OpenMinecraft 是一个 Minecraft 风格的**引擎 + 客户端 Demo**：C++17、xmake 构建、SDL3 负责窗口/输入，
渲染后端可切换 Vulkan 1.2 与 OpenGL 4.0 Core，界面使用自研的 Demiurge（Yoga 布局 + 实例化批渲染），
虚拟机 Elysia 直接执行 JVM 字节码，用来承载 Minecraft 的数据与逻辑。

启动链路：

```text
src/openminecraft/om_launcher.cpp   main()
  ├─ vfs::fsmountZipArchive("boot.bundle",     "/bootassets")
  ├─ vfs::fsmountZipArchive("external.bundle", "/external")
  └─ shell::OMApplication::entry()            SDL 初始化、参数解析、后端选择
       └─ OMApplication::mainLoop(backend)    窗口 + 渲染器 + 各 handler
            └─ OMWindow                       创建 SDL 窗口与后端渲染器
                 └─ OMRendererVk / OMRendererOpenGL（+ OMRenderer 基类的任务图与资源注册表）
```

## 2. 顶层目录

| 路径 | 职责 |
| --- | --- |
| `include/openminecraft/` | 核心库（`openminecraft-core`）的公共头文件，与 `src/openminecraft-core/` 基本对应（另有 header-only 的 `binary/`、`plat/`） |
| `include/openminecraft-shell/` | Shell 层（`openminecraft` 可执行程序）的公共头文件 |
| `src/openminecraft-core/` | 引擎各模块的静态库源码（渲染、VM、世界、解析器……） |
| `src/openminecraft/` | Shell 层与 Demo：入口、窗口、UI、世界渲染、协议、方块/群系数据 |
| `extlibs/` | xmake 自定义包描述（Vulkan、SDL3 移植、libffi 等） |
| `tools/elysiavis/` | Elysia 虚拟机检查工具（解析 class、输出字节码/描述符信息） |
| `scripts/` | 资源打包、代码生成、脚本工具 |
| `bootassets/` | 启动期资源：渲染器 shader、字体、内建语言文件 |
| `externalassets/` | 游戏资源与数据：Minecraft assets、方块模型/群系 JSON 等 |
| `misc/` | 杂项：iOS `Info.plist`、网络包测试、Windows 兼容清单 |
| `doc/` | 项目文档（本文件所在目录） |
| `vmstd/` | Java 类库源码/编译产物（`vmstd/out/*.class`），Elysia 的运行时类库；**不入库** |
| `build/`、`vsxmake2026/` | xmake 构建产物与生成的 VS 工程；**不入库** |
| `chunks/`、`chunks_mapped/`、`exports/` | 运行时生成的区块缓存与数据导出；**不入库** |

> `boot.bundle` / `external.bundle` 是 `bootassets/` 与 `externalassets/` 的 zip 打包结果，
> 通过 xmake 的 `utils.bin2obj` 规则以二进制形式链接进可执行文件，运行时由 `fsmountZipArchive` 挂载。

## 3. 代码分层与构建目标

代码分为两层：核心库（多个 static target，最终聚合为 `openminecraft-core`）和可执行程序 `openminecraft`。

```text
openminecraft (exe)
  └─ openminecraft-core (聚合静态库)
       ├─ openminecraft-log        （无依赖）
       ├─ openminecraft-util       （无依赖）
       ├─ openminecraft-compiler   （无依赖，JSON / GSL 前端）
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

每个模块都有自己的 `xmake.lua`，由上级 `includes()` 汇总；平台/架构相关源码通过 `utils.lua` 的
`addExtFiles` 按 `plat/`、`arch/` 子目录条件编译。

## 4. 核心模块（`src/openminecraft-core/`）

| 模块 | 职责 | 关键头文件 |
| --- | --- | --- |
| `log` | 分级日志、ANSI 颜色、线程名、堆栈打印 | `om_log_common.hpp` |
| `mem` | 追踪分配器、STL 分配器、安全读取、预分配 | `om_mem_allocator.hpp`、`om_mem_record.hpp` |
| `util` | ticker、`OMResult`、位缓冲、CRC、UTF 编码、内存流 | `om_util_ticker*.hpp`、`om_util_result.hpp` |
| `binary` | 字符串哈希、字节序转换（header-only，无独立 target） | `om_bin_hash.hpp`、`om_bin_endians.hpp` |
| `compiler` | 词法/语法前端、JSON 解析、GSL 编译器（未完成） | `om_compiler_parser.hpp`、`json/` |
| `specs` | 各类文件格式：PNG、JFIF(JPEG)、ZIP、zlib、NBT、Java class、bundle | `om_png.hpp`、`om_zip.hpp`、`om_classfile.hpp` |
| `vfs` | 虚拟文件系统：真实目录、zip、bundle、TCP、虚拟挂载 | `om_vfs_base.hpp`、`om_vfs_zipfs.hpp` |
| `i18n` | locale 与资源表加载、`translate()` | `om_i18n_res.hpp` |
| `geom` | HarfBuzz 字体整形封装、字形轮廓、SVG 结构 | `om_fontset.hpp`、`om_svg_structure.hpp` |
| `world` | 区块数据、区块管理器、注册表 | `om_world_chunkmanager.hpp` |
| `network` | DNS、包流、协议基础类型（开发中） | `om_network_packetstream.hpp` |
| `vm` | Elysia 虚拟机：字节码、类加载、堆、解释器、OS 抽象 | `vm/elysia/*`、`vm/bytecode/*` |
| `renderer` | 渲染后端抽象、Demiurge UI、体素渲染、合成与模糊 | `renderer/om_renderer_layer.hpp` |

## 5. 渲染器

### 5.1 分层

```text
renderer/
├─ om_renderer_layer.hpp       OMRenderer：对象注册表、任务图、handler 列表、帧循环入口
├─ om_renderer_window.cpp      OMWindow：SDL 窗口 + 选择后端渲染器
├─ common/                     后端无关层
│   ├─ om_renderer_*.hpp       对象模型：buffer / texture / pipeline / resource set / task /
│   │                          render target / frame context / sync point / lifecycle
│   ├─ basics/                 camera、顶点格式
│   ├─ shader/ shadercompiler  shaderc 编译后端、shader 管理
│   ├─ model/                  OBJ 模型
│   ├─ animation/ event/       动画值与事件
│   ├─ demiurge/               UI 框架（node / element / control）
│   └─ wrap/                   体素管理器（voxel/）与模糊合成（blur）
├─ vk/                         Vulkan 后端：swapchain、frame context、validation layer、任务录制
└─ opengl/                     OpenGL 后端：函数表、命令列表录制与回放
```

### 5.2 对象模型

- 所有 GPU 资源都实现 `OMRendererObject`，分属 buffer / texture / pipeline / task / render target 等类型。
- `OMRenderer` 提供按 **字符串 tag** 的资源注册表（`registerBuffer/registerTexture/registerRenderTarget`），
  业务代码不再直接持有裸指针。
- 资源的生命周期由 `OMRendererLifeCycle` 管理：注销后按 `OMRendererResourceTag{frameIndex, frameSerial}`
  延迟回收，避免销毁仍在飞行帧中使用的对象。
- `OMRendererFrameContext` 持有**每帧槽位**的同步对象与资源；`OMRendererSyncPoint` / `OMRendererGpuCpuBridge`
  负责 GPU→CPU 的完成通知。
- `OMRendererResourceSet` 把“管线状态”（shader、顶点布局）与“绑定的资源”分离，便于复用与热重载。

### 5.3 任务图与帧流程

渲染被拆成若干 `OMRendererTask`：每个 task 记录一段命令（target / pipeline / resourceSet / draw）。
task 之间用 `dependOn()` 声明顺序，`buildTaskGraph()` 按依赖把它们切成 `layeredTasks`，每层一次 `vkQueueSubmit`。

```text
init / 重建：
  handlers[i]->submitTasks()      创建并录制 task
  buildTaskGraph()                依赖 → 分层
  updateSyncObjects()             为每层准备 semaphore
  rebuildDefaults()               默认渲染目标的 command buffer

每帧：
  handlers[i]->beforeFrame()      更新动画 / 实例数据 / 录制变化
  wait fence → acquire image
  for layer in layeredTasks:      逐层提交（semaphore 串起来）
  present
  尺寸变化 → 走 rebuild 分支      交换链重建 + 资源重建 + 同步对象重置
```

### 5.4 Demiurge UI

`common/demiurge/` 是即时模式 UI：`OMDemiurgeNode` 树 + style 键值 → Yoga 布局 → 各 **element 通道**
（rect / roundedrect / image / sector / svg / textsdf / shaderscene / cliprect）把实例数据写入缓冲，
再按图层深度录制成 task。细节见 [demiurge/README.md](demiurge/README.md)。

### 5.5 体素与合成

- `common/wrap/voxel/` 的 `OMVoxelManager` 管理区块实例数据、编译器线程池（`OMVoxelCompilerPool`）、
  多套 MSAA 渲染目标（cutout / translucent / cloud）与天空/日月/星空绘制；深度在目标之间用
  `copyDepthTo()` 传递，颜色用 `resolveTo()` 解析到单采样目标。
- `src/openminecraft/renderer/` 是 Demo 的四个 handler：`OMSurfaceRenderer`（主菜单 UI）、
  `OMDebugRenderer`（调试 HUD）、`OMWorldRenderer`（世界）、`OMComposeRenderer`（图层合成 + 背景模糊）。

## 6. Shell 层（`src/openminecraft/`）

| 目录/文件 | 职责 |
| --- | --- |
| `om_launcher.cpp` | `main()`：挂载 bundle、构造 `OMApplication`、处理崩溃信号 |
| `om_application.cpp/.hpp` | SDL 初始化、参数解析、后端选择、事件总线、主循环、退出 |
| `application/` | 窗口创建与图标（`om_application_window.cpp`）、地形生成、网络客户端 |
| `renderer/` | 四个渲染 handler（surface / debug / world / compose） |
| `data/` | 标识符、方块/方块状态/群系注册表、纹理图集、模型预编译 |
| `network/` | Minecraft 协议编解码（按协议版本拆分，如 777） |
| `supplements/` | 颜色插值等小工具 |

## 7. 虚拟机（Elysia）

- `vm/` 实现 JVM：`bytecode/`（指令集）、`elysia/`（class 加载、堆、方法/字段描述符、监视器、解释器）、
  `os/`（硬件信息、IO）、`err/`、`atomic/`。
- 解释器有两种：**zero interpreter**（已完整支持）与 **x86_64 模板解释器**（开发中，`vm/arch/x86_64/`）。
- Java class 解析在 `specs/classfile/`；运行时从 `vmstd/out/<类名>.class` 加载类（`vmstd/` 不入库）。
- `tools/elysiavis/` 是配套的检查工具，可加载 class 并打印字节码/描述符信息。
- 指令支持情况见 [elysiavm/Instructions.md](elysiavm/Instructions.md)。

## 8. 资源与 VFS

```text
bootassets/            ──打包──▶ boot.bundle     ──bin2obj──▶ 可执行文件 ──挂载──▶ /bootassets
openminecraft-boot/    （启动模块：语言、图标等）
openminecraft-renderer/（shader、字体、语言）

externalassets/        ──打包──▶ external.bundle ──bin2obj──▶ 可执行文件 ──挂载──▶ /external
assets/                （Minecraft 材质、模型、语言）
data/                  （方块/群系等数据 JSON）
```

- 打包脚本：`scripts/updateassets.sh`（Linux/macOS）；Windows 可用 `zip -9 -r` 手工打包。
- 挂载点：`/bootassets`、`/external`；开发期也可用 `fsmountReal` 直接挂载目录。
- 运行时数据：`chunks/`、`chunks_mapped/`（区块缓存与映射）、`exports/`（导出报告与数据包）。

## 9. 构建与运行

```bash
xmake                                   # 构建
xmake run openminecraft                 # 运行（默认 Vulkan）
xmake run openminecraft gl              # OpenGL 后端
xmake run openminecraft vk              # Vulkan 后端
xmake f -m releasedbg                   # 选择构建模式（debug/release/releasedbg/minsizerel）
```

- 依赖包由 xmake 管理：`vulkan-loader`、`vulkan-headers`、`vulkan-hpp`、`shaderc`、`glm`、`bullet3`、
  `libffi`、`libsdl3`、`yoga`、`harfbuzz`、`zlib`、`fmt`、`boost`、`tinyobjloader`、`opengl-headers`、
  `nlohmann_json`；Apple 平台额外使用 `moltenvk`。
- `extlibs/` 下的 `.lua` 是自定义包/移植描述（Vulkan 加载方式、SDL3 移植、libffi 的架构适配）。
- 平台/架构差异通过源码目录体现：
  `src/openminecraft-core/{log,mem,network,vm}/plat/<平台>/`、`src/openminecraft-core/vm/arch/<架构>/`。

## 10. 平台支持

| 平台 | 说明 |
| --- | --- |
| Windows / MinGW | 默认开发平台，MSVC 工具链 |
| Linux / BSD | Vulkan 通过 `dlopen` 动态加载（`OM_VULKAN_DYNAMIC`） |
| macOS / iOS | Apple 平台，使用 MoltenVK 与 Metal 视图 |
| Android / HarmonyOS | 移动端构建，渲染后端为 Vulkan / GLES |

## 11. 文档索引

| 文档 | 内容 |
| --- | --- |
| [project-structure.md](project-structure.md) | 本文：项目结构与模块边界 |
| [naming-conventions.md](naming-conventions.md) | 命名规范、目录与 include guard 约定 |
| [demiurge/README.md](demiurge/README.md) | Demiurge UI 框架 API 与 style 键 |
| [elysiavm/Instructions.md](elysiavm/Instructions.md) | Elysia 字节码支持情况 |
| [changelog.md](changelog.md) | 版本变更记录 |
| [todo.md](todo.md) | 待办事项 |

## 12. 快速上手

1. `xmake` 构建（首次会拉取并编译依赖包）。
2. 修改了 `bootassets/` 或 `externalassets/` 后，先重新打包 `*.bundle`，否则运行的是旧资源。
3. `xmake run openminecraft gl|vk` 切换后端；Vulkan 默认开启验证层（需安装 Vulkan SDK）。
4. 新增核心模块时：在 `src/openminecraft-core/<module>/` 建 `xmake.lua` 与 `include/openminecraft/<module>/`，
   在 `src/openminecraft-core/xmake.lua` 里 `includes()` 并加入 `openminecraft-core` 的 `add_deps`。