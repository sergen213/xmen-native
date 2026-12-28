#include "zge/loading_picture.h"
#include "zge/picture_textures.h"
#include "zge/device.h"
#include "zge/files.h"
#include "zge/math.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/shader_state.h"
#include <cstdio>
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
struct PictureVertex { float x, y, z, w; uint32_t colour; float u, v; };
struct Quad { PictureVertex v[4]; };
struct LevelDescription { uint32_t words[8]; };
struct Locked { int32_t pitch; addr bits; };
struct Path { char text[0x100]; };
enum Slot : uint32_t { Release = 2, GetLevelDescription = 17, Lock = 19, Unlock = 20, CreateTexture = 23 }; // of a texture; CreateTexture of the device
constexpr uint32_t kStrip = 5, kArgb = 0x15, kManaged = 1, kSameAccess = 2;
constexpr uint32_t kBright = 0xffff0000, kFaded = 0x20ff0000, kWhite = 0xffffffff;

uint32_t& stop_requested_inverse() { return ref<uint32_t>(original::kPictureThreadRuns); }
addr& thread() { return ref<addr>(original::kPictureThread); }
addr& picture() { return ref<addr>(original::kPictureTexture); }
addr& semaphore() { return ref<addr>(original::kDeviceSemaphore); }
float& seconds() { return ref<float>(original::kPictureSeconds); }

// A method of a Direct3D object.
template <class... A> int method(addr object, uint32_t slot, A... args) {
    return port::Original<int(addr, A...)>::call(ref<addr>(ref<addr>(object) + slot * 4), port::Convention::Stdcall, object, args...);
}
template <class R, class... A> R windows(addr import, A... args) { return port::Original<R(A...)>::call(ref<addr>(import), port::Convention::Stdcall, args...); }
int release_semaphore(addr s, uint32_t* before) { return windows<int>(original::kReleaseSemaphore, s, 1u, before); }
void wait_for(addr handle) { windows<uint32_t>(original::kWaitForObject, handle, ~0u); }
void sleep(uint32_t milliseconds) { windows<void>(original::kSleepImport, milliseconds); }

void use_texture(uint32_t stage, addr texture) {        // unless the device has it already
    if (device::texture(stage) != texture || ref<uint8_t>(original::kTexturesLost)) device::set_texture(stage, texture);
}
void draw_bar(Quad& q, float left, float right, uint32_t left_colour, uint32_t right_colour) {
    q.v[0] = {left, 480, 1, 1, left_colour, 0, 0};
    q.v[1] = {left, 0, 1, 1, left_colour, 0, 0};
    q.v[2] = {right, 480, 1, 1, right_colour, 0, 0};
    q.v[3] = {right, 0, 1, 1, right_colour, 0, 0};
    device::draw(kStrip, 2, q.v, sizeof(PictureVertex));
}
// What the picture needs of the device, whatever was set before.
void set_up_device() {
    device::forget_states();
    auto* const shader = ptr<ShaderState>(ref<addr>(original::kDrawState));
    shader->forget_shader();
    constexpr struct { uint32_t state, value; } kStates[] = {{7, 0}, {14, 0}, {27, 1}, {15, 0}, {171, 1}, {19, 5}, {20, 6}, {22, 1}};
    for (const auto& s : kStates) device::set_state(s.state, s.value);
    const addr at = guest::to_guest(shader);
    if (shader->scale_is_one[0]) {
        ref<float>(at + 0x90) = 1;
        ref<float>(at + 0x94) = 1;
        shader->set_constants(0x26, ptr<Vector>(at + 0x90), 1);
    }
    shader->scale_is_one[0] = 0;
    for (uint32_t stage = 0; stage < 4; ++stage) use_texture(stage, 0);
    constexpr struct { uint32_t state, value; } kSampler[] = {{1, 3}, {2, 3}};
    for (const auto& s : kSampler) device::set_sampler(0, s.state, s.value);
    constexpr struct { uint32_t stage, state, value; } kStages[] = {{0, 1, 4}, {0, 2, 2}, {0, 3, 0}, {0, 4, 4}, {0, 5, 2}, {0, 6, 0}};
    for (const auto& s : kStages) device::set_stage(s.stage, s.state, s.value);
    constexpr struct { uint32_t state, value; } kFilters[] = {{6, 2}, {5, 2}, {7, 2}};
    for (const auto& s : kFilters) device::set_sampler(0, s.state, s.value);
    for (uint32_t stage = 1; stage < 4; ++stage) for (const uint32_t state : {1u, 4u}) device::set_stage(stage, state, 1);
    device::set_state(195, 0);
}
} // namespace

void draw_loading_picture() {
    device::begin_scene();
    const port::Temporary<LevelDescription> description;
    method(picture(), GetLevelDescription, 0u, &*description);
    set_up_device();
    static const float kTwo = 2.0f, kOne = 1.0f, kAcross = 580.0f, kWidth = 30.0f, kStep = 0.016666668f;
    float t = seconds();
    if (t > kTwo) {
        do t -= kTwo;
        while (t > kTwo);
        seconds() = t;
    }
    if (t > kOne) t = kTwo - t;
    const float x = t * kAcross + kWidth;
    if (!ref<uint8_t>(original::kPictureStreamSet)) {
        port::virtual_call<int>(ptr(ref<addr>(ref<addr>(original::kPictureStreamOwner))), 11, 0u, 0u, 0u);
        ref<uint8_t>(original::kPictureStreamSet) = 1;
    }
    auto* const shader = ptr<ShaderState>(ref<addr>(original::kDrawState));
    shader->use_shader(0, 0, 1);
    const port::Temporary<Quad> quad;
    draw_bar(*quad, x - kWidth, x, kFaded, kBright);
    draw_bar(*quad, x, x + kWidth, kBright, kFaded);
    use_texture(0, picture());
    const float width = float(ref<int32_t>(original::kBackWidth)), height = float(ref<int32_t>(original::kBackHeight));
    quad->v[0] = {0, height, 1, 1, kWhite, 0, 1};
    quad->v[1] = {0, 0, 1, 1, kWhite, 0, 0};
    quad->v[2] = {width, height, 1, 1, kWhite, 1, 1};
    quad->v[3] = {width, 0, 1, 1, kWhite, 1, 0};
    shader->use_shader(0, 0, 1);
    device::draw(kStrip, 2, quad->v, sizeof(PictureVertex));
    use_texture(0, 0);
    device::end_scene();
    device::show();
    device::clear(1, 0);
    seconds() = seconds() + kStep;
}
uint32_t loading_picture_thread(addr own_handle) {
    const port::Temporary<uint32_t> before;
    *before = 0;
    bool runs;
    do {
        wait_for(semaphore());
        runs = stop_requested_inverse() != 0;
        draw_loading_picture();
        release_semaphore(semaphore(), &*before);
        sleep(15);
    } while (runs);
    wait_for(semaphore());
    windows<int>(original::kCloseHandle, own_handle);
    const addr s = semaphore();
    thread() = 0;
    semaphore() = 0;
    release_semaphore(s, &*before);
    return 0;
}
int show_loading_picture(const char* file, uint32_t width, uint32_t height, uint32_t bits) {
    const size_t length = std::strlen(file);
    if (length && (file[length - 1] == 'W' || file[length - 1] == 'w')) {
        if (File* const f = open(file, 1)) {
            const uint32_t pixel = bits >> 3, row = pixel * width, total = row * height;
            auto* const raw = static_cast<uint8_t*>(engine_heap().allocate_high(16, total)); // the only caller asks for 512 x 448 or 512
            read(f, raw, total);
            close(f);
            if (method(ref<addr>(original::kDevice), CreateTexture, width, height, 1u, 0u, kArgb, kManaged, &picture(), 0u) < 0) windows<void>(original::kDebugOutput, original::kTextureFailedText);
            ++ref<uint32_t>(original::kTexturesMade);
            const addr texture = picture();
            const port::Temporary<Locked> locked;
            method(texture, Lock, 0u, &*locked, 0u, 0u);
            for (uint32_t y = 0; y < height; ++y) {
                const uint8_t* from = raw + 2 + y * row;
                for (uint32_t x = 0; x < width; ++x, from += pixel) {
                    const uint32_t alpha = bits == 32 ? from[1] : 0xff;
                    ref<uint32_t>(locked->bits + uint32_t(locked->pitch) * y + x * 4) = alpha << 24 | uint32_t(from[-2]) << 16 | uint32_t(from[-1]) << 8 | from[0];
                }
            }
            method(texture, Unlock, 0u);
            engine_heap().release(raw);
        }
    } else {
        const port::Temporary<Path> path;
        std::snprintf(path->text, sizeof path->text, "%s%s", ptr<const char>(original::kPictureFolder), file);
        make_picture_texture_from_file(ref<addr>(original::kDevice), path->text, PictureUse::Whole, &picture());
    }
    seconds() = 0;
    ref<uint32_t>(original::kPictureUnknown) = 0;
    draw_loading_picture();
    const addr self = windows<addr>(original::kCurrentThread);
    const port::Temporary<addr> handle;
    const addr into = windows<addr>(original::kCurrentProcess);
    const addr from = windows<addr>(original::kCurrentProcess);
    windows<int>(original::kDuplicateHandle, from, self, into, &*handle, 0u, 0u, kSameAccess);
    stop_requested_inverse() = 1;
    ref<uint32_t>(original::kPictureGone) = 0;
    semaphore() = windows<addr>(original::kCreateSemaphore, 0u, 1u, 1u, 0u);
    thread() = windows<addr>(original::kCreateThread, 0u, 0x4000u, original::kPictureThreadStart, *handle, 0u, 0u);
    return 1;
}
void end_loading_picture() {
    if (thread()) {
        const addr s = semaphore();
        stop_requested_inverse() = 0;
        release_semaphore(s, nullptr);
        sleep(0);
        bool runs;
        do {
            if (semaphore()) wait_for(semaphore());
            runs = thread() != 0;
            if (semaphore()) release_semaphore(semaphore(), nullptr);
            sleep(0);
        } while (runs);
        ref<uint32_t>(original::kPictureGone) = 1;
    }
    if (!picture()) return;
    for (uint32_t stage = 0; stage < 4; ++stage) use_texture(stage, 0);
    method(picture(), Release);
    picture() = 0;
}
} // namespace xmn::zge
