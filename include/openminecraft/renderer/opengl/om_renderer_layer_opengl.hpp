#ifndef OM_RENDERER_LAYER_OPENGL_HPP
#define OM_RENDERER_LAYER_OPENGL_HPP

#include "GL/glcorearb.h"
#include "openminecraft/log/om_log_common.hpp"
#include "openminecraft/renderer/common/om_renderer_rendertarget.hpp"
#include "openminecraft/renderer/common/om_renderer_task.hpp"
#include "openminecraft/renderer/om_renderer_layer.hpp"
#include "openminecraft/renderer/opengl/om_renderer_layer_opengl_frame_context.hpp"
#include "openminecraft/util/om_util_ticker.hpp"
namespace openminecraft::renderer::opengl
{
struct OMRendererOpenGLFuncs
{
#define OM_OGL_DEF
#include "openminecraft/renderer/opengl/om_renderer_layer_opengl_funcs.hpp"
#undef OM_OGL_DEF
};
class OMRendererOpenGL : public OMRenderer
{
  public:
    OMRendererOpenGL(AppInfo info, void *window, std::string shaderPath);
    ~OMRendererOpenGL() override;
    auto init(bool debug = false) -> util::OMResult<std::monostate, OMRendererException> override;

    auto driver() -> std::string override;
    auto deviceInfos() -> std::string override;
    auto createGpuEvent() -> common::OMRendererGpuEvent * override;
    auto createGpuCpuBridge(bool signaled) -> common::OMRendererGpuCpuBridge * override;
    auto allocateBuffer(common::OMBufferUsage usage, uint64_t length, common::OMBufferLocation location)
        -> common::OMRendererBuffer * override;
    auto allocateTexture(uint64_t width, uint64_t height, uint64_t layers, uint64_t mipmap, common::OMTextureType type,
                         common::OMTextureArrangement arr) -> common::OMRendererTexture * override;
    auto createRenderTarget() -> common::OMRendererRenderTarget * override;
    auto getDefaultRenderTarget() -> common::OMRendererRenderTarget * override;
    auto createPipeline() -> common::OMRendererPipeline * override;
    auto createTask(std::string name) -> common::OMRendererTask * override;
    auto fetchFrameTime() -> float override
    {
        return frameTimeMs;
    }

    auto getExtent() const -> glm::vec2 override;
    auto getLogicalExtent() const -> glm::vec2 override;

    void baseInit() override;

    void render(util::OMTicker &) override;
    void requestResize() override;
    void nameBuffer(const std::string &tag) override;
    void nameTexture(const std::string &tag) override;

    float frameTimeMs = 0.0f;
    std::chrono::steady_clock::time_point frameStamp = {};

    OMRendererOpenGLFuncs gl;
    std::unique_ptr<OMRendererFrameContextOpenGL> frameContext;
    common::OMRendererRenderTarget *defaultTarget;

  private:
    void *glContext;
    log::OMLogger logger;
    bool needResize = true;

    void initGlFuncs();
};
} // namespace openminecraft::renderer::opengl

#endif
