// Pipeline layouts, graphics pipelines, and what of them is kept between runs.
#include <algorithm>
#include <cstring>
#include "core/log.h"
#include "gpu/vk/vk_device.h"

namespace xmn::gpu {
using log::Cat;
using Clock = std::chrono::steady_clock;

namespace {
constexpr uint32_t kKeysVersion = 1;
constexpr size_t kMaxKeys = 4096;

VkFormat vertex_format(VertexFormat f) {
    switch (f) {
    case VertexFormat::Float1: return VK_FORMAT_R32_SFLOAT;
    case VertexFormat::Float2: return VK_FORMAT_R32G32_SFLOAT;
    case VertexFormat::Float3: return VK_FORMAT_R32G32B32_SFLOAT;
    case VertexFormat::Float4: return VK_FORMAT_R32G32B32A32_SFLOAT;
    case VertexFormat::Color: return VK_FORMAT_B8G8R8A8_UNORM;
    case VertexFormat::UByte4: return VK_FORMAT_R8G8B8A8_USCALED;
    case VertexFormat::UByte4N: return VK_FORMAT_R8G8B8A8_UNORM;
    case VertexFormat::Short2: return VK_FORMAT_R16G16_SSCALED;
    case VertexFormat::Short4: return VK_FORMAT_R16G16B16A16_SSCALED;
    case VertexFormat::Short2N: return VK_FORMAT_R16G16_SNORM;
    case VertexFormat::Short4N: return VK_FORMAT_R16G16B16A16_SNORM;
    case VertexFormat::UShort2N: return VK_FORMAT_R16G16_UNORM;
    case VertexFormat::UShort4N: return VK_FORMAT_R16G16B16A16_UNORM;
    case VertexFormat::Half2: return VK_FORMAT_R16G16_SFLOAT;
    case VertexFormat::Half4: return VK_FORMAT_R16G16B16A16_SFLOAT;
    }
    return VK_FORMAT_R32G32B32A32_SFLOAT;
}
constexpr VkPrimitiveTopology kTopologies[]{VK_PRIMITIVE_TOPOLOGY_POINT_LIST, VK_PRIMITIVE_TOPOLOGY_LINE_LIST, VK_PRIMITIVE_TOPOLOGY_LINE_STRIP,
                                            VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP};
constexpr uint8_t kTopologyClass[]{0, 1, 1, 2, 2};
VkBlendFactor blend_factor(uint32_t f, bool alpha) {
    switch (Blend(f)) {
    case Blend::Zero: return VK_BLEND_FACTOR_ZERO;
    case Blend::One: return VK_BLEND_FACTOR_ONE;
    case Blend::SrcColor: return VK_BLEND_FACTOR_SRC_COLOR;
    case Blend::InvSrcColor: return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
    case Blend::SrcAlpha: return VK_BLEND_FACTOR_SRC_ALPHA;
    case Blend::InvSrcAlpha: return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    case Blend::DstAlpha: return VK_BLEND_FACTOR_DST_ALPHA;
    case Blend::InvDstAlpha: return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
    case Blend::DstColor: return VK_BLEND_FACTOR_DST_COLOR;
    case Blend::InvDstColor: return VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
    case Blend::SrcAlphaSaturate: return VK_BLEND_FACTOR_SRC_ALPHA_SATURATE;
    case Blend::Constant: return alpha ? VK_BLEND_FACTOR_CONSTANT_ALPHA : VK_BLEND_FACTOR_CONSTANT_COLOR;
    case Blend::InvConstant: return alpha ? VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA : VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR;
    }
    return VK_BLEND_FACTOR_ONE;
}
// bit 0 enable, 1..4 source, 5..8 destination, 9..12 and 13..16 for alpha, 17..19 and 20..22 operations, 23..26 write mask
constexpr uint32_t kBlendEnable = 1, kBlendMask = 15u << 23, kBlendEquation = (1u << 23) - 2;
uint32_t pack(const BlendTarget& b, bool written) {
    const uint32_t mask = written ? uint32_t(b.write_mask & 15) << 23 : 0; // a target without a shader output would get garbage
    if (!b.enable) return mask;
    return 1 | uint32_t(b.src) << 1 | uint32_t(b.dst) << 5 | uint32_t(b.src_alpha) << 9 | uint32_t(b.dst_alpha) << 13 | uint32_t(b.op) << 17 | uint32_t(b.op_alpha) << 20 | mask;
}
VkPipelineColorBlendAttachmentState unpack(uint32_t b) {
    return {b & 1, blend_factor(b >> 1 & 15, false), blend_factor(b >> 5 & 15, false), VkBlendOp(b >> 17 & 7), blend_factor(b >> 9 & 15, true), blend_factor(b >> 13 & 15, true),
            VkBlendOp(b >> 20 & 7), b >> 23 & 15};
}
template <class Binding, class Attribute> void describe(const VertexInput& v, std::array<Binding, kMaxStreams>& bindings, uint32_t& binding_count, std::array<Attribute, kMaxAttributes>& attributes) {
    binding_count = 0;
    for (uint32_t s = 0; s < kMaxStreams; ++s)
        if (v.streams & 1u << s) {
            Binding& b = bindings[binding_count++];
            b.binding = s;
            b.stride = v.strides[s];
            b.inputRate = v.instance_streams & 1u << s ? VK_VERTEX_INPUT_RATE_INSTANCE : VK_VERTEX_INPUT_RATE_VERTEX;
        }
    for (uint32_t i = 0; i < v.count; ++i) {
        const uint32_t a = v.attributes[i];
        attributes[i].location = a & 15;
        attributes[i].binding = a >> 4 & 15;
        attributes[i].format = vertex_format(VertexFormat(a >> 8 & 15));
        attributes[i].offset = a >> 16;
    }
}
} // namespace

size_t PipelineKeyHasher::operator()(const PipelineKey& k) const {
    uint64_t words[sizeof k / 8], h = 0;
    std::memcpy(words, &k, sizeof k);
    for (const uint64_t w : words) h = (h ^ w) * 0x9e3779b97f4a7c15, h ^= h >> 29;
    return h;
}

// ---- layouts ----------------------------------------------------------------------------------------
const PipelineLayout* VulkanDevice::layout_for(uint64_t bindings, bool graphics) {
    // All ordinary graphics programs share one layout, so that descriptors stay valid when the program changes.
    constexpr uint64_t common = kTextureBits | kStorageBits;
    if (graphics && !(bindings & ~common) && features_.push_descriptors >= kTextures + kStorages) bindings = common;
    const std::lock_guard lock(layouts_mutex_);
    for (const auto& l : layouts_) if (l->bindings == bindings) return l.get();

    auto l = std::make_unique<PipelineLayout>();
    l->bindings = bindings;
    std::array<VkDescriptorSetLayoutBinding, kBindings> list{};
    uint32_t count = 0;
    for (uint32_t i = 0; i < kBindings; ++i) {
        if (!(bindings >> i & 1)) continue;
        const VkDescriptorType type = i < kStorageBinding ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : i < kImageBinding ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER
                                    : i < kSceneBinding ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
        list[count++] = {i, type, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
    }
    l->push = count && count <= features_.push_descriptors;
    VkDescriptorSetLayoutCreateInfo set{.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    set.flags = l->push ? VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR : 0;
    set.bindingCount = count;
    set.pBindings = list.data();
    if (!check(vk_.CreateDescriptorSetLayout(device_, &set, nullptr, &l->set), "vkCreateDescriptorSetLayout")) return nullptr;
    const std::array sets{uniform_layout_, l->set};
    VkPipelineLayoutCreateInfo info{.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 2, .pSetLayouts = sets.data()};
    if (!check(vk_.CreatePipelineLayout(device_, &info, nullptr, &l->layout), "vkCreatePipelineLayout")) {
        vk_.DestroyDescriptorSetLayout(device_, l->set, nullptr);
        return nullptr;
    }
    return layouts_.emplace_back(std::move(l)).get();
}

// ---- wanted state -----------------------------------------------------------------------------------
void VulkanDevice::set_pipeline(const PipelineDesc& d) {
    // Equal bytes are the quick test; different padding only costs the slow one.
    if (std::memcmp(static_cast<const void*>(&d), static_cast<const void*>(&pipeline_desc_), sizeof d) == 0 || d == pipeline_desc_) return;
    pipeline_desc_ = d;
    if (program_.get() != d.program) program_ = Ref<Program>(d.program);
    if (!d.program) return;
    ++statistics_.pipelines_bound;
    const auto& program = static_cast<const VulkanProgram&>(*d.program);

    VertexInput v;
    v.count = uint8_t(std::min<uint32_t>(d.attribute_count, kMaxAttributes));
    uint32_t given = 0;
    for (uint32_t i = 0; i < v.count; ++i) {
        const Attribute& a = d.attributes[i];
        v.attributes[i] = (a.location & 15u) | (a.stream & 15u) << 4 | uint32_t(a.format) << 8 | uint32_t(a.offset) << 16;
        v.streams |= 1u << (a.stream & 15);
        given |= 1u << (a.location & 15);
    }
    for (uint32_t s = 0; s < kMaxStreams; ++s) if (v.streams & 1u << s) v.strides[s] = d.strides[s];
    v.instance_streams = d.instance_streams & v.streams;
    if (uint32_t missing = program.vertex->info.inputs & 0xffff & ~given) { // so fewer than 16 streams are in use
        v.default_stream = int8_t(std::countr_one(v.streams));
        v.streams |= 1u << v.default_stream;
        for (; missing && v.count < kMaxAttributes; missing &= missing - 1)
            v.attributes[v.count++] = uint32_t(std::countr_zero(missing)) | uint32_t(v.default_stream) << 4 | uint32_t(VertexFormat::Float4) << 8;
    }
    if (v != input_) {
        streams_dirty_ |= v.streams & ~input_.streams;
        if (v.strides != input_.strides) streams_dirty_ |= v.streams;
        if (v.default_stream != input_.default_stream) {
            if (v.default_stream >= 0) streams_dirty_ |= 1u << v.default_stream;
            if (input_.default_stream >= 0) streams_dirty_ |= 1u << input_.default_stream;
        }
        input_ = v;
        input_dirty_ = true;
    }

    DynamicState& s = state_;
    for (uint32_t i = 0; i < kMaxTargets; ++i) s.blend[i] = pack(d.blend[i], program.info.outputs & 1u << i);
    s.sample_mask = d.sample_mask;
    s.topology = uint8_t(d.topology);
    s.cull = uint8_t(d.cull);
    s.flags = uint8_t((d.wireframe ? kWireframe : 0) | (d.depth_clamp ? kDepthClamp : 0) | (d.alpha_to_coverage ? kAlphaToCoverage : 0));
    s.depth_test = d.depth_test;
    s.depth_write = d.depth_test && d.depth_write;
    s.depth_compare = d.depth_compare;
    s.stencil = d.stencil;
    s.stencil_read = d.stencil_read;
    s.stencil_write = d.stencil_write;
    s.front = d.front;
    s.back = d.back;
    writes_depth_ = s.depth_write || (s.stencil && s.stencil_write);
    state_dirty_ = pipeline_dirty_ = true;
}

bool VulkanDevice::select_pipeline() {
    const auto& program = static_cast<const VulkanProgram&>(*program_.get());
    PipelineKey k;
    k.color = pass_key_.color;
    k.depth = pass_key_.depth;
    k.samples = pass_key_.samples;
    k.vertex = program.vertex->hash;
    if (program.fragment) k.fragment = program.fragment->hash;
    k.topology = kTopologyClass[state_.topology];
    if (!features_.dynamic_blend) {
        k.flags = state_.flags;
        for (uint32_t i = 0; i < kMaxTargets; ++i) if (k.color[i]) k.blend[i] = state_.blend[i];
        k.sample_mask = k.samples > 1 ? state_.sample_mask : ~0u;
    }
    if (!features_.dynamic_input) {
        k.attributes = input_.attributes;
        k.attribute_count = input_.count;
        k.instance_streams = input_.instance_streams;
    }
    pipeline_dirty_ = false;
    if (bound_pipeline_ && k == key_) return true;

    VkPipeline p = VK_NULL_HANDLE;
    if (const auto i = pipelines_.find(k); i != pipelines_.end()) {
        p = i->second;
    } else {
        bool make = true;
        if (!warm_keys_.empty()) {                 // the worker may have it, or be at it
            std::unique_lock lock(warm_mutex_);
            if (const auto w = warm_.find(k); w != warm_.end()) {
                warm_changed_.wait(lock, [&] { return w->second.state != Warm::Building; });
                p = w->second.pipeline;
                w->second = {Warm::Taken, VK_NULL_HANDLE};
                make = !p;
            }
        }
        if (make) {
            const auto start = Clock::now();
            p = build_pipeline(k, program.vertex->module, program.fragment ? program.fragment->module : VK_NULL_HANDLE, program.layout->layout);
            ++statistics_.pipelines_created;
            log::debug(Cat::Renderer, "pipeline {} made in {:.2f} ms", pipelines_.size() + 1, std::chrono::duration<double, std::milli>(Clock::now() - start).count());
        }
        if (!p) return false;
        pipelines_.emplace(k, p);
        const std::lock_guard lock(warm_mutex_);
        new_keys_.push_back(k);
    }
    key_ = k;
    if (p != bound_pipeline_) {
        vk_.CmdBindPipeline(cmd(), VK_PIPELINE_BIND_POINT_GRAPHICS, p);
        bound_pipeline_ = p;
    }
    return true;
}

// ---- pipelines --------------------------------------------------------------------------------------
VkPipeline VulkanDevice::build_pipeline(const PipelineKey& k, VkShaderModule vertex, VkShaderModule fragment, VkPipelineLayout layout) {
    std::array<VkPipelineShaderStageCreateInfo, 2> stages{};
    stages[0] = {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = vertex, .pName = "main"};
    stages[1] = {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = fragment, .pName = "main"};

    std::array<VkVertexInputBindingDescription, kMaxStreams> bindings{};
    std::array<VkVertexInputAttributeDescription, kMaxAttributes> attributes{};
    VkPipelineVertexInputStateCreateInfo input{.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VertexInput v;
    v.attributes = k.attributes;
    v.count = uint8_t(k.attribute_count);
    v.instance_streams = k.instance_streams;
    for (uint32_t i = 0; i < v.count; ++i) v.streams |= 1u << (v.attributes[i] >> 4 & 15);
    describe(v, bindings, input.vertexBindingDescriptionCount, attributes);
    input.pVertexBindingDescriptions = bindings.data();
    input.vertexAttributeDescriptionCount = v.count;
    input.pVertexAttributeDescriptions = attributes.data();
    VkPipelineInputAssemblyStateCreateInfo assembly{.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    assembly.topology = k.topology == 0 ? VK_PRIMITIVE_TOPOLOGY_POINT_LIST : k.topology == 1 ? VK_PRIMITIVE_TOPOLOGY_LINE_LIST : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo viewport{.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .scissorCount = 1};

    // The negative viewport height keeps windings as seen on the screen.
    VkPipelineRasterizationStateCreateInfo raster{.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    raster.frontFace = VK_FRONT_FACE_CLOCKWISE;
    raster.polygonMode = k.flags & kWireframe ? VK_POLYGON_MODE_LINE : VK_POLYGON_MODE_FILL;
    raster.depthClampEnable = k.flags & kDepthClamp ? VK_TRUE : VK_FALSE;
    raster.lineWidth = 1;
    const Format depth = Format(k.depth);
    const VkDepthBiasRepresentationInfoEXT representation{.sType = VK_STRUCTURE_TYPE_DEPTH_BIAS_REPRESENTATION_INFO_EXT,
        .depthBiasRepresentation = features_.bias_float ? VK_DEPTH_BIAS_REPRESENTATION_FLOAT_EXT : VK_DEPTH_BIAS_REPRESENTATION_LEAST_REPRESENTABLE_VALUE_FORCE_UNORM_EXT,
        .depthBiasExact = features_.bias_exact};
    if (features_.bias_float || features_.bias_unorm) raster.pNext = &representation;
    VkPipelineMultisampleStateCreateInfo multisample{.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    multisample.rasterizationSamples = VkSampleCountFlagBits(k.samples);
    multisample.pSampleMask = &k.sample_mask;
    multisample.alphaToCoverageEnable = k.flags & kAlphaToCoverage && k.samples > 1;
    const VkPipelineDepthStencilStateCreateInfo depth_stencil{.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO, .maxDepthBounds = 1};

    std::array<VkPipelineColorBlendAttachmentState, kMaxTargets> blend{};
    std::array<VkFormat, kMaxTargets> formats{};
    uint32_t targets = 0;
    for (uint32_t i = 0; i < kMaxTargets; ++i) {
        formats[i] = vk_format(Format(k.color[i]));
        blend[i] = unpack(k.blend[i]);
        if (k.color[i]) targets = i + 1;
    }
    VkPipelineColorBlendStateCreateInfo color{.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = targets, .pAttachments = blend.data()};
    VkPipelineRenderingCreateInfo rendering{.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, .colorAttachmentCount = targets, .pColorAttachmentFormats = formats.data()};
    rendering.depthAttachmentFormat = vk_format(depth);
    rendering.stencilAttachmentFormat = has_stencil(depth) ? vk_format(depth) : VK_FORMAT_UNDEFINED;

    std::vector<VkDynamicState> dynamic{
        VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_DEPTH_BIAS, VK_DYNAMIC_STATE_BLEND_CONSTANTS, VK_DYNAMIC_STATE_STENCIL_COMPARE_MASK,
        VK_DYNAMIC_STATE_STENCIL_WRITE_MASK, VK_DYNAMIC_STATE_STENCIL_REFERENCE, VK_DYNAMIC_STATE_CULL_MODE, VK_DYNAMIC_STATE_PRIMITIVE_TOPOLOGY,
        VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE, VK_DYNAMIC_STATE_DEPTH_WRITE_ENABLE, VK_DYNAMIC_STATE_DEPTH_COMPARE_OP, VK_DYNAMIC_STATE_STENCIL_TEST_ENABLE, VK_DYNAMIC_STATE_STENCIL_OP,
        VK_DYNAMIC_STATE_DEPTH_BIAS_ENABLE};
    if (features_.dynamic_input) dynamic.push_back(VK_DYNAMIC_STATE_VERTEX_INPUT_EXT);
    else if (v.streams) dynamic.push_back(VK_DYNAMIC_STATE_VERTEX_INPUT_BINDING_STRIDE);
    if (features_.dynamic_blend)
        dynamic.insert(dynamic.end(), {VK_DYNAMIC_STATE_COLOR_BLEND_ENABLE_EXT, VK_DYNAMIC_STATE_COLOR_BLEND_EQUATION_EXT, VK_DYNAMIC_STATE_COLOR_WRITE_MASK_EXT, VK_DYNAMIC_STATE_SAMPLE_MASK_EXT,
                                       VK_DYNAMIC_STATE_POLYGON_MODE_EXT, VK_DYNAMIC_STATE_ALPHA_TO_COVERAGE_ENABLE_EXT, VK_DYNAMIC_STATE_DEPTH_CLAMP_ENABLE_EXT});
    const VkPipelineDynamicStateCreateInfo states{.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, .dynamicStateCount = uint32_t(dynamic.size()), .pDynamicStates = dynamic.data()};

    VkGraphicsPipelineCreateInfo info{.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, .pNext = &rendering};
    info.stageCount = fragment ? 2 : 1;
    info.pStages = stages.data();
    info.pVertexInputState = &input;
    info.pInputAssemblyState = &assembly;
    info.pViewportState = &viewport;
    info.pRasterizationState = &raster;
    info.pMultisampleState = &multisample;
    info.pDepthStencilState = &depth_stencil;
    info.pColorBlendState = &color;
    info.pDynamicState = &states;
    info.layout = layout;
    VkPipeline p = VK_NULL_HANDLE;
    const VkResult r = vk_.CreateGraphicsPipelines(device_, pipeline_cache_, 1, &info, nullptr, &p);
    if (r != VK_SUCCESS) log::error(Cat::Renderer, "vkCreateGraphicsPipelines failed with result {}", int(r));
    return r == VK_SUCCESS ? p : VK_NULL_HANDLE;
}

// ---- dynamic state ----------------------------------------------------------------------------------
void VulkanDevice::apply_state() {
    const VkCommandBuffer c = cmd();
    const bool all = !applied_valid_;
    if (viewport_dirty_) {
        const auto depth = [](float z) { return z >= 0 ? std::min(z, 1.f) : 0.f; };
        const VkViewport v{viewport_.x, viewport_.y + viewport_.height, viewport_.width, -viewport_.height, depth(viewport_.min_depth), depth(viewport_.max_depth)};
        vk_.CmdSetViewport(c, 0, 1, &v);
        viewport_dirty_ = false;
    }
    if (scissor_dirty_) { vk_.CmdSetScissor(c, 0, 1, &scissor_); scissor_dirty_ = false; }
    if (constant_dirty_) { vk_.CmdSetBlendConstants(c, blend_constant_.data()); constant_dirty_ = false; }
    if (reference_dirty_) { vk_.CmdSetStencilReference(c, VK_STENCIL_FACE_FRONT_AND_BACK, stencil_reference_); reference_dirty_ = false; }
    if (bias_dirty_) {
        const Format format = Format(pass_key_.depth);
        // Direct3D gives the offset as a depth; Vulkan counts in steps of the format. Without the extension the step of a floating
        // point buffer follows the depth of the triangle; 2^-24 is right for 0.5 to 1, where most of a scene is.
        // With bias_unorm the step is constant: 2^-24 measured on NVIDIA 580, 2^-23 (the mantissa) elsewhere.
        const float step = features_.bias_float ? 1.f : format == Format::D16 ? 0x1p16f : vk_format(format) == VK_FORMAT_D24_UNORM_S8_UINT ? 0x1p24f
                         : features_.bias_unorm && properties_.vendorID != 0x10de ? 0x1p23f : 0x1p24f;
        const bool enable = bias_constant_ != 0 || bias_slope_ != 0;
        vk_.CmdSetDepthBiasEnable(c, enable);
        if (features_.bias_float || features_.bias_unorm) {
            const VkDepthBiasRepresentationInfoEXT representation{.sType = VK_STRUCTURE_TYPE_DEPTH_BIAS_REPRESENTATION_INFO_EXT,
                .depthBiasRepresentation = features_.bias_float ? VK_DEPTH_BIAS_REPRESENTATION_FLOAT_EXT : VK_DEPTH_BIAS_REPRESENTATION_LEAST_REPRESENTABLE_VALUE_FORCE_UNORM_EXT,
                .depthBiasExact = features_.bias_exact};
            const VkDepthBiasInfoEXT info{.sType = VK_STRUCTURE_TYPE_DEPTH_BIAS_INFO_EXT, .pNext = &representation, .depthBiasConstantFactor = bias_constant_ * step, .depthBiasSlopeFactor = bias_slope_};
            vk_.CmdSetDepthBias2EXT(c, &info);
        } else {
            vk_.CmdSetDepthBias(c, bias_constant_ * step, 0, bias_slope_);
        }
        bias_dirty_ = false;
    }
    if (input_dirty_ && features_.dynamic_input && (all || input_ != applied_input_)) {
        std::array<VkVertexInputBindingDescription2EXT, kMaxStreams> bindings;
        std::array<VkVertexInputAttributeDescription2EXT, kMaxAttributes> attributes;
        for (auto& b : bindings) b = {.sType = VK_STRUCTURE_TYPE_VERTEX_INPUT_BINDING_DESCRIPTION_2_EXT, .divisor = 1};
        for (auto& a : attributes) a = {.sType = VK_STRUCTURE_TYPE_VERTEX_INPUT_ATTRIBUTE_DESCRIPTION_2_EXT};
        uint32_t count = 0;
        describe(input_, bindings, count, attributes);
        vk_.CmdSetVertexInputEXT(c, count, bindings.data(), input_.count, attributes.data());
        applied_input_ = input_;
    }
    input_dirty_ = false;
    if (!state_dirty_ && !all) return;
    state_dirty_ = false;

    const DynamicState& s = state_;
    DynamicState& o = applied_;
    if (all || s.topology != o.topology) vk_.CmdSetPrimitiveTopology(c, kTopologies[s.topology]);
    if (all || s.cull != o.cull) vk_.CmdSetCullMode(c, Cull(s.cull) == Cull::None ? VK_CULL_MODE_NONE : Cull(s.cull) == Cull::Clockwise ? VK_CULL_MODE_FRONT_BIT : VK_CULL_MODE_BACK_BIT);
    if (all || s.depth_test != o.depth_test) vk_.CmdSetDepthTestEnable(c, s.depth_test);
    if (all || s.depth_write != o.depth_write) vk_.CmdSetDepthWriteEnable(c, s.depth_write);
    if (all || s.depth_compare != o.depth_compare) vk_.CmdSetDepthCompareOp(c, VkCompareOp(s.depth_compare));
    if (all || s.stencil != o.stencil) vk_.CmdSetStencilTestEnable(c, s.stencil);
    if (all || s.stencil_read != o.stencil_read) vk_.CmdSetStencilCompareMask(c, VK_STENCIL_FACE_FRONT_AND_BACK, s.stencil_read);
    if (all || s.stencil_write != o.stencil_write) vk_.CmdSetStencilWriteMask(c, VK_STENCIL_FACE_FRONT_AND_BACK, s.stencil_write);
    const auto face = [&](VkStencilFaceFlags f, const StencilFace& x) { vk_.CmdSetStencilOp(c, f, VkStencilOp(x.fail), VkStencilOp(x.pass), VkStencilOp(x.depth_fail), VkCompareOp(x.compare)); };
    if (all || s.front != o.front) face(VK_STENCIL_FACE_FRONT_BIT, s.front);
    if (all || s.back != o.back) face(VK_STENCIL_FACE_BACK_BIT, s.back);
    if (features_.dynamic_blend) {
        const bool samples = all || pass_key_.samples != o.samples;
        if (all || (s.flags ^ o.flags) & kWireframe) vk_.CmdSetPolygonModeEXT(c, s.flags & kWireframe ? VK_POLYGON_MODE_LINE : VK_POLYGON_MODE_FILL);
        if (all || (s.flags ^ o.flags) & kDepthClamp) vk_.CmdSetDepthClampEnableEXT(c, s.flags & kDepthClamp ? VK_TRUE : VK_FALSE);
        if (samples || (s.flags ^ o.flags) & kAlphaToCoverage) vk_.CmdSetAlphaToCoverageEnableEXT(c, s.flags & kAlphaToCoverage && pass_key_.samples > 1);
        if (samples || s.sample_mask != o.sample_mask) {
            const VkSampleMask mask = pass_key_.samples > 1 ? s.sample_mask : ~0u;
            vk_.CmdSetSampleMaskEXT(c, VkSampleCountFlagBits(pass_key_.samples), &mask);
        }
        // Drivers take these calls seriously, so only what differs is sent. Targets outside the pass count as well: they may come later.
        for (uint32_t i = 0; i < kMaxTargets; ++i) {
            const uint32_t want = s.blend[i], have = o.blend[i];
            if (!all && want == have) continue;
            const VkPipelineColorBlendAttachmentState b = unpack(want);
            if (all || (want ^ have) & kBlendEnable) vk_.CmdSetColorBlendEnableEXT(c, i, 1, &b.blendEnable);
            if (all || (b.blendEnable && (want ^ o.equation[i]) & kBlendEquation)) {
                const VkColorBlendEquationEXT equation{b.srcColorBlendFactor, b.dstColorBlendFactor, b.colorBlendOp, b.srcAlphaBlendFactor, b.dstAlphaBlendFactor, b.alphaBlendOp};
                vk_.CmdSetColorBlendEquationEXT(c, i, 1, &equation);
                o.equation[i] = want & kBlendEquation;
            }
            if (all || (want ^ have) & kBlendMask) vk_.CmdSetColorWriteMaskEXT(c, i, 1, &b.colorWriteMask);
        }
    }
    const auto equation = o.equation;
    o = s;
    o.equation = equation;
    o.samples = pass_key_.samples;
    applied_valid_ = true;
}

// ---- kept between runs ------------------------------------------------------------------------------
namespace {
struct KeysHeader {
    uint32_t version = kKeysVersion, key_size = sizeof(PipelineKey), extensions = 0, count = 0;
    Hash128 compiler;
};
std::string cache_name(const VkPhysicalDeviceProperties& p) {
    std::string id(reinterpret_cast<const char*>(p.pipelineCacheUUID), VK_UUID_SIZE);
    for (const uint32_t v : {p.vendorID, p.deviceID, p.driverVersion}) id.append(reinterpret_cast<const char*>(&v), 4);
    return std::format("pipelines-{:016x}", hash128(id).a);
}
} // namespace

void VulkanDevice::open_pipeline_cache() {
    std::string data;
    if (!cache_dir_.empty()) {
        const std::filesystem::path base = cache_dir_ / cache_name(properties_);
        data = read_checked(base.string() + ".bin");
        const std::string keys = read_checked(base.string() + ".keys");
        KeysHeader h;
        if (keys.size() >= sizeof h) {
            std::memcpy(&h, keys.data(), sizeof h);
            const uint32_t extensions = features_.dynamic_blend | features_.dynamic_input << 1;
            // Another text in front of the shaders gives other hashes; such keys would find nothing.
            if (h.version == kKeysVersion && h.key_size == sizeof(PipelineKey) && h.extensions == extensions && h.compiler == compiler_->key(Stage::Vertex, {}) &&
                h.count <= kMaxKeys && keys.size() == sizeof h + size_t(h.count) * sizeof(PipelineKey)) {
                warm_keys_.resize(h.count);
                std::memcpy(static_cast<void*>(warm_keys_.data()), keys.data() + sizeof h, h.count * sizeof(PipelineKey));
                for (const PipelineKey& k : warm_keys_) warm_.emplace(k, Warm{});
            }
        }
    }
    VkPipelineCacheCreateInfo info{.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO, .initialDataSize = data.size(), .pInitialData = data.data()};
    if (vk_.CreatePipelineCache(device_, &info, nullptr, &pipeline_cache_) != VK_SUCCESS) {
        info.initialDataSize = 0;
        check(vk_.CreatePipelineCache(device_, &info, nullptr, &pipeline_cache_), "vkCreatePipelineCache");
    }
}

void VulkanDevice::save_pipeline_cache() {
    if (cache_dir_.empty()) return;
    std::vector<PipelineKey> keys;
    {
        const std::lock_guard lock(warm_mutex_);
        if (new_keys_.empty()) return;
        keys = new_keys_;                          // of this run first, older ones as long as there is room
        const std::unordered_map<PipelineKey, int, PipelineKeyHasher> seen = [&] { std::unordered_map<PipelineKey, int, PipelineKeyHasher> m; for (const auto& k : keys) m.emplace(k, 0); return m; }();
        for (const PipelineKey& k : warm_keys_) if (!seen.contains(k)) keys.push_back(k);
    }
    if (keys.size() > kMaxKeys) keys.resize(kMaxKeys);
    const std::filesystem::path base = cache_dir_ / cache_name(properties_);
    size_t size = 0;
    std::string data;
    if (vk_.GetPipelineCacheData(device_, pipeline_cache_, &size, nullptr) == VK_SUCCESS) {
        data.resize(size);
        if (vk_.GetPipelineCacheData(device_, pipeline_cache_, &size, data.data()) != VK_SUCCESS) size = 0; // it may have grown; next time
        data.resize(size);
        if (size) write_checked(base.string() + ".bin", data);
    }
    KeysHeader h;
    h.extensions = features_.dynamic_blend | features_.dynamic_input << 1;
    h.count = uint32_t(keys.size());
    h.compiler = compiler_->key(Stage::Vertex, {});
    std::string list(reinterpret_cast<const char*>(&h), sizeof h);
    list.append(reinterpret_cast<const char*>(keys.data()), keys.size() * sizeof(PipelineKey));
    write_checked(base.string() + ".keys", list);
}

void VulkanDevice::warm_up(std::stop_token stop) {
    const auto start = Clock::now();
    std::unordered_map<Hash128, std::pair<VkShaderModule, Reflection>, Hash128Hasher> modules;
    const auto module = [&](const Hash128& h) -> const std::pair<VkShaderModule, Reflection>& {
        auto [i, fresh] = modules.try_emplace(h);
        std::string error;
        if (fresh) {
            const std::vector<uint32_t> code = compiler_->cached(h);
            if (!code.empty() && reflect(code, i->second.second, error)) i->second.first = make_module(code);
        }
        return i->second;
    };
    uint32_t made = 0;
    for (const PipelineKey& k : warm_keys_) {
        if (stop.stop_requested()) break;
        {
            const std::lock_guard lock(warm_mutex_);
            Warm& w = warm_.at(k);
            if (w.state != Warm::Queued) continue;
            w.state = Warm::Building;
        }
        VkPipeline p = VK_NULL_HANDLE;
        const auto& vertex = module(k.vertex);
        const VkShaderModule vertex_module = vertex.first;
        const uint64_t vertex_used = vertex.second.used;
        const bool has_fragment = !(k.fragment == Hash128{});
        const std::pair<VkShaderModule, Reflection> fragment = has_fragment ? module(k.fragment) : std::pair<VkShaderModule, Reflection>{};
        if (vertex_module && (fragment.first || !has_fragment))
            if (const PipelineLayout* l = layout_for(vertex_used | fragment.second.used, true)) p = build_pipeline(k, vertex_module, fragment.first, l->layout);
        made += p != VK_NULL_HANDLE;
        {
            const std::lock_guard lock(warm_mutex_);
            warm_.at(k) = {p ? Warm::Ready : Warm::Taken, p};
        }
        warm_changed_.notify_all();
    }
    for (const auto& [hash, m] : modules) vk_.DestroyShaderModule(device_, m.first, nullptr);
    log::debug(Cat::Renderer, "{} pipelines of earlier runs made in {:.0f} ms", made, std::chrono::duration<double, std::milli>(Clock::now() - start).count());
}

template <class F> void VulkanDevice::start_worker(F f) {
    stop_worker();
    worker_busy_ = true;
    worker_ = std::jthread([this, f](std::stop_token stop) { f(stop); worker_busy_ = false; });
}
void VulkanDevice::begin_warm_up() {
    start_worker([this](std::stop_token stop) {
        if (!warm_keys_.empty()) warm_up(stop);
        if (!stop.stop_requested()) compiler_->warm_up();
    });
}
void VulkanDevice::save_now_and_then() {
    if (cache_dir_.empty() || worker_busy_ || pipelines_.size() == saved_pipelines_ || Clock::now() - last_save_ < std::chrono::seconds(30)) return;
    saved_pipelines_ = pipelines_.size();         // the game may end without a proper shutdown
    last_save_ = Clock::now();
    start_worker([this](std::stop_token) { save_pipeline_cache(); });
}
void VulkanDevice::stop_worker() {
    if (worker_.joinable()) {
        worker_.request_stop();
        worker_.join();
    }
}
} // namespace xmn::gpu
