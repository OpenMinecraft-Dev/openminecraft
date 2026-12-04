#include "openminecraft/renderer/vk/om_renderer_layer_vk_task.hpp"
#include "openminecraft/renderer/common/om_renderer_buffer.hpp"
#include "openminecraft/renderer/common/om_renderer_texture.hpp"
#include "openminecraft/renderer/om_renderer_exception.hpp"
#include "openminecraft/renderer/vk/om_renderer_layer_vk.hpp"
#include "openminecraft/renderer/vk/om_renderer_layer_vk_buffer.hpp"
#include "openminecraft/renderer/vk/om_renderer_layer_vk_pipeline.hpp"
#include "openminecraft/renderer/vk/om_renderer_layer_vk_rendertarget.hpp"
#include "openminecraft/renderer/vk/om_renderer_layer_vk_texture.hpp"
#include "vulkan/vulkan.hpp"
#include "vulkan/vulkan_enums.hpp"
#include "vulkan/vulkan_structs.hpp"
#include <cstdint>
#include <stdexcept>
#include <vulkan/vulkan.hpp>
#include "openminecraft/i18n/om_i18n_res.hpp"

using namespace ::vk;
using namespace openminecraft::i18n::res;

namespace openminecraft::renderer::vk
{
OMRendererTaskVk::OMRendererTaskVk(OMRendererVk *renderer)
    : common::OMRendererTask(renderer), renderer(renderer), indirectBuffer(nullptr)
{
    try
    {
        commandBuffer = renderer->logicalDevice.allocateCommandBuffers(
            {renderer->tempCommandPool, CommandBufferLevel::eSecondary, 1})[0];

        if (renderer->timestampSupported)
        {
            timestampPool = renderer->logicalDevice.createQueryPool(
                QueryPoolCreateInfo({}, QueryType::eTimestamp, 2), renderer->allocator);
            // Put both queries in the reset/available state before the first
            // submission so tasks that are never submitted read back as 0
            // instead of leaving the queries undefined.
            renderer->logicalDevice.resetQueryPool(timestampPool, 0, 2);
        }
    }
    catch (SystemError &e)
    {
        throw OMRendererException(VkErrorTranslate(e, "openminecraft.renderer.vk.err.task"));
    }
}
OMRendererTaskVk::~OMRendererTaskVk()
{
    try
    {
        if (timestampPool)
        {
            renderer->logicalDevice.destroyQueryPool(timestampPool, renderer->allocator);
        }
        renderer->logicalDevice.freeCommandBuffers(renderer->tempCommandPool, commandBuffer);
    }
    catch (SystemError &e)
    {
    }
}

void OMRendererTaskVk::writeGpuTimestamp(uint32_t index)
{
    if (!timestampPool)
    {
        return;
    }

    commandBuffer.writeTimestamp(index == 0 ? PipelineStageFlagBits::eTopOfPipe : PipelineStageFlagBits::eBottomOfPipe,
                                  timestampPool, index);
}

void OMRendererTaskVk::collectGpuTiming()
{
    if (!timestampPool)
    {
        return;
    }

    uint64_t data[2] = {0, 0};
    // Stride is the distance between consecutive query results (8 bytes for
    // 64-bit timestamps), not the total data size. Using sizeof(data) here
    // made the second result land outside the buffer.
    auto result = renderer->logicalDevice.getQueryPoolResults(timestampPool, 0, 2, sizeof(data), data,
                                                              sizeof(uint64_t), QueryResultFlagBits::e64);
    if (result == Result::eSuccess && data[1] >= data[0])
    {
        const double ns = static_cast<double>(data[1] - data[0]) * renderer->timestampPeriodNs;
        setGpuTimeNs(static_cast<uint64_t>(ns));
    }
}

auto OMRendererTaskVk::isOnDefault() -> bool
{
    return isDefault;
}

void OMRendererTaskVk::setScissor(float x, float y, float width, float height)
{
    try
    {
        const glm::vec2 ext = target != nullptr ? target->fetchSize()
                                                : glm::vec2(static_cast<float>(renderer->getExtent().x),
                                                            static_cast<float>(renderer->getExtent().y));
        const float clampW = std::max(0.0f, std::min(width, ext.x - x));
        const float clampH = std::max(0.0f, std::min(height, ext.y - y));

        // The API uses top-left coordinates; this renderer's framebuffer rows are
        // stored bottom-up, so convert to the framebuffer's own y axis.
        const float flipY = ext.y - y - clampH;

        commandBuffer.setScissor(
            0, {Rect2D(Offset2D(static_cast<int32_t>(std::max(0.0f, x)), static_cast<int32_t>(std::max(0.0f, flipY))),
                       Extent2D(static_cast<uint32_t>(clampW), static_cast<uint32_t>(clampH)))});
    }
    catch (SystemError &e)
    {
        throw OMRendererException(VkErrorTranslate(e, "openminecraft.renderer.vk.err.task"));
    }
}

void OMRendererTaskVk::bindPipeline(common::OMRendererPipeline *pipeline)
{
    pipe = pipeline;
    try
    {
        commandBuffer.bindPipeline(PipelineBindPoint::eGraphics,
                                   reinterpret_cast<OMRendererPipelineVk *>(pipeline)->getPipeline());
    }
    catch (SystemError &e)
    {
        throw OMRendererException(VkErrorTranslate(e, "openminecraft.renderer.vk.err.task"));
    }
}

void OMRendererTaskVk::bindResourceSet(common::OMRendererResourceSet *resources)
{
    resourceSet = reinterpret_cast<OMRendererResourceSetVk *>(resources);

    if (resourceSet == nullptr || pipe == nullptr || !resourceSet->descriptorSet())
    {
        return;
    }

    try
    {
        commandBuffer.bindDescriptorSets(PipelineBindPoint::eGraphics,
                                         reinterpret_cast<OMRendererPipelineVk *>(pipe)->getPipelineLayout(), 0,
                                         resourceSet->descriptorSet(), nullptr);
    }
    catch (SystemError &e)
    {
        throw OMRendererException(VkErrorTranslate(e, "openminecraft.renderer.vk.err.task"));
    }
}
void OMRendererTaskVk::bindVertexBuffer(std::vector<common::OMRendererBuffer *> buffer)
{
    try
    {
        std::vector<DeviceSize> sizes = {};
        std::vector<Buffer> buffers = {};
        for (auto b : buffer)
        {
            sizes.push_back(0);
            buffers.push_back(reinterpret_cast<OMRendererBufferVk *>(b)->buffer);
        }
        commandBuffer.bindVertexBuffers(0, buffers, sizes);
    }
    catch (SystemError &e)
    {
        throw OMRendererException(VkErrorTranslate(e, "openminecraft.renderer.vk.err.task"));
    }
}
void OMRendererTaskVk::bindIndexBuffer(common::OMRendererBuffer *buffer)
{
    try
    {
        commandBuffer.bindIndexBuffer(reinterpret_cast<OMRendererBufferVk *>(buffer)->buffer, 0, IndexType::eUint32);
    }
    catch (SystemError &e)
    {
        throw OMRendererException(VkErrorTranslate(e, "openminecraft.renderer.vk.err.task"));
    }
}
void OMRendererTaskVk::bindIndirectBuffer(common::OMRendererBuffer *buffer)
{
    indirectBuffer = buffer;
}
void OMRendererTaskVk::drawIndirect(uint64_t begin, uint64_t count)
{
    try
    {
        commandBuffer.drawIndexedIndirect(reinterpret_cast<OMRendererBufferVk *>(indirectBuffer)->buffer,
                                          static_cast<DeviceSize>(begin * 5 * sizeof(uint32_t)), count,
                                          5 * sizeof(uint32_t));
    }
    catch (SystemError &e)
    {
        throw OMRendererException(VkErrorTranslate(e, "openminecraft.renderer.vk.err.task"));
    }
}
void OMRendererTaskVk::drawIndirect()
{
    try
    {
        commandBuffer.drawIndexedIndirect(reinterpret_cast<OMRendererBufferVk *>(indirectBuffer)->buffer, 0, 1,
                                          5 * sizeof(uint32_t));
    }
    catch (SystemError &e)
    {
        throw OMRendererException(VkErrorTranslate(e, "openminecraft.renderer.vk.err.task"));
    }
}
void OMRendererTaskVk::bindTarget(common::OMRendererRenderTarget *target)
{
    this->target = target;
    try
    {
        if (target == renderer->getDefaultRenderTarget())
        {
            isDefault = true;
        }
        auto ext = target->fetchSize();
        renderer->logicalDevice.waitIdle();
        if (isDefault)
        {
            auto inheritanceInfo =
                CommandBufferInheritanceInfo(reinterpret_cast<OMRendererRenderTargetVk *>(target)->renderPass);

            if (!begin)
            {
                commandBuffer.begin(
                    {CommandBufferUsageFlagBits::eSimultaneousUse | CommandBufferUsageFlagBits::eRenderPassContinue,
                     &inheritanceInfo});
                begin = true;
                writeGpuTimestamp(0);
            }
        }
        else
        {
            if (!begin)
            {
                renderer->logicalDevice.freeCommandBuffers(renderer->tempCommandPool, commandBuffer);
                commandBuffer = renderer->logicalDevice.allocateCommandBuffers(
                    {renderer->tempCommandPool, CommandBufferLevel::ePrimary, 1})[0];
            }

            auto rt = reinterpret_cast<OMRendererRenderTargetVk *>(target);

            std::vector<ClearValue> test;
            int i = 0;
            for (auto texture : rt->textures)
            {
                if (!isColorFormat(texture->arr))
                {
                    test.push_back(ClearValue({depthClear, 0}));
                }
                else
                {
                    test.push_back(ClearValue({colorClear[i].r, colorClear[i].g, colorClear[i].b, colorClear[i].a}));
                    ++i;
                }
            }

            if (!begin)
            {
                commandBuffer.begin({CommandBufferUsageFlagBits::eSimultaneousUse});
                begin = true;
                writeGpuTimestamp(0);
            }
            else
            {
                if (!isResolved)
                {
                    commandBuffer.endRenderPass();
                }
                else
                {
                    isResolved = false;
                }
            }

            commandBuffer.beginRenderPass(
                RenderPassBeginInfo(reinterpret_cast<OMRendererRenderTargetVk *>(target)->renderPass,
                                    reinterpret_cast<OMRendererRenderTargetVk *>(target)->block->framebuffer,
                                    Rect2D(Offset2D(0, 0), Extent2D(ext.x, ext.y)), test),
                SubpassContents::eInline);
        }
        commandBuffer.setViewport(0, {Viewport(0, 0, ext.x, ext.y, 0, 1)});
        commandBuffer.setScissor(0, {Rect2D(Offset2D(0, 0), Extent2D(ext.x, ext.y))});
    }
    catch (SystemError &e)
    {
        throw OMRendererException(VkErrorTranslate(e, "openminecraft.renderer.vk.err.task"));
    }
}
void OMRendererTaskVk::draw(uint64_t vertexCount)
{
    try
    {
        commandBuffer.draw(vertexCount, 1, 0, 0);
    }
    catch (SystemError &e)
    {
        throw OMRendererException(VkErrorTranslate(e, "openminecraft.renderer.vk.err.task"));
    }
}
void OMRendererTaskVk::drawInstance(uint64_t vertexCount, uint64_t instanceCount)
{
    try
    {
        commandBuffer.draw(vertexCount, instanceCount, 0, 0);
    }
    catch (SystemError &e)
    {
        throw OMRendererException(VkErrorTranslate(e, "openminecraft.renderer.vk.err.task"));
    }
}
void OMRendererTaskVk::drawInstance(uint64_t vertexCount, uint64_t instanceCount, uint64_t firstInstance)
{
    try
    {
        commandBuffer.draw(vertexCount, instanceCount, 0, firstInstance);
    }
    catch (SystemError &e)
    {
        throw OMRendererException(VkErrorTranslate(e, "openminecraft.renderer.vk.err.task"));
    }
}
void OMRendererTaskVk::drawIndexed(uint64_t vertexCount)
{
    try
    {
        commandBuffer.drawIndexed(vertexCount, 1, 0, 0, 0);
    }
    catch (SystemError &e)
    {
        throw OMRendererException(VkErrorTranslate(e, "openminecraft.renderer.vk.err.task"));
    }
}
void OMRendererTaskVk::drawIndexedInstance(uint64_t vertexCount, uint64_t instanceCount)
{
    try
    {
        commandBuffer.drawIndexed(vertexCount, instanceCount, 0, 0, 0);
    }
    catch (SystemError &e)
    {
        throw OMRendererException(VkErrorTranslate(e, "openminecraft.renderer.vk.err.task"));
    }
}
void OMRendererTaskVk::drawIndexedInstance(uint64_t vertexCount, uint64_t instanceCount, uint64_t firstInstance)
{
    try
    {
        commandBuffer.drawIndexed(vertexCount, instanceCount, 0, 0, firstInstance);
    }
    catch (SystemError &e)
    {
        throw OMRendererException(VkErrorTranslate(e, "openminecraft.renderer.vk.err.task"));
    }
}
void OMRendererTaskVk::finish()
{
    try
    {
        if (timestampPool && begin)
        {
            writeGpuTimestamp(1);
        }

        if (!isDefault && !isResolved)
        {
            commandBuffer.endRenderPass();
        }
        commandBuffer.end();
        begin = false;
    }
    catch (SystemError &e)
    {
        throw OMRendererException(VkErrorTranslate(e, "openminecraft.renderer.vk.err.task"));
    }
}
void OMRendererTaskVk::copyDepthTo(common::OMRendererRenderTarget *source,
                               common::OMRendererRenderTarget *destination)
{
    try
    {
        auto *srcTarget = reinterpret_cast<OMRendererRenderTargetVk *>(source);
        auto *dstTarget = reinterpret_cast<OMRendererRenderTargetVk *>(destination);
        if (srcTarget == nullptr || dstTarget == nullptr)
        {
            return;
        }

        OMRendererTextureVk *srcDepth = nullptr;
        OMRendererTextureVk *dstDepth = nullptr;
        for (auto *texture : srcTarget->textures)
        {
            if (!common::isColorFormat(texture->arr))
            {
                srcDepth = reinterpret_cast<OMRendererTextureVk *>(texture);
            }
        }
        for (auto *texture : dstTarget->textures)
        {
            if (!common::isColorFormat(texture->arr))
            {
                dstDepth = reinterpret_cast<OMRendererTextureVk *>(texture);
            }
        }
        if (srcDepth == nullptr || dstDepth == nullptr || srcDepth->image == dstDepth->image)
        {
            return;
        }

        // vkCmdPipelineBarrier / vkCmdCopyImage 不能出现在 render pass 内部：先把当前 pass 结束掉，
        // 下一次 bindTarget 看到 isResolved == true 会直接开新 pass。
        if (begin && !isResolved)
        {
            commandBuffer.endRenderPass();
            isResolved = true;
        }

        const auto size = destination->fetchSize();
        const Extent3D extent(static_cast<uint32_t>(size.x), static_cast<uint32_t>(size.y), 1);
        const ImageSubresourceRange range(ImageAspectFlagBits::eDepth, 0, 1, 0, 1);

        const auto depthStage = PipelineStageFlagBits::eEarlyFragmentTests | PipelineStageFlagBits::eLateFragmentTests;
        const auto depthWrite = AccessFlagBits::eDepthStencilAttachmentWrite;
        const auto depthReadWrite =
            AccessFlagBits::eDepthStencilAttachmentRead | AccessFlagBits::eDepthStencilAttachmentWrite;

        // 注意 vk::ImageMemoryBarrier 的构造参数顺序是
        // (srcAccessMask, dstAccessMask, oldLayout, newLayout, srcQueueFamily, dstQueueFamily, image, range)，
        // old/new layout、src/dst access、src/dst stage 必须一一对应，否则验证层会报
        // "dstAccessMask is not supported by stage mask" 以及后续 copyImage 的 layout 不匹配。
        auto barrier = [&](OMRendererTextureVk *texture, ImageLayout oldLayout, ImageLayout newLayout,
                           PipelineStageFlags srcStage, AccessFlags srcAccess, PipelineStageFlags dstStage,
                           AccessFlags dstAccess) {
            ImageMemoryBarrier b(srcAccess, dstAccess, oldLayout, newLayout, VK_QUEUE_FAMILY_IGNORED,
                                 VK_QUEUE_FAMILY_IGNORED, texture->image, range);
            commandBuffer.pipelineBarrier(srcStage, dstStage, {}, {}, {}, {b});
        };

        // DEPTH_STENCIL_ATTACHMENT_OPTIMAL -> TRANSFER_SRC / TRANSFER_DST
        barrier(srcDepth, ImageLayout::eDepthStencilAttachmentOptimal, ImageLayout::eTransferSrcOptimal, depthStage,
                depthWrite, PipelineStageFlagBits::eTransfer, AccessFlagBits::eTransferRead);
        // 目标深度图会被整张覆盖，所以用 UNDEFINED 作为旧布局：无论它是首次使用（UNDEFINED）还是
        // 上一帧留下的 DEPTH_STENCIL_ATTACHMENT_OPTIMAL，都是合法的转换起点。
        barrier(dstDepth, ImageLayout::eUndefined, ImageLayout::eTransferDstOptimal, depthStage, depthWrite,
                PipelineStageFlagBits::eTransfer, AccessFlagBits::eTransferWrite);

        ImageCopy copy{};
        copy.srcSubresource = ImageSubresourceLayers(ImageAspectFlagBits::eDepth, 0, 0, 1);
        copy.dstSubresource = ImageSubresourceLayers(ImageAspectFlagBits::eDepth, 0, 0, 1);
        copy.extent = extent;
        commandBuffer.copyImage(srcDepth->image, ImageLayout::eTransferSrcOptimal, dstDepth->image,
                                ImageLayout::eTransferDstOptimal, {copy});

        // 拷完切回深度附件：后续 render pass 的 initialLayout 是 DEPTH_STENCIL_ATTACHMENT_OPTIMAL。
        barrier(srcDepth, ImageLayout::eTransferSrcOptimal, ImageLayout::eDepthStencilAttachmentOptimal,
                PipelineStageFlagBits::eTransfer, AccessFlagBits::eTransferRead, depthStage, depthReadWrite);
        barrier(dstDepth, ImageLayout::eTransferDstOptimal, ImageLayout::eDepthStencilAttachmentOptimal,
                PipelineStageFlagBits::eTransfer, AccessFlagBits::eTransferWrite, depthStage, depthReadWrite);
    }
    catch (SystemError &e)
    {
        throw OMRendererException(VkErrorTranslate(e, "openminecraft.renderer.vk.err.task"));
    }
}

void OMRendererTaskVk::resolveTo(common::OMRendererRenderTarget *target)
{
    try
    {
        commandBuffer.endRenderPass();
        isResolved = true;

        auto src = reinterpret_cast<OMRendererRenderTargetVk *>(this->target);
        auto dst = reinterpret_cast<OMRendererRenderTargetVk *>(target);

        if (src->textures.size() != dst->textures.size())
        {
            throw std::logic_error("fail!");
        }

        for (int i = 0; i < src->textures.size(); ++i)
        {
            auto srci = reinterpret_cast<OMRendererTextureVk *>(src->textures[i]);
            auto dsti = reinterpret_cast<OMRendererTextureVk *>(dst->textures[i]);
            if (src->textures[i]->arr != common::D32Sfloat && dst->textures[i]->arr != common::D32Sfloat)
            {
                srci->transitionImageLayout(commandBuffer, ImageLayout::eShaderReadOnlyOptimal,
                                            ImageLayout::eTransferSrcOptimal, 0, 0, 1);
                dsti->transitionImageLayout(commandBuffer, ImageLayout::eUndefined, ImageLayout::eTransferDstOptimal, 0,
                                            0, 1);

                commandBuffer.resolveImage(
                    srci->image, ImageLayout::eTransferSrcOptimal, dsti->image, ImageLayout::eTransferDstOptimal,
                    {ImageResolve(ImageSubresourceLayers(ImageAspectFlagBits::eColor, 0, 0, 1), Offset3D(0, 0, 0),
                                  ImageSubresourceLayers(ImageAspectFlagBits::eColor, 0, 0, 1), Offset3D(0, 0, 0),
                                  Extent3D(srci->width, srci->height, 1))});

                srci->transitionImageLayout(commandBuffer, ImageLayout::eTransferSrcOptimal,
                                            ImageLayout::eShaderReadOnlyOptimal, 0, 0, 1);
                dsti->transitionImageLayout(commandBuffer, ImageLayout::eTransferDstOptimal,
                                            ImageLayout::eShaderReadOnlyOptimal, 0, 0, 1);
            }
        }
    }
    catch (SystemError &e)
    {
        throw OMRendererException(VkErrorTranslate(e, "openminecraft.renderer.vk.err.task"));
    }
}
void OMRendererTaskVk::pushDebugTag(std::string tag)
{
#ifdef OM_VULKAN_DYNAMIC
    renderer->validationLayer->ifEnable(
        [&]() { commandBuffer.beginDebugUtilsLabelEXT(DebugUtilsLabelEXT(tag.data(), {0.5f, 0.5f, 0.5f, 0.5f})); });
#endif
}
void OMRendererTaskVk::popDebugTag()
{
#ifdef OM_VULKAN_DYNAMIC
    renderer->validationLayer->ifEnable([&]() { commandBuffer.endDebugUtilsLabelEXT(); });
#endif
}
} // namespace openminecraft::renderer::vk
