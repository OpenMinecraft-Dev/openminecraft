#ifndef OM_RENDERER_LAYER_VK_BUFFER_HPP
#define OM_RENDERER_LAYER_VK_BUFFER_HPP
#include "openminecraft/renderer/common/om_renderer_buffer.hpp"

#ifdef OM_VULKAN_DYNAMIC
#define VULKAN_HPP_DISPATCH_LOADER_DYNAMIC 1
#endif
#include "vulkan/vulkan.hpp"
#include "vulkan/vulkan_core.h"
#include <vector>

namespace openminecraft::renderer::vk
{
class OMRendererVk;
class OMRendererBufferVk : public common::OMRendererBuffer
{
  public:
    OMRendererBufferVk(common::OMBufferUsage usage, uint64_t length, OMRendererVk *renderer,
                       common::OMBufferLocation location = common::OMBufferLocation::Auto);
    ~OMRendererBufferVk() override;

    void updateData(void *src) override;
    void updateDataPart(void *src, uint64_t offset, uint64_t length) override;
    void moveDataPart(uint64_t target, uint64_t original, uint64_t length) override;
    void copyTo(OMRendererBuffer *) override;
    auto fetchData() -> std::shared_ptr<void> override;

    ::vk::Buffer buffer;
    ::vk::DeviceMemory bufferMemory;

    auto hasPendingSync(uint32_t slot) const -> bool;
    void recordSyncCopy(::vk::CommandBuffer cmd, uint32_t slot);

    // Device-local geometry buffers stage CPU writes in a persistently mapped
    // buffer and flush them with one reusable transfer command buffer.
    void flushUpload();
    void waitUpload();

    // Must be called while the renderer's transfer command pool is still alive;
    // the normal destructor path runs after the renderer has destroyed its pools.
    void releaseUploadResources();

  private:
    void initialize();
    void release() const;
    void ensureSecondary();
    void releaseSecondary();
    void prepareSecondarySlot(uint32_t slot);
    void invalidateOtherSecondarySlots(uint32_t slot);
    void ensureUploadResources();

    bool deviceLocal = false;
    bool hostVisible = true;
    bool uploadPending = false;
    bool uploadInFlight = false;
    ::vk::Buffer stagingBuffer;
    ::vk::DeviceMemory stagingMemory;
    void *stagingData = nullptr;
    ::vk::CommandBuffer uploadCommandBuffer;
    ::vk::Fence uploadFence;

    std::vector<::vk::Buffer> secondaryBuffers;
    std::vector<::vk::DeviceMemory> secondaryMemories;
    std::vector<void *> secondaryData;
    std::vector<bool> secondaryPending;
    std::vector<bool> secondaryValid;
    std::vector<uint8_t> cpuShadow;
};
} // namespace openminecraft::renderer::vk

#endif
