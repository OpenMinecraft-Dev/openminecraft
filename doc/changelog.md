# Changelog

本项目的版本变更记录。

## v0.0.0.5 - 2026-12-05

**Commit:** `cf4fe30f`

### Added

- [Renderer] 新增 shader binding group。
- [Debug] 新增 instanced ticker，用于按实例统计渲染耗时。
- [Debug] 新增 chunk compiler queue、worker busy、每秒编译数等调试信息。
- [Chunk] 区块编译优先级改为 3D 空间距离，使表层区块优先编译。
- [Assets] 新增纹理图集相关调整与若干缺失方块注册。

### Changed

- [Renderer] 优化 shader 结构。
- [Renderer] 调整深度系统。
- [Infrastructure] 将 buffer 更新改为延迟更新，减少同步等待。
- [Build] 更新资源包构建流程。

### Removed

- [Renderer] 移除 voxel index 相关路径。

### Fixed

- [Renderer] 修复 Vulkan 下多项渲染问题。
- [Renderer] 修复 mipmap 图像布局错误导致的树叶透明问题。
- [Renderer] 修复天空盒、太阳、月亮、云和 OIT 的多处显示问题。
- [Chunk] 修复区块边界 dirty 状态竞态，避免邻居加载后漏编译。
- [Chunk] 修复 chunk compiler 内部模型查询、邻居缓存和 pack 性能问题。
- [Chunk] 修复未注册方块回退到石头的问题，未知方块改为空气。
- [Renderer] 修复 OpenGL task 计时在 Apple 平台始终返回 0 的问题。

---

## v0.0.0.4 - 2026-11-27

**Commit:** `36ae57cf`

### Added

- [UI] 新增 Demiurge dialog、simple dialog、tooltip、输入框和进度条。
- [UI] 新增 clip system。
- [Renderer] 新增 frame context。
- [Renderer] 新增水 / 岩浆雾效。
- [Infrastructure] 新增预处理器框架。
- [Ports] 新增 OpenBSD 平台支持。
- [UI] 新增 UI scale。

### Changed

- [Renderer] 大规模重构 Voxel renderer。
- [Renderer] 重新实现流体渲染。
- [Chunk] 新增 voxel culling，并优化 chunk 渲染。
- [Infrastructure] 合并、整理渲染代码路径，调整命名和目录结构。
- [UI] 优化 textsdf。
- [Build] 更新 Vulkan 构建脚本和构建流程。

### Fixed

- [Renderer] 修复大量 Voxel 渲染、区块剔除和可见性问题。
- [UI] 修复 UI 滚动、文本、进度条和 bar 状态问题。
- [Build] 修复多个平台构建问题。

---

## v0.0.0.3 - 2026-11-06

**Commit:** `a5aaa421`

### Added

- [Network] 新增 chunk 接收包及多种网络协议包。
- [Data] 新增 NBT 读写。
- [Chunk] 新增 chunk palette。
- [Data] 新增 blockstate registry。
- [Worldgen] 新增 biome、colormap、timeline 数据。
- [Infrastructure] 新增数据组件与缓存机制。
- [Data] 新增 zlib deflate 和图像读取。
- [UI] 新增 Demiurge scene shader、背景和图层。
- [Debug] 新增 FPS 统计和队列状态。
- [Ports] 新增 HarmonyOS SDL 移植。
- [Ports] 新增 macOS arm64 构建支持。

### Changed

- [Worldgen] 完善地形生成与区块加载逻辑。
- [Chunk] 调整 chunk 数据格式与读取流程。
- [UI] 更新 UI / 文本 / bar 的渲染路径。
- [Build] 更新构建 workflow。

### Fixed

- [Network] 修复多种网络包、chunk 读取和缓存问题。
- [UI] 修复部分 UI 和文本显示问题。
- [Build] 修复 macOS、HarmonyOS 构建问题。

---

## v0.0.0.2 - 2026-10-07

**Commit:** `6ae6698b`

### Added

- [Renderer] 新增流动云渲染。
- [Renderer] 新增 MRT（多渲染目标）支持。
- [Renderer] 新增 OIT 测试管线。
- [Renderer] 新增视锥裁剪和 task 录制优化。
- [Debug] 新增调试信息。
- [Infrastructure] 新增按键事件和 Shell 输入处理。

### Changed

- [Renderer] 重做 culling 与 task recording。
- [Renderer] 调整深度比较。
- [UI] 更新基础 UI。
- [Renderer] 调整云阴影与云显示。

### Removed

- [Renderer] 移除 reverse-Z。

### Fixed

- [Renderer] 修复云的显示与阴影问题。
- [Renderer] 修复 reverse-Z 移除后的深度问题。

---

## v0.0.0.1 - 2026-10-03

**Commit:** `2c4dca06`

初始版本。

### Added

- [Renderer] OpenGL / Vulkan 双渲染后端骨架。
- [UI] Demiurge UI 基础节点、元素和样式系统。
- [Renderer] 相机、位置、顶点格式。
- [Renderer] Buffer / Texture / Pipeline 抽象。
- [Infrastructure] 动画 easing、timeline、value。
- [Chunk] Voxel 渲染器与区块管理基础接口。
- [Infrastructure] SDL3 窗口、事件总线和应用入口。
- [Data] Minecraft 数据与资源加载框架。
- [Assets] 初始 shader、字体、纹理和启动资源。
