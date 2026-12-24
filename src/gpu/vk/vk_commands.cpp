// Frames, barriers, passes, draws, copies, queries.
#include <algorithm>
#include <cmath>
#include <cstring>
#include "core/log.h"
#include "gpu/vk/vk_device.h"

namespace xmn::gpu {
using log::Cat;

namespace {
VulkanTexture* vk(Texture* t) { return static_cast<VulkanTexture*>(t); }
VulkanBuffer* vk(Buffer* b) { return static_cast<VulkanBuffer*>(b); }

constexpr ImageState kColorTarget{VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                                  VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT};
// Vulkan resolves depth in the stage of colour output.
constexpr ImageState kDepthTarget{VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, kDepthStages | VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                                  VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT |
                                      VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT};

VkClearColorValue clear_value(Format f, const std::array<float, 4>& c) {
    VkClearColorValue v;
    for (int i = 0; i < 4; ++i) {
        if (f == Format::R32U || f == Format::RG32U) v.uint32[i] = uint32_t(std::max(c[i], 0.f));
        else v.float32[i] = c[i];
    }
    return v;
}
VkImageSubresourceLayers layers_of(const VulkanTexture& t, const Region& r, VkImageAspectFlags aspect) {
    return {aspect, r.level, t.desc().kind == TextureKind::Tex3D ? 0 : r.layer, 1};
}
VkOffset3D offset_of(const Region& r) { return {int32_t(r.x), int32_t(r.y), int32_t(r.z)}; }
bool inside(const VulkanTexture& t, const Region& r) {
    const TextureDesc& d = t.desc();
    const uint32_t depth = d.kind == TextureKind::Tex3D ? std::max(1u, d.depth >> r.level) : 1;
    // The last block of a compressed level may reach beyond the edge.
    const uint32_t slack = is_compressed(d.format) ? 3 : 0;
    return r.width && r.height && r.depth && r.level < d.levels && r.layer < t.layers && uint64_t(r.x) + r.width <= t.width(r.level) + slack && uint64_t(r.y) + r.height <= t.height(r.level) + slack &&
           uint64_t(r.z) + r.depth <= depth;
}
VkExtent3D extent_of(const VulkanTexture& t, const Region& r) { return {std::min(r.width, t.width(r.level) - r.x), std::min(r.height, t.height(r.level) - r.y), r.depth}; }
} // namespace

// ---- submissions ------------------------------------------------------------------------------------
VkCommandBuffer VulkanDevice::open_commands() {
    if (!commands_in_flight_.empty() && commands_in_flight_.front()->value <= completed_) {
        commands_ = std::move(commands_in_flight_.front());
        commands_in_flight_.pop_front();
        vk_.ResetCommandPool(device_, commands_->pool, 0);
        for (size_t i = 0; i < commands_->used_descriptor_pools; ++i) vk_.ResetDescriptorPool(device_, commands_->descriptor_pools[i], 0);
        commands_->used_descriptor_pools = 0;
    } else {
        commands_ = std::make_unique<Commands>();
        const VkCommandPoolCreateInfo pool{.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT, .queueFamilyIndex = queue_family_};
        check(vk_.CreateCommandPool(device_, &pool, nullptr, &commands_->pool), "vkCreateCommandPool");
        VkCommandBufferAllocateInfo info{.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = commands_->pool, .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1};
        check(vk_.AllocateCommandBuffers(device_, &info, &commands_->buffer), "vkAllocateCommandBuffers");
    }
    const VkCommandBufferBeginInfo begin{.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    check(vk_.BeginCommandBuffer(commands_->buffer, &begin), "vkBeginCommandBuffer");
    forget_command_state();
    return commands_->buffer;
}

void VulkanDevice::forget_command_state() {
    bound_pipeline_ = VK_NULL_HANDLE;
    applied_valid_ = false;
    pipeline_dirty_ = state_dirty_ = input_dirty_ = viewport_dirty_ = scissor_dirty_ = bias_dirty_ = constant_dirty_ = reference_dirty_ = index_dirty_ = true;
    streams_dirty_ = ~0u;
    for (BindPoint* b : {&graphics_, &compute_}) {
        b->layout = nullptr;
        b->uniforms_dirty = true;
    }
}

void VulkanDevice::submit(VkSemaphore signal) {
    if (rendering_) suspend_rendering();
    if (!commands_ && !signal) return;
    cmd();
    flush_barriers();
    check(vk_.EndCommandBuffer(commands_->buffer), "vkEndCommandBuffer");
    const VkCommandBufferSubmitInfo buffer{.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO, .commandBuffer = commands_->buffer};
    VkSemaphoreSubmitInfo wait{.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO, .semaphore = acquired_[frame_ % kFramesInFlight]};
    wait.stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
    std::array<VkSemaphoreSubmitInfo, 2> done{};
    done[0] = {.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO, .semaphore = timeline_, .value = next_value_, .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT};
    done[1] = {.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO, .semaphore = signal, .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT};
    VkSubmitInfo2 info{.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
    info.waitSemaphoreInfoCount = wait_for_image_ ? 1 : 0;
    info.pWaitSemaphoreInfos = &wait;
    info.commandBufferInfoCount = 1;
    info.pCommandBufferInfos = &buffer;
    info.signalSemaphoreInfoCount = signal ? 2 : 1;
    info.pSignalSemaphoreInfos = done.data();
    if (!lost_) {
        VkResult r = vk_.QueueSubmit2(queue_, 1, &info, VK_NULL_HANDLE);
        if (lose_after_ >= 0 && lose_after_-- == 0) { vk_.DeviceWaitIdle(device_); r = VK_ERROR_DEVICE_LOST; }
        // A failed submission never signals its number, and everything waits for numbers: there is no way on.
        if (!check(r, "vkQueueSubmit2")) lost_ = true;
    }
    wait_for_image_ = false;
    commands_->value = next_value_;
    commands_in_flight_.push_back(std::move(commands_));
    submitted_ = next_value_++;
}

void VulkanDevice::refresh_completed() {
    if (lost_) return;
    uint64_t value = 0;
    if (check(vk_.GetSemaphoreCounterValue(device_, timeline_, &value), "vkGetSemaphoreCounterValue")) completed_ = std::max(completed_, value);
}

bool VulkanDevice::wait(uint64_t value) {
    if (value > submitted_) submit();
    if (lost_ || value <= completed_) return !lost_;
    const VkSemaphoreWaitInfo info{.sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO, .semaphoreCount = 1, .pSemaphores = &timeline_, .pValues = &value};
    constexpr uint64_t second = 1'000'000'000;
    const int limit = info_.software ? 600 : 30;   // a software driver compiles while it draws, perhaps on a busy machine
    VkResult r = vk_.WaitSemaphores(device_, &info, second);
    for (int i = 1; r == VK_TIMEOUT; ++i) {
        if (i == limit) {                          // the kernel resets a hanging GPU much earlier
            fail(std::format("the GPU did not finish within {} seconds", limit));
            lost_ = true;
            return false;
        }
        if (i == 5) log::warn(Cat::Renderer, "waiting for the GPU for 5 seconds");
        r = vk_.WaitSemaphores(device_, &info, second);
    }
    if (!check(r, "vkWaitSemaphores")) return false;
    refresh_completed();
    return !lost_;
}

void VulkanDevice::flush() {
    submit();
    wait(submitted_);
    collect_garbage();
}

// ---- frames -----------------------------------------------------------------------------------------
void VulkanDevice::begin_frame() {
    const uint32_t slot = frame_ % kFramesInFlight;
    wait(frame_values_[slot]);
    refresh_completed();
    collect_garbage();
    statistics_ = {};
    in_frame_ = true;

    FrameTimes& t = frame_times_[slot];
    if (t.pool && !lost_) {
        timings_.clear();
        if (!t.names.empty()) {
            const uint32_t n = uint32_t(t.names.size()) * 2;
            std::vector<uint64_t> stamps(n);
            if (vk_.GetQueryPoolResults(device_, t.pool, 0, n, n * 8, stamps.data(), 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS)
                for (uint32_t i = 0; i < n / 2; ++i) {
                    const uint64_t ticks = (stamps[i * 2 + 1] - stamps[i * 2]) & timestamp_mask_;
                    timings_.push_back({std::move(t.names[i]), double(ticks) * double(properties_.limits.timestampPeriod) * 1e-6});
                }
            vk_.ResetQueryPool(device_, t.pool, 0, n);
            t.names.clear();
        }
    }
    open_scopes_.clear();

    for (uint32_t i = 0; i < kTextures; ++i) textures_[i] = {};
    for (auto& i : images_) i = {};
    for (auto& b : storages_) b = {};
    for (auto& b : uniforms_) b = {};
    for (auto& b : streams_) b = {};
    index_ = {};
    scene_ = {};
    graphics_.dirty = ~uint64_t(0);
    graphics_.uniforms_dirty = compute_.uniforms_dirty = true;
    current_uniform_set_ = VK_NULL_HANDLE;
    streams_dirty_ = ~0u;
    index_dirty_ = true;
}

void VulkanDevice::end_frame() {
    if (pass_open_) { log::error(Cat::Renderer, "end_frame inside a pass"); end_pass(); }
    while (!open_scopes_.empty()) end_scope();
    VkSemaphore ready = VK_NULL_HANDLE;
    if (image_acquired_ && !lost_) {
        cmd();
        transition(*vk(window_images_[image_index_].get()), VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_PIPELINE_STAGE_2_NONE, 0);
        ready = rendered_[image_index_];
        present_ready_ = true;
    }
    image_acquired_ = false;
    submit(ready);
    if (lost_) completed_ = submitted_;            // nothing is in use any more as far as the caller can tell
    frame_values_[frame_ % kFramesInFlight] = submitted_;
    stream_.end_frame();
    staging_.end_frame();
    ++frame_;
    in_frame_ = false;
    save_now_and_then();
}

Statistics VulkanDevice::statistics() const {
    Statistics s = statistics_;
    std::array<VmaBudget, VK_MAX_MEMORY_HEAPS> budgets{};
    const VkPhysicalDeviceMemoryProperties* memory = nullptr;
    vmaGetMemoryProperties(allocator_, &memory);
    vmaGetHeapBudgets(allocator_, budgets.data());
    for (uint32_t i = 0; i < memory->memoryHeapCount; ++i)
        if (memory->memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) s.video_memory_used += budgets[i].usage;
    return s;
}

// ---- barriers ---------------------------------------------------------------------------------------
void VulkanDevice::transition(VulkanTexture& t, VkImageLayout layout, VkPipelineStageFlags2 stages, VkAccessFlags2 access, bool discard) {
    if (t.state.layout == layout && !(t.state.access & kWrites) && !(access & kWrites)) return; // readers of a layout are always announced together
    if (t.barrier_batch == batch_) flush_barriers();
    t.barrier_batch = batch_;
    VkImageMemoryBarrier2 b{.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    b.srcStageMask = t.state.stages;
    b.srcAccessMask = t.state.access & kWrites;
    b.dstStageMask = stages;
    b.dstAccessMask = access;
    b.oldLayout = discard ? VK_IMAGE_LAYOUT_UNDEFINED : t.state.layout;
    b.newLayout = layout;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = t.image;
    b.subresourceRange = {t.aspect, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS};
    image_barriers_.push_back(b);
    t.state = {layout, stages, access};
    if (t.desc().sampled && layout != t.rest() && !t.unrested) {
        t.unrested = true;
        unrested_.push_back(&t);
    }
}

void VulkanDevice::to_rest(VulkanTexture& t) {
    if (is_depth(t.desc().format)) transition(t, t.rest(), kShaderStages | kDepthStages, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT);
    else transition(t, t.rest(), kShaderStages, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
}

// Every sampled texture that a pass does not write is brought into its reading layout before the pass, because barriers are not
// allowed inside one and textures are bound late.
void VulkanDevice::rest_textures() {
    size_t kept = 0;
    for (VulkanTexture* t : unrested_) {
        const bool stored = t->state.layout == VK_IMAGE_LAYOUT_GENERAL && std::ranges::any_of(images_, [&](const ImageBinding& i) { return i.texture.get() == t; });
        if (t->attached || stored) { unrested_[kept++] = t; continue; }
        t->unrested = false;
        to_rest(*t);
    }
    unrested_.resize(kept);
}

void VulkanDevice::memory_barrier() {
    memory_source_ |= written_stages_ | VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT | kShaderStages;
    if (features_.rays) memory_source_ |= VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
    memory_source_access_ |= written_access_;
    written_stages_ = 0;
    written_access_ = 0;
    ++epoch_;
}
void VulkanDevice::before_write(VulkanBuffer& b) {
    if (b.written == epoch_ || b.read == epoch_) memory_barrier();
}
void VulkanDevice::wrote(VulkanBuffer& b, VkPipelineStageFlags2 stages, VkAccessFlags2 access) {
    b.written = epoch_;
    written_stages_ |= stages;
    written_access_ |= access;
}

void VulkanDevice::flush_barriers() {
    if (image_barriers_.empty() && !memory_source_) return;
    VkMemoryBarrier2 memory{.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    memory.srcStageMask = memory_source_;
    memory.srcAccessMask = memory_source_access_;
    memory.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    memory.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
    VkDependencyInfo info{.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    info.memoryBarrierCount = memory_source_ ? 1 : 0;
    info.pMemoryBarriers = &memory;
    info.imageMemoryBarrierCount = uint32_t(image_barriers_.size());
    info.pImageMemoryBarriers = image_barriers_.data();
    vk_.CmdPipelineBarrier2(cmd(), &info);
    image_barriers_.clear();
    memory_source_ = 0;
    memory_source_access_ = 0;
    ++batch_;
}

// ---- passes -----------------------------------------------------------------------------------------
void VulkanDevice::begin_pass(const PassDesc& p) {
    if (pass_open_) { log::error(Cat::Renderer, "begin_pass inside a pass"); end_pass(); }
    if (lost_) return;
    PassShape shape;
    if (const std::string why = check_pass(p, shape); !why.empty()) { // draws and clears do nothing until the next begin_pass
        refusals_.add(p.name, why);
        return;
    }
    pass_ = p;
    pass_key_ = {};
    pass_size_ = {shape.width, shape.height};
    const auto use = [&](Attachment& a, size_t slot) {
        if (!a.texture || a.texture->desc().samples == 1) a.resolve = nullptr;
        pass_textures_[slot] = Ref<Texture>(a.texture);
        pass_textures_[slot + 1] = Ref<Texture>(a.resolve);
        if (!a.texture) return uint8_t(0);
        vk(a.texture)->attached = true;
        if (a.resolve) vk(a.resolve)->attached = true;
        return uint8_t(a.texture->desc().format);
    };
    for (uint32_t i = 0; i < kMaxTargets; ++i) pass_key_.color[i] = use(pass_.color[i], i * 2);
    pass_key_.depth = use(pass_.depth, kMaxTargets * 2);
    pass_key_.samples = uint8_t(shape.samples);
    pass_.name = nullptr;                          // belongs to the caller
    pass_open_ = true;
    pass_started_ = depth_read_only_ = false;
    ++statistics_.passes;
    pipeline_dirty_ = true;
    state_dirty_ |= applied_.samples != pass_key_.samples;
    bias_dirty_ = true;                            // its unit follows the depth format
    set_viewport({0, 0, float(pass_size_.width), float(pass_size_.height), 0, 1});
    set_scissor({0, 0, int32_t(pass_size_.width), int32_t(pass_size_.height)});

    // Textures that are still bound from before and are now targets.
    find_depth_slots();
    for (uint32_t i = 0; i < kTextures; ++i)
        if (textures_[i].texture && vk(textures_[i].texture.get())->attached) dirty_binding(i);
}

void VulkanDevice::find_depth_slots() {
    depth_slots_ = 0;
    if (pass_.depth.texture)
        for (uint32_t i = 0; i < kTextures; ++i) if (textures_[i].texture.get() == pass_.depth.texture) depth_slots_ |= 1u << i;
}

void VulkanDevice::start_rendering() {
    cmd();
    rest_textures();
    const auto load_op = [](Load l) { return l == Load::Load ? VK_ATTACHMENT_LOAD_OP_LOAD : l == Load::Clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_DONT_CARE; };
    // The state covers the whole image, so old contents may only be dropped when the attachment is all of it.
    const auto drop = [](const VulkanTexture& t, bool replaced) { return replaced && t.desc().levels == 1 && t.layers == 1 && t.desc().kind != TextureKind::Tex3D; };
    const bool depth_loads = pass_.depth.load == Load::Load && pass_.stencil_load == Load::Load;
    if (depth_read_only_ && !depth_loads) {        // a read-only layout cannot be cleared: do that first
        depth_read_only_ = false;
        start_rendering();
        suspend_rendering();
        depth_read_only_ = true;
    }

    std::array<VkRenderingAttachmentInfo, kMaxTargets> color{};
    VkRenderingInfo info{.sType = VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = {{0, 0}, pass_size_}, .layerCount = 1};
    for (uint32_t i = 0; i < kMaxTargets; ++i) {
        VkRenderingAttachmentInfo& a = color[i];
        a = {.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        const Attachment& from = pass_.color[i];
        VulkanTexture* t = vk(from.texture);
        if (!t) continue;
        transition(*t, kColorTarget.layout, kColorTarget.stages, kColorTarget.access, drop(*t, from.load != Load::Load));
        a.imageView = level_view(*t, from.level, from.layer, false);
        a.imageLayout = kColorTarget.layout;
        a.loadOp = load_op(from.load);
        a.storeOp = VK_ATTACHMENT_STORE_OP_STORE;  // also without `store`: a pass may have to be interrupted
        a.clearValue.color = clear_value(t->desc().format, pass_.clear_color[i]);
        if (VulkanTexture* r = vk(from.resolve)) {
            transition(*r, kColorTarget.layout, kColorTarget.stages, kColorTarget.access, drop(*r, true));
            a.resolveMode = t->kind.type == SampledType::Uint ? VK_RESOLVE_MODE_SAMPLE_ZERO_BIT : VK_RESOLVE_MODE_AVERAGE_BIT;
            a.resolveImageView = level_view(*r, 0, 0, false);
            a.resolveImageLayout = kColorTarget.layout;
        }
        info.colorAttachmentCount = i + 1;
    }
    info.pColorAttachments = color.data();
    VkRenderingAttachmentInfo depth{.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO}, stencil;
    if (VulkanTexture* t = vk(pass_.depth.texture)) {
        if (depth_read_only_) to_rest(*t);
        else transition(*t, kDepthTarget.layout, kDepthTarget.stages, kDepthTarget.access, drop(*t, pass_.depth.load != Load::Load && pass_.stencil_load != Load::Load));
        depth.imageView = level_view(*t, pass_.depth.level, pass_.depth.layer, false);
        depth.imageLayout = t->state.layout;
        depth.loadOp = load_op(pass_.depth.load);
        depth.storeOp = depth_read_only_ ? VK_ATTACHMENT_STORE_OP_NONE : VK_ATTACHMENT_STORE_OP_STORE;
        depth.clearValue.depthStencil = {std::clamp(pass_.clear_depth, 0.f, 1.f), pass_.clear_stencil};
        if (VulkanTexture* r = vk(pass_.depth.resolve)) {
            transition(*r, kDepthTarget.layout, kDepthTarget.stages, kDepthTarget.access, drop(*r, true));
            depth.resolveMode = VK_RESOLVE_MODE_SAMPLE_ZERO_BIT;
            depth.resolveImageView = level_view(*r, 0, 0, false);
            depth.resolveImageLayout = kDepthTarget.layout;
        }
        stencil = depth;
        stencil.loadOp = load_op(pass_.stencil_load);
        info.pDepthAttachment = &depth;
        if (has_stencil(t->desc().format)) info.pStencilAttachment = &stencil;
    }
    if (written_stages_) memory_barrier();
    flush_barriers();
    vk_.CmdBeginRendering(cmd(), &info);
    rendering_ = pass_started_ = true;
    for (Attachment& a : pass_.color) a.load = Load::Load; // should the pass be interrupted
    pass_.depth.load = pass_.stencil_load = Load::Load;
    mark_bound_buffers();
}

void VulkanDevice::mark_bound_buffers() {
    const auto mark = [&](const auto& list) { for (const BufferBinding& b : list) if (b.buffer) vk(b.buffer.get())->read = epoch_; };
    mark(streams_);
    mark(uniforms_);
    mark(storages_);
    if (index_.buffer) vk(index_.buffer.get())->read = epoch_;
}

void VulkanDevice::suspend_rendering() {
    close_segment();
    vk_.CmdEndRendering(cmd());
    rendering_ = false;
}

void VulkanDevice::end_pass() {
    if (!pass_open_) return;
    if (!lost_) {
        bool work = pass_.depth.resolve || (pass_.depth.texture && (pass_.depth.load == Load::Clear || pass_.stencil_load == Load::Clear));
        for (const Attachment& a : pass_.color) work |= a.texture && (a.load == Load::Clear || a.resolve);
        if (!pass_started_ && work) start_rendering(); // no draws, only clears
        if (rendering_) suspend_rendering();
    }
    for (Ref<Texture>& t : pass_textures_) {
        if (t) vk(t.get())->attached = false;
        t = {};
    }
    pass_open_ = rendering_ = false;
    pass_.depth.texture = nullptr;
    graphics_.dirty |= feedback_slots_;
    feedback_slots_ = depth_slots_ = 0;
}

void VulkanDevice::clear_attachments(uint32_t color_mask, std::array<float, 4> color, bool depth, float z, bool stencil, uint8_t s, const Rect& rect) {
    if (!pass_open_ || lost_) return;
    const int64_t x0 = std::max<int64_t>(rect.x, scissor_.offset.x), y0 = std::max<int64_t>(rect.y, scissor_.offset.y);
    const int64_t x1 = std::min({int64_t(rect.x) + rect.width, int64_t(scissor_.offset.x) + scissor_.extent.width, int64_t(pass_size_.width)});
    const int64_t y1 = std::min({int64_t(rect.y) + rect.height, int64_t(scissor_.offset.y) + scissor_.extent.height, int64_t(pass_size_.height)});
    if (x1 <= x0 || y1 <= y0) return;
    const bool with_stencil = stencil && pass_.depth.texture && has_stencil(pass_.depth.texture->desc().format);
    const bool with_depth = depth && pass_.depth.texture;
    z = std::clamp(z, 0.f, 1.f);
    if (!pass_started_ && x0 == 0 && y0 == 0 && x1 == pass_size_.width && y1 == pass_size_.height) { // becomes the clear of the pass
        for (uint32_t i = 0; i < kMaxTargets; ++i)
            if (color_mask >> i & 1 && pass_.color[i].texture) { pass_.color[i].load = Load::Clear; pass_.clear_color[i] = color; }
        if (with_depth) { pass_.depth.load = Load::Clear; pass_.clear_depth = z; }
        if (with_stencil) { pass_.stencil_load = Load::Clear; pass_.clear_stencil = s; }
        return;
    }
    if (depth_read_only_ && (with_depth || with_stencil)) {
        if (rendering_) suspend_rendering();
        depth_read_only_ = false;
    }
    if (!rendering_) start_rendering();
    std::array<VkClearAttachment, kMaxTargets + 1> list;
    uint32_t n = 0;
    for (uint32_t i = 0; i < kMaxTargets; ++i)
        if (color_mask >> i & 1 && pass_.color[i].texture) list[n++] = {VK_IMAGE_ASPECT_COLOR_BIT, i, {.color = clear_value(pass_.color[i].texture->desc().format, color)}};
    if (with_depth || with_stencil)
        list[n++] = {VkImageAspectFlags((with_depth ? VK_IMAGE_ASPECT_DEPTH_BIT : 0) | (with_stencil ? VK_IMAGE_ASPECT_STENCIL_BIT : 0)), 0, {.depthStencil = {z, s}}};
    const VkClearRect area{{{int32_t(x0), int32_t(y0)}, {uint32_t(x1 - x0), uint32_t(y1 - y0)}}, 0, 1};
    if (n) vk_.CmdClearAttachments(cmd(), n, list.data(), 1, &area);
}

// ---- state ------------------------------------------------------------------------------------------
void VulkanDevice::set_viewport(const Viewport& v) {
    viewport_ = v;
    viewport_dirty_ = true;
    // It may be larger than the targets, the scissor keeps drawing inside; but not larger than the hardware can count. NaN fails too.
    const VkPhysicalDeviceLimits& l = properties_.limits;
    const auto fits = [&](float at, float size, uint32_t most) { return size > 0 && size <= float(most) && at >= l.viewportBoundsRange[0] && at + size <= l.viewportBoundsRange[1]; };
    viewport_fits_ = fits(v.x, v.width, l.maxViewportDimensions[0]) && fits(v.y, v.height, l.maxViewportDimensions[1]);
}
void VulkanDevice::set_scissor(const Rect& r) {
    // Never beyond the smallest attachment: drawing outside the render area is undefined in Vulkan.
    const int64_t right = pass_open_ ? int64_t(pass_size_.width) : INT32_MAX, bottom = pass_open_ ? int64_t(pass_size_.height) : INT32_MAX;
    const int64_t x0 = std::clamp<int64_t>(r.x, 0, right), y0 = std::clamp<int64_t>(r.y, 0, bottom);
    const int64_t x1 = std::clamp(int64_t(r.x) + r.width, x0, right), y1 = std::clamp(int64_t(r.y) + r.height, y0, bottom);
    scissor_ = {{int32_t(x0), int32_t(y0)}, {uint32_t(x1 - x0), uint32_t(y1 - y0)}};
    scissor_dirty_ = true;
}
void VulkanDevice::set_stencil_reference(uint8_t v) { reference_dirty_ |= v != stencil_reference_; stencil_reference_ = v; }
void VulkanDevice::set_blend_constant(std::array<float, 4> c) { constant_dirty_ |= c != blend_constant_; blend_constant_ = c; }
void VulkanDevice::set_depth_bias(float constant, float slope) {
    if (constant == bias_constant_ && slope == bias_slope_) return;
    bias_constant_ = constant;
    bias_slope_ = slope;
    bias_dirty_ = true;
}
void VulkanDevice::set_vertex_buffer(uint32_t stream, Buffer* b, uint64_t offset) {
    if (stream >= kMaxStreams) return;
    BufferBinding& s = streams_[stream];
    if (s.buffer.get() == b && s.offset == offset) return;
    if (s.buffer.get() != b) s.buffer = Ref<Buffer>(b);
    s.offset = offset;
    streams_dirty_ |= 1u << stream;
    if (b && rendering_) vk(b)->read = epoch_;
}
void VulkanDevice::set_index_buffer(Buffer* b, uint64_t offset, bool index32) {
    if (index_.buffer.get() == b && index_.offset == offset && index32_ == index32) return;
    index_.buffer = Ref<Buffer>(b);
    index_.offset = offset;
    index32_ = index32;
    index_dirty_ = true;
    if (b && rendering_) vk(b)->read = epoch_;
}
void VulkanDevice::set_uniforms(uint32_t slot, const Slice& s) {
    if (slot >= kUniforms) return;
    BufferBinding& b = uniforms_[slot];
    if (b.buffer.get() != s.buffer) {
        b.buffer = Ref<Buffer>(s.buffer);
        current_uniform_set_ = VK_NULL_HANDLE;
    } else if (b.offset == s.offset) {
        return;
    }
    b.offset = s.offset;
    graphics_.uniforms_dirty = compute_.uniforms_dirty = true;
    if (s.buffer && rendering_) vk(s.buffer)->read = epoch_;
}
void VulkanDevice::set_storage(uint32_t slot, const Slice& s) {
    if (slot >= kStorages) return;
    storages_[slot] = {Ref<Buffer>(s.buffer), s.offset, s.size};
    dirty_binding(kStorageBinding + slot);
    if (s.buffer && rendering_) vk(s.buffer)->read = epoch_;
}
void VulkanDevice::set_texture(uint32_t slot, Texture* t, const SamplerDesc& s, bool srgb) {
    if (slot >= kTextures) return;
    TextureBinding& b = textures_[slot];
    if (b.texture.get() == t && b.srgb == srgb && b.sampler == s) return;
    if (b.texture.get() != t) b.texture = Ref<Texture>(t);
    b.sampler = s;
    b.srgb = srgb;
    dirty_binding(slot);
    const uint32_t bit = 1u << slot;
    depth_slots_ = pass_open_ && t && t == pass_.depth.texture ? depth_slots_ | bit : depth_slots_ & ~bit;
}
void VulkanDevice::set_image(uint32_t slot, Texture* t, uint32_t level) {
    if (slot >= kImages) return;
    images_[slot] = {Ref<Texture>(t), level};
    dirty_binding(kImageBinding + slot);
}

// ---- descriptors ------------------------------------------------------------------------------------
VkDescriptorSet VulkanDevice::uniform_set() {
    std::array<VkBuffer, kUniforms> key;
    for (uint32_t i = 0; i < kUniforms; ++i) key[i] = vk(uniforms_[i].buffer ? uniforms_[i].buffer.get() : zero_.get())->buffer;
    for (const UniformSet& s : uniform_sets_) if (s.buffers == key) return s.set;

    UniformSet made{key, VK_NULL_HANDLE, VK_NULL_HANDLE};
    VkDescriptorSetAllocateInfo info{.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorSetCount = 1, .pSetLayouts = &uniform_layout_};
    for (size_t i = 0; !made.set; ++i) {
        if (i == uniform_pools_.size()) {
            constexpr uint32_t sets = 128;
            const VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, sets * kUniforms};
            const VkDescriptorPoolCreateInfo pool{.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT, .maxSets = sets, .poolSizeCount = 1, .pPoolSizes = &size};
            VkDescriptorPool p = VK_NULL_HANDLE;
            if (!check(vk_.CreateDescriptorPool(device_, &pool, nullptr, &p), "vkCreateDescriptorPool")) return VK_NULL_HANDLE;
            uniform_pools_.push_back(p);
        }
        info.descriptorPool = made.pool = uniform_pools_[i];
        if (vk_.AllocateDescriptorSets(device_, &info, &made.set) != VK_SUCCESS) made.set = VK_NULL_HANDLE;
    }
    std::array<VkDescriptorBufferInfo, kUniforms> buffers;
    for (uint32_t i = 0; i < kUniforms; ++i) buffers[i] = {key[i], 0, uniform_range_};
    const VkWriteDescriptorSet write{.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = made.set, .descriptorCount = kUniforms,
                                     .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, .pBufferInfo = buffers.data()};
    vk_.UpdateDescriptorSets(device_, 1, &write, 0, nullptr);
    uniform_sets_.push_back(made);
    return made.set;
}

void VulkanDevice::bind_uniforms(BindPoint& b, const VulkanProgram& p) {
    if (!b.uniforms_dirty || !p.info.uniforms) return;
    if (!current_uniform_set_) current_uniform_set_ = uniform_set();
    std::array<uint32_t, kUniforms> offsets;
    for (uint32_t i = 0; i < kUniforms; ++i) offsets[i] = uint32_t(uniforms_[i].offset);
    vk_.CmdBindDescriptorSets(cmd(), b.point, p.layout->layout, 0, 1, &current_uniform_set_, kUniforms, offsets.data());
    b.uniforms_dirty = false;
}

VkDescriptorSet VulkanDevice::allocate_set(VkDescriptorSetLayout layout) {
    Commands& c = *commands_;
    VkDescriptorSetAllocateInfo info{.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorSetCount = 1, .pSetLayouts = &layout};
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (attempt || !c.used_descriptor_pools) {
            if (c.used_descriptor_pools == c.descriptor_pools.size()) {
                constexpr uint32_t sets = 256;
                const std::array<VkDescriptorPoolSize, 4> sizes{{{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, sets * 8}, {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, sets * 2}, {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, sets * 2},
                                                                 {VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, sets}}};
                const VkDescriptorPoolCreateInfo pool{.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = sets, .poolSizeCount = features_.rays ? 4u : 3u, .pPoolSizes = sizes.data()};
                VkDescriptorPool p = VK_NULL_HANDLE;
                if (!check(vk_.CreateDescriptorPool(device_, &pool, nullptr, &p), "vkCreateDescriptorPool")) return VK_NULL_HANDLE;
                c.descriptor_pools.push_back(p);
            }
            ++c.used_descriptor_pools;
        }
        info.descriptorPool = c.descriptor_pools[c.used_descriptor_pools - 1];
        VkDescriptorSet s = VK_NULL_HANDLE;
        if (vk_.AllocateDescriptorSets(device_, &info, &s) == VK_SUCCESS) return s;
    }
    return VK_NULL_HANDLE;
}

// Brings set 1 up to date. May interrupt the pass when a texture still needs a barrier.
bool VulkanDevice::bind_resources(BindPoint& b, const VulkanProgram& p) {
    const Reflection& info = p.info;
    const uint64_t used = info.used;
    const bool graphics = &b == &graphics_;
    uint64_t write = graphics ? b.dirty & used : used; // dispatches are few: no need to be clever
    if (b.layout != p.layout) { b.dirty = ~uint64_t(0); write = used; } // another layout disturbs the whole set
    if (b.program != p.serial) {
        for (uint64_t bits = used & kTextureBits & ~write; bits; bits &= bits - 1) {
            const uint32_t i = uint32_t(std::countr_zero(bits));
            if (b.kinds[i] != info.textures[i]) write |= uint64_t(1) << i;
        }
        b.program = p.serial;
    }
    if (graphics && depth_slots_ & used) {
        // The depth target is read as a texture: fine as long as nothing writes it.
        write |= depth_slots_ & used;
        if (!writes_depth_ && !depth_read_only_) {
            if (rendering_) suspend_rendering();
            depth_read_only_ = true;
        }
    }
    write |= used & kImageBits;
    if (!write) return true;

    const auto needs_barrier = [&] { if (rendering_) suspend_rendering(); };
    std::array<VulkanTexture*, kImages> stored{};
    for (uint64_t bits = used & kImageBits; bits; bits &= bits - 1) {
        const uint32_t i = uint32_t(std::countr_zero(bits)) - kImageBinding;
        VulkanTexture* t = vk(images_[i].texture.get());
        if (!t || !t->desc().storage || images_[i].level >= t->desc().levels) { log::error(Cat::Renderer, "a shader needs image {}, but no storage texture is set", i); return false; }
        stored[i] = t;
    }
    for (uint32_t i = 0; i < kImages && used & kImageBits; ++i) {
        VulkanTexture* t = stored[i];
        if (!t || (rendering_ && t->state.layout == VK_IMAGE_LAYOUT_GENERAL)) continue;
        if (std::find(stored.begin(), stored.begin() + i, t) != stored.begin() + i) continue; // another level of a texture that was handled
        bool writes = false;
        for (uint32_t j = i; j < kImages; ++j) writes |= stored[j] == t && info.written >> (kImageBinding + j) & 1;
        needs_barrier();
        transition(*t, VK_IMAGE_LAYOUT_GENERAL, kShaderStages, VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_SAMPLED_READ_BIT | (writes ? VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT : 0));
    }

    std::array<VkWriteDescriptorSet, kBindings> writes;
    std::array<VkDescriptorImageInfo, kBindings> images;
    std::array<VkDescriptorBufferInfo, kStorages> buffers;
    VkWriteDescriptorSetAccelerationStructureKHR structure{.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR, .accelerationStructureCount = 1};
    VkAccelerationStructureKHR scene = VK_NULL_HANDLE;
    uint32_t n = 0;
    const uint64_t listed = p.layout->push ? write : used; // a set from a pool is new and needs everything
    uint64_t again = 0;                                    // must be looked at again next time
    for (uint64_t bits = listed; bits; bits &= bits - 1) {
        const uint32_t binding = uint32_t(std::countr_zero(bits));
        const uint64_t bit = uint64_t(1) << binding;
        VkWriteDescriptorSet& w = writes[n++];
        w = {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstBinding = binding, .descriptorCount = 1};
        if (binding < kStorageBinding) {
            const TextureBinding& bound = textures_[binding];
            const SampledKind kind = info.textures[binding];
            VulkanTexture* t = vk(bound.texture.get());
            const auto suitable = [&] {
                if (!t->desc().sampled || t->kind.dim != kind.dim) return false;
                return t->kind.type == SampledType::Shadow ? kind.type != SampledType::Uint : t->kind.type == kind.type;
            };
            if (t && !suitable()) t = nullptr;
            VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
            if (t && graphics && t->attached && !(t == pass_.depth.texture && depth_read_only_)) { // reads its own target
                t = nullptr;
                feedback_slots_ |= uint32_t(bit);
            }
            if (!t) {
                t = substitute(kind);
                if (!t) return false;
            }
            if (std::ranges::contains(stored, t)) {
                layout = VK_IMAGE_LAYOUT_GENERAL;
                again |= bit;
            } else {
                layout = t->rest();
                if (t->state.layout != layout && !t->attached) { needs_barrier(); to_rest(*t); }
            }
            images[binding] = {sampler(bound.sampler, kind.type == SampledType::Shadow, t->linear), t->sampled[bound.srgb], layout};
            w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            w.pImageInfo = &images[binding];
            b.kinds[binding] = kind;
        } else if (binding < kImageBinding) {
            const uint32_t i = binding - kStorageBinding;
            const BufferBinding& bound = storages_[i];
            VulkanBuffer* buffer = vk(bound.buffer ? bound.buffer.get() : zero_.get());
            buffers[i] = {buffer->buffer, bound.offset, bound.buffer && bound.size ? bound.size : VK_WHOLE_SIZE};
            w.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            w.pBufferInfo = &buffers[i];
        } else if (binding < kSceneBinding) {
            const uint32_t i = binding - kImageBinding;
            images[binding] = {VK_NULL_HANDLE, level_view(*vk(images_[i].texture.get()), images_[i].level, 0, true), VK_IMAGE_LAYOUT_GENERAL};
            w.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
            w.pImageInfo = &images[binding];
        } else {
            if (!scene_) { log::error(Cat::Renderer, "a shader needs a ray tracing scene, but none is set"); return false; }
            scene = static_cast<VulkanStructure*>(scene_.get())->handle;
            structure.pAccelerationStructures = &scene;
            w.descriptorType = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
            w.pNext = &structure;
        }
    }
    cmd();
    if (p.layout->push) {
        vk_.CmdPushDescriptorSetKHR(cmd(), b.point, p.layout->layout, 1, n, writes.data());
    } else {
        const VkDescriptorSet set = allocate_set(p.layout->set);
        if (!set) return false;
        for (uint32_t i = 0; i < n; ++i) writes[i].dstSet = set;
        vk_.UpdateDescriptorSets(device_, n, writes.data(), 0, nullptr);
        vk_.CmdBindDescriptorSets(cmd(), b.point, p.layout->layout, 1, 1, &set, 0, nullptr);
    }
    if (graphics) b.dirty = (b.dirty & ~write) | again;
    b.layout = p.layout;
    return true;
}

// ---- draws ------------------------------------------------------------------------------------------
void VulkanDevice::bind_vertex_buffers() {
    const uint32_t wanted = streams_dirty_ & input_.streams;
    streams_dirty_ &= ~input_.streams;
    for (uint32_t left = wanted; left;) {
        const uint32_t first = uint32_t(std::countr_zero(left)), count = uint32_t(std::countr_one(left >> first));
        std::array<VkBuffer, kMaxStreams> buffers;
        std::array<VkDeviceSize, kMaxStreams> offsets, strides;
        for (uint32_t i = 0; i < count; ++i) {
            const uint32_t s = first + i;
            const BufferBinding& b = streams_[s];
            if (int(s) == input_.default_stream) buffers[i] = vk(zero_.get())->buffer, offsets[i] = uniform_range_;
            else if (b.buffer) buffers[i] = vk(b.buffer.get())->buffer, offsets[i] = b.offset;
            else buffers[i] = vk(zero_.get())->buffer, offsets[i] = 0;
            strides[i] = input_.strides[s];
        }
        vk_.CmdBindVertexBuffers2(cmd(), first, count, buffers.data(), offsets.data(), nullptr, features_.dynamic_input ? nullptr : strides.data());
        left &= ~(((1u << count) - 1) << first);
    }
}

bool VulkanDevice::prepare_draw() {
    if (!pass_open_ || lost_ || !program_) return false;
    if (!viewport_fits_ || !scissor_.extent.width || !scissor_.extent.height) return false;
    const auto& p = static_cast<const VulkanProgram&>(*program_.get());
    if (depth_read_only_ && writes_depth_) {
        if (rendering_) suspend_rendering();
        depth_read_only_ = false;
    }
    cmd();
    // Substitutes and barriers may interrupt the pass, so descriptors come before the pass goes on.
    if (p.info.used && !bind_resources(graphics_, p)) return false;
    if (!rendering_) start_rendering();
    if (pipeline_dirty_ && !select_pipeline()) return false;
    bind_uniforms(graphics_, p);
    apply_state();
    if (streams_dirty_ & input_.streams) bind_vertex_buffers();
    if (!active_queries_.empty() && open_segment_ < 0) open_segment();
    if (p.info.written & kStorageBits)
        for (uint32_t i = 0; i < kStorages; ++i)
            if (p.info.written >> (kStorageBinding + i) & 1 && storages_[i].buffer) wrote(*vk(storages_[i].buffer.get()), kShaderStages, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    ++statistics_.draws;
    return true;
}
void VulkanDevice::draw(uint32_t first, uint32_t count, uint32_t instances) {
    if (count && instances && prepare_draw()) vk_.CmdDraw(cmd(), count, instances, first, 0);
}
void VulkanDevice::draw_indexed(uint32_t first, uint32_t count, int32_t base_vertex, uint32_t instances) {
    if (!count || !instances || !index_.buffer || !prepare_draw()) return;
    if (index_dirty_) {
        vk_.CmdBindIndexBuffer(cmd(), vk(index_.buffer.get())->buffer, index_.offset, index32_ ? VK_INDEX_TYPE_UINT32 : VK_INDEX_TYPE_UINT16);
        index_dirty_ = false;
    }
    vk_.CmdDrawIndexed(cmd(), count, instances, first, base_vertex, 0);
}

void VulkanDevice::dispatch(Program* program, uint32_t x, uint32_t y, uint32_t z) {
    if (!program || lost_) return;
    const auto& p = static_cast<const VulkanProgram&>(*program);
    if (!p.compute) { log::error(Cat::Renderer, "dispatch of a program that is not a compute program"); return; }
    outside();
    if (p.info.used && !bind_resources(compute_, p)) return;
    bind_uniforms(compute_, p);
    const auto access = [&](const BufferBinding& bound, bool writes) {
        if (!bound.buffer) return;
        VulkanBuffer& b = *vk(bound.buffer.get());
        if (writes) before_write(b);
        else if (b.written == epoch_) memory_barrier();
    };
    const auto each = [&](auto f) {
        for (uint32_t i = 0; i < kUniforms; ++i) if (p.info.uniforms >> i & 1) f(uniforms_[i], false);
        for (uint32_t i = 0; i < kStorages; ++i) if (p.info.used >> (kStorageBinding + i) & 1) f(storages_[i], p.info.written >> (kStorageBinding + i) & 1);
    };
    each(access);
    if (p.info.used & kSceneBit && written_stages_) memory_barrier();
    each([&](const BufferBinding& bound, bool writes) {
        if (!bound.buffer) return;
        vk(bound.buffer.get())->read = epoch_;
        if (writes) wrote(*vk(bound.buffer.get()), VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    });
    flush_barriers();
    vk_.CmdBindPipeline(cmd(), VK_PIPELINE_BIND_POINT_COMPUTE, p.compute);
    vk_.CmdDispatch(cmd(), x, y, z);
}

// ---- copies -----------------------------------------------------------------------------------------
void VulkanDevice::update_buffer(Buffer* to, uint64_t offset, std::span<const std::byte> data) {
    if (!to || data.empty() || lost_) return;
    if (offset + data.size() > to->desc().size) { log::error(Cat::Renderer, "update_buffer: {} bytes at {} in a buffer of {}", data.size(), offset, to->desc().size); return; }
    Slice from;
    std::byte* p = staging_.allocate(data.size(), from);
    if (!p) return;
    std::memcpy(p, data.data(), data.size());
    statistics_.uploaded_bytes += data.size();
    copy_buffer(from, {to, offset, data.size()});
}
void VulkanDevice::copy_buffer(Slice from, Slice to) {
    const uint64_t size = std::min(from.size, to.size);
    if (!from.buffer || !to.buffer || !size || lost_) return;
    outside();
    VulkanBuffer &a = *vk(from.buffer), &b = *vk(to.buffer);
    before_write(b);
    if (a.written == epoch_) memory_barrier();
    flush_barriers();
    const VkBufferCopy region{from.offset, to.offset, size};
    vk_.CmdCopyBuffer(cmd(), a.buffer, b.buffer, 1, &region);
    a.read = epoch_;
    wrote(b, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
}

void VulkanDevice::update_texture(Texture* to, const Region& r, std::span<const std::byte> data, uint32_t row_pitch) {
    if (!to || lost_) return;
    VulkanTexture& t = *vk(to);
    const Format format = t.desc().format;
    if (!inside(t, r) || t.desc().samples > 1 || is_depth(format)) { log::error(Cat::Renderer, "update_texture: region or format cannot be written"); return; }
    const uint32_t block = is_compressed(format) ? 4 : 1;
    const uint64_t row = uint64_t(r.width + block - 1) / block * block_bytes(format), rows = uint64_t(r.height + block - 1) / block * r.depth;
    if (row_pitch < row || data.size() < row_pitch * (rows - 1) + row) { log::error(Cat::Renderer, "update_texture: {} bytes with a pitch of {} are too few", data.size(), row_pitch); return; }
    Slice from;
    std::byte* p = staging_.allocate(row * rows, from);
    if (!p) return;
    if (row_pitch == row) std::memcpy(p, data.data(), row * rows);
    else for (uint64_t y = 0; y < rows; ++y) std::memcpy(p + y * row, data.data() + y * row_pitch, row);
    statistics_.uploaded_bytes += row * rows;
    outside();
    transition(t, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    flush_barriers();
    VkBufferImageCopy copy{.bufferOffset = from.offset, .imageSubresource = layers_of(t, r, t.aspect), .imageOffset = offset_of(r), .imageExtent = extent_of(t, r)};
    vk_.CmdCopyBufferToImage(cmd(), vk(from.buffer)->buffer, t.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
}

void VulkanDevice::copy_texture(Texture* from, const Region& a, Texture* to, const Region& b) {
    if (!from || !to || lost_) return;
    VulkanTexture &f = *vk(from), &t = *vk(to);
    if (!inside(f, a) || !inside(t, b) || f.format != t.format || f.desc().samples != t.desc().samples) { log::error(Cat::Renderer, "copy_texture: regions or formats do not fit"); return; }
    outside();
    const bool same = &f == &t;
    const VkImageLayout source = same ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, target = same ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    if (!same) transition(f, source, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    transition(t, target, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT | (same ? VK_ACCESS_2_TRANSFER_READ_BIT : 0));
    flush_barriers();
    const VkImageCopy copy{layers_of(f, a, f.aspect), offset_of(a), layers_of(t, b, t.aspect), offset_of(b), extent_of(f, a)};
    vk_.CmdCopyImage(cmd(), f.image, source, t.image, target, 1, &copy);
}

void VulkanDevice::blit_texture(Texture* from, const Region& a, Texture* to, const Region& b, Filter filter) {
    if (!from || !to || lost_) return;
    VulkanTexture &f = *vk(from), &t = *vk(to);
    if (!inside(f, a) || !inside(t, b) || f.desc().samples > 1 || t.desc().samples > 1) { log::error(Cat::Renderer, "blit_texture: the regions do not fit"); return; }
    VkFormatProperties pf, pt;
    vk_.GetPhysicalDeviceFormatProperties(gpu_, f.format, &pf);
    vk_.GetPhysicalDeviceFormatProperties(gpu_, t.format, &pt);
    if (!(pf.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_SRC_BIT) || !(pt.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_DST_BIT) || (f.aspect != t.aspect)) {
        log::error(Cat::Renderer, "blit_texture: not possible from format {} to {}", int(f.desc().format), int(t.desc().format));
        return;
    }
    outside();
    const bool same = &f == &t, linear = filter == Filter::Linear && f.linear && !is_depth(f.desc().format);
    const VkImageLayout source = same ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, target = same ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    if (!same) transition(f, source, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    transition(t, target, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT | (same ? VK_ACCESS_2_TRANSFER_READ_BIT : 0));
    flush_barriers();
    const auto end = [](const VulkanTexture& x, const Region& r) { const VkExtent3D e = extent_of(x, r); return VkOffset3D{int32_t(r.x + e.width), int32_t(r.y + e.height), int32_t(r.z + e.depth)}; };
    const VkImageBlit blit{layers_of(f, a, f.aspect), {offset_of(a), end(f, a)}, layers_of(t, b, t.aspect), {offset_of(b), end(t, b)}};
    vk_.CmdBlitImage(cmd(), f.image, source, t.image, target, 1, &blit, linear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST);
}

void VulkanDevice::resolve_texture(Texture* from, Texture* to) {
    if (!from || !to || lost_) return;
    VulkanTexture &f = *vk(from), &t = *vk(to);
    if (f.format != t.format || f.desc().width != t.desc().width || f.desc().height != t.desc().height || t.desc().samples > 1 ||
        (f.desc().samples > 1 && is_depth(f.desc().format) && !(f.desc().target && t.desc().target))) { log::error(Cat::Renderer, "resolve_texture: the textures do not fit"); return; }
    if (f.desc().samples == 1) { copy_texture(from, {.width = f.width(), .height = f.height()}, to, {.width = f.width(), .height = f.height()}); return; }
    outside();
    if (!is_depth(f.desc().format)) {
        transition(f, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
        transition(t, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
        flush_barriers();
        const Region whole;
        const VkImageResolve r{layers_of(f, whole, f.aspect), {}, layers_of(t, whole, t.aspect), {}, {f.width(), f.height(), 1}};
        vk_.CmdResolveImage(cmd(), f.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, t.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
        return;
    }
    // Only a pass can resolve depth.
    transition(f, kDepthTarget.layout, kDepthTarget.stages, kDepthTarget.access);
    transition(t, kDepthTarget.layout, kDepthTarget.stages, kDepthTarget.access);
    flush_barriers();
    VkRenderingAttachmentInfo depth{.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = level_view(f, 0, 0, false), .imageLayout = kDepthTarget.layout,
                                    .resolveMode = VK_RESOLVE_MODE_SAMPLE_ZERO_BIT, .resolveImageView = level_view(t, 0, 0, false), .resolveImageLayout = kDepthTarget.layout,
                                    .loadOp = VK_ATTACHMENT_LOAD_OP_LOAD, .storeOp = VK_ATTACHMENT_STORE_OP_STORE};
    VkRenderingInfo info{.sType = VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = {{0, 0}, {f.width(), f.height()}}, .layerCount = 1, .pDepthAttachment = &depth};
    if (has_stencil(f.desc().format)) info.pStencilAttachment = &depth;
    vk_.CmdBeginRendering(cmd(), &info);
    vk_.CmdEndRendering(cmd());
}

void VulkanDevice::generate_mips(Texture* texture) {
    if (!texture || lost_ || texture->desc().levels < 2) return;
    VulkanTexture& t = *vk(texture);
    VkFormatProperties p;
    vk_.GetPhysicalDeviceFormatProperties(gpu_, t.format, &p);
    constexpr VkFormatFeatureFlags need = VK_FORMAT_FEATURE_BLIT_SRC_BIT | VK_FORMAT_FEATURE_BLIT_DST_BIT;
    if ((p.optimalTilingFeatures & need) != need || t.desc().samples > 1) { log::error(Cat::Renderer, "generate_mips: not possible for format {}", int(t.desc().format)); return; }
    outside();
    constexpr VkPipelineStageFlags2 stage = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
    transition(t, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, stage, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    flush_barriers();
    VkImageMemoryBarrier2 b{.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2, .srcStageMask = stage, .srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT, .dstStageMask = stage,
                            .dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT, .oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, .newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                            .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .image = t.image};
    const VkDependencyInfo info{.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO, .imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &b};
    const bool volume = t.desc().kind == TextureKind::Tex3D;
    const auto size = [&](uint32_t l) { return VkOffset3D{int32_t(t.width(l)), int32_t(t.height(l)), volume ? int32_t(std::max(1u, t.desc().depth >> l)) : 1}; };
    for (uint32_t l = 1; l < t.desc().levels; ++l) {
        b.subresourceRange = {t.aspect, l - 1, 1, 0, t.layers};
        vk_.CmdPipelineBarrier2(cmd(), &info);
        const VkImageBlit blit{{t.aspect, l - 1, 0, t.layers}, {{}, size(l - 1)}, {t.aspect, l, 0, t.layers}, {{}, size(l)}};
        vk_.CmdBlitImage(cmd(), t.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, t.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, t.linear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST);
    }
    std::swap(b.oldLayout, b.newLayout);           // all levels share one state again
    b.srcAccessMask = 0;
    b.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    b.subresourceRange = {t.aspect, 0, t.desc().levels - 1, 0, t.layers};
    vk_.CmdPipelineBarrier2(cmd(), &info);
}

void VulkanDevice::clear_texture(Texture* texture, std::array<float, 4> c) {
    if (!texture || lost_) return;
    VulkanTexture& t = *vk(texture);
    if (is_compressed(t.desc().format)) { log::error(Cat::Renderer, "clear_texture: the format is compressed"); return; }
    outside();
    transition(t, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, true);
    flush_barriers();
    const VkImageSubresourceRange all{t.aspect, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS};
    if (is_depth(t.desc().format)) {
        const VkClearDepthStencilValue v{std::clamp(c[0], 0.f, 1.f), 0};
        vk_.CmdClearDepthStencilImage(cmd(), t.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &v, 1, &all);
    } else {
        const VkClearColorValue v = clear_value(t.desc().format, c);
        vk_.CmdClearColorImage(cmd(), t.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &v, 1, &all);
    }
}

std::vector<std::byte> VulkanDevice::read_texture(Texture* texture, const Region& r) {
    if (!texture) return {};
    VulkanTexture& t = *vk(texture);
    if (!inside(t, r)) { log::error(Cat::Renderer, "read_texture: the region is outside the texture"); return {}; }
    const Format format = t.desc().format;
    if (t.desc().samples > 1) {
        TextureDesc d = t.desc();
        d.samples = 1;
        d.target = true;
        const Ref<Texture> plain = create_texture(d);
        resolve_texture(texture, plain.get());
        return plain ? read_texture(plain.get(), r) : std::vector<std::byte>();
    }
    const bool depth = is_depth(format);
    const uint32_t block = is_compressed(format) ? 4 : 1;
    const size_t texels = size_t(r.width + block - 1) / block * (size_t(r.height + block - 1) / block) * r.depth;
    std::vector<std::byte> out(texels * (depth ? 4 : block_bytes(format)));
    if (lost_) return out;
    if (!readback_ || readback_->desc().size < out.size()) {
        readback_ = make_buffer(std::max<uint64_t>(out.size(), 1 << 20), 0, VMA_MEMORY_USAGE_AUTO, VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT, VK_MEMORY_PROPERTY_HOST_CACHED_BIT, "readback");
        if (!readback_) return out;
    }
    outside();
    transition(t, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    flush_barriers();
    const VkBufferImageCopy copy{.imageSubresource = layers_of(t, r, depth ? VkImageAspectFlags(VK_IMAGE_ASPECT_DEPTH_BIT) : t.aspect), .imageOffset = offset_of(r), .imageExtent = extent_of(t, r)};
    const VulkanBuffer& to = *vk(readback_.get());
    vk_.CmdCopyImageToBuffer(cmd(), t.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, to.buffer, 1, &copy);
    VkMemoryBarrier2 host{.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2, .srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT, .srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT,
                          .dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT, .dstAccessMask = VK_ACCESS_2_HOST_READ_BIT};
    const VkDependencyInfo info{.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO, .memoryBarrierCount = 1, .pMemoryBarriers = &host};
    vk_.CmdPipelineBarrier2(cmd(), &info);
    flush();
    if (lost_) return out;
    if (!depth || t.format == VK_FORMAT_D32_SFLOAT || t.format == VK_FORMAT_D32_SFLOAT_S8_UINT) {
        std::memcpy(out.data(), to.mapped, out.size());
    } else {
        float* f = reinterpret_cast<float*>(out.data());
        if (t.format == VK_FORMAT_D16_UNORM) for (size_t i = 0; i < texels; ++i) f[i] = float(reinterpret_cast<const uint16_t*>(to.mapped)[i]) / 65535.f;
        else for (size_t i = 0; i < texels; ++i) f[i] = float(double(reinterpret_cast<const uint32_t*>(to.mapped)[i] & 0xffffff) / 16777215.0);
    }
    return out;
}

// ---- queries ----------------------------------------------------------------------------------------
uint32_t VulkanDevice::begin_query() {
    close_segment();
    uint32_t q;
    if (free_queries_.empty()) {
        q = uint32_t(queries_.size());
        queries_.emplace_back();
    } else {
        q = free_queries_.back();
        free_queries_.pop_back();
    }
    queries_[q].used = queries_[q].active = true;
    active_queries_.push_back(q);
    return q + 1;
}
void VulkanDevice::end_query(uint32_t handle) {
    if (!handle || handle > queries_.size() || !queries_[handle - 1].active) return;
    close_segment();
    queries_[handle - 1].active = false;
    std::erase(active_queries_, handle - 1);
}
void VulkanDevice::open_segment() {
    if (free_segments_.empty()) {
        VkQueryPoolCreateInfo info{.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, .queryType = VK_QUERY_TYPE_OCCLUSION, .queryCount = kSegmentsPerPool};
        VkQueryPool pool = VK_NULL_HANDLE;
        if (!check(vk_.CreateQueryPool(device_, &info, nullptr, &pool), "vkCreateQueryPool")) return;
        vk_.ResetQueryPool(device_, pool, 0, kSegmentsPerPool);
        const uint32_t first = uint32_t(segment_pools_.size()) * kSegmentsPerPool;
        segment_pools_.push_back(pool);
        segments_.resize(first + kSegmentsPerPool);
        for (uint32_t i = kSegmentsPerPool; i--;) free_segments_.push_back(first + i);
    }
    const uint32_t s = free_segments_.back();
    free_segments_.pop_back();
    vk_.CmdBeginQuery(cmd(), segment_pools_[s / kSegmentsPerPool], s % kSegmentsPerPool, VK_QUERY_CONTROL_PRECISE_BIT);
    segments_[s] = {uint32_t(active_queries_.size()), next_value_};
    for (const uint32_t q : active_queries_) queries_[q].segments.push_back(s);
    open_segment_ = s;
}
void VulkanDevice::close_segment() {
    if (open_segment_ < 0) return;
    vk_.CmdEndQuery(cmd(), segment_pools_[size_t(open_segment_) / kSegmentsPerPool], uint32_t(open_segment_) % kSegmentsPerPool);
    open_segment_ = -1;
}
bool VulkanDevice::query_result(uint32_t handle, uint64_t& samples, bool block) {
    if (!handle || handle > queries_.size() || !queries_[handle - 1].used || queries_[handle - 1].active) return false;
    Query& q = queries_[handle - 1];
    uint64_t last = 0;
    for (const uint32_t s : q.segments) last = std::max(last, segments_[s].value);
    if (last > completed_ && !lost_) {
        if (block) wait(last);
        else refresh_completed();
        if (last > completed_ && !lost_) return false;
    }
    samples = 0;
    for (const uint32_t s : q.segments) {
        const VkQueryPool pool = segment_pools_[s / kSegmentsPerPool];
        const uint32_t index = s % kSegmentsPerPool;
        uint64_t n = 0;
        if (!lost_ && vk_.GetQueryPoolResults(device_, pool, index, 1, 8, &n, 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) samples += n;
        if (--segments_[s].references == 0) {
            if (!lost_) vk_.ResetQueryPool(device_, pool, index, 1);
            free_segments_.push_back(s);
        }
    }
    q = {};
    free_queries_.push_back(handle - 1);
    return true;
}

// ---- scopes -----------------------------------------------------------------------------------------
void VulkanDevice::begin_scope(const char* name) {
    if (lost_) return;
    if (features_.debug) {
        const VkDebugUtilsLabelEXT label{.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT, .pLabelName = name ? name : ""};
        vk_.CmdBeginDebugUtilsLabelEXT(cmd(), &label);
    }
    FrameTimes& t = frame_times_[frame_ % kFramesInFlight];
    uint32_t scope = kMaxScopes;
    if (in_frame_ && t.pool && t.names.size() < kMaxScopes) {
        scope = uint32_t(t.names.size());
        t.names.emplace_back(name ? name : "");
        vk_.CmdWriteTimestamp2(cmd(), VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, t.pool, scope * 2);
    }
    open_scopes_.push_back(scope);
}
void VulkanDevice::end_scope() {
    if (open_scopes_.empty()) return;
    const uint32_t scope = open_scopes_.back();
    open_scopes_.pop_back();
    if (lost_) return;
    if (scope < kMaxScopes) vk_.CmdWriteTimestamp2(cmd(), VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, frame_times_[frame_ % kFramesInFlight].pool, scope * 2 + 1);
    if (features_.debug) vk_.CmdEndDebugUtilsLabelEXT(cmd());
}
} // namespace xmn::gpu
