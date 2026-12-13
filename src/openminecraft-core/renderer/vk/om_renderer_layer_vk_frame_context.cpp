#include "openminecraft/renderer/vk/om_renderer_layer_vk_frame_context.hpp"
#include "openminecraft/renderer/vk/om_renderer_layer_vk.hpp"
#include "openminecraft/renderer/vk/om_renderer_layer_vk_sync_point.hpp"
#include "openminecraft/renderer/om_renderer_exception.hpp"
#include "openminecraft/i18n/om_i18n_res.hpp"
#include "openminecraft/util/om_util_ticker.hpp"
#include <chrono>
#include <iostream>
#include <limits>
#include <optional>
#include <string>
#include <tuple>

using namespace vk;
using namespace openminecraft::i18n::res;

namespace openminecraft::renderer::vk
{
OMRendererFrameContextVk::OMRendererFrameContextVk(OMRendererVk *renderer, uint32_t index)
    : renderer(renderer), frameIndex(index)
{
    pipelineSemaphores.push_back(reinterpret_cast<OMRendererGpuEventVk *>(renderer->createGpuEvent()));
    syncFence = renderer->createGpuCpuBridge(true);
}

OMRendererFrameContextVk::~OMRendererFrameContextVk()
{
    for (auto *sem : pipelineSemaphores)
    {
        delete sem;
    }
    pipelineSemaphores.clear();
    delete syncFence;
    syncFence = nullptr;
}

auto OMRendererFrameContextVk::imageAvailable() -> common::OMRendererGpuEvent *
{
    return pipelineSemaphores.front();
}

void OMRendererFrameContextVk::begin()
{
    beginFrame();
}

void OMRendererFrameContextVk::end()
{
}

auto OMRendererFrameContextVk::beginFrame(util::OMTicker *ticker) -> bool
{
    try
    {
        {
            std::optional<util::OMTickerScope> scope;
            if (ticker)
            {
                scope.emplace(*ticker, "wait_fence");
            }
            syncFence->waitCpu();
        }

        auto event = reinterpret_cast<OMRendererGpuEventVk *>(imageAvailable());
        Result result;
        uint32_t image = 0;
        {
            std::optional<util::OMTickerScope> scope;
            if (ticker)
            {
                scope.emplace(*ticker, "acquire_image");
            }
            std::tie(result, image) = renderer->logicalDevice.acquireNextImageKHR(
                renderer->swapchainManager->swapchain, std::numeric_limits<uint64_t>::max(), event->semaphore(), {});
        }

        if (result == Result::eErrorOutOfDateKHR || result == Result::eErrorSurfaceLostKHR)
        {
            return false;
        }
        if (result != Result::eSuccess && result != Result::eSuboptimalKHR)
        {
            throw OMRendererException(VkErrorTranslate(SystemError(result), "openminecraft.renderer.vk.err.nextimage"));
        }

        currentImage = image;

        // No CPU-side per-image fence wait is needed here. Re-acquiring an
        // image means its previous present completed, and present waits on the
        // render-finished semaphore of the last submit, so the GPU is already
        // done writing it. Waiting for a frame fence at this point only
        // serialises the CPU with a still-running frame slot and was one of the
        // stalls visible inside beginFrame.
        {
            std::optional<util::OMTickerScope> scope;
            if (ticker)
            {
                scope.emplace(*ticker, "reset_fence");
            }
            reinterpret_cast<OMRendererGpuCpuBridgeVk *>(syncFence)->reset();
        }
        ++frameSerial;
        return true;
    }
    catch (SystemError &e)
    {
        // Vulkan-Hpp throws for some acquire results instead of returning them
        // through the ResultValue (notably OUT_OF_DATE / SURFACE_LOST during a
        // resize). These are expected control-flow results: report "frame not
        // ready" so OMRendererVk::render takes its rebuild path. Wrapping them
        // in OMRendererException escapes the render loop's SystemError handler
        // and turns a resize into a fatal error.
        const auto code = e.code().value();
        if (code == VK_ERROR_OUT_OF_DATE_KHR || code == VK_ERROR_SURFACE_LOST_KHR || code == VK_SUBOPTIMAL_KHR)
        {
            return false;
        }
        throw OMRendererException(VkErrorTranslate(e, "openminecraft.renderer.vk.err.nextimage"));
    }
}

auto OMRendererFrameContextVk::isFrameComplete(uint64_t serial) -> bool
{
    if (serial == 0)
    {
        return true;
    }
    if (serial < frameSerial)
    {
        return true;
    }
    if (serial > frameSerial)
    {
        return false;
    }
    return syncFence != nullptr && syncFence->isSignaled();
}

void OMRendererFrameContextVk::submit(const std::vector<CommandBuffer> &commands, uint32_t layer, bool lastLayer,
                                      util::OMTicker *ticker)
{
    if (layer >= pipelineSemaphores.size())
    {
        return;
    }

    auto *waitSync = pipelineSemaphores[layer];
    auto *dstSync = lastLayer ? renderer->imageRenderFinished[currentImage] : pipelineSemaphores[layer + 1];
    const PipelineStageFlags stages = PipelineStageFlagBits::eColorAttachmentOutput;
    Semaphore waitSemaphore = reinterpret_cast<OMRendererGpuEventVk *>(waitSync)->semaphore();
    Semaphore signalSemaphore = reinterpret_cast<OMRendererGpuEventVk *>(dstSync)->semaphore();

    SubmitInfo info(1, &waitSemaphore, &stages, static_cast<uint32_t>(commands.size()), commands.data(), 1,
                    &signalSemaphore);
    std::optional<util::OMTickerScope> scope;
    if (ticker)
    {
        scope.emplace(*ticker, "vk_queue_submit_l" + std::to_string(layer));
    }

    renderer->queues.first.submit(info, lastLayer ? reinterpret_cast<OMRendererGpuCpuBridgeVk *>(syncFence)->fence()
                                                  : nullptr);
}

auto OMRendererFrameContextVk::present(util::OMTicker *ticker) -> bool
{
    auto semaphore = reinterpret_cast<OMRendererGpuEventVk *>(renderer->imageRenderFinished[currentImage])->semaphore();
    PresentInfoKHR info(1, &semaphore, 1, &renderer->swapchainManager->swapchain, &currentImage);
    Result result;
    {
        std::optional<util::OMTickerScope> scope;
        if (ticker)
        {
            scope.emplace(*ticker, "queue_present");
        }
        result = renderer->queues.second.presentKHR(info);
    }

    if (result == Result::eSuboptimalKHR || result == Result::eErrorOutOfDateKHR ||
        result == Result::eErrorSurfaceLostKHR)
    {
        return false;
    }
    if (result != Result::eSuccess)
    {
        throw OMRendererException(VkErrorTranslate(SystemError(result), "openminecraft.renderer.vk.err.queuepresent"));
    }

    return true;
}

void OMRendererFrameContextVk::ensurePipelineSemaphores(size_t count)
{
    while (pipelineSemaphores.size() < count)
    {
        pipelineSemaphores.push_back(renderer->createGpuEvent());
    }
    while (pipelineSemaphores.size() > count)
    {
        delete pipelineSemaphores.back();
        pipelineSemaphores.pop_back();
    }
}
} // namespace openminecraft::renderer::vk
