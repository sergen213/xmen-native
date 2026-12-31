#pragma once
// Functions of time that move the numbers of an effect's elements ("VFXFunctionInst"). Each one writes into one number of its element.
#include "heroes/objects.h"

namespace xmn::heroes {
struct EffectFunctionDefinition {
    uint8_t unknown_00[0x14];
    float low, high, seconds;                      // 14: seconds: of one round
    float unknown_20;
    uint8_t unknown_24[8];
    float parts[6];                                // 2c: what they are depends on the kind
};
struct EffectFunction {
    uint32_t table;
    uint8_t unknown_04[0x18];
    Ptr<EffectFunctionDefinition> source;          // 1c
    uint32_t unknown_20, unknown_24;
    float time, round_time, half_range;            // 28: all of it, and since the round began
    uint32_t number;                               // 34: what it writes
    bool is_over(float seconds);                   // goes on in time, too
    void write(float);
};
struct AdsrFunction : EffectFunction {             // rises, holds and falls
    float falls_at, rise, fall;                    // 38: seconds
    AdsrFunction* create(EffectFunctionDefinition*, uint32_t, uint32_t);
    uint32_t update(float seconds);
};
struct CurveFunction : EffectFunction {            // a power of the time
    float factor, exponent;                        // 38
    CurveFunction* create(EffectFunctionDefinition*, uint32_t, uint32_t);
    uint32_t update(float seconds);
};
struct PerlinFunction : EffectFunction {           // smooth noise
    uint32_t unknown_38, octaves;
    float persistence;                             // 40
    PerlinFunction* create(EffectFunctionDefinition*, uint32_t, uint32_t);
    uint32_t update(float seconds);
    x87 noise(float at) const;
};
struct SineFunction : EffectFunction {
    SineFunction* create(EffectFunctionDefinition*, uint32_t, uint32_t);
    uint32_t update(float seconds);
};
struct TemplateFunction : EffectFunction {         // the empty kind: it writes nothing
    TemplateFunction* create(EffectFunctionDefinition*, uint32_t, uint32_t);
    uint32_t update(float seconds);
};
struct SwitchFunction : EffectFunction {           // jumps between two numbers, at random times
    float first, second, changes_at;               // 38
    uint32_t is_first;
    Ptr<EffectFunctionDefinition> definition;      // 48
    SwitchFunction* create(EffectFunctionDefinition*, uint32_t, uint32_t);
    uint32_t update(float seconds);
};
static_assert(sizeof(EffectFunction) == 0x38 && offsetof(SwitchFunction, definition) == 0x48);
} // namespace xmn::heroes
