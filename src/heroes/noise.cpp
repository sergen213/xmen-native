#include "heroes/noise.h"
#include "heroes/objects.h"
#include "heroes/original.h"
#include "zge/memory.h"

namespace xmn::heroes {
namespace {
const float kOne = 1, kHalf = 0.5f;
constexpr uint32_t kLine = 1;                      // dimensions; planes exist in the original, too, but nobody asks for one
x87 random_height() {                              // -1 to 1
    static const float kPart = 9.31322575e-10f;
    uint32_t n = next_random();
    n ^= int32_t(n) < 13;
    return kOne - x87(int32_t(((n * n * 15731 + 789221) * n + 1376312589) & 0x7fffffff)) * kPart;
}
float* new_numbers(uint32_t count) { return static_cast<float*>(zge::operator_new(count * 4)); }
}
void NoiseLayer::create() {
    *this = {1, 1, 1, 100, 0, {}};
    make_room();
}
void NoiseLayer::make_room() {
    if (values) {
        zge::operator_delete(values.get());
        values = {};
    }
    if (dimensions == kLine) count = size;
    else if (dimensions == 2) count = size * size;
    values = keep(new_numbers(count));
    zge::fill_bytes(values.get(), 0, count * 4);
}
void NoiseLayer::destroy() {
    if (!values) return;
    zge::operator_delete(values.get());
    values = {};
}
void NoiseLayer::fill() {
    static const float kPi = 3.14159274f;
    if (dimensions != kLine) return;
    const uint32_t all = knots + 2, parts = all - 1, per_part = size / parts;
    float* const knot = new_numbers(all);
    for (uint32_t i = 0; i < all; ++i) knot[i] = random_height() < largest ? float(random_height()) : largest; // another number, which may be larger
    knot[0] = knot[all - 1] = 0;
    float* to = values.get();
    for (uint32_t k = 0; k < parts; ++k)
        for (uint32_t i = 0; i < per_part; ++i) {
            const x87 next = kOne - zge::cosine(x87(i) / x87(per_part) * kPi) * kHalf; // 0.5 to 1.5: it jumps at each knot
            *to++ = float((kOne - next) * knot[k] + next * knot[k + 1]);
        }
    zge::operator_delete(knot);
}
void NoiseLayer::smooth() {
    static const float kThird = 0.333333343f;
    float* const before = new_numbers(count);
    std::memcpy(before, values.get(), count * 4);
    if (dimensions == kLine)
        for (uint32_t i = 1; i < size - 1; ++i) values.get()[i] = float((x87(before[i - 1]) + before[i] + before[i + 1]) * kThird);
    zge::operator_delete(before);
}

Noise* Noise::create() {
    smooths = 0;
    dimensions = kLine;
    octaves = 5;
    size = 100;
    knots = 3;
    persistence = kHalf;
    strength = 1;
    auto* const layer = static_cast<NoiseLayer*>(zge::operator_new(sizeof(NoiseLayer)));
    if (layer) layer->create();
    sum = keep(layer);
    return this;
}
void Noise::destroy() {
    if (!sum) return;
    sum->destroy();
    zge::operator_delete(sum.get());
    sum = {};
}
void Noise::set(uint32_t smooths_, uint32_t dimensions_, uint32_t octaves_, uint32_t size_, uint32_t knots_, float persistence_, float strength_) {
    smooths = smooths_ & 1;
    dimensions = dimensions_ & 7;
    octaves = octaves_ & 0xff;
    size = size_ & 0xfffff;
    knots = knots_;
    persistence = persistence_;
    strength = strength_;
    const bool other = sum->dimensions != dimensions || sum->size != size;
    sum->knots = knots;
    sum->largest = strength;
    sum->dimensions = dimensions;
    sum->size = size;
    if (other) sum->make_room();
    sum->fill();
}
void Noise::add_octaves() {
    static const float kTwo = 2;
    auto* const layer = static_cast<NoiseLayer*>(zge::operator_new(sizeof(NoiseLayer)));
    if (layer) layer->create();
    for (uint32_t octave = 1; octave < octaves; ++octave) {
        const float exponent = float(octave);
        const uint32_t finer = uint32_t(int64_t(original::power(kTwo, exponent)));
        const float largest = float(original::power(persistence, exponent) * strength);
        const bool other = layer->dimensions != dimensions || layer->size != size;
        layer->largest = largest;
        layer->knots = finer * knots;
        layer->dimensions = dimensions;
        layer->size = size;
        if (other) layer->make_room();
        layer->fill();
        for (uint32_t i = 0; i < sum->count; ++i) sum->values.get()[i] = float(x87(layer->values.get()[i]) + sum->values.get()[i]);
    }
    if (smooths) sum->smooth();
    if (!layer) return;
    layer->destroy();
    zge::operator_delete(layer);
}
} // namespace xmn::heroes
