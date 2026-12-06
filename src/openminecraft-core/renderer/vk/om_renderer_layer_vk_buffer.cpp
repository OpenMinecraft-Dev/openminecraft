#include "openminecraft/renderer/vk/om_renderer_layer_vk_buffer.hpp"

#include "openminecraft/i18n/om_i18n_res.hpp"
#include "openminecraft/renderer/common/om_renderer_buffer.hpp"
#include "openminecraft/renderer/om_renderer_exception.hpp"
#include "openminecraft/renderer/vk/om_renderer_layer_vk.hpp"
#include "vulkan/vulkan_enums.hpp"
#include "vulkan/vulkan_handles.hpp"
#include "vulkan/vulkan_structs.hpp"

using namespace vk;
using namespace openminecraft::renderer::common;
using namespace openminecraft::i18n::res;

namespace openminecraft::renderer::vk
{
OMRendererBufferVk::OMRendererBufferVk(OMBufferUsage usage, uint64_t length, OMRendererVk *renderer,
                                       OMBufferLocation location)
    : OMRendererBuffer(usage, length, reinterpret_cast<OMRenderer *>(renderer), location)
{
    this->initialize();
}

OMRendererBufferVk::~OMRendererBufferVk()
{
    auto renderer = reinterpret_cast<OMRendererVk *>(this->renderer);
    renderer->removeBufferSync(this);
    renderer->logicalDevice.waitIdle();
    this->release();
}

static auto findMemoryType(uint32_t typeFilter, MemoryPropertyFlags properties,
                           const PhysicalDeviceMemoryProperties &memProperties) -> uint32_t
{
    for (uint32_t i = 0; i < memProperties.memoryTypeCount; ++i)
    {
        if ((typeFilter & (1 << i)) && (memProperties.memoryTypes[i].propertyFlags & properties) == properties)
        {
            return i;
        }
    }

    throw OMRendererException(translate("openminecraft.renderer.vk.err.memory.type"));
}

static auto defFlags() -> MemoryPropertyFlags
{
    return MemoryPropertyFlagBits::eHostVisible | MemoryPropertyFlagBits::eHostCoherent;
}

static auto isGeometryUsage(OMBufferUsage usage) -> bool
{
    return usage == VertexData || usage == InstanceData || usage == VertexIndex;
}

static auto mapToUsageFlag(OMBufferUsage usage) -> BufferUsageFlags
{
    switch (usage)
    {
    case VertexData:
    case InstanceData:
    default:
        return BufferUsageFlagBits::eVertexBuffer | BufferUsageFlagBits::eTransferDst;
    case VertexIndex:
        return BufferUsageFlagBits::eIndexBuffer | BufferUsageFlagBits::eTransferDst;
    case Misc:
        return BufferUsageFlagBits::eTransferSrc | BufferUsageFlagBits::eTransferDst;
    case Uniform:
        return BufferUsageFlagBits::eUniformBuffer | BufferUsageFlagBits::eTransferDst;
    case Indirect:
        return BufferUsageFlagBits::eIndirectBuffer | BufferUsageFlagBits::eTransferDst;
    case ShaderStorage:
        return BufferUsageFlagBits::eStorageBuffer | BufferUsageFlagBits::eTransferDst;
    case UniformTexel:
        return BufferUsageFlagBits::eUniformTexelBuffer | BufferUsageFlagBits::eTransferDst;
    }
}

void OMRendererBufferVk::initialize()
{
    try
    {
        auto renderer = reinterpret_cast<OMRendererVk *>(this->renderer);

        const auto resolved = resolveBufferLocation(this->usage, this->length, this->location);
        deviceLocal = resolved == OMBufferLocation::DeviceLocal;
        hostVisible = resolved == OMBufferLocation::Host;

        std::vector<uint32_t> sharingFamilies;
        SharingMode sharingMode = SharingMode::eExclusive;
        if (deviceLocal && renderer->queueFamilyIndex.first != renderer->transferQueueFamily)
        {
            // The transfer queue writes the buffer and the graphics queue reads
            // it. Concurrent sharing avoids a queue-family ownership transfer
            // for a buffer that is uploaded repeatedly.
            sharingFamilies.push_back(renderer->transferQueueFamily);
            sharingFamilies.push_back(renderer->queueFamilyIndex.first);
            sharingMode = SharingMode::eConcurrent;
        }

        this->buffer = renderer->logicalDevice.createBuffer(
            BufferCreateInfo({}, this->length, mapToUsageFlag(this->usage), sharingMode, sharingFamilies),
            renderer->allocator);

        auto memprop = renderer->physicalDevice.getMemoryProperties();

        auto req = renderer->logicalDevice.getBufferMemoryRequirements(this->buffer);

        if (hostVisible)
        {
            this->bufferMemory = renderer->logicalDevice.allocateMemory(
                MemoryAllocateInfo(req.size, findMemoryType(req.memoryTypeBits, defFlags(), memprop)),
                renderer->allocator);
        }
        else
        {
            uint32_t memoryType = -1;
            bool dmaMemory = true;
            try
            {
                memoryType = findMemoryType(req.memoryTypeBits,
                                            MemoryPropertyFlagBits::eDeviceLocal | MemoryPropertyFlagBits::eHostVisible,
                                            memprop);
            }
            catch (OMRendererException &e)
            {
                memoryType = findMemoryType(req.memoryTypeBits, MemoryPropertyFlagBits::eDeviceLocal, memprop);
                dmaMemory = false;
            }

            if (dmaMemory)
            {
                hostVisible = true;
            }

            this->bufferMemory =
                renderer->logicalDevice.allocateMemory(MemoryAllocateInfo(req.size, memoryType), renderer->allocator);
        }
        renderer->logicalDevice.bindBufferMemory(this->buffer, this->bufferMemory, 0);
        alwaysMapped = hostVisible;

        if (alwaysMapped)
        {
            data = renderer->logicalDevice.mapMemory(this->bufferMemory, 0, this->length);
        }
        else
        {
            ensureUploadResources();
        }
    }
    catch (SystemError &e)
    {
        throw OMRendererException(VkErrorTranslate(e, "openminecraft.renderer.vk.err.buffer"));
    }
}

void OMRendererBufferVk::ensureUploadResources()
{
    if (!deviceLocal || stagingBuffer || this->length == 0)
    {
        return;
    }

    auto renderer = reinterpret_cast<OMRendererVk *>(this->renderer);
    const auto memprop = renderer->physicalDevice.getMemoryProperties();

    stagingBuffer = renderer->logicalDevice.createBuffer(
        BufferCreateInfo({}, this->length, BufferUsageFlagBits::eTransferSrc, SharingMode::eExclusive),
        renderer->allocator);
    auto req = renderer->logicalDevice.getBufferMemoryRequirements(stagingBuffer);
    stagingMemory = renderer->logicalDevice.allocateMemory(
        MemoryAllocateInfo(req.size, findMemoryType(req.memoryTypeBits, defFlags(), memprop)), renderer->allocator);
    renderer->logicalDevice.bindBufferMemory(stagingBuffer, stagingMemory, 0);
    stagingData = renderer->logicalDevice.mapMemory(stagingMemory, 0, this->length);
    if (stagingData != nullptr)
    {
        std::memset(stagingData, 0, this->length);
    }

    uploadCommandBuffer = renderer->logicalDevice.allocateCommandBuffers(
        CommandBufferAllocateInfo(renderer->tempCommandPoolTransfer, CommandBufferLevel::ePrimary, 1))[0];
    uploadFence =
        renderer->logicalDevice.createFence(FenceCreateInfo(FenceCreateFlagBits::eSignaled), renderer->allocator);
}

void OMRendererBufferVk::releaseUploadResources()
{
    auto renderer = reinterpret_cast<OMRendererVk *>(this->renderer);

    if (uploadFence)
    {
        renderer->logicalDevice.destroyFence(uploadFence, renderer->allocator);
        uploadFence = nullptr;
    }
    if (uploadCommandBuffer)
    {
        renderer->logicalDevice.freeCommandBuffers(renderer->tempCommandPoolTransfer, uploadCommandBuffer);
        uploadCommandBuffer = nullptr;
    }
    if (stagingData)
    {
        renderer->logicalDevice.unmapMemory(stagingMemory);
        stagingData = nullptr;
    }
    if (stagingBuffer)
    {
        renderer->logicalDevice.destroyBuffer(stagingBuffer, renderer->allocator);
        renderer->logicalDevice.freeMemory(stagingMemory, renderer->allocator);
        stagingBuffer = nullptr;
        stagingMemory = nullptr;
    }
    uploadPending = false;
    uploadInFlight = false;
}

void OMRendererBufferVk::waitUpload()
{
    if (!deviceLocal || !uploadInFlight || !uploadFence)
    {
        return;
    }

    auto renderer = reinterpret_cast<OMRendererVk *>(this->renderer);
    try
    {
        (void)renderer->logicalDevice.waitForFences(1, &uploadFence, true, std::numeric_limits<uint64_t>::max());
        uploadInFlight = false;
    }
    catch (SystemError &e)
    {
        throw OMRendererException(VkErrorTranslate(e, "openminecraft.renderer.vk.err.waitfence"));
    }
}

void OMRendererBufferVk::flushUpload()
{
    if (!deviceLocal || !uploadPending || this->length == 0)
    {
        return;
    }

    ensureUploadResources();
    // The staging buffer and command buffer are both reused, so the previous
    // transfer must have completed before they can be overwritten/re-recorded.
    waitUpload();

    auto renderer = reinterpret_cast<OMRendererVk *>(this->renderer);
    try
    {
        uploadCommandBuffer.reset({});
        uploadCommandBuffer.begin(CommandBufferBeginInfo(CommandBufferUsageFlagBits::eOneTimeSubmit));
        uploadCommandBuffer.copyBuffer(stagingBuffer, buffer, BufferCopy(0, 0, this->length));
        uploadCommandBuffer.end();

        (void)renderer->logicalDevice.resetFences(1, &uploadFence);
        renderer->transferQueue.submit(SubmitInfo({}, {}, {}, 1, &uploadCommandBuffer), uploadFence);
        uploadInFlight = true;
        uploadPending = false;
    }
    catch (SystemError &e)
    {
        throw OMRendererException(VkErrorTranslate(e, "openminecraft.renderer.vk.err.buffer.update"));
    }
}

void OMRendererBufferVk::release() const
{
    try
    {
        auto renderer = reinterpret_cast<OMRendererVk *>(this->renderer);

        const_cast<OMRendererBufferVk *>(this)->releaseSecondary();
        const_cast<OMRendererBufferVk *>(this)->releaseUploadResources();

        if (alwaysMapped)
        {
            renderer->logicalDevice.unmapMemory(this->bufferMemory);
        }

        renderer->logicalDevice.destroyBuffer(this->buffer, renderer->allocator);
        renderer->logicalDevice.freeMemory(this->bufferMemory, renderer->allocator);
    }
    catch (SystemError &e)
    {
        throw OMRendererException(VkErrorTranslate(e, "openminecraft.renderer.vk.err.cleanup"));
    }
}

void OMRendererBufferVk::ensureSecondary()
{
    if (!secondaryBuffers.empty())
    {
        return;
    }

    auto renderer = reinterpret_cast<OMRendererVk *>(this->renderer);
    const auto memprop = renderer->physicalDevice.getMemoryProperties();
    const uint32_t slots = static_cast<uint32_t>(std::max(1, renderer->framesInFlight));

    secondaryBuffers.resize(slots);
    secondaryMemories.resize(slots);
    secondaryData.resize(slots, nullptr);
    secondaryPending.resize(slots, false);
    secondaryValid.resize(slots, false);
    cpuShadow.resize(this->length);
    if (alwaysMapped && data != nullptr)
    {
        std::memcpy(cpuShadow.data(), data, this->length);
    }
    else
    {
        auto mapped = renderer->logicalDevice.mapMemory(this->bufferMemory, 0, this->length);
        if (mapped != nullptr)
        {
            std::memcpy(cpuShadow.data(), mapped, this->length);
        }
        renderer->logicalDevice.unmapMemory(this->bufferMemory);
    }

    for (uint32_t i = 0; i < slots; ++i)
    {
        secondaryBuffers[i] = renderer->logicalDevice.createBuffer(
            BufferCreateInfo({}, this->length, BufferUsageFlagBits::eTransferSrc, SharingMode::eExclusive),
            renderer->allocator);
        const auto req = renderer->logicalDevice.getBufferMemoryRequirements(secondaryBuffers[i]);
        secondaryMemories[i] = renderer->logicalDevice.allocateMemory(
            MemoryAllocateInfo(req.size, findMemoryType(req.memoryTypeBits, defFlags(), memprop)), renderer->allocator);
        renderer->logicalDevice.bindBufferMemory(secondaryBuffers[i], secondaryMemories[i], 0);
        secondaryData[i] = renderer->logicalDevice.mapMemory(secondaryMemories[i], 0, this->length);
    }
}

void OMRendererBufferVk::releaseSecondary()
{
    auto renderer = reinterpret_cast<OMRendererVk *>(this->renderer);
    for (size_t i = 0; i < secondaryBuffers.size(); ++i)
    {
        if (secondaryData[i])
        {
            renderer->logicalDevice.unmapMemory(secondaryMemories[i]);
        }
        renderer->logicalDevice.destroyBuffer(secondaryBuffers[i], renderer->allocator);
        renderer->logicalDevice.freeMemory(secondaryMemories[i], renderer->allocator);
    }
    secondaryBuffers.clear();
    secondaryMemories.clear();
    secondaryData.clear();
    secondaryPending.clear();
    secondaryValid.clear();
    cpuShadow.clear();
}

void OMRendererBufferVk::prepareSecondarySlot(uint32_t slot)
{
    if (slot >= secondaryData.size() || secondaryValid[slot])
    {
        return;
    }
    std::memcpy(secondaryData[slot], cpuShadow.data(), this->length);
    secondaryValid[slot] = true;
}

void OMRendererBufferVk::invalidateOtherSecondarySlots(uint32_t slot)
{
    for (size_t i = 0; i < secondaryValid.size(); ++i)
    {
        if (i != slot)
        {
            secondaryValid[i] = false;
        }
    }
}

auto OMRendererBufferVk::hasPendingSync(uint32_t slot) const -> bool
{
    return slot < secondaryPending.size() && secondaryPending[slot];
}

void OMRendererBufferVk::recordSyncCopy(::vk::CommandBuffer cmd, uint32_t slot)
{
    if (slot >= secondaryBuffers.size() || !secondaryPending[slot])
    {
        return;
    }

    cmd.copyBuffer(secondaryBuffers[slot], buffer, BufferCopy(0, 0, this->length));
    secondaryPending[slot] = false;
}

void OMRendererBufferVk::updateData(void *src)
{
    try
    {
        auto renderer = reinterpret_cast<OMRendererVk *>(this->renderer);

        if (synced)
        {
            ensureSecondary();
            const uint32_t slot = static_cast<uint32_t>((renderer->thisFrame + 1) % secondaryBuffers.size());
            std::memcpy(cpuShadow.data(), src, this->length);
            std::memcpy(secondaryData[slot], src, this->length);
            secondaryPending[slot] = true;
            secondaryValid[slot] = true;
            invalidateOtherSecondarySlots(slot);
            renderer->requestBufferSync(this);
            return;
        }

        if (deviceLocal)
        {
            ensureUploadResources();
            waitUpload();
            std::memcpy(stagingData, src, this->length);
            uploadPending = true;
            return;
        }

        if (alwaysMapped)
        {
            if (std::memcmp(data, src, length) == 0)
            {
                return;
            }
            std::memcpy(data, src, this->length);
        }
        else
        {
            auto vtx = renderer->logicalDevice.mapMemory(this->bufferMemory, 0, this->length);
            if (vtx)
            {
                std::memcpy(vtx, src, this->length);
            }
            renderer->logicalDevice.unmapMemory(this->bufferMemory);
        }
    }
    catch (SystemError &e)
    {
        throw OMRendererException(VkErrorTranslate(e, "openminecraft.renderer.vk.err.buffer.update"));
    }
}

void OMRendererBufferVk::moveDataPart(uint64_t target, uint64_t original, uint64_t length)
{
    try
    {
        auto renderer = reinterpret_cast<OMRendererVk *>(this->renderer);

        if (synced)
        {
            if (length == 0 || target == original)
            {
                return;
            }

            ensureSecondary();
            const uint32_t slot = static_cast<uint32_t>((renderer->thisFrame + 1) % secondaryBuffers.size());
            prepareSecondarySlot(slot);

            std::memmove(cpuShadow.data() + target, cpuShadow.data() + original, length);
            std::memmove(reinterpret_cast<uint8_t *>(secondaryData[slot]) + target,
                         reinterpret_cast<uint8_t *>(secondaryData[slot]) + original, length);
            secondaryPending[slot] = true;
            invalidateOtherSecondarySlots(slot);
            renderer->requestBufferSync(this);
            return;
        }

        if (deviceLocal)
        {
            ensureUploadResources();
            waitUpload();
            std::memmove(reinterpret_cast<uint8_t *>(stagingData) + target,
                         reinterpret_cast<uint8_t *>(stagingData) + original, length);
            uploadPending = true;
            return;
        }

        if (alwaysMapped)
        {
            std::memmove(reinterpret_cast<uint8_t *>(data) + target, reinterpret_cast<uint8_t *>(data) + original,
                         length);
        }
        else
        {
            auto vtx = renderer->logicalDevice.mapMemory(this->bufferMemory, 0, this->length);
            std::memmove(reinterpret_cast<uint8_t *>(vtx) + target, reinterpret_cast<uint8_t *>(vtx) + original,
                         length);
            renderer->logicalDevice.unmapMemory(this->bufferMemory);
        }
    }
    catch (SystemError &e)
    {
        throw OMRendererException(VkErrorTranslate(e, "openminecraft.renderer.vk.err.buffer.update"));
    }
}

void OMRendererBufferVk::updateDataPart(void *src, uint64_t offset, uint64_t length)
{
    try
    {
        auto renderer = reinterpret_cast<OMRendererVk *>(this->renderer);

        if (synced)
        {
            ensureSecondary();
            const uint32_t slot = static_cast<uint32_t>((renderer->thisFrame + 1) % secondaryBuffers.size());
            prepareSecondarySlot(slot);
            std::memcpy(cpuShadow.data() + offset, src, length);
            std::memcpy(reinterpret_cast<uint8_t *>(secondaryData[slot]) + offset, src, length);
            secondaryPending[slot] = true;
            invalidateOtherSecondarySlots(slot);
            renderer->requestBufferSync(this);
            return;
        }

        if (deviceLocal)
        {
            ensureUploadResources();
            waitUpload();
            std::memcpy(reinterpret_cast<uint8_t *>(stagingData) + offset, src, length);
            uploadPending = true;
            return;
        }

        if (alwaysMapped)
        {
            if (std::memcmp(reinterpret_cast<void *>(reinterpret_cast<uintptr_t>(data) + offset), src, length) == 0)
            {
                return;
            }
            std::memcpy(reinterpret_cast<void *>(reinterpret_cast<uintptr_t>(data) + offset), src, length);
        }
        else
        {
            auto vtx = renderer->logicalDevice.mapMemory(this->bufferMemory, 0, this->length);

            std::memcpy(reinterpret_cast<void *>(reinterpret_cast<uintptr_t>(vtx) + offset), src, length);
            renderer->logicalDevice.unmapMemory(this->bufferMemory);
        }
    }
    catch (SystemError &e)
    {
        throw OMRendererException(VkErrorTranslate(e, "openminecraft.renderer.vk.err.buffer.update"));
    }
}

auto OMRendererBufferVk::fetchData() -> std::shared_ptr<void>
{
    try
    {
        auto renderer = reinterpret_cast<OMRendererVk *>(this->renderer);

        if (deviceLocal)
        {
            ensureUploadResources();
            flushUpload();
            waitUpload();
            std::shared_ptr<void> result(std::malloc(this->length), [](void *p) { std::free(p); });
            std::memcpy(result.get(), stagingData, this->length);
            return result;
        }

        renderer->queues.first.waitIdle();

        std::shared_ptr<void> result(std::malloc(this->length), [](void *p) { std::free(p); });

        if (alwaysMapped && data != nullptr)
        {
            std::memcpy(result.get(), data, this->length);
        }
        else
        {
            void *mapped = renderer->logicalDevice.mapMemory(this->bufferMemory, 0, this->length);
            std::memcpy(result.get(), mapped, this->length);
            renderer->logicalDevice.unmapMemory(this->bufferMemory);
        }

        return result;
    }
    catch (SystemError &e)
    {
        throw OMRendererException(VkErrorTranslate(e, "openminecraft.renderer.vk.err.buffer.fetch"));
    }
}

void OMRendererBufferVk::copyTo(OMRendererBuffer *dst)
{
    try
    {
        auto renderer = reinterpret_cast<OMRendererVk *>(this->renderer);

        if (deviceLocal)
        {
            ensureUploadResources();
            waitUpload();
            dst->updateDataPart(stagingData, 0, length);
        }
        else if (alwaysMapped)
        {
            dst->updateDataPart(data, 0, length);
        }
        else
        {
            auto vtx = renderer->logicalDevice.mapMemory(this->bufferMemory, 0, this->length);
            dst->updateDataPart(vtx, 0, length);
            renderer->logicalDevice.unmapMemory(this->bufferMemory);
        }
    }
    catch (SystemError &e)
    {
        throw OMRendererException(VkErrorTranslate(e, "openminecraft.renderer.vk.err.buffer.update"));
    }
}
} // namespace openminecraft::renderer::vk
