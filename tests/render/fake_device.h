#pragma once
// A gpu::Device without a GPU. It checks the rules of gpu.h (what may happen inside a pass, reading a bound target, one
// thread), counts and logs the calls, and can pretend to be lost.
#include "gpu/gpu.h"
#include <atomic>
#include <map>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace xmn::render::test {
struct FakeControl {                               // shared with the devices that create_*_device makes
    std::atomic<int> devices{0}, presents{0}, frames{0}, violations{0};
    std::atomic<int> lose_after{-1};               // frames until the device is lost
    std::atomic<int> refuse{0};                    // devices that cannot be opened
    std::atomic<int> hdr_programs{0};              // made for the light of HDR windows
    std::atomic<bool> hdr{false};                  // windows are HDR10 when asked for
    std::atomic<uint64_t> texture_bytes{0}, buffer_bytes{0};
    static FakeControl& get() { static FakeControl c; return c; }
    void reset() { devices = presents = frames = violations = 0; lose_after = -1; refuse = hdr_programs = 0; hdr = false; texture_bytes = buffer_bytes = 0; }
};

struct FakeTexture final : gpu::Texture { explicit FakeTexture(const gpu::TextureDesc& d) : Texture(d) {} };
struct FakeBuffer final : gpu::Buffer {
    explicit FakeBuffer(const gpu::BufferDesc& d) : Buffer(d) {}
};

class FakeDevice final : public gpu::Device {
public:
    explicit FakeDevice(bool log = false);
    ~FakeDevice() override = default;
    std::vector<std::string> calls;                // when logging
    size_t count(std::string_view prefix) const;
    int violations = 0;

    const gpu::DeviceInfo& info() const override { return info_; }
    gpu::Ref<gpu::Texture> create_texture(const gpu::TextureDesc&) override;
    gpu::Ref<gpu::Buffer> create_buffer(const gpu::BufferDesc&) override;
    gpu::Ref<gpu::Program> create_program(const gpu::ProgramDesc&) override;
    gpu::Ref<gpu::Program> create_compute(const gpu::ComputeDesc&) override { return new gpu::Program; }
    void prepare_program(const gpu::ProgramDesc&) override { ++prepared; }
    std::atomic<int> prepared{0};
    const std::string& last_error() const override { return error_; }
    void begin_frame() override;
    void end_frame() override;
    bool lost() const override { return lost_; }
    gpu::Slice upload(std::span<const std::byte>) override;
    void update_buffer(gpu::Buffer*, uint64_t, std::span<const std::byte>) override;
    void copy_buffer(gpu::Slice, gpu::Slice) override { outside("copy_buffer"); }
    void update_texture(gpu::Texture*, const gpu::Region&, std::span<const std::byte>, uint32_t) override;
    void copy_texture(gpu::Texture*, const gpu::Region&, gpu::Texture*, const gpu::Region&) override { outside("copy_texture"); }
    void blit_texture(gpu::Texture*, const gpu::Region&, gpu::Texture*, const gpu::Region&, gpu::Filter) override { outside("blit_texture"); }
    void resolve_texture(gpu::Texture*, gpu::Texture*) override { outside("resolve_texture"); }
    void generate_mips(gpu::Texture*) override { outside("generate_mips"); }
    void clear_texture(gpu::Texture*, std::array<float, 4>) override { outside("clear_texture"); }
    void dispatch(gpu::Program*, uint32_t, uint32_t, uint32_t) override { outside("dispatch"); }
    void begin_pass(const gpu::PassDesc&) override;
    void end_pass() override;
    void set_viewport(const gpu::Viewport&) override { inside("set_viewport"); }
    void set_scissor(const gpu::Rect&) override { inside("set_scissor"); }
    void set_stencil_reference(uint8_t) override { inside("set_stencil_reference"); }
    void set_blend_constant(std::array<float, 4>) override { inside("set_blend_constant"); }
    void set_depth_bias(float, float) override { inside("set_depth_bias"); }
    void set_pipeline(const gpu::PipelineDesc&) override { inside("set_pipeline"); }
    void set_vertex_buffer(uint32_t, gpu::Buffer*, uint64_t) override { inside("set_vertex_buffer"); }
    void set_index_buffer(gpu::Buffer*, uint64_t, bool) override { inside("set_index_buffer"); }
    void clear_attachments(uint32_t, std::array<float, 4>, bool, float, bool, uint8_t, const gpu::Rect&) override { inside("clear_attachments"); }
    void draw(uint32_t, uint32_t, uint32_t) override { on_draw("draw"); }
    void draw_indexed(uint32_t, uint32_t, int32_t, uint32_t) override { on_draw("draw_indexed"); }
    void set_uniforms(uint32_t, const gpu::Slice&) override { any("set_uniforms"); }
    void set_storage(uint32_t, const gpu::Slice&) override { any("set_storage"); }
    void set_texture(uint32_t, gpu::Texture*, const gpu::SamplerDesc&, bool) override;
    void set_image(uint32_t, gpu::Texture*, uint32_t) override { any("set_image"); }
    std::vector<std::byte> read_texture(gpu::Texture*, const gpu::Region&) override;
    void flush() override { any("flush"); }
    uint32_t begin_query() override { inside("begin_query"); return ++query_; }
    void end_query(uint32_t) override { inside("end_query"); }
    bool query_result(uint32_t, uint64_t& samples, bool) override { samples = 100; return true; }
    gpu::Texture* acquire_backbuffer() override;
    void present() override { ++FakeControl::get().presents; any("present"); }
    void set_vsync(bool) override { any("set_vsync"); }
    void window_resized(uint32_t, uint32_t) override {}
    gpu::ColorSpace color_space() const override { return hdr ? gpu::ColorSpace::Hdr10 : gpu::ColorSpace::Srgb; }
    float peak_nits() const override { return hdr ? 800 : 0; }
    bool hdr = false;
    void begin_scope(const char*) override {}
    void end_scope() override {}
    const std::vector<gpu::Timing>& timings() const override { return timings_; }
    gpu::Statistics statistics() const override { return statistics_; }

private:
    void any(const char* name);
    void inside(const char* name);
    void outside(const char* name);
    void on_draw(const char* name);
    void violation(const std::string&);
    gpu::DeviceInfo info_;
    std::string error_;
    bool log_, in_frame_ = false, in_pass_ = false, lost_ = false;
    std::thread::id thread_;
    std::set<const gpu::Texture*> attached_;
    std::map<uint32_t, const gpu::Texture*> bound_;
    gpu::Ref<gpu::Buffer> memory_;
    gpu::Ref<gpu::Texture> window_;
    uint64_t used_ = 0;
    uint32_t query_ = 0;
    std::vector<gpu::Timing> timings_;
    gpu::Statistics statistics_;
};
} // namespace xmn::render::test
