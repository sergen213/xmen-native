#include "fake_device.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <format>

namespace xmn::render::test {
FakeDevice::FakeDevice(bool log) : log_(log), thread_(std::this_thread::get_id()) {
    info_.name = "fake";
    info_.max_samples = 8;
    info_.max_texture_size = 16384;
    info_.software = true;
    memory_ = gpu::Ref<gpu::Buffer>(new FakeBuffer({.size = 1ull << 40}));
    window_ = gpu::Ref<gpu::Texture>(new FakeTexture({.format = gpu::Format::BGRA8, .width = 640, .height = 480, .target = true}));
}
size_t FakeDevice::count(std::string_view prefix) const {
    return size_t(std::ranges::count_if(calls, [&](const std::string& s) { return s.starts_with(prefix); }));
}
void FakeDevice::violation(const std::string& text) {
    ++violations;
    ++FakeControl::get().violations;
    std::fprintf(stderr, "fake device: %s\n", text.c_str());
}
void FakeDevice::any(const char* name) {
    if (std::this_thread::get_id() != thread_) violation(std::string(name) + " from another thread");
    if (log_) calls.push_back(name);
}
void FakeDevice::inside(const char* name) { any(name); if (!in_pass_) violation(std::string(name) + " outside a pass"); }
void FakeDevice::outside(const char* name) {
    any(name);
    if (in_pass_) violation(std::string(name) + " inside a pass");
    if (!in_frame_) violation(std::string(name) + " outside a frame");
}
void FakeDevice::on_draw(const char* name) {
    inside(name);
    ++statistics_.draws;
    for (const auto& [slot, t] : bound_)
        if (attached_.contains(t)) violation(std::format("slot {} is also a target", slot));
}
gpu::Ref<gpu::Texture> FakeDevice::create_texture(const gpu::TextureDesc& d) { any("create_texture"); return new FakeTexture(d); }
gpu::Ref<gpu::Buffer> FakeDevice::create_buffer(const gpu::BufferDesc& d) { any("create_buffer"); return new FakeBuffer(d); }
gpu::Ref<gpu::Program> FakeDevice::create_program(const gpu::ProgramDesc& d) {
    any("create_program");
    if (std::string_view(d.name) == "hdr.frag" || std::string_view(d.name).contains("hdr")) ++FakeControl::get().hdr_programs;
    ++statistics_.programs_created; return new gpu::Program; }
void FakeDevice::begin_frame() {
    any("begin_frame");
    if (in_frame_) violation("begin_frame twice");
    in_frame_ = true;
    bound_.clear();
    statistics_ = {};
    used_ = 0;
}
void FakeDevice::end_frame() {
    any("end_frame");
    if (!in_frame_ || in_pass_) violation("end_frame at the wrong place");
    in_frame_ = false;
    auto& c = FakeControl::get();
    ++c.frames;
    if (c.lose_after >= 0 && c.lose_after-- == 0) lost_ = true;
}
gpu::Slice FakeDevice::upload(std::span<const std::byte> s) {
    any("upload");
    if (!in_frame_) violation("upload outside a frame");
    const uint64_t at = used_;
    used_ = (used_ + s.size() + 255) & ~255ull;
    statistics_.uploaded_bytes += s.size();
    return {memory_.get(), at, s.size()};
}
void FakeDevice::update_buffer(gpu::Buffer* b, uint64_t offset, std::span<const std::byte> s) {
    outside("update_buffer");
    if (offset + s.size() > b->desc().size) violation("update_buffer out of range");
    FakeControl::get().buffer_bytes += s.size();
}
void FakeDevice::update_texture(gpu::Texture*, const gpu::Region&, std::span<const std::byte> s, uint32_t) { outside("update_texture"); FakeControl::get().texture_bytes += s.size(); }
void FakeDevice::begin_pass(const gpu::PassDesc& p) {
    outside("begin_pass");
    if (log_) calls.back() += std::format(" {} color={} depth={}", p.name, int(p.color[0].load), p.depth.texture ? int(p.depth.load) : -1);
    in_pass_ = true;
    ++statistics_.passes;
    for (const auto& a : p.color) if (a.texture) attached_.insert(a.texture);
    if (p.depth.texture) attached_.insert(p.depth.texture);
    if (attached_.empty()) violation("a pass without targets");
    for (const gpu::Texture* t : attached_) if (t->desc().samples != (*attached_.begin())->desc().samples) violation("targets with different sample counts");
}
void FakeDevice::end_pass() { inside("end_pass"); in_pass_ = false; attached_.clear(); }
void FakeDevice::set_texture(uint32_t slot, gpu::Texture* t, const gpu::SamplerDesc&, bool) {
    any("set_texture");
    if (t && t->desc().samples > 1) violation("a multisampled texture cannot be sampled");
    if (t) bound_[slot] = t;
    else bound_.erase(slot);
}
std::vector<std::byte> FakeDevice::read_texture(gpu::Texture* t, const gpu::Region& r) {
    any("read_texture");
    if (in_pass_) violation("read_texture inside a pass");
    return std::vector<std::byte>(size_t(r.width) * r.height * gpu::block_bytes(t->desc().format));
}
gpu::Texture* FakeDevice::acquire_backbuffer() { any("acquire"); return window_.get(); }
} // namespace xmn::render::test

namespace xmn::gpu {
namespace {
std::unique_ptr<Device> open(const DeviceDesc& d, std::string& error) {
    auto& c = render::test::FakeControl::get();
    if (c.refuse > 0) { --c.refuse; error = "refused"; return nullptr; }
    ++c.devices;
    auto device = std::make_unique<render::test::FakeDevice>();
    device->hdr = d.hdr && c.hdr;
    return device;
}
} // namespace
std::unique_ptr<Device> create_vulkan_device(const DeviceDesc& d, std::string& e) { return open(d, e); }
std::unique_ptr<Device> create_opengl_device(const DeviceDesc& d, std::string& e) { return open(d, e); }
} // namespace xmn::gpu
