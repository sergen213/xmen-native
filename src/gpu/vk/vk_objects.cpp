// Textures, buffers, samplers, programs, and their end.
#include <algorithm>
#include <cmath>
#include <cstring>
#include "core/log.h"
#include "gpu/vk/vk_device.h"

namespace xmn::gpu {
using log::Cat;

namespace {
VkFormat srgb_format(Format f) {
    switch (f) {
    case Format::RGBA8: return VK_FORMAT_R8G8B8A8_SRGB;
    case Format::BGRA8: return VK_FORMAT_B8G8R8A8_SRGB;
    case Format::BC1: return VK_FORMAT_BC1_RGBA_SRGB_BLOCK;
    case Format::BC2: return VK_FORMAT_BC2_SRGB_BLOCK;
    case Format::BC3: return VK_FORMAT_BC3_SRGB_BLOCK;
    default: return VK_FORMAT_UNDEFINED;
    }
}
VkComponentSwizzle swizzle(Swizzle s, VkComponentSwizzle same) {
    switch (s) {
    case Swizzle::R: return same == VK_COMPONENT_SWIZZLE_R ? VK_COMPONENT_SWIZZLE_IDENTITY : VK_COMPONENT_SWIZZLE_R;
    case Swizzle::G: return same == VK_COMPONENT_SWIZZLE_G ? VK_COMPONENT_SWIZZLE_IDENTITY : VK_COMPONENT_SWIZZLE_G;
    case Swizzle::B: return same == VK_COMPONENT_SWIZZLE_B ? VK_COMPONENT_SWIZZLE_IDENTITY : VK_COMPONENT_SWIZZLE_B;
    case Swizzle::A: return same == VK_COMPONENT_SWIZZLE_A ? VK_COMPONENT_SWIZZLE_IDENTITY : VK_COMPONENT_SWIZZLE_A;
    case Swizzle::Zero: return VK_COMPONENT_SWIZZLE_ZERO;
    case Swizzle::One: return VK_COMPONENT_SWIZZLE_ONE;
    }
    return VK_COMPONENT_SWIZZLE_IDENTITY;
}
} // namespace

VkFormat VulkanDevice::vk_format(Format f) const {
    switch (f) {
    case Format::None: return VK_FORMAT_UNDEFINED;
    case Format::R8: return VK_FORMAT_R8_UNORM;
    case Format::RG8: return VK_FORMAT_R8G8_UNORM;
    case Format::RGBA8: return VK_FORMAT_R8G8B8A8_UNORM;
    case Format::BGRA8: return VK_FORMAT_B8G8R8A8_UNORM;
    case Format::RGB10A2: return VK_FORMAT_A2B10G10R10_UNORM_PACK32;
    case Format::R16: return VK_FORMAT_R16_UNORM;
    case Format::RG16: return VK_FORMAT_R16G16_UNORM;
    case Format::RGBA16: return VK_FORMAT_R16G16B16A16_UNORM;
    case Format::RG8S: return VK_FORMAT_R8G8_SNORM;
    case Format::RGBA8S: return VK_FORMAT_R8G8B8A8_SNORM;
    case Format::RG16S: return VK_FORMAT_R16G16_SNORM;
    case Format::RGBA16S: return VK_FORMAT_R16G16B16A16_SNORM;
    case Format::R16F: return VK_FORMAT_R16_SFLOAT;
    case Format::RG16F: return VK_FORMAT_R16G16_SFLOAT;
    case Format::RGBA16F: return VK_FORMAT_R16G16B16A16_SFLOAT;
    case Format::R32F: return VK_FORMAT_R32_SFLOAT;
    case Format::RG32F: return VK_FORMAT_R32G32_SFLOAT;
    case Format::RGBA32F: return VK_FORMAT_R32G32B32A32_SFLOAT;
    case Format::R11G11B10F: return VK_FORMAT_B10G11R11_UFLOAT_PACK32;
    case Format::R32U: return VK_FORMAT_R32_UINT;
    case Format::RG32U: return VK_FORMAT_R32G32_UINT;
    case Format::BC1: return VK_FORMAT_BC1_RGBA_UNORM_BLOCK;
    case Format::BC2: return VK_FORMAT_BC2_UNORM_BLOCK;
    case Format::BC3: return VK_FORMAT_BC3_UNORM_BLOCK;
    case Format::D16: return VK_FORMAT_D16_UNORM;
    case Format::D24S8: return depth24_;
    case Format::D32F: return VK_FORMAT_D32_SFLOAT;
    case Format::D32FS8: return VK_FORMAT_D32_SFLOAT_S8_UINT;
    }
    return VK_FORMAT_UNDEFINED;
}

// ---- end of objects ---------------------------------------------------------------------------------
void VulkanTexture::dispose() {
    if (unrested) std::erase(device.unrested_, this);
    if (barrier_batch == device.batch_) device.flush_barriers(); // the list names the image
    device.discard(VK_OBJECT_TYPE_IMAGE_VIEW, sampled[0]);
    if (sampled[1] != sampled[0]) device.discard(VK_OBJECT_TYPE_IMAGE_VIEW, sampled[1]);
    for (const View& v : views) device.discard(VK_OBJECT_TYPE_IMAGE_VIEW, v.view);
    if (memory) device.discard(VK_OBJECT_TYPE_IMAGE, image, memory);
    delete this;
}
void VulkanBuffer::dispose() {
    device.discard(VK_OBJECT_TYPE_BUFFER, buffer, memory);
    delete this;
}
void VulkanStructure::dispose() {
    device.discard(VK_OBJECT_TYPE_ACCELERATION_STRUCTURE_KHR, handle);
    delete this;                                   // `memory` follows into the same list
}
void VulkanProgram::dispose() {
    device.discard(VK_OBJECT_TYPE_PIPELINE, compute);
    delete this;
}

void VulkanDevice::collect_garbage() {
    // After a loss nobody knows what the GPU still touches: the destructor waits and cleans up.
    while (!garbage_.empty() && garbage_.front().value <= completed_ && (!lost_ || closing_)) {
        const Garbage g = garbage_.front();
        garbage_.pop_front();
        switch (g.type) {
        case VK_OBJECT_TYPE_IMAGE: vmaDestroyImage(allocator_, reinterpret_cast<VkImage>(g.handle), g.memory); break;
        case VK_OBJECT_TYPE_IMAGE_VIEW: vk_.DestroyImageView(device_, reinterpret_cast<VkImageView>(g.handle), nullptr); break;
        case VK_OBJECT_TYPE_BUFFER: {
            const VkBuffer b = reinterpret_cast<VkBuffer>(g.handle);
            std::erase_if(uniform_sets_, [&](const UniformSet& s) {
                if (!std::ranges::contains(s.buffers, b)) return false;
                vk_.FreeDescriptorSets(device_, s.pool, 1, &s.set);
                if (s.set == current_uniform_set_) current_uniform_set_ = VK_NULL_HANDLE;
                return true;
            });
            vmaDestroyBuffer(allocator_, b, g.memory);
            break;
        }
        case VK_OBJECT_TYPE_ACCELERATION_STRUCTURE_KHR: vk_.DestroyAccelerationStructureKHR(device_, reinterpret_cast<VkAccelerationStructureKHR>(g.handle), nullptr); break;
        case VK_OBJECT_TYPE_PIPELINE: vk_.DestroyPipeline(device_, reinterpret_cast<VkPipeline>(g.handle), nullptr); break;
        default: break;
        }
    }
}

// ---- textures ---------------------------------------------------------------------------------------
Ref<Texture> VulkanDevice::create_texture(const TextureDesc& wanted) {
    TextureDesc d = wanted;
    // The nearest count that all targets can have (lavapipe has 4 and 8, but not 2); desc() tells the real one.
    d.samples = std::min(d.samples, info_.max_samples);
    while (d.samples > 1 && d.samples < info_.max_samples && !(sample_counts_ & d.samples)) d.samples *= 2;
    if (wanted.samples > 1) log::debug(Cat::Renderer, "target {}x{} format {}: {} samples wanted, {} used", d.width, d.height, int(d.format), wanted.samples, d.samples);
    const VkFormat format = vk_format(d.format);
    const auto refuse = [&](std::string_view why) {
        fail(std::format("texture \"{}\" {}x{}x{}, {} levels, {} samples, format {}: {}", d.name ? d.name : "", d.width, d.height, d.depth, d.levels, d.samples, int(d.format), why));
        return Ref<Texture>();
    };
    if (!format || !d.width || !d.height || !d.depth || !d.levels || !d.samples) return refuse("incomplete description");
    const bool depth = is_depth(d.format), volume = d.kind == TextureKind::Tex3D;
    const uint32_t layers = d.kind == TextureKind::Cube ? 6 : d.kind == TextureKind::Tex2DArray ? d.depth : 1;

    VkImageCreateInfo info{.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    info.imageType = volume ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D;
    info.format = format;
    info.extent = {d.width, d.height, volume ? d.depth : 1};
    info.mipLevels = d.levels;
    info.arrayLayers = layers;
    info.samples = VkSampleCountFlagBits(d.samples);
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (d.sampled) info.usage |= VK_IMAGE_USAGE_SAMPLED_BIT;
    if (d.storage) info.usage |= VK_IMAGE_USAGE_STORAGE_BIT;
    if (d.target) info.usage |= depth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    if (d.kind == TextureKind::Cube) info.flags |= VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;
    if (volume && d.target) info.flags |= VK_IMAGE_CREATE_2D_ARRAY_COMPATIBLE_BIT;
    const VkFormat srgb = d.sampled ? srgb_format(d.format) : VK_FORMAT_UNDEFINED;
    const std::array formats{format, srgb};
    const VkImageFormatListCreateInfo list{.sType = VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO, .viewFormatCount = 2, .pViewFormats = formats.data()};
    if (srgb) {                                    // named, so that the driver can keep its compression
        info.flags |= VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT | (d.storage ? VK_IMAGE_CREATE_EXTENDED_USAGE_BIT : 0);
        info.pNext = &list;
    }
    VkPhysicalDeviceImageFormatInfo2 question{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_FORMAT_INFO_2, .pNext = info.pNext, .format = format, .type = info.imageType,
                                              .tiling = info.tiling, .usage = info.usage, .flags = info.flags};
    VkImageFormatProperties2 limits{.sType = VK_STRUCTURE_TYPE_IMAGE_FORMAT_PROPERTIES_2};
    if (vk_.GetPhysicalDeviceImageFormatProperties2(gpu_, &question, &limits) != VK_SUCCESS) return refuse("the driver does not support this format for this use");
    const VkImageFormatProperties& l = limits.imageFormatProperties;
    if (info.extent.width > l.maxExtent.width || info.extent.height > l.maxExtent.height || info.extent.depth > l.maxExtent.depth || layers > l.maxArrayLayers || d.levels > l.maxMipLevels ||
        !(l.sampleCounts & d.samples) || uint32_t(std::bit_width(std::max({d.width, d.height, volume ? d.depth : 1}))) < d.levels)
        return refuse("larger than the driver supports");

    Ref<VulkanTexture> t(new VulkanTexture(*this, d));
    VmaAllocationCreateInfo memory{};
    memory.usage = VMA_MEMORY_USAGE_AUTO;
    memory.priority = d.target ? 1.f : 0.5f;
    if (d.target && uint64_t(d.width) * d.height >= 1u << 20) memory.flags = VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT;
    if (!check(vmaCreateImage(allocator_, &info, &memory, &t->image, &t->memory, nullptr), "vmaCreateImage")) return refuse(error_);
    set_name(VK_OBJECT_TYPE_IMAGE, t->image, d.name);
    t->format = format;
    t->layers = layers;
    t->aspect = !depth ? VK_IMAGE_ASPECT_COLOR_BIT : VK_IMAGE_ASPECT_DEPTH_BIT | (has_stencil(d.format) ? VK_IMAGE_ASPECT_STENCIL_BIT : 0);
    t->kind.dim = d.samples > 1 ? SampledDim::Tex2DMS : d.kind == TextureKind::Cube ? SampledDim::Cube : volume ? SampledDim::Tex3D
                : d.kind == TextureKind::Tex2DArray ? SampledDim::Tex2DArray : SampledDim::Tex2D;
    t->kind.type = depth ? SampledType::Shadow : d.format == Format::R32U || d.format == Format::RG32U ? SampledType::Uint : SampledType::Float;
    if (d.sampled) {
        VkFormatProperties p;
        vk_.GetPhysicalDeviceFormatProperties(gpu_, format, &p);
        t->linear = p.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
        const VkImageViewType type = d.kind == TextureKind::Cube ? VK_IMAGE_VIEW_TYPE_CUBE : volume ? VK_IMAGE_VIEW_TYPE_3D
                                   : d.kind == TextureKind::Tex2DArray ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D;
        const VkComponentMapping map{swizzle(d.swizzle[0], VK_COMPONENT_SWIZZLE_R), swizzle(d.swizzle[1], VK_COMPONENT_SWIZZLE_G),
                                     swizzle(d.swizzle[2], VK_COMPONENT_SWIZZLE_B), swizzle(d.swizzle[3], VK_COMPONENT_SWIZZLE_A)};
        const VkImageAspectFlags aspect = depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
        t->sampled[0] = make_view(*t.get(), type, format, aspect, 0, d.levels, 0, layers, &map, VK_IMAGE_USAGE_SAMPLED_BIT);
        t->sampled[1] = srgb ? make_view(*t.get(), type, srgb, aspect, 0, d.levels, 0, layers, &map, VK_IMAGE_USAGE_SAMPLED_BIT) : t->sampled[0];
        if (!t->sampled[0] || !t->sampled[1]) return refuse(error_);
        t->unrested = true;
        unrested_.push_back(t.get());
    }
    return Ref<Texture>(t.get());
}

VkImageView VulkanDevice::make_view(const VulkanTexture& t, VkImageViewType type, VkFormat format, VkImageAspectFlags aspect, uint32_t level, uint32_t levels, uint32_t layer,
                                    uint32_t layers, const VkComponentMapping* map, VkImageUsageFlags usage) {
    const VkImageViewUsageCreateInfo use{.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_USAGE_CREATE_INFO, .usage = usage};
    VkImageViewCreateInfo info{.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .pNext = &use, .image = t.image, .viewType = type, .format = format};
    if (map) info.components = *map;
    info.subresourceRange = {aspect, level, levels, layer, layers};
    VkImageView view = VK_NULL_HANDLE;
    check(vk_.CreateImageView(device_, &info, nullptr, &view), "vkCreateImageView");
    return view;
}

VkImageView VulkanDevice::level_view(VulkanTexture& t, uint32_t level, uint32_t layer, bool storage) {
    for (const VulkanTexture::View& v : t.views)
        if (v.level == level && v.layer == layer && v.storage == storage) return v.view;
    VkImageView view;
    if (storage) {                                 // all layers, as OpenGL binds images
        const TextureKind k = t.desc().kind;
        const VkImageViewType type = k == TextureKind::Tex3D ? VK_IMAGE_VIEW_TYPE_3D : k == TextureKind::Cube ? VK_IMAGE_VIEW_TYPE_CUBE
                                   : k == TextureKind::Tex2DArray ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D;
        view = make_view(t, type, t.format, t.aspect, level, 1, 0, t.layers, nullptr, VK_IMAGE_USAGE_STORAGE_BIT);
    } else {
        view = make_view(t, VK_IMAGE_VIEW_TYPE_2D, t.format, t.aspect, level, 1, layer, 1, nullptr,
                         is_depth(t.desc().format) ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
    }
    t.views.push_back({uint8_t(level), uint16_t(layer), storage, view});
    return view;
}

VulkanTexture* VulkanDevice::substitute(SampledKind k) {
    Ref<Texture>& r = substitutes_[size_t(k.dim) * size_t(SampledType::Count) + size_t(k.type)];
    if (!r) {
        TextureDesc d{.name = "opaque black"};
        d.kind = k.dim == SampledDim::Cube ? TextureKind::Cube : k.dim == SampledDim::Tex3D ? TextureKind::Tex3D : k.dim == SampledDim::Tex2DArray ? TextureKind::Tex2DArray : TextureKind::Tex2D;
        d.format = k.type == SampledType::Shadow ? Format::D16 : k.type == SampledType::Uint ? Format::R32U : Format::RGBA8;
        d.samples = k.dim == SampledDim::Tex2DMS ? std::min(4u, info_.max_samples) : 1;
        d.target = d.samples > 1 || k.type == SampledType::Shadow;
        r = create_texture(d);
        if (!r) return nullptr;
        clear_texture(r.get(), k.type == SampledType::Float ? std::array<float, 4>{0, 0, 0, 1} : std::array<float, 4>{});
    }
    return static_cast<VulkanTexture*>(r.get());
}

// ---- buffers ----------------------------------------------------------------------------------------
Ref<Buffer> VulkanDevice::make_buffer(uint64_t size, VkBufferUsageFlags extra, VmaMemoryUsage usage, VmaAllocationCreateFlags flags, VkMemoryPropertyFlags preferred, const char* name) {
    VkBufferCreateInfo info{.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = size};
    info.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
                 VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | extra;
    if (features_.rays)
        info.usage |= VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
                      (extra & VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR ? 0 : VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR);
    VmaAllocationCreateInfo memory{};
    memory.usage = usage;
    memory.flags = flags;
    memory.preferredFlags = preferred;
    if (flags & VMA_ALLOCATION_CREATE_MAPPED_BIT) memory.requiredFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    Ref<VulkanBuffer> b(new VulkanBuffer(*this, {.size = size, .name = name}));
    VmaAllocationInfo where{};
    if (!check(vmaCreateBuffer(allocator_, &info, &memory, &b->buffer, &b->memory, &where), "vmaCreateBuffer")) return {};
    b->mapped = static_cast<std::byte*>(where.pMappedData);
    set_name(VK_OBJECT_TYPE_BUFFER, b->buffer, name);
    if (features_.rays) {
        const VkBufferDeviceAddressInfo a{.sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO, .buffer = b->buffer};
        b->address = vk_.GetBufferDeviceAddress(device_, &a);
    }
    return Ref<Buffer>(b.get());
}

Ref<Buffer> VulkanDevice::create_buffer(const BufferDesc& d) {
    if (!d.size) { fail("buffer without a size"); return {}; }
    // The descriptor of a uniform block always covers uniform_range_ bytes behind the dynamic offset.
    const uint64_t size = (d.size + 3) / 4 * 4 + (d.uniform ? uniform_range_ : 0);
    Ref<Buffer> b = make_buffer(size, 0, VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE, 0, 0, d.name);
    if (b) static_cast<VulkanBuffer*>(b.get())->describe(d);
    return b;
}

std::byte* UploadRing::allocate(uint64_t size, Slice& out) {
    constexpr uint64_t kChunk = 8 << 20, kAlignment = 256;
    if (!chunks_.empty()) {
        Chunk& last = chunks_.back();
        const uint64_t at = (last.used + kAlignment - 1) / kAlignment * kAlignment;
        if (at + size > last.buffer->desc().size) {
            // Take the oldest chunk again if the GPU has finished with it. Slices of this frame stay valid even after a flush.
            Chunk& first = chunks_.front();
            if (chunks_.size() > 1 && first.frame != device_.frame_ && first.value <= device_.completed_ && first.buffer->desc().size >= size) {
                Chunk again = std::move(first);
                chunks_.pop_front();
                again.used = 0;
                chunks_.push_back(std::move(again));
            } else {
                chunks_.push_back({});
            }
        }
    } else {
        chunks_.push_back({});
    }
    Chunk& c = chunks_.back();
    if (!c.buffer) {
        const uint64_t capacity = std::max(size, kChunk);
        c.buffer = device_.make_buffer(capacity + device_.uniform_range_, 0, VMA_MEMORY_USAGE_AUTO, VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT,
                                       device_local_ ? VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT : 0, "upload");
        if (!c.buffer) { chunks_.pop_back(); return nullptr; }
        static_cast<VulkanBuffer*>(c.buffer.get())->describe({.size = capacity});
    }
    const uint64_t at = (c.used + kAlignment - 1) / kAlignment * kAlignment;
    c.used = at + size;
    c.frame = device_.frame_;
    out = {c.buffer.get(), at, size};
    return static_cast<VulkanBuffer*>(c.buffer.get())->mapped + at;
}
void UploadRing::end_frame() {
    for (Chunk& c : chunks_)
        if (c.frame == device_.frame_) c.value = device_.submitted_;
    // What the GPU finished long ago belongs to a peak, for example the loading of a level.
    while (chunks_.size() > 1 && chunks_.front().value + 120 < device_.completed_) chunks_.pop_front();
}

Slice VulkanDevice::upload(std::span<const std::byte> data) {
    Slice s;
    if (std::byte* to = stream_.allocate(std::max<uint64_t>(data.size(), 1), s)) std::memcpy(to, data.data(), data.size());
    s.size = data.size();
    statistics_.uploaded_bytes += data.size();
    return s;
}

// ---- samplers ---------------------------------------------------------------------------------------
size_t VulkanDevice::SamplerHasher::operator()(const std::array<uint32_t, 5>& k) const {
    uint64_t h = 0;
    for (const uint32_t v : k) h = (h ^ v) * 0x9e3779b97f4a7c15, h ^= h >> 32;
    return h;
}

VkSampler VulkanDevice::sampler(SamplerDesc d, bool shadow, bool linear) {
    // Only what makes a difference goes into the key.
    d.compare = shadow;                            // as the shader declares it; anything else is undefined
    if (!shadow) d.compare_op = Compare::Always;
    if (!linear) { d.min = d.mag = Filter::Nearest; if (d.mip == MipFilter::Linear) d.mip = MipFilter::Nearest; }
    if (!features_.mirror_once)
        for (Address* a : {&d.u, &d.v, &d.w}) if (*a == Address::MirrorOnce) *a = Address::Mirror;
    if (d.min == Filter::Nearest) d.anisotropy = 1;
    if (d.u != Address::Border && d.v != Address::Border && d.w != Address::Border) d.border_argb = 0;
    const std::array<uint32_t, 5> key{uint32_t(d.min) | uint32_t(d.mag) << 1 | uint32_t(d.mip) << 2 | uint32_t(d.u) << 4 | uint32_t(d.v) << 7 | uint32_t(d.w) << 10 | uint32_t(d.compare) << 13 |
                                          uint32_t(d.compare_op) << 14,
                                      uint32_t(d.anisotropy) | uint32_t(d.max_level) << 8, std::bit_cast<uint32_t>(d.lod_bias), d.border_argb, 0};
    if (const auto i = samplers_.find(key); i != samplers_.end()) return i->second;

    const auto address = [](Address a) {
        switch (a) {
        case Address::Wrap: return VK_SAMPLER_ADDRESS_MODE_REPEAT;
        case Address::Mirror: return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
        case Address::Clamp: return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        case Address::Border: return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
        case Address::MirrorOnce: return VK_SAMPLER_ADDRESS_MODE_MIRROR_CLAMP_TO_EDGE;
        }
        return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    };
    const auto filter = [](Filter f) { return f == Filter::Linear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST; };
    VkSamplerCreateInfo info{.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    info.minFilter = filter(d.min);
    info.magFilter = filter(d.mag);
    info.mipmapMode = d.mip == MipFilter::Linear ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
    info.addressModeU = address(d.u);
    info.addressModeV = address(d.v);
    info.addressModeW = address(d.w);
    const float limit = properties_.limits.maxSamplerLodBias;
    info.mipLodBias = std::isfinite(d.lod_bias) ? std::clamp(d.lod_bias, -limit, limit) : 0;
    info.minLod = d.max_level;
    // Without levels: a quarter keeps the first level and still lets the hardware tell minification from magnification.
    info.maxLod = d.mip == MipFilter::None ? d.max_level + 0.25f : VK_LOD_CLAMP_NONE;
    info.anisotropyEnable = d.anisotropy > 1 && info_.max_anisotropy > 1;
    info.maxAnisotropy = float(std::min<uint32_t>(d.anisotropy, info_.max_anisotropy));
    info.compareEnable = d.compare;
    info.compareOp = VkCompareOp(d.compare_op);
    VkSamplerCustomBorderColorCreateInfoEXT custom{.sType = VK_STRUCTURE_TYPE_SAMPLER_CUSTOM_BORDER_COLOR_CREATE_INFO_EXT};
    if (d.border_argb == 0) {
        info.borderColor = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
    } else if (d.border_argb == 0xff000000 || d.border_argb == 0xffffffff || !features_.borders) {
        const uint32_t r = d.border_argb >> 16 & 255, g = d.border_argb >> 8 & 255, b = d.border_argb & 255;
        info.borderColor = d.border_argb >> 24 < 128 ? VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK : r + g + b >= 383 ? VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE : VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK;
    } else {
        info.borderColor = VK_BORDER_COLOR_FLOAT_CUSTOM_EXT;
        for (int i = 0; i < 4; ++i) custom.customBorderColor.float32[i] = float(d.border_argb >> (i == 3 ? 24 : 16 - i * 8) & 255) / 255;
        info.pNext = &custom;
    }
    VkSampler s = VK_NULL_HANDLE;
    check(vk_.CreateSampler(device_, &info, nullptr, &s), "vkCreateSampler");
    return samplers_[key] = s;
}

// ---- programs ---------------------------------------------------------------------------------------
VkShaderModule VulkanDevice::make_module(const std::vector<uint32_t>& code) {
    const VkShaderModuleCreateInfo info{.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = code.size() * 4, .pCode = code.data()};
    VkShaderModule m = VK_NULL_HANDLE;
    return vk_.CreateShaderModule(device_, &info, nullptr, &m) == VK_SUCCESS ? m : VK_NULL_HANDLE;
}

const ShaderModule* VulkanDevice::shader(Stage stage, std::string_view source, const char* name) {
    const Hash128 hash = compiler_->key(stage, source);
    if (const auto i = shaders_.find(hash); i != shaders_.end()) return i->second.get();
    std::string error;
    const std::vector<uint32_t> code = compiler_->compile(stage, source, name, error);
    auto s = std::make_unique<ShaderModule>();
    s->hash = hash;
    if (code.empty() || !reflect(code, s->info, error)) { fail(std::format("shader \"{}\": {}", name ? name : "", error)); return nullptr; }
    s->module = make_module(code);
    if (!s->module) { fail(std::format("shader \"{}\" was refused by the driver", name ? name : "")); return nullptr; }
    set_name(VK_OBJECT_TYPE_SHADER_MODULE, s->module, name);
    return (shaders_[hash] = std::move(s)).get();
}

void VulkanDevice::prepare_program(const ProgramDesc& d) {
    std::string error;                             // create_program reports it
    compiler_->compile(Stage::Vertex, d.vertex, d.name, error);
    if (!d.fragment.empty()) compiler_->compile(Stage::Fragment, d.fragment, d.name, error);
}

Ref<Program> VulkanDevice::create_program(const ProgramDesc& d) {
    const ShaderModule* vertex = shader(Stage::Vertex, d.vertex, d.name);
    const ShaderModule* fragment = d.fragment.empty() ? nullptr : shader(Stage::Fragment, d.fragment, d.name);
    if (!vertex || (!fragment && !d.fragment.empty())) return {};
    Ref<VulkanProgram> p(new VulkanProgram(*this));
    p->vertex = vertex;
    p->fragment = fragment;
    p->info = vertex->info;
    p->info.outputs = 0;
    if (fragment) {
        const Reflection& f = fragment->info;
        const uint64_t both = p->info.used & f.used & kTextureBits;
        for (uint32_t i = 0; i < kTextures; ++i) {
            const uint64_t bit = uint64_t(1) << i;
            if (both & bit && p->info.textures[i] != f.textures[i]) { fail(std::format("program \"{}\": the stages declare texture {} differently", d.name ? d.name : "", i)); return {}; }
            if (f.used & bit) p->info.textures[i] = f.textures[i];
        }
        p->info.used |= f.used;
        p->info.written |= f.written;
        p->info.uniforms |= f.uniforms;
        p->info.outputs = f.outputs;
    }
    p->layout = layout_for(p->info.used, true);
    if (!p->layout) return {};
    p->serial = next_serial_++;
    ++statistics_.programs_created;
    return Ref<Program>(p.get());
}

Ref<Program> VulkanDevice::create_compute(const ComputeDesc& d) {
    const ShaderModule* s = shader(Stage::Compute, d.source, d.name);
    if (!s) return {};
    Ref<VulkanProgram> p(new VulkanProgram(*this));
    p->info = s->info;
    p->layout = layout_for(s->info.used, false);
    if (!p->layout) return {};
    VkComputePipelineCreateInfo info{.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    info.stage = {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_COMPUTE_BIT, .module = s->module, .pName = "main"};
    info.layout = p->layout->layout;
    if (!check(vk_.CreateComputePipelines(device_, pipeline_cache_, 1, &info, nullptr, &p->compute), "vkCreateComputePipelines")) return {};
    set_name(VK_OBJECT_TYPE_PIPELINE, p->compute, d.name);
    p->serial = next_serial_++;
    ++statistics_.programs_created;
    return Ref<Program>(p.get());
}
} // namespace xmn::gpu
