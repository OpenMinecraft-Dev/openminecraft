#ifndef OM_RENDERER_LAYER_OPENGL_TASK_HPP
#define OM_RENDERER_LAYER_OPENGL_TASK_HPP

#include "openminecraft/renderer/common/basics/om_vertex_format.hpp"
#include "openminecraft/renderer/common/om_renderer_task.hpp"
#include "openminecraft/renderer/opengl/om_renderer_layer_opengl.hpp"
#include "openminecraft/renderer/opengl/om_renderer_layer_opengl_pipeline.hpp"
#include "openminecraft/renderer/opengl/om_renderer_layer_opengl_resource_set.hpp"
#include "openminecraft/renderer/opengl/om_renderer_layer_opengl_rendertarget.hpp"
#include <array>
#include <cstdint>
#include <vector>
#include <list>
namespace openminecraft::renderer::opengl
{
static const std::array<std::string, 9> opnames = {"BindFramebuffer", "Clear",          "Disable",
                                                   "BindVertexArray", "BindBufferBase", "ActiveTexture",
                                                   "BindTexture",     "UseProgram",     "DrawElements"};
enum OMRendererOpType
{
    BindFramebuffer,
    Clear,
    ClearDepth,
    ClearBufferfv,
    Disable,
    Enable,
    BindVertexArray,
    BindBufferBase,
    ActiveTexture,
    BindTexture,
    UseProgram,
    DrawElements,
    DrawElementsInstanced,
    MultiDrawElementsIndirect,
    DrawElementsIndirect,
    BindBuffer,
    BlendFunc,
    DepthFunc,
    BlendFuncSeparate,
    BlendFuncSeparatei,
    DepthMask,
    DrawElementsInstancedBaseInstance,
    ClearColor,
    DrawArraysInstanced,
    BlitFramebuffer,
    DrawArrays,
    PolygonMode,
    CullFace,
    FrontFace,
    LineWidth,
    PolygonOffset,
    BlendColor,
    BlendEquationSeparate,
    LogicOp,
    Viewport,
    Scissor,
    PushDebugGroup,
    PopDebugGroup,
    ReadBuffer,
    DrawBuffers,
    ColorMask
};
union OMRendererOpenGLArg {
    GLuint i;
    void *p;

    OMRendererOpenGLArg(void *p)
    {
        this->p = p;
    }

    OMRendererOpenGLArg(GLuint i)
    {
        this->i = i;
    }
};
struct OMRendererTaskOp
{
    OMRendererOpType type;
    std::array<GLuint, 12> args;
    std::array<void *, 2> ptrArgs;
    std::array<GLfloat, 8> floatArgs;
};
class OMRendererTaskOpenGL : public common::OMRendererTask
{
  public:
    OMRendererTaskOpenGL(OMRendererOpenGL *renderer);
    ~OMRendererTaskOpenGL() override;

    void bindPipeline(common::OMRendererPipeline *pipeline) override;
    void bindResourceSet(common::OMRendererResourceSet *resources) override;
    void setScissor(float x, float y, float width, float height) override;
    void bindVertexBuffer(std::vector<common::OMRendererBuffer *> buffer) override;
    void bindVertexBufferInstanced(std::vector<common::OMRendererBuffer *> buffer, int off) override;
    void bindIndexBuffer(common::OMRendererBuffer *buffer) override;
    void bindIndirectBuffer(common::OMRendererBuffer *buffer) override;
    auto isSupportIndirect() const -> bool override;
    void bindTarget(common::OMRendererRenderTarget *target) override;
    void copyDepthTo(common::OMRendererRenderTarget *source, common::OMRendererRenderTarget *destination) override;
    void draw(uint64_t vertexCount) override;
    void drawInstance(uint64_t vertexCount, uint64_t instanceCount) override;
    void drawInstance(uint64_t vertexCount, uint64_t instanceCount, uint64_t firstInstance) override;
    void drawIndexed(uint64_t vertexCount) override;
    void drawIndexedInstance(uint64_t vertexCount, uint64_t instanceCount) override;
    void drawIndexedInstance(uint64_t vertexCount, uint64_t instanceCount, uint64_t firstInstance) override;
    void drawIndirect(uint64_t begin, uint64_t count) override;
    void drawIndirect() override;
    void finish() override;
    void resolveTo(common::OMRendererRenderTarget *target) override;
    void pushDebugTag(std::string tag) override;
    void popDebugTag() override;

    void execute();

    void collectGpuTiming() override;

    OMRendererResourceSetOpenGL *resourceSet = nullptr;

    // A small ring avoids reusing a GL_TIME_ELAPSED query before its result has
    // been consumed. macOS in particular is sensitive to reuse-before-read and
    // to blocking GL_QUERY_RESULT calls.
    static constexpr size_t gpuTimerSlots = 4;
    GLuint gpuTimerQueries[gpuTimerSlots] = {};
    uint64_t gpuTimerSerial[gpuTimerSlots] = {};
    uint64_t gpuTimerNextSerial = 1;

  private:
    auto primitiveType() -> GLenum;
    OMRendererOpenGLFuncs *gl;
    OMRendererPipelineOpenGL *pipeline;
    std::vector<GLuint> vaos;

    GLuint program;
    GLuint framebuffer;
    OMRendererRenderTargetOpenGL *target;
    common::basics::OMVertexFormat vtxFormat;

    std::vector<OMRendererTaskOp> ops;
    bool isCleared = false;
    bool needClearDepth = false;
    bool finished = false;
    std::list<std::string> tags;
    // glMultiDrawElementsIndirect requires GL 4.3+ (used by drawIndirect(begin,count))
    bool supportIndirect = false;
};
} // namespace openminecraft::renderer::opengl

#endif
