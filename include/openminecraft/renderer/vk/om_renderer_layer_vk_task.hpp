#ifndef OM_RENDERER_LAYER_VK_TASK_HPP
#define OM_RENDERER_LAYER_VK_TASK_HPP

#include "openminecraft/renderer/common/om_renderer_buffer.hpp"
#include "openminecraft/renderer/common/om_renderer_pipeline.hpp"
#include "openminecraft/renderer/common/om_renderer_rendertarget.hpp"
#include "openminecraft/renderer/common/om_renderer_task.hpp"
#include "openminecraft/renderer/vk/om_renderer_layer_vk.hpp"
#include "openminecraft/renderer/vk/om_renderer_layer_vk_resource_set.hpp"
#include <cstdint>

namespace openminecraft::renderer::vk
{
class OMRendererTaskVk : public common::OMRendererTask
{
  public:
    OMRendererTaskVk(OMRendererVk *renderer);
    ~OMRendererTaskVk() override;

    void bindPipeline(common::OMRendererPipeline *pipeline) override;
    void bindResourceSet(common::OMRendererResourceSet *resources) override;
    void setScissor(float x, float y, float width, float height) override;
    void bindVertexBuffer(std::vector<common::OMRendererBuffer *> buffer) override;
    void bindIndexBuffer(common::OMRendererBuffer *buffer) override;
    void bindIndirectBuffer(common::OMRendererBuffer *buffer) override;
    auto isSupportIndirect() const -> bool override
    {
        return true;
    }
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

    auto isOnDefault() -> bool;

    void collectGpuTiming() override;

    ::vk::CommandBuffer commandBuffer;
    common::OMRendererBuffer *indirectBuffer;

  private:
    void writeGpuTimestamp(uint32_t index);

    ::vk::QueryPool timestampPool;
    common::OMRendererRenderTarget *target;
    OMRendererVk *renderer;
    bool isDefault = false;
    bool isResolved = false;
    bool begin = false;
    common::OMRendererPipeline *pipe;
    OMRendererResourceSetVk *resourceSet = nullptr;
};
}; // namespace openminecraft::renderer::vk

#endif
