#pragma once
// The functions of Vulkan that we use, fetched at run time, so that the program also starts without a Vulkan loader.
#ifndef VK_NO_PROTOTYPES
#define VK_NO_PROTOTYPES
#endif
#include <vulkan/vulkan.h>
#define VMA_STATIC_VULKAN_FUNCTIONS 0
#define VMA_DYNAMIC_VULKAN_FUNCTIONS 1
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#endif
#include <vk_mem_alloc.h>
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

namespace xmn::gpu {
#define XMN_VK_INSTANCE(X) \
    X(DestroyInstance) X(EnumeratePhysicalDevices) X(GetPhysicalDeviceProperties2) X(GetPhysicalDeviceFeatures2) \
    X(GetPhysicalDeviceQueueFamilyProperties) X(GetPhysicalDeviceFormatProperties) X(GetPhysicalDeviceImageFormatProperties2) \
    X(GetPhysicalDeviceMemoryProperties) X(EnumerateDeviceExtensionProperties) X(CreateDevice) X(GetDeviceProcAddr)
#define XMN_VK_INSTANCE_OPTIONAL(X) \
    X(CreateDebugUtilsMessengerEXT) X(DestroyDebugUtilsMessengerEXT) X(DestroySurfaceKHR) X(GetPhysicalDeviceSurfaceSupportKHR) \
    X(GetPhysicalDeviceSurfaceFormatsKHR) X(GetPhysicalDeviceSurfacePresentModesKHR) X(GetPhysicalDeviceSurfaceCapabilitiesKHR)
#define XMN_VK_DEVICE(X) \
    X(DestroyDevice) X(DeviceWaitIdle) X(GetDeviceQueue) X(QueueSubmit2) X(CreateCommandPool) X(DestroyCommandPool) \
    X(ResetCommandPool) X(AllocateCommandBuffers) X(BeginCommandBuffer) X(EndCommandBuffer) X(CreateSemaphore) X(DestroySemaphore) \
    X(WaitSemaphores) X(GetSemaphoreCounterValue) X(CreateQueryPool) X(DestroyQueryPool) X(ResetQueryPool) X(GetQueryPoolResults) \
    X(CmdBeginQuery) X(CmdEndQuery) X(CmdWriteTimestamp2) X(CreateImageView) X(DestroyImageView) X(CreateSampler) X(DestroySampler) \
    X(CreateShaderModule) X(DestroyShaderModule) X(CreateDescriptorSetLayout) X(DestroyDescriptorSetLayout) X(CreateDescriptorPool) \
    X(DestroyDescriptorPool) X(ResetDescriptorPool) X(AllocateDescriptorSets) X(FreeDescriptorSets) X(UpdateDescriptorSets) \
    X(CreatePipelineLayout) X(DestroyPipelineLayout) X(CreatePipelineCache) X(DestroyPipelineCache) X(GetPipelineCacheData) \
    X(CreateGraphicsPipelines) X(CreateComputePipelines) X(DestroyPipeline) X(CmdBeginRendering) X(CmdEndRendering) \
    X(CmdPipelineBarrier2) X(CmdCopyBufferToImage) X(CmdCopyImageToBuffer) X(CmdCopyImage) X(CmdCopyBuffer) X(CmdBlitImage) \
    X(CmdResolveImage) X(CmdClearColorImage) X(CmdClearDepthStencilImage) X(CmdClearAttachments) X(CmdBindPipeline) \
    X(CmdBindDescriptorSets) X(CmdBindVertexBuffers2) X(CmdBindIndexBuffer) X(CmdSetViewport) X(CmdSetScissor) \
    X(CmdSetBlendConstants) X(CmdSetDepthBias) X(CmdSetDepthBiasEnable) X(CmdSetStencilReference) X(CmdSetStencilCompareMask) \
    X(CmdSetStencilWriteMask) X(CmdSetStencilOp) X(CmdSetStencilTestEnable) X(CmdSetCullMode) X(CmdSetPrimitiveTopology) \
    X(CmdSetDepthTestEnable) X(CmdSetDepthWriteEnable) X(CmdSetDepthCompareOp) X(CmdDraw) X(CmdDrawIndexed) X(CmdDispatch) \
    X(GetBufferDeviceAddress)
// Functions of extensions; null when the extension is not enabled.
#define XMN_VK_DEVICE_OPTIONAL(X) \
    X(CreateSwapchainKHR) X(DestroySwapchainKHR) X(GetSwapchainImagesKHR) X(AcquireNextImageKHR) X(QueuePresentKHR) \
    X(SetHdrMetadataEXT) X(CmdPushDescriptorSetKHR) X(CmdSetVertexInputEXT) X(CmdSetDepthBias2EXT) \
    X(CmdSetPolygonModeEXT) X(CmdSetSampleMaskEXT) X(CmdSetAlphaToCoverageEnableEXT) X(CmdSetDepthClampEnableEXT) \
    X(CmdSetColorBlendEnableEXT) X(CmdSetColorBlendEquationEXT) X(CmdSetColorWriteMaskEXT) \
    X(CreateAccelerationStructureKHR) X(DestroyAccelerationStructureKHR) X(GetAccelerationStructureBuildSizesKHR) \
    X(GetAccelerationStructureDeviceAddressKHR) X(CmdBuildAccelerationStructuresKHR) \
    X(SetDebugUtilsObjectNameEXT) X(CmdBeginDebugUtilsLabelEXT) X(CmdEndDebugUtilsLabelEXT)

struct VulkanApi {
    PFN_vkGetInstanceProcAddr GetInstanceProcAddr = nullptr;
#define X(n) PFN_vk##n n = nullptr;
    XMN_VK_INSTANCE(X) XMN_VK_INSTANCE_OPTIONAL(X) XMN_VK_DEVICE(X) XMN_VK_DEVICE_OPTIONAL(X)
#undef X
    bool load_instance(VkInstance instance) {
        bool ok = true;
#define X(n) n = reinterpret_cast<PFN_vk##n>(GetInstanceProcAddr(instance, "vk" #n));
        XMN_VK_INSTANCE(X) XMN_VK_INSTANCE_OPTIONAL(X)
#undef X
#define X(n) ok = n && ok;
        XMN_VK_INSTANCE(X)
#undef X
        return ok;
    }
    bool load_device(VkDevice device) {
        bool ok = true;
#define X(n) n = reinterpret_cast<PFN_vk##n>(GetDeviceProcAddr(device, "vk" #n));
        XMN_VK_DEVICE(X) XMN_VK_DEVICE_OPTIONAL(X)
#undef X
#define X(n) ok = n && ok;
        XMN_VK_DEVICE(X)
#undef X
        return ok;
    }
};
} // namespace xmn::gpu
