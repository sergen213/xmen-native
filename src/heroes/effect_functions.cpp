#include "heroes/effect_functions.h"
#include "heroes/original.h"

namespace xmn::heroes {
using namespace original;
namespace {
const float kOne = 1, kNearlyNone = 9.99999975e-05f;
template <class T> T* start(T* f, uint32_t table, EffectFunctionDefinition* d, uint32_t a, uint32_t b) {
    create_effect_function(f, d, a, b);
    f->table = table;
    return f;
}
x87 wave(x87 (*of)(x87), x87 angle) {              // the angle is cut off to 16 bits
    static const float kUnit = 9.58738019e-05f;
    return of(x87(float(x87(int32_t(int16_t(int32_t(int64_t(angle))))) * kUnit)));
}
x87 random_part_of(float range) {                  // of -range to range
    static const float kUnit = 4.65661287e-10f;
    const x87 part = x87(int32_t(next_random() & 0x7fffffff)) * kUnit;
    return (part + part - kOne) * range;
}
}
bool EffectFunction::is_over(float seconds) { return !step_effect_function(this, seconds); }
void EffectFunction::write(float v) { write_effect_number(this, v); }

AdsrFunction* AdsrFunction::create(EffectFunctionDefinition* d, uint32_t a, uint32_t b) {
    start(this, kAdsrTable, d, a, b);
    rise = float(x87(d->parts[0]) * d->seconds);
    const x87 falls = x87(d->parts[1]) * d->seconds;
    fall = float(falls);
    falls_at = float(d->seconds - falls);
    return this;
}
uint32_t AdsrFunction::update(float seconds) {
    if (is_over(seconds)) return 0;
    const EffectFunctionDefinition& d = *source;
    if (round_time < rise) write(float((x87(d.high) - d.low) / rise * round_time + d.low));
    else if (round_time > falls_at) write(float((x87(d.low) - d.high) / fall * (x87(round_time) - falls_at) + d.high));
    else write(d.high);
    return 1;
}
CurveFunction* CurveFunction::create(EffectFunctionDefinition* d, uint32_t a, uint32_t b) {
    static const float kNone = 0;
    start(this, kCurveTable, d, a, b);
    exponent = kNone > d->parts[0] ? kNone : d->parts[0];
    const x87 end = zge::power_of(source->seconds, exponent);
    factor = end > kNearlyNone ? float((x87(source->high) - source->low) / end) : 0;
    return this;
}
uint32_t CurveFunction::update(float seconds) {
    if (is_over(seconds)) return 0;
    if (number && source->seconds > kNearlyNone) {
        if (round_time > source->seconds) round_time = 0;
        write(float(zge::power_of(round_time, exponent) * factor + source->low));
    }
    return 1;
}
PerlinFunction* PerlinFunction::create(EffectFunctionDefinition* d, uint32_t a, uint32_t b) {
    start(this, kPerlinTable, d, a, b);
    persistence = d->parts[0];
    octaves = std::bit_cast<uint32_t>(d->parts[1]);
    return this;
}
x87 PerlinFunction::noise(float at) const {
    static const float kHalf = 0.5f, kHalfTurn = 32768, kUnit = 9.31322575e-10f, kMinus = -1;
    static const double kLeast = -1;
    const auto height = [](uint32_t n) {
        n ^= n << 13;
        return kOne - x87(int32_t((n * (n * n * 15731 + 789221) + 1376312589) & 0x7fffffff)) * kUnit;
    };
    float sum = 0, frequency = 1, amplitude = 1;
    for (uint32_t i = 0; i < octaves; ++i) {
        const x87 x = x87(frequency) * at;
        const uint32_t knot = uint32_t(int64_t(x));
        const x87 part = (kOne - wave(zge::cosine, (x - x87(knot)) * kHalfTurn)) * kHalf;
        sum = float((height(knot) * (kOne - part) + height(knot + 1) * part) * amplitude + sum);
        frequency = float(x87(frequency) + frequency);
        amplitude = float(x87(amplitude) * persistence);
    }
    // What lies outside of -1 to 1 comes back from there.
    if (sum > kOne) return kOne - (x87(sum) - x87(int32_t(int64_t(x87(sum)))));
    if (sum < kLeast) return kMinus - (x87(sum) - x87(int32_t(int64_t(x87(sum)))));
    return sum;
}
uint32_t PerlinFunction::update(float seconds) {
    if (is_over(seconds)) return 0;
    if (number) write(float(noise(round_time) * half_range + (x87(source->low) + half_range)));
    return 1;
}
TemplateFunction* TemplateFunction::create(EffectFunctionDefinition* d, uint32_t a, uint32_t b) { return start(this, kTemplateInstanceTable, d, a, b); }
uint32_t TemplateFunction::update(float seconds) { return !is_over(seconds); }
SineFunction* SineFunction::create(EffectFunctionDefinition* d, uint32_t a, uint32_t b) { return start(this, kSineTable, d, a, b); }
uint32_t SineFunction::update(float seconds) {
    static const float kDegrees = 360, kUnits = 182.044449f;
    if (is_over(seconds)) return 0;
    if (number && source->seconds > kNearlyNone)
        write(float((wave(zge::sine, x87(time) / source->seconds * kDegrees * kUnits) + kOne) * half_range + source->low));
    return 1;
}
SwitchFunction* SwitchFunction::create(EffectFunctionDefinition* d, uint32_t a, uint32_t b) {
    start(this, kSwitchTable, d, a, b);
    definition = keep(d);
    first = d->parts[0];
    second = d->parts[1];
    changes_at = -1;
    is_first = 0;
    if (!number) return this;
    write(first);
    changes_at = float(random_part_of(definition->parts[4]) + definition->parts[2]);
    is_first = 1;
    return this;
}
uint32_t SwitchFunction::update(float seconds) {
    if (is_over(seconds)) return 0;
    if (!number || !(time > changes_at)) return 1;
    write(is_first ? second : first);
    is_first = !is_first;
    const uint32_t which = is_first ? 0 : 1;       // how long the number stays, and how much more or less at random
    changes_at = float(random_part_of(definition->parts[4 + which]) + definition->parts[2 + which] + time);
    return 1;
}
} // namespace xmn::heroes
