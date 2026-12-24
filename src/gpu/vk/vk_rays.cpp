// Acceleration structures for GL_EXT_ray_query in compute shaders.
#include <algorithm>
#include <cstring>
#include "core/log.h"
#include "gpu/vk/vk_device.h"

namespace xmn::gpu {
using log::Cat;

namespace {
VkDeviceAddress address_of(const Slice& s) { return static_cast<const VulkanBuffer*>(s.buffer)->address + s.offset; }
} // namespace

Ref<VulkanStructure> VulkanDevice::build_structure(VkAccelerationStructureTypeKHR type, VkBuildAccelerationStructureFlagsKHR flags, std::span<const VkAccelerationStructureGeometryKHR> geometry,
                                                   std::span<const VkAccelerationStructureBuildRangeInfoKHR> ranges) {
    VkAccelerationStructureBuildGeometryInfoKHR build{.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR};
    build.type = type;
    build.flags = flags;
    build.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
    build.geometryCount = uint32_t(geometry.size());
    build.pGeometries = geometry.data();
    std::vector<uint32_t> counts;
    for (const auto& r : ranges) counts.push_back(r.primitiveCount);
    VkAccelerationStructureBuildSizesInfoKHR sizes{.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
    vk_.GetAccelerationStructureBuildSizesKHR(device_, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &build, counts.data(), &sizes);

    // One scratch buffer for all builds; the barriers below let them follow each other.
    const uint64_t scratch = sizes.buildScratchSize + scratch_alignment_;
    if (!scratch_ || scratch_->desc().size < scratch) scratch_ = make_buffer(std::max<uint64_t>(scratch * 3 / 2, 1 << 20), 0, VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE, 0, 0, "acceleration structure scratch");
    Ref<VulkanStructure> made(new VulkanStructure(*this));
    made->memory = make_buffer(sizes.accelerationStructureSize, VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR, VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE, 0, 0, "acceleration structure");
    if (!scratch_ || !made->memory) return {};
    VkAccelerationStructureCreateInfoKHR info{.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR};
    info.buffer = static_cast<VulkanBuffer*>(made->memory.get())->buffer;
    info.size = sizes.accelerationStructureSize;
    info.type = type;
    if (!check(vk_.CreateAccelerationStructureKHR(device_, &info, nullptr, &made->handle), "vkCreateAccelerationStructureKHR")) return {};
    VkAccelerationStructureDeviceAddressInfoKHR where{.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR, .accelerationStructure = made->handle};
    made->address = vk_.GetAccelerationStructureDeviceAddressKHR(device_, &where);

    build.dstAccelerationStructure = made->handle;
    build.scratchData.deviceAddress = (static_cast<VulkanBuffer*>(scratch_.get())->address + scratch_alignment_ - 1) / scratch_alignment_ * scratch_alignment_;
    outside();
    if (written_stages_) memory_barrier();         // vertices, the scratch buffer, structures this one refers to
    flush_barriers();
    const VkAccelerationStructureBuildRangeInfoKHR* list = ranges.data();
    vk_.CmdBuildAccelerationStructuresKHR(cmd(), 1, &build, &list);
    wrote(*static_cast<VulkanBuffer*>(made->memory.get()), VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR, VK_ACCESS_2_ACCELERATION_STRUCTURE_WRITE_BIT_KHR);
    return made;
}

Ref<AccelerationStructure> VulkanDevice::build_geometry(std::span<const RayGeometry> parts, bool fast_build) {
    if (lost_) return {};
    std::vector<VkAccelerationStructureGeometryKHR> geometry;
    std::vector<VkAccelerationStructureBuildRangeInfoKHR> ranges;
    for (const RayGeometry& p : parts) {
        const uint32_t corners = p.indices.buffer ? p.index_count : p.vertex_count;
        if (!p.vertices.buffer || p.vertex_count < 3 || corners < 3) continue;
        VkAccelerationStructureGeometryKHR g{.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
        g.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
        g.flags = p.opaque ? VK_GEOMETRY_OPAQUE_BIT_KHR : 0;
        auto& t = g.geometry.triangles;
        t.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
        t.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
        t.vertexData.deviceAddress = address_of(p.vertices);
        t.vertexStride = p.stride;
        t.maxVertex = p.vertex_count - 1;
        t.indexType = p.indices.buffer ? p.index32 ? VK_INDEX_TYPE_UINT32 : VK_INDEX_TYPE_UINT16 : VK_INDEX_TYPE_NONE_KHR;
        if (p.indices.buffer) t.indexData.deviceAddress = address_of(p.indices);
        geometry.push_back(g);
        ranges.push_back({.primitiveCount = corners / 3});
        for (Buffer* b : {p.vertices.buffer, p.indices.buffer}) if (b) static_cast<VulkanBuffer*>(b)->read = epoch_;
    }
    if (geometry.empty()) { fail("build_geometry without triangles"); return {}; }
    const auto s = build_structure(VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR,
                                   fast_build ? VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_BUILD_BIT_KHR : VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR, geometry, ranges);
    // The build started a new epoch if it needed a barrier.
    for (const RayGeometry& p : parts) for (Buffer* b : {p.vertices.buffer, p.indices.buffer}) if (b) static_cast<VulkanBuffer*>(b)->read = epoch_;
    return Ref<AccelerationStructure>(s.get());
}

Ref<AccelerationStructure> VulkanDevice::build_scene(std::span<const RayInstance> instances) {
    if (lost_) return {};
    std::vector<Ref<AccelerationStructure>> parts;
    Slice list;
    std::byte* to = stream_.allocate(std::max<size_t>(instances.size(), 1) * sizeof(VkAccelerationStructureInstanceKHR), list);
    if (!to) return {};
    uint32_t count = 0;
    for (const RayInstance& from : instances) {
        if (!from.geometry) continue;
        VkAccelerationStructureInstanceKHR i{};
        std::memcpy(&i.transform, from.transform.data(), sizeof i.transform);
        i.instanceCustomIndex = from.id & 0xffffff;
        i.mask = from.mask;
        i.flags = from.double_sided ? VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR : 0;
        i.accelerationStructureReference = static_cast<const VulkanStructure*>(from.geometry)->address;
        std::memcpy(to + size_t(count++) * sizeof i, &i, sizeof i);
        parts.emplace_back(from.geometry);
    }
    VkAccelerationStructureGeometryKHR geometry{.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
    geometry.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
    geometry.geometry.instances = {.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR};
    geometry.geometry.instances.data.deviceAddress = address_of(list);
    const VkAccelerationStructureBuildRangeInfoKHR range{.primitiveCount = count};
    // A scene lives for a frame or two.
    const auto s = build_structure(VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR, VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR, {&geometry, 1}, {&range, 1});
    if (s) s->parts = std::move(parts);
    return Ref<AccelerationStructure>(s.get());
}

void VulkanDevice::set_scene(AccelerationStructure* s) {
    scene_ = Ref<AccelerationStructure>(s);
    dirty_binding(kSceneBinding);
}
} // namespace xmn::gpu
