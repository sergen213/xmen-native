// Presentation.
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <algorithm>
#include "core/log.h"
#include "gpu/vk/vk_device.h"

namespace xmn::gpu {
using log::Cat;

namespace {
Format window_format(VkFormat f) {
    switch (f) {
    case VK_FORMAT_B8G8R8A8_UNORM: return Format::BGRA8;
    case VK_FORMAT_R8G8B8A8_UNORM: case VK_FORMAT_A8B8G8R8_UNORM_PACK32: return Format::RGBA8;
    case VK_FORMAT_A2B10G10R10_UNORM_PACK32: return Format::RGB10A2;
    case VK_FORMAT_R16G16B16A16_SFLOAT: return Format::RGBA16F;
    default: return Format::None;
    }
}
} // namespace

// SDL wants its window functions on the main thread, which has to pump events meanwhile (directly when this is the main thread).
bool VulkanDevice::create_surface() {
    struct Call { VulkanDevice* d; bool ok; } call{this, false};
    const bool ran = SDL_RunOnMainThread([](void* p) {
        Call& c = *static_cast<Call*>(p);
        VulkanDevice& d = *c.d;
        c.ok = SDL_Vulkan_CreateSurface(d.window_, d.instance_, nullptr, &d.surface_);
        if (!c.ok) d.error_ = std::format("no Vulkan surface for the window: {}", SDL_GetError());
        int width = 0, height = 0;
        SDL_GetWindowSizeInPixels(d.window_, &width, &height);
        d.window_size_ = uint64_t(uint32_t(width)) << 32 | uint32_t(height);
        const SDL_PropertiesID about = SDL_GetWindowProperties(d.window_);
        d.peak_nits_ = SDL_GetBooleanProperty(about, SDL_PROP_WINDOW_HDR_ENABLED_BOOLEAN, false)
                           ? 80 * SDL_GetFloatProperty(about, SDL_PROP_WINDOW_SDR_WHITE_LEVEL_FLOAT, 1) * SDL_GetFloatProperty(about, SDL_PROP_WINDOW_HDR_HEADROOM_FLOAT, 1) : 0;
    }, &call, true);
    if (!ran) error_ = std::format("no Vulkan surface for the window: {}", SDL_GetError());
    return ran && call.ok;
}

bool VulkanDevice::pick_surface_format() {
    uint32_t count = 0;
    vk_.GetPhysicalDeviceSurfaceFormatsKHR(gpu_, surface_, &count, nullptr);
    std::vector<VkSurfaceFormatKHR> formats(count);
    vk_.GetPhysicalDeviceSurfaceFormatsKHR(gpu_, surface_, &count, formats.data());
    const auto pick = [&](VkFormat format, VkColorSpaceKHR space) {
        for (const VkSurfaceFormatKHR& f : formats) if (f.format == format && f.colorSpace == space) { surface_format_ = f; return true; }
        return false;
    };
    if (hdr_) {
        if (pick(VK_FORMAT_A2B10G10R10_UNORM_PACK32, VK_COLOR_SPACE_HDR10_ST2084_EXT)) return true;
        if (pick(VK_FORMAT_R16G16B16A16_SFLOAT, VK_COLOR_SPACE_EXTENDED_SRGB_LINEAR_EXT)) return true;
        log::info(Cat::Renderer, "HDR: the display offers no such format");
    }
    // Not an sRGB format: the values of the shader reach the display unchanged.
    for (const VkFormat f : {VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_A8B8G8R8_UNORM_PACK32, VK_FORMAT_A2B10G10R10_UNORM_PACK32})
        if (pick(f, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)) return true;
    return false;
}

void VulkanDevice::destroy_swapchain() {
    for (const Ref<Texture>& i : window_images_) { // the views must go before the images, so not through the garbage list
        auto& t = static_cast<VulkanTexture&>(*i.get());
        for (const VulkanTexture::View& v : t.views) vk_.DestroyImageView(device_, v.view, nullptr);
        t.views.clear();
    }
    window_images_.clear();
    for (VkSemaphore s : rendered_) vk_.DestroySemaphore(device_, s, nullptr);
    rendered_.clear();
    if (swapchain_) vk_.DestroySwapchainKHR(device_, swapchain_, nullptr);
    swapchain_ = VK_NULL_HANDLE;
}

bool VulkanDevice::create_swapchain() {
    const uint64_t size = window_size_;
    VkSurfaceCapabilitiesKHR caps;
    VkResult r = vk_.GetPhysicalDeviceSurfaceCapabilitiesKHR(gpu_, surface_, &caps);
    if (r == VK_ERROR_SURFACE_LOST_KHR) {
        vk_.DeviceWaitIdle(device_);
        destroy_swapchain();
        SDL_Vulkan_DestroySurface(instance_, surface_, nullptr);
        surface_ = VK_NULL_HANDLE;
        if (!create_surface() || !pick_surface_format()) {
            fail("the window surface is gone");
            lost_ = true;
            return false;
        }
        r = vk_.GetPhysicalDeviceSurfaceCapabilitiesKHR(gpu_, surface_, &caps);
    }
    if (!check(r, "vkGetPhysicalDeviceSurfaceCapabilitiesKHR")) return false;
    VkExtent2D extent = caps.currentExtent;
    if (extent.width == UINT32_MAX)                // Wayland: the picture decides the size
        extent = {std::min(uint32_t(size >> 32), caps.maxImageExtent.width), std::min(uint32_t(size), caps.maxImageExtent.height)};
    if (!extent.width || !extent.height) return false; // minimised

    uint32_t count = 0;
    vk_.GetPhysicalDeviceSurfacePresentModesKHR(gpu_, surface_, &count, nullptr);
    std::vector<VkPresentModeKHR> modes(count);
    vk_.GetPhysicalDeviceSurfacePresentModesKHR(gpu_, surface_, &count, modes.data());
    VkPresentModeKHR mode = VK_PRESENT_MODE_FIFO_KHR;
    if (!vsync_)
        for (const VkPresentModeKHR want : {VK_PRESENT_MODE_IMMEDIATE_KHR, VK_PRESENT_MODE_MAILBOX_KHR}) // the last one that exists: without tearing
            if (std::ranges::contains(modes, want)) mode = want;

    uint32_t images = std::max(caps.minImageCount, mode == VK_PRESENT_MODE_MAILBOX_KHR ? 4u : 3u);
    if (caps.maxImageCount) images = std::min(images, caps.maxImageCount);
    vk_.DeviceWaitIdle(device_);
    refresh_completed();
    VkSwapchainCreateInfoKHR info{.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    info.surface = surface_;
    info.minImageCount = images;
    info.imageFormat = surface_format_.format;
    info.imageColorSpace = surface_format_.colorSpace;
    info.imageExtent = extent;
    info.imageArrayLayers = 1;
    info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | (caps.supportedUsageFlags & (VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT));
    info.preTransform = caps.currentTransform;
    info.compositeAlpha = caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR ? VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR : VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
    info.presentMode = mode;
    info.clipped = VK_TRUE;
    info.oldSwapchain = swapchain_;
    VkSwapchainKHR made = VK_NULL_HANDLE;
    r = vk_.CreateSwapchainKHR(device_, &info, nullptr, &made);
    destroy_swapchain();
    if (r == VK_ERROR_NATIVE_WINDOW_IN_USE_KHR || !check(r, "vkCreateSwapchainKHR")) return false;
    swapchain_ = made;
    vk_.GetSwapchainImagesKHR(device_, swapchain_, &count, nullptr);
    std::vector<VkImage> handles(count);
    vk_.GetSwapchainImagesKHR(device_, swapchain_, &count, handles.data());
    for (VkImage handle : handles) {
        Ref<VulkanTexture> t(new VulkanTexture(*this, {.format = window_format(surface_format_.format), .width = extent.width, .height = extent.height, .sampled = false, .target = true}));
        t->image = handle;
        t->format = surface_format_.format;
        t->aspect = VK_IMAGE_ASPECT_COLOR_BIT;
        const VkSemaphoreCreateInfo semaphore{.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        VkSemaphore s = VK_NULL_HANDLE;
        const bool ok = check(vk_.CreateSemaphore(device_, &semaphore, nullptr, &s), "vkCreateSemaphore");
        window_images_.push_back(Ref<Texture>(t.get()));
        rendered_.push_back(s);
        if (!ok) { destroy_swapchain(); return false; }
    }
    if (surface_format_.colorSpace == VK_COLOR_SPACE_HDR10_ST2084_EXT && vk_.SetHdrMetadataEXT) {
        VkHdrMetadataEXT data{.sType = VK_STRUCTURE_TYPE_HDR_METADATA_EXT}; // BT.2020
        data.displayPrimaryRed = {0.708f, 0.292f};
        data.displayPrimaryGreen = {0.170f, 0.797f};
        data.displayPrimaryBlue = {0.131f, 0.046f};
        data.whitePoint = {0.3127f, 0.3290f};
        data.maxLuminance = data.maxContentLightLevel = peak_nits_ > 0 ? peak_nits_ : 1000;
        data.maxFrameAverageLightLevel = 400;
        vk_.SetHdrMetadataEXT(device_, 1, &swapchain_, &data);
    }
    swapchain_size_ = size;
    swapchain_stale_ = false;
    log::debug(Cat::Renderer, "swapchain {}x{}, {} images, format {}, colour space {}, present mode {}", extent.width, extent.height, count, int(surface_format_.format),
               int(surface_format_.colorSpace), int(mode));
    return true;
}

Texture* VulkanDevice::acquire_backbuffer() {
    constexpr uint64_t longest_wait = 100'000'000; // ns; a covered FIFO window may never get an image back
    if (!surface_ || lost_ || !in_frame_) return nullptr;
    if (image_acquired_) return window_images_[image_index_].get();
    if (present_ready_) present();                 // the caller left it out
    if (pass_open_) { log::error(Cat::Renderer, "acquire_backbuffer inside a pass"); return nullptr; }
    for (int attempt = 0; attempt < 3; ++attempt) {
        const uint64_t size = window_size_;
        if (!(size >> 32) || !uint32_t(size)) return nullptr; // minimised
        const bool resized = size != swapchain_size_;
        if (resized) suboptimal_seen_ = false;
        if ((!swapchain_ || swapchain_stale_ || resized) && !create_swapchain()) return nullptr;
        const VkResult r = vk_.AcquireNextImageKHR(device_, swapchain_, longest_wait, acquired_[frame_ % kFramesInFlight], VK_NULL_HANDLE, &image_index_);
        if (r == VK_TIMEOUT || r == VK_NOT_READY) return nullptr;
        if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_ERROR_SURFACE_LOST_KHR) { swapchain_stale_ = true; continue; }
        if (!check(r, "vkAcquireNextImageKHR")) return nullptr;
        auto& t = static_cast<VulkanTexture&>(*window_images_[image_index_].get());
        t.state = {VK_IMAGE_LAYOUT_UNDEFINED, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, 0}; // where submit() waits for the semaphore
        image_acquired_ = wait_for_image_ = true;
        return &t;
    }
    return nullptr;                                // the window changes faster than it can be followed; the next frame tries again
}

void VulkanDevice::present() {
    if (!present_ready_) return;
    present_ready_ = false;
    if (lost_) return;
    VkPresentInfoKHR info{.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    info.waitSemaphoreCount = 1;
    info.pWaitSemaphores = &rendered_[image_index_];
    info.swapchainCount = 1;
    info.pSwapchains = &swapchain_;
    info.pImageIndices = &image_index_;
    const VkResult r = vk_.QueuePresentKHR(queue_, &info);
    if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_ERROR_SURFACE_LOST_KHR) {
        swapchain_stale_ = true;
    } else if (r == VK_SUBOPTIMAL_KHR) {           // some drivers report this forever: rebuild once per size
        swapchain_stale_ |= !suboptimal_seen_;
        suboptimal_seen_ = true;
    } else {
        check(r, "vkQueuePresentKHR");
    }
}

void VulkanDevice::set_vsync(bool on) {
    if (on == vsync_) return;
    vsync_ = on;
    swapchain_stale_ = true;
}
ColorSpace VulkanDevice::color_space() const {
    switch (surface_format_.colorSpace) {
    case VK_COLOR_SPACE_HDR10_ST2084_EXT: return ColorSpace::Hdr10;
    case VK_COLOR_SPACE_EXTENDED_SRGB_LINEAR_EXT: return ColorSpace::ScRgb;
    default: return ColorSpace::Srgb;
    }
}
void VulkanDevice::window_resized(uint32_t width, uint32_t height) { window_size_ = uint64_t(width) << 32 | height; }
} // namespace xmn::gpu
