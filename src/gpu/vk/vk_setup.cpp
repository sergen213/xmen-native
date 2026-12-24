// Instance, choice of the graphics card, device, shutdown.
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <dlfcn.h>
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include "core/log.h"
#include "gpu/vk/vk_device.h"

namespace xmn::gpu {
using log::Cat;

namespace {
std::atomic<uint64_t> validation_count{0};

VKAPI_ATTR VkBool32 VKAPI_CALL on_message(VkDebugUtilsMessageSeverityFlagBitsEXT severity, VkDebugUtilsMessageTypeFlagsEXT type,
                                          const VkDebugUtilsMessengerCallbackDataEXT* data, void*) {
    const char* text = data->pMessage ? data->pMessage : "";
    if (type & (VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT)) ++validation_count;
    if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) log::error(Cat::Renderer, "Vulkan validation: {}", text);
    else log::warn(Cat::Renderer, "Vulkan validation: {}", text);
    return VK_FALSE;
}

bool contains(const std::vector<VkExtensionProperties>& list, std::string_view name) {
    return std::ranges::any_of(list, [&](const VkExtensionProperties& e) { return name == e.extensionName; });
}
// XMN_VK_DISABLE=all or a list of: blend, input, push, borders, bias, rays, warmup. For drivers with defects and for tests.
bool disabled(std::string_view what) {
    const char* v = std::getenv("XMN_VK_DISABLE");
    const std::string list = v ? "," + std::string(v) + "," : "";
    return list == ",all," || list.find("," + std::string(what) + ",") != std::string::npos;
}
std::string lower(std::string s) {
    std::ranges::transform(s, s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}
// Appends a structure to the pNext chain that starts at `head`.
template <class Head, class T> void chain(Head& head, T& next) {
    next.pNext = head.pNext;
    head.pNext = &next;
}
} // namespace

uint64_t vulkan_validation_messages() { return validation_count; }

std::unique_ptr<Device> create_vulkan_device(const DeviceDesc& d, std::string& error) { return VulkanDevice::open(d, error); }

std::unique_ptr<Device> VulkanDevice::open(const DeviceDesc& d, std::string& error) {
    std::unique_ptr<VulkanDevice> device(new VulkanDevice);
    if (!device->start(d, error)) {
        if (error.empty()) error = device->error_;
        return nullptr;
    }
    return device;
}

void VulkanDevice::fail(std::string text) {
    log::error(Cat::Renderer, "Vulkan: {}", text);
    error_ = std::move(text);
}
bool VulkanDevice::check(VkResult r, const char* what) {
    if (r >= 0) return true;
    if (r == VK_ERROR_DEVICE_LOST) {
        if (!lost_) fail(std::format("the graphics device was lost ({})", what));
        lost_ = true;
    } else {
        fail(std::format("{} failed with result {}", what, int(r)));
    }
    return false;
}
void VulkanDevice::name_object(VkObjectType type, uint64_t handle, const char* name) {
    VkDebugUtilsObjectNameInfoEXT info{.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT};
    info.objectType = type;
    info.objectHandle = handle;
    info.pObjectName = name;
    vk_.SetDebugUtilsObjectNameEXT(device_, &info);
}

bool VulkanDevice::start(const DeviceDesc& d, std::string& error) {
    window_ = d.window;
    vsync_ = d.vsync;
    hdr_ = d.hdr;
    if (const char* n = std::getenv("XMN_VK_LOSE_AFTER")) lose_after_ = std::atoll(n);
    if (!make_instance(d, error) || !pick_gpu(d, error) || !make_device(error)) return false;

    VkSemaphoreTypeCreateInfo type{.sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO, .semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE};
    const VkSemaphoreCreateInfo semaphore{.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, .pNext = &type};
    if (!check(vk_.CreateSemaphore(device_, &semaphore, nullptr, &timeline_), "vkCreateSemaphore")) return false;

    if (!d.cache_dir.empty()) cache_dir_ = std::filesystem::path(d.cache_dir) / "vulkan";
    compiler_ = std::make_unique<ShaderCompiler>(cache_dir_, features_.rays);
    std::array<VkDescriptorSetLayoutBinding, kUniforms> blocks{};
    for (uint32_t i = 0; i < kUniforms; ++i)
        blocks[i] = {i, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo layout{.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    layout.bindingCount = kUniforms;
    layout.pBindings = blocks.data();
    if (!check(vk_.CreateDescriptorSetLayout(device_, &layout, nullptr, &uniform_layout_), "vkCreateDescriptorSetLayout")) return false;

    for (FrameTimes& t : frame_times_) {
        VkQueryPoolCreateInfo q{.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, .queryType = VK_QUERY_TYPE_TIMESTAMP, .queryCount = kMaxScopes * 2};
        if (timestamp_mask_ && !check(vk_.CreateQueryPool(device_, &q, nullptr, &t.pool), "vkCreateQueryPool")) return false;
        if (t.pool) vk_.ResetQueryPool(device_, t.pool, 0, kMaxScopes * 2);
    }

    zero_ = make_buffer(uniform_range_ + 256, 0, VMA_MEMORY_USAGE_AUTO, VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT,
                        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, "zeros");
    if (!zero_) return false;
    std::byte* zeros = static_cast<VulkanBuffer&>(*zero_.get()).mapped;
    std::memset(zeros, 0, uniform_range_ + 256);
    const float w = 1;
    std::memcpy(zeros + uniform_range_ + 12, &w, 4); // (0, 0, 0, 1)

    if (window_) {
        for (VkSemaphore& s : acquired_) {
            const VkSemaphoreCreateInfo binary{.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
            if (!check(vk_.CreateSemaphore(device_, &binary, nullptr, &s), "vkCreateSemaphore")) return false;
        }
        int width = 0, height = 0;
        SDL_GetWindowSizeInPixels(window_, &width, &height);
        window_size_ = uint64_t(uint32_t(width)) << 32 | uint32_t(height);
        if (!pick_surface_format()) { error = "the window offers no pixel format that can be used"; return false; }
    }
    open_pipeline_cache();
    if (!disabled("warmup")) begin_warm_up();
    log::info(Cat::Renderer, "Vulkan {} on {} ({}){}{}{}", info_.api_version, info_.name, info_.driver, features_.dynamic_blend && features_.dynamic_input ? "" : ", more pipelines than usual",
              features_.push_descriptors ? "" : ", no push descriptors", features_.rays ? ", ray query" : "");
    return true;
}

// ---- instance ---------------------------------------------------------------------------------------
bool VulkanDevice::make_instance(const DeviceDesc& d, std::string& error) {
    if (void* library = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL))
        vk_.GetInstanceProcAddr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(library, "vkGetInstanceProcAddr"));
    if (!vk_.GetInstanceProcAddr) { error = "Vulkan is not installed (libvulkan.so.1)"; return false; }
    const auto get = [&]<class F>(F& f, const char* name) { f = reinterpret_cast<F>(vk_.GetInstanceProcAddr(nullptr, name)); };
    PFN_vkEnumerateInstanceVersion version;
    PFN_vkEnumerateInstanceExtensionProperties extensions;
    PFN_vkEnumerateInstanceLayerProperties layers;
    PFN_vkCreateInstance create;
    get(version, "vkEnumerateInstanceVersion");
    get(extensions, "vkEnumerateInstanceExtensionProperties");
    get(layers, "vkEnumerateInstanceLayerProperties");
    get(create, "vkCreateInstance");
    uint32_t v = 0;
    if (!version || !extensions || !layers || !create || version(&v) != VK_SUCCESS || v < VK_API_VERSION_1_3) { error = "Vulkan 1.3 is needed"; return false; }

    std::vector<const char*> wanted_layers;
    uint32_t count = 0;
    if (d.validation) {
        layers(&count, nullptr);
        std::vector<VkLayerProperties> list(count);
        layers(&count, list.data());
        for (const VkLayerProperties& l : list)
            if (std::string_view(l.layerName) == "VK_LAYER_KHRONOS_validation") wanted_layers.push_back("VK_LAYER_KHRONOS_validation");
        if (wanted_layers.empty()) log::warn(Cat::Renderer, "the Vulkan validation layer is not installed");
    }
    extensions(nullptr, &count, nullptr);
    std::vector<VkExtensionProperties> have(count);
    extensions(nullptr, &count, have.data());
    std::vector<const char*> wanted;
    if (window_) {
        uint32_t n = 0;
        const char* const* names = SDL_Vulkan_GetInstanceExtensions(&n);
        if (!names) { error = std::format("this display cannot show Vulkan pictures: {}", SDL_GetError()); return false; }
        wanted.assign(names, names + n);
        if (contains(have, VK_EXT_SWAPCHAIN_COLOR_SPACE_EXTENSION_NAME)) wanted.push_back(VK_EXT_SWAPCHAIN_COLOR_SPACE_EXTENSION_NAME);
    }
    features_.debug = contains(have, VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    if (features_.debug) wanted.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);

    VkDebugUtilsMessengerCreateInfoEXT messenger{.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
    messenger.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    messenger.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
    messenger.pfnUserCallback = on_message;
    const VkValidationFeatureEnableEXT enable = VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT;
    VkValidationFeaturesEXT validation{.sType = VK_STRUCTURE_TYPE_VALIDATION_FEATURES_EXT, .enabledValidationFeatureCount = 1, .pEnabledValidationFeatures = &enable};

    VkApplicationInfo app{.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .pApplicationName = "xmen-native", .pEngineName = "xmen-native", .apiVersion = VK_API_VERSION_1_3};
    VkInstanceCreateInfo info{.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app};
    info.enabledLayerCount = uint32_t(wanted_layers.size());
    info.ppEnabledLayerNames = wanted_layers.data();
    info.enabledExtensionCount = uint32_t(wanted.size());
    info.ppEnabledExtensionNames = wanted.data();
    const bool messages = !wanted_layers.empty() && features_.debug;
    if (messages) { chain(info, validation); chain(info, messenger); }
    if (const VkResult r = create(&info, nullptr, &instance_); r != VK_SUCCESS) { error = std::format("no Vulkan driver could be started (result {})", int(r)); return false; }
    if (!vk_.load_instance(instance_)) { error = "the Vulkan driver lacks functions of version 1.3"; return false; }
    if (messages) {
        messenger.pNext = nullptr;
        vk_.CreateDebugUtilsMessengerEXT(instance_, &messenger, nullptr, &messenger_);
    }
    if (window_ && !SDL_Vulkan_CreateSurface(window_, instance_, nullptr, &surface_)) { error = std::format("no Vulkan surface for the window: {}", SDL_GetError()); return false; }
    return true;
}

// ---- graphics card ----------------------------------------------------------------------------------
bool VulkanDevice::pick_gpu(const DeviceDesc& d, std::string& error) {
    uint32_t count = 0;
    vk_.EnumeratePhysicalDevices(instance_, &count, nullptr);
    std::vector<VkPhysicalDevice> gpus(count);
    vk_.EnumeratePhysicalDevices(instance_, &count, gpus.data());
    int best = -1;
    std::string reasons;
    for (VkPhysicalDevice g : gpus) {
        VkPhysicalDeviceVulkan12Properties p12{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_PROPERTIES};
        VkPhysicalDeviceProperties2 p{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
        chain(p, p12);
        vk_.GetPhysicalDeviceProperties2(g, &p);
        const std::string name = p.properties.deviceName;
        const auto refuse = [&](const char* why) { reasons += std::format("; {}: {}", name, why); };
        if (p.properties.apiVersion < VK_API_VERSION_1_3) { refuse("no Vulkan 1.3"); continue; }

        vk_.GetPhysicalDeviceQueueFamilyProperties(g, &count, nullptr);
        std::vector<VkQueueFamilyProperties> families(count);
        vk_.GetPhysicalDeviceQueueFamilyProperties(g, &count, families.data());
        int family = -1;
        for (uint32_t i = 0; i < count && family < 0; ++i) {
            constexpr VkQueueFlags need = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT;
            VkBool32 presents = VK_TRUE;
            if (surface_) vk_.GetPhysicalDeviceSurfaceSupportKHR(g, i, surface_, &presents);
            if ((families[i].queueFlags & need) == need && presents) family = int(i);
        }
        if (family < 0) { refuse("no queue for graphics and this window"); continue; }

        int score = p.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 4 : p.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 3
                  : p.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU ? 2 : 1;
        if (!d.gpu.empty() && lower(name).find(lower(d.gpu)) != std::string::npos) score += 10;
        if (score <= best) continue;
        best = score;
        gpu_ = g;
        queue_family_ = uint32_t(family);
        properties_ = p.properties;
        const uint32_t bits = families[uint32_t(family)].timestampValidBits;
        timestamp_mask_ = bits >= 64 ? ~uint64_t(0) : (uint64_t(1) << bits) - 1;
        info_.name = name;
        info_.driver = std::format("{} {}", p12.driverName, p12.driverInfo);
        info_.software = p.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU;
    }
    if (!gpu_) {
        error = "no graphics card with Vulkan 1.3" + reasons;
        return false;
    }
    const VkPhysicalDeviceLimits& l = properties_.limits;
    const uint32_t v = properties_.apiVersion;
    info_.api = Api::Vulkan;
    info_.api_version = std::format("{}.{}.{}", VK_API_VERSION_MAJOR(v), VK_API_VERSION_MINOR(v), VK_API_VERSION_PATCH(v));
    info_.max_texture_size = l.maxImageDimension2D;
    const VkSampleCountFlags samples = l.framebufferColorSampleCounts & l.framebufferDepthSampleCounts & l.framebufferStencilSampleCounts & l.sampledImageColorSampleCounts;
    for (const uint32_t n : {2u, 4u, 8u}) if (samples & n) info_.max_samples = n;
    VkPhysicalDeviceMemoryProperties memory;
    vk_.GetPhysicalDeviceMemoryProperties(gpu_, &memory);
    for (uint32_t i = 0; i < memory.memoryHeapCount; ++i)
        if (memory.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) info_.video_memory = std::max<uint64_t>(info_.video_memory, memory.memoryHeaps[i].size);
    uniform_range_ = std::min(65536u, l.maxUniformBufferRange);
    return true;
}

// ---- device -----------------------------------------------------------------------------------------
bool VulkanDevice::make_device(std::string& error) {
    uint32_t count = 0;
    vk_.EnumerateDeviceExtensionProperties(gpu_, nullptr, &count, nullptr);
    std::vector<VkExtensionProperties> have(count);
    vk_.EnumerateDeviceExtensionProperties(gpu_, nullptr, &count, have.data());
    std::vector<const char*> wanted;
    const auto want = [&](const char* name) { const bool there = contains(have, name); if (there) wanted.push_back(name); return there; };

    // What there is. A structure of an extension may only be asked for when the extension exists.
    VkPhysicalDeviceVulkan11Features f11{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES};
    VkPhysicalDeviceVulkan12Features f12{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    VkPhysicalDeviceVulkan13Features f13{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    VkPhysicalDeviceExtendedDynamicState3FeaturesEXT blend{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTENDED_DYNAMIC_STATE_3_FEATURES_EXT};
    VkPhysicalDeviceVertexInputDynamicStateFeaturesEXT input{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VERTEX_INPUT_DYNAMIC_STATE_FEATURES_EXT};
    VkPhysicalDeviceCustomBorderColorFeaturesEXT borders{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_CUSTOM_BORDER_COLOR_FEATURES_EXT};
    VkPhysicalDeviceBorderColorSwizzleFeaturesEXT swizzle{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BORDER_COLOR_SWIZZLE_FEATURES_EXT};
    VkPhysicalDeviceDepthBiasControlFeaturesEXT bias{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DEPTH_BIAS_CONTROL_FEATURES_EXT};
    VkPhysicalDeviceAccelerationStructureFeaturesKHR structures{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR};
    VkPhysicalDeviceRayQueryFeaturesKHR query{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR};
    VkPhysicalDeviceFeatures2 f{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    chain(f, f11);
    chain(f, f12);
    chain(f, f13);
    const bool has_blend = contains(have, VK_EXT_EXTENDED_DYNAMIC_STATE_3_EXTENSION_NAME) && !disabled("blend");
    const bool has_input = contains(have, VK_EXT_VERTEX_INPUT_DYNAMIC_STATE_EXTENSION_NAME) && !disabled("input");
    const bool has_borders = contains(have, VK_EXT_CUSTOM_BORDER_COLOR_EXTENSION_NAME) && !disabled("borders");
    const bool has_swizzle = has_borders && contains(have, VK_EXT_BORDER_COLOR_SWIZZLE_EXTENSION_NAME);
    const bool has_bias = contains(have, VK_EXT_DEPTH_BIAS_CONTROL_EXTENSION_NAME) && !disabled("bias");
    const bool has_rays = contains(have, VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME) && contains(have, VK_KHR_RAY_QUERY_EXTENSION_NAME) &&
                          contains(have, VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME) && !disabled("rays");
    if (has_blend) chain(f, blend);
    if (has_input) chain(f, input);
    if (has_borders) chain(f, borders);
    if (has_swizzle) chain(f, swizzle);
    if (has_bias) chain(f, bias);
    if (has_rays) { chain(f, structures); chain(f, query); }
    vk_.GetPhysicalDeviceFeatures2(gpu_, &f);
    if (!f12.timelineSemaphore || !f12.hostQueryReset || !f13.dynamicRendering || !f13.synchronization2 || !f.features.independentBlend) {
        error = info_.name + ": the driver lacks required features of Vulkan 1.3";
        return false;
    }

    features_.dynamic_blend = has_blend && blend.extendedDynamicState3ColorBlendEnable && blend.extendedDynamicState3ColorBlendEquation && blend.extendedDynamicState3ColorWriteMask &&
                              blend.extendedDynamicState3PolygonMode && blend.extendedDynamicState3SampleMask && blend.extendedDynamicState3AlphaToCoverageEnable &&
                              blend.extendedDynamicState3DepthClampEnable;
    features_.dynamic_input = has_input && input.vertexInputDynamicState;
    features_.borders = has_borders && borders.customBorderColors && borders.customBorderColorWithoutFormat;
    features_.bias_float = has_bias && bias.depthBiasControl && bias.floatRepresentation;
    features_.bias_unorm = has_bias && bias.depthBiasControl && bias.leastRepresentableValueForceUnormRepresentation;
    features_.bias_exact = has_bias && bias.depthBiasExact;
    features_.rays = has_rays && structures.accelerationStructure && query.rayQuery && f12.bufferDeviceAddress;
    features_.mirror_once = f12.samplerMirrorClampToEdge;
    features_.storage_formats = f.features.shaderStorageImageExtendedFormats;

    // What we use.
    const VkPhysicalDeviceFeatures all = f.features;
    f.features = {};
    VkPhysicalDeviceFeatures& use = f.features;
    use.independentBlend = VK_TRUE;
    use.robustBufferAccess = all.robustBufferAccess;  // a wrong index from the game must not hang the GPU
    use.depthClamp = all.depthClamp;
    use.depthBiasClamp = all.depthBiasClamp;
    use.fillModeNonSolid = all.fillModeNonSolid;
    use.largePoints = all.largePoints;
    use.samplerAnisotropy = all.samplerAnisotropy;
    use.textureCompressionBC = all.textureCompressionBC;
    use.occlusionQueryPrecise = all.occlusionQueryPrecise;
    use.shaderClipDistance = all.shaderClipDistance;
    use.fragmentStoresAndAtomics = all.fragmentStoresAndAtomics;
    use.vertexPipelineStoresAndAtomics = all.vertexPipelineStoresAndAtomics;
    use.shaderStorageImageExtendedFormats = all.shaderStorageImageExtendedFormats;
    use.shaderStorageImageWriteWithoutFormat = all.shaderStorageImageWriteWithoutFormat;
    use.shaderImageGatherExtended = all.shaderImageGatherExtended;
    use.imageCubeArray = all.imageCubeArray;
    use.sampleRateShading = all.sampleRateShading;
    f11 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES, .pNext = f11.pNext};
    f12 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, .pNext = f12.pNext};
    f12.timelineSemaphore = f12.hostQueryReset = VK_TRUE;
    f12.samplerMirrorClampToEdge = features_.mirror_once;
    f12.bufferDeviceAddress = features_.rays;
    f13 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, .pNext = f13.pNext};
    f13.dynamicRendering = f13.synchronization2 = VK_TRUE;
    f13.maintenance4 = VK_TRUE;                       // required by Vulkan 1.3; lets stages differ in unused outputs
    f.pNext = nullptr;
    chain(f, f11);
    chain(f, f12);
    chain(f, f13);
    if (features_.dynamic_blend) {
        blend = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTENDED_DYNAMIC_STATE_3_FEATURES_EXT};
        blend.extendedDynamicState3ColorBlendEnable = blend.extendedDynamicState3ColorBlendEquation = blend.extendedDynamicState3ColorWriteMask = VK_TRUE;
        blend.extendedDynamicState3PolygonMode = blend.extendedDynamicState3SampleMask = blend.extendedDynamicState3AlphaToCoverageEnable = VK_TRUE;
        blend.extendedDynamicState3DepthClampEnable = VK_TRUE;
        want(VK_EXT_EXTENDED_DYNAMIC_STATE_3_EXTENSION_NAME);
        chain(f, blend);
    }
    if (features_.dynamic_input) { want(VK_EXT_VERTEX_INPUT_DYNAMIC_STATE_EXTENSION_NAME); chain(f, input); }
    if (features_.borders) {
        want(VK_EXT_CUSTOM_BORDER_COLOR_EXTENSION_NAME);
        chain(f, borders);
        if (has_swizzle && swizzle.borderColorSwizzle) { want(VK_EXT_BORDER_COLOR_SWIZZLE_EXTENSION_NAME); chain(f, swizzle); }
    }
    if (features_.bias_float || features_.bias_unorm) { want(VK_EXT_DEPTH_BIAS_CONTROL_EXTENSION_NAME); chain(f, bias); }
    if (features_.rays) {
        structures = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR, .accelerationStructure = VK_TRUE};
        want(VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME);
        want(VK_KHR_RAY_QUERY_EXTENSION_NAME);
        want(VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME);
        chain(f, structures);
        chain(f, query);
    }
    features_.budget = want(VK_EXT_MEMORY_BUDGET_EXTENSION_NAME);
    if (surface_) {
        if (!want(VK_KHR_SWAPCHAIN_EXTENSION_NAME)) { error = info_.name + ": the driver cannot present to a window"; return false; }
        if (hdr_) want(VK_EXT_HDR_METADATA_EXTENSION_NAME);
    }
    // Properties of extensions.
    VkPhysicalDevicePushDescriptorPropertiesKHR push{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PUSH_DESCRIPTOR_PROPERTIES_KHR};
    VkPhysicalDeviceAccelerationStructurePropertiesKHR structure{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_PROPERTIES_KHR};
    VkPhysicalDeviceProperties2 p{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
    const bool pushes = !disabled("push") && want(VK_KHR_PUSH_DESCRIPTOR_EXTENSION_NAME);
    if (pushes) chain(p, push);
    if (features_.rays) chain(p, structure);
    vk_.GetPhysicalDeviceProperties2(gpu_, &p);
    if (pushes) features_.push_descriptors = push.maxPushDescriptors;
    if (features_.rays) scratch_alignment_ = std::max(16u, structure.minAccelerationStructureScratchOffsetAlignment);

    const float priority = 1;
    VkDeviceQueueCreateInfo queue{.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueFamilyIndex = queue_family_, .queueCount = 1, .pQueuePriorities = &priority};
    VkDeviceCreateInfo info{.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .pNext = &f, .queueCreateInfoCount = 1, .pQueueCreateInfos = &queue};
    info.enabledExtensionCount = uint32_t(wanted.size());
    info.ppEnabledExtensionNames = wanted.data();
    if (const VkResult r = vk_.CreateDevice(gpu_, &info, nullptr, &device_); r != VK_SUCCESS) {
        error = std::format("{} could not be opened (result {})", info_.name, int(r));
        return false;
    }
    if (!vk_.load_device(device_)) { error = info_.name + ": the driver lacks functions of Vulkan 1.3"; return false; }
    vk_.GetDeviceQueue(device_, queue_family_, 0, &queue_);
    info_.ray_query = features_.rays;
    info_.max_anisotropy = use.samplerAnisotropy ? uint32_t(properties_.limits.maxSamplerAnisotropy) : 1;

    VmaVulkanFunctions functions{};
    functions.vkGetInstanceProcAddr = vk_.GetInstanceProcAddr;
    functions.vkGetDeviceProcAddr = vk_.GetDeviceProcAddr;
    VmaAllocatorCreateInfo allocator{};
    allocator.flags = (features_.budget ? VMA_ALLOCATOR_CREATE_EXT_MEMORY_BUDGET_BIT : 0) | (features_.rays ? VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT : 0);
    allocator.physicalDevice = gpu_;
    allocator.device = device_;
    allocator.instance = instance_;
    allocator.vulkanApiVersion = VK_API_VERSION_1_3;
    allocator.pVulkanFunctions = &functions;
    if (!check(vmaCreateAllocator(&allocator, &allocator_), "vmaCreateAllocator")) return false;

    VkFormatProperties depth24;
    vk_.GetPhysicalDeviceFormatProperties(gpu_, VK_FORMAT_D24_UNORM_S8_UINT, &depth24);
    constexpr VkFormatFeatureFlags need = VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
    if ((depth24.optimalTilingFeatures & need) == need) depth24_ = VK_FORMAT_D24_UNORM_S8_UINT;
    return true;
}

// ---- end --------------------------------------------------------------------------------------------
VulkanDevice::~VulkanDevice() {
    if (device_) {
        stop_worker();
        if (rendering_ && !lost_) suspend_rendering();
        if (commands_ && !lost_) submit();
        vk_.DeviceWaitIdle(device_);
        if (pipeline_cache_ && !lost_) save_pipeline_cache();
        // Everything goes into the garbage list first, then the list is emptied.
        for (auto& t : textures_) t = {};
        for (auto& i : images_) i = {};
        for (auto* list : {&storages_, &uniforms_}) for (auto& b : *list) b = {};
        for (auto& b : streams_) b = {};
        index_ = {};
        for (auto& t : pass_textures_) t = {};
        program_ = {};
        scene_ = {};
        scratch_ = readback_ = zero_ = {};
        for (auto& t : substitutes_) t = {};
        stream_.clear();
        staging_.clear();
        destroy_swapchain();
        completed_ = next_value_;
        closing_ = true;
        collect_garbage();
        for (const auto& [key, pipeline] : pipelines_) vk_.DestroyPipeline(device_, pipeline, nullptr);
        for (const auto& [key, w] : warm_) if (w.state == Warm::Ready) vk_.DestroyPipeline(device_, w.pipeline, nullptr);
        for (const auto& [hash, s] : shaders_) vk_.DestroyShaderModule(device_, s->module, nullptr);
        for (const auto& l : layouts_) {
            vk_.DestroyPipelineLayout(device_, l->layout, nullptr);
            vk_.DestroyDescriptorSetLayout(device_, l->set, nullptr);
        }
        for (const auto& [desc, s] : samplers_) vk_.DestroySampler(device_, s, nullptr);
        for (VkDescriptorPool p : uniform_pools_) vk_.DestroyDescriptorPool(device_, p, nullptr);
        for (VkQueryPool p : segment_pools_) vk_.DestroyQueryPool(device_, p, nullptr);
        for (const FrameTimes& t : frame_times_) vk_.DestroyQueryPool(device_, t.pool, nullptr);
        if (commands_) commands_in_flight_.push_back(std::move(commands_));
        for (const auto& c : commands_in_flight_) {
            for (VkDescriptorPool p : c->descriptor_pools) vk_.DestroyDescriptorPool(device_, p, nullptr);
            vk_.DestroyCommandPool(device_, c->pool, nullptr);
        }
        for (VkSemaphore s : acquired_) vk_.DestroySemaphore(device_, s, nullptr);
        vk_.DestroySemaphore(device_, timeline_, nullptr);
        vk_.DestroyPipelineCache(device_, pipeline_cache_, nullptr);
        vk_.DestroyDescriptorSetLayout(device_, uniform_layout_, nullptr);
        if (allocator_) vmaDestroyAllocator(allocator_);
        vk_.DestroyDevice(device_, nullptr);
    }
    if (surface_) SDL_Vulkan_DestroySurface(instance_, surface_, nullptr);
    if (messenger_) vk_.DestroyDebugUtilsMessengerEXT(instance_, messenger_, nullptr);
    if (instance_ && vk_.DestroyInstance) vk_.DestroyInstance(instance_, nullptr);
    // The library stays open: drivers leave handlers for the end of threads behind.
}
} // namespace xmn::gpu
