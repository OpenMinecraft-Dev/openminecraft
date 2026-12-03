#include "openminecraft/renderer/vk/om_renderer_layer_vk_swapchainmanager.hpp"
#include "openminecraft/i18n/om_i18n_res.hpp"
#include "openminecraft/renderer/om_renderer_exception.hpp"
#include "openminecraft/renderer/vk/om_renderer_layer_vk.hpp"
#include "vulkan/vulkan_enums.hpp"
#include <iostream>

#ifdef OM_VULKAN_DYNAMIC
#define VULKAN_HPP_DISPATCH_LOADER_DYNAMIC 1
#endif
#include "vulkan/vulkan.hpp"

#include <SDL3/SDL_video.h>

#include <algorithm>
#include <utility>

using namespace ::vk;
using namespace openminecraft::i18n::res;

namespace openminecraft::renderer::vk::swapchain
{
OMSwapchainManager::OMSwapchainManager(SurfaceKHR surface, std::function<OMSwapchainCap()> fetch,
                                       std::pair<uint32_t, uint32_t> families, Device dev,
                                       AllocationCallbacks callbacks, void *window, bool vsync,
                                       uint32_t minImageCount)
    : surface(surface), families(std::move(families)), fetch(std::move(fetch)), device(dev), callbacks(callbacks),
      window(window), vsync(vsync), minImageCount(minImageCount), logger("OMSwapchainManager", this)
{
    OMSwapchainManager::reinit();
}

auto OMSwapchainManager::chooseSurfaceFormat(OMSwapchainCap cap) -> SurfaceFormatKHR
{
    for (auto sf : cap.formats)
    {
        if ((sf.format == Format::eB8G8R8A8Srgb || sf.format == Format::eR8G8B8A8Srgb) &&
            sf.colorSpace == ColorSpaceKHR::eSrgbNonlinear)
        {
            return sf;
        }
    }

    return cap.formats[0];
}

auto OMSwapchainManager::chooseExtent(OMSwapchainCap &cap) -> Extent2D
{
    if (cap.capabilities.currentExtent.width != -1)
    {
        return cap.capabilities.currentExtent;
    }

    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(static_cast<SDL_Window *>(window), &w, &h);

    return VkExtent2D{std::min(cap.capabilities.maxImageExtent.width,
                               std::max(static_cast<uint32_t>(w), cap.capabilities.minImageExtent.width)),
                      std::min(cap.capabilities.maxImageExtent.height,
                               std::max(static_cast<uint32_t>(h), cap.capabilities.minImageExtent.height))};
}

auto OMSwapchainManager::choosePresentMode(const OMSwapchainCap &cap, bool vsync) -> PresentModeKHR
{
    auto has = [&](PresentModeKHR pm) {
        return std::find(cap.presentModes.begin(), cap.presentModes.end(), pm) != cap.presentModes.end();
    };

    // Unlocked presentation is the default here (the application config sets
    // vsync=false). Mailbox is the closest Vulkan equivalent of an unthrottled
    // OpenGL swapchain: the presentation engine keeps only the newest pending
    // image, so acquireNextImage does not starve every display refresh.
    if (!vsync)
    {
        if (has(PresentModeKHR::eMailbox))
        {
            return PresentModeKHR::eMailbox;
        }
        if (has(PresentModeKHR::eImmediate))
        {
            return PresentModeKHR::eImmediate;
        }
    }
    else
    {
        if (has(PresentModeKHR::eFifo))
        {
            return PresentModeKHR::eFifo;
        }
        if (has(PresentModeKHR::eFifoRelaxed))
        {
            return PresentModeKHR::eFifoRelaxed;
        }
    }

    // Never request a mode the surface did not advertise.
    if (has(PresentModeKHR::eFifo))
    {
        return PresentModeKHR::eFifo;
    }
    if (has(PresentModeKHR::eFifoRelaxed))
    {
        return PresentModeKHR::eFifoRelaxed;
    }
    if (has(PresentModeKHR::eImmediate))
    {
        return PresentModeKHR::eImmediate;
    }
    if (has(PresentModeKHR::eMailbox))
    {
        return PresentModeKHR::eMailbox;
    }

    return cap.presentModes.empty() ? PresentModeKHR::eFifo : cap.presentModes.front();
}

void OMSwapchainManager::reinit()
{
    auto supp = fetch();

    logger.info("Surface formats ({}):", supp.formats.size());
    for (const auto &sf : supp.formats)
    {
        logger.info("  format={} colorSpace={}", ::vk::to_string(sf.format), ::vk::to_string(sf.colorSpace));
    }

    logger.info("Present modes ({}):", supp.presentModes.size());
    for (const auto &pm : supp.presentModes)
    {
        logger.info("  {}", ::vk::to_string(pm));
    }

    // Keep at least one spare image beyond the number of frames the CPU can
    // have in flight. With imageCount == framesInFlight every acquire must wait
    // for the presentation engine to release an image, which shows up as
    // 60Hz-sized stalls in beginFrame (vkAcquireNextImageKHR).
    auto imageCount = std::max(minImageCount, supp.capabilities.minImageCount + 1);
    if (supp.capabilities.maxImageCount > 0 && imageCount > supp.capabilities.maxImageCount)
    {
        imageCount = supp.capabilities.maxImageCount;
    }

    auto form = chooseSurfaceFormat(supp);
    this->format = form;

    extent = chooseExtent(supp);
    if (supp.capabilities.currentTransform &
        (SurfaceTransformFlagBitsKHR::eRotate90 | SurfaceTransformFlagBitsKHR::eRotate270))
    {
        auto temp = extent.width;
        extent.width = extent.height;
        extent.height = temp;
    }

    SwapchainCreateInfoKHR createInfo({}, surface, imageCount, form.format, form.colorSpace, extent, 1,
                                      ImageUsageFlagBits::eColorAttachment, {}, {}, {},
                                      supp.capabilities.currentTransform, CompositeAlphaFlagBitsKHR::eOpaque,
                                      choosePresentMode(supp, vsync), false, nullptr);

    std::vector<uint32_t> fams = {families.first, families.second};
    if (families.first != families.second)
    {
        createInfo.imageSharingMode = SharingMode::eConcurrent;
        createInfo.queueFamilyIndexCount = 2;
        createInfo.pQueueFamilyIndices = fams.data();
    }
    else
    {
        createInfo.imageSharingMode = SharingMode::eExclusive;
        createInfo.queueFamilyIndexCount = 1;
        createInfo.pQueueFamilyIndices = fams.data();
    }

    logger.info("Chosen surface format={} colorSpace={}, present mode={}, extent={}x{}, images={}",
                ::vk::to_string(form.format), ::vk::to_string(form.colorSpace), ::vk::to_string(createInfo.presentMode),
                extent.width, extent.height, imageCount);

    swapchain = device.createSwapchainKHR(createInfo, callbacks);

    auto target = device.getSwapchainImagesKHR(swapchain, &swapchainImageCount, nullptr);
    if (target != Result::eSuccess)
    {
        throw OMRendererException(
            VkErrorTranslate(SystemError(target), "openminecraft.renderer.vk.err.swapchain.images"));
    }

    std::vector<Image> images(swapchainImageCount);
    target = device.getSwapchainImagesKHR(swapchain, &swapchainImageCount, images.data());
    if (target != Result::eSuccess)
    {
        throw OMRendererException(
            VkErrorTranslate(SystemError(target), "openminecraft.renderer.vk.err.swapchain.images"));
    }

    swapchainImages = images;

    for (auto img : images)
    {
        ImageViewCreateInfo createInfo({}, img, ImageViewType::e2D, form.format,
                                       {ComponentSwizzle::eIdentity, ComponentSwizzle::eIdentity,
                                        ComponentSwizzle::eIdentity, ComponentSwizzle::eIdentity},
                                       ImageSubresourceRange(ImageAspectFlagBits::eColor, 0, 1, 0, 1));

        ImageView imgv;
        target = device.createImageView(&createInfo, &callbacks, &imgv);
        if (target != Result::eSuccess)
        {
            throw OMRendererException(
                VkErrorTranslate(SystemError(target), "openminecraft.renderer.vk.err.swapchain.imageview"));
        }

        swapchainImageViews.push_back(imgv);
    }
}

void OMSwapchainManager::destroy()
{
    for (auto view : swapchainImageViews)
    {
        device.destroyImageView(view, callbacks);
    }
    swapchainImageViews.clear();
    device.destroySwapchainKHR(swapchain, callbacks);
}
} // namespace openminecraft::renderer::vk::swapchain
