#ifndef OM_RENDERER_LAYER_VK_HPP
#define OM_RENDERER_LAYER_VK_HPP

#include "openminecraft/log/om_log_common.hpp"
#include "openminecraft/renderer/common/om_renderer_handler.hpp"
#include "openminecraft/renderer/common/om_renderer_rendertarget.hpp"
#include "openminecraft/renderer/common/om_renderer_task.hpp"
#include "openminecraft/renderer/common/om_renderer_texture.hpp"
#include "openminecraft/renderer/om_renderer_layer.hpp"
#include "openminecraft/renderer/vk/om_renderer_layer_vk_validation.hpp"
#include "openminecraft/renderer/vk/om_renderer_layer_vk_sync_point.hpp"
#include "openminecraft/renderer/vk/om_renderer_layer_vk_frame_context.hpp"
#include "openminecraft/util/om_util_result.hpp"
#include "openminecraft/util/om_util_ticker.hpp"
#include "vulkan/vulkan_handles.hpp"
#include <any>
#include <functional>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
#ifdef OM_VULKAN_DYNAMIC
#define VULKAN_HPP_DISPATCH_LOADER_DYNAMIC 1
#endif
#include "openminecraft/renderer/vk/om_renderer_layer_vk_swapchainmanager.hpp"
#include "vulkan/vulkan.hpp"
#include "vulkan/vulkan_core.h"

#include <map>
#include <chrono>
#include <memory>
#define VkErrorTranslate(err, key)                                                                                     \
    translate(key, translate("openminecraft.renderer.vk.err.shell",                                                    \
                             translate(fmt::format("openminecraft.renderer.vk.err.{}", err.code().message())),         \
                             (uint32_t)err.code().value()))
namespace openminecraft::renderer::vk
{
class OMRendererBufferVk;
auto vkAlloc(void *, size_t size, size_t align, VkSystemAllocationScope s) -> void *;
auto vkRealloc(void *, void *o, size_t size, size_t align, VkSystemAllocationScope s) -> void *;
void vkFree(void *, void *p);
void vkInternalAlloc(void *, size_t size, VkInternalAllocationType t, VkSystemAllocationScope s);
void vkInternalFree(void *, size_t size, VkInternalAllocationType t, VkSystemAllocationScope s);

class OMRendererVk : public OMRenderer
{
  public:
    OMRendererVk(AppInfo info, std::function<int(std::vector<std::string>)> dev, void *window, std::string shaderPath,
                 bool vsync = false);
    ~OMRendererVk() override;

    auto fetchRequiredExtensions() -> util::OMResult<std::vector<const char *>, std::string>;
    auto instanceCreation(AppInfo info, std::vector<const char *> exts) -> util::OMResult<::vk::Instance, std::string>;
    auto deviceSelection(std::function<int(std::vector<std::string>)> dev)
        -> util::OMResult<::vk::PhysicalDevice, std::string>;
    auto sdlVulkanLoading() -> util::OMResult<std::any, std::string>;
    auto deviceCreation() -> util::OMResult<::vk::Device, std::string>;
    auto deviceQueueFetch() -> util::OMResult<std::any, std::string>;
    auto getSwapchainCap() -> swapchain::OMSwapchainCap;

    auto driver() -> std::string override;
    auto deviceInfos() -> std::string override;
    auto createGpuEvent() -> common::OMRendererGpuEvent * override;
    auto createGpuCpuBridge(bool signaled) -> common::OMRendererGpuCpuBridge * override;
    auto isFrameComplete(uint32_t frameIndex, uint64_t frameSerial) -> bool override;
    auto allocateBuffer(common::OMBufferUsage usage, uint64_t length) -> common::OMRendererBuffer * override;
    void requestBufferSync(OMRendererBufferVk *buffer);
    void removeBufferSync(OMRendererBufferVk *buffer);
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
    auto taskRecreate(std::string id) -> void override;

    void baseInit() override;

    void render(util::OMTicker &) override;
    void requestResize() override;
    void nameBuffer(const std::string &tag) override;
    void nameTexture(const std::string &tag) override;

    float frameTimeMs = 0.0f;
    std::chrono::steady_clock::time_point frameStamp = {};

    std::shared_ptr<validation::OMRendererVkValidation> validationLayer;
    std::shared_ptr<swapchain::OMSwapchainManager> swapchainManager;

    common::OMRendererRenderTarget *defaultTarget;
    common::OMRendererTexture *defaultDepthBuffer;
    std::vector<::vk::Framebuffer> defaultFramebuffers;
    std::unordered_map<common::OMRendererTask *, std::vector<::vk::CommandBuffer>> defaultCommandBuffers;

    ::vk::AllocationCallbacks allocator;
    ::vk::Instance instance;
    ::vk::PhysicalDevice physicalDevice;
    ::vk::Device logicalDevice;
    ::vk::DebugReportCallbackEXT reportCallback;
    ::vk::SurfaceKHR surface;
    std::pair<uint32_t, uint32_t> queueFamilyIndex;
    uint32_t graphicsQueueIndex = 0;
    uint32_t presentQueueIndex = 0;
    std::pair<::vk::Queue, ::vk::Queue> queues;
    uint32_t transferQueueFamily = 0;
    uint32_t transferQueueIndex = 0;
    ::vk::Queue transferQueue;

    ::vk::CommandPool tempCommandPool, tempCommandPoolTransfer;

    std::vector<std::unique_ptr<OMRendererFrameContextVk>> frameContexts;
    // One render-finished semaphore per swapchain image: re-signaling is only safe once the same image has been
    // re-acquired, i.e. its previous present completed.
    std::vector<common::OMRendererGpuEvent *> imageRenderFinished;

    int framesInFlight = 3;
    int thisFrame = 0;

    // Timestamp query support of the selected graphics queue family.
    bool timestampSupported = false;
    float timestampPeriodNs = 0.0f;

    // Wait for all submitted work, then let every task read its timestamp query.
    void prepareGpuTaskTimings() override;

    bool needRebuild = false;

    std::vector<OMRendererBufferVk *> syncBuffers;
    std::vector<::vk::CommandBuffer> syncCommandBuffers;
    std::vector<bool> syncCommandReady;

  private:
    void recordBufferSyncCommand();
    friend class OMRendererFrameContextVk;
    bool active = true;
    std::thread *scheThr = nullptr;
    void rebuildDefaults();
    void updateSyncObjects();
    void resetFrameSynchronization();
    void resetImageRenderSemaphores();

    std::shared_ptr<log::OMLogger> logger;
    ::vk::PhysicalDeviceMemoryProperties memProps;
};
}; // namespace openminecraft::renderer::vk

#endif
