#pragma once
// The records of materials in the files.
#include "zge/material.h"

namespace xmn::zge {
struct MaterialRecord {
    uint8_t blend;                                       // 0 to 3; others: as the kind of material does it
    uint8_t write_depth, test_depth, alpha, in_fog;
    uint8_t flags, glow, unknown_07;
    float far, shine, shine_power;
    uint8_t shines, unknown_15[3];                       // 1, 2: with the two numbers above
    uint32_t normals;                                    // name of a texture
    uint8_t unknown_1c[12];
    template <class Part> const Part& rest() const { return *reinterpret_cast<const Part*>(this + 1); }
};
static_assert(sizeof(MaterialRecord) == 0x28);
struct MovingRecord {
    enum Mode : uint8_t { None = 8 };                    // the mode stands in front
    float speed_u, speed_v, pause, most_u, most_v;
    uint8_t end, unknown_15[3];
    uint32_t tree_name, object_name;
    uint8_t axis_u, axis_v, unknown_22[2];
};
struct MovingPart { uint8_t unknown_00[2], mode, unknown_03; MovingRecord moving; uint8_t unknown_28[12]; float scale_u, scale_v; };
struct SecondLayerPart {
    MovingPart first;
    uint32_t texture;
    uint8_t mix, mode, unknown_42[2];
    MovingRecord moving;
    uint8_t unknown_68[8];
    float scale_u, scale_v;
};
static_assert(sizeof(MovingRecord) == 0x24 && offsetof(MovingPart, scale_u) == 0x34 && offsetof(SecondLayerPart, moving) == 0x44 && offsetof(SecondLayerPart, scale_u) == 0x70);
struct PicturePart { uint8_t kind, count, unknown_02[2]; float each, pause; uint8_t mode, unknown_0d[3]; uint32_t names[32]; };
static_assert(offsetof(PicturePart, names) == 0x10);
struct ParticlePart { uint8_t unknown_00, unknown_01[3]; float unknown_04; int8_t columns, rows; uint8_t blinks, unknown_0b; float on, off, first, unknown_18, unknown_1c; };
struct OneLayerPart { uint32_t texture; uint8_t mix; };
struct IcedPart { uint8_t first_alpha, unknown_01[3]; uint32_t texture; uint8_t mix; };
struct WavePart {
    MovingPart first;
    uint8_t unknown_3c[16];
    float steepness;                                     // +74 of the record
    uint8_t round, count, unknown_52[2];
    struct Wave { float height, length, speed, degrees, x, y; } waves[3];
};
static_assert(offsetof(WavePart, steepness) == 0x4c && offsetof(WavePart, waves) == 0x54);
struct MergedPart { MovingPart moving; uint32_t first, second; uint8_t mix; };
struct RipplePart { uint8_t colour[4]; uint8_t unknown_04, unknown_05[3]; float height, length, speed, steepness, time; };
struct TwoLayerPart { uint32_t first, second; uint8_t mix; };
struct FadingRecord { uint8_t unknown_00, unknown_01[3]; float far, unknown_08; };
struct DecalRecord { uint8_t flags, unknown_01[3]; float unknown_04, unknown_08; uint8_t blend, unknown_0d[3]; uint32_t texture; uint8_t alpha, mix; };
// The records of the steps that no file of the game has.
struct AddedPicturePart { uint8_t unknown_00[0x34]; uint32_t texture; uint8_t mix, unknown_39[3]; float scale_u, scale_v; };
struct CutPicturePart { uint32_t texture; uint8_t mix, alpha; };
struct OneWavePart { uint8_t unknown_00[0x4c]; float steepness, height, length, speed, degrees; uint8_t round; };
struct ColouredWavePart { uint8_t colour[4]; float height; uint32_t unknown_08; };
struct PlainWaveRecord { float unknown_00, unknown_04; uint32_t colour; };   // of a type that has no common part
struct ChannelRecord { uint8_t on, unknown_01[3]; float b, a; };
struct PalettePart {                                      // two moving pictures, the first one with colours that change
    MovingPart first;
    float duration;
    uint32_t unknown_68;
    ChannelRecord channels[3];
    uint8_t unknown_90[8];
    uint32_t texture;
    uint8_t mix, mode, unknown_9e[2];
    float speed_u, speed_v, pause, most_u, most_v;
    uint8_t end, unknown_b5[3];
    float scale_u, scale_v;
};
static_assert(offsetof(PalettePart, texture) == 0x70 && offsetof(PalettePart, scale_u) == 0x90);
static_assert(sizeof(AddedPicturePart) == 0x44 && offsetof(OneWavePart, steepness) == 0x4c);

Texture* texture_of_level(uint32_t name);                // 0 if there is none
void read_material(Material*, const uint8_t* file);      // the type, one byte, the record
int read_common(const MaterialRecord*, Material*);       // always 1, like all that follow
int read_moving(const MaterialRecord*, uint8_t type, Material*);
int read_second_layer(const MaterialRecord*, Material*);
int read_pictures(const MaterialRecord*, Material*);
int read_particle(const MaterialRecord*, Material*);
int read_chrome(const MaterialRecord*, Material*);
int read_iced(const MaterialRecord*, Material*);
int read_waves(const MaterialRecord*, Material*);
int read_merged(const MaterialRecord*, Material*);
int read_ripple(const MaterialRecord*, Material*);
int read_two_layers(const MaterialRecord*, Material*);
int read_decal(const DecalRecord*, Material*);
int read_look_bits(const MaterialRecord*, Material*);
int read_added_picture(const MaterialRecord*, Material*);
int read_moving_palette(const MaterialRecord*, Material*);
int read_one_wave(const MaterialRecord*, Material*);
int read_still_picture(const MaterialRecord*, Material*);
int read_coloured_wave(const MaterialRecord*, Material*);
int read_plain_wave(const PlainWaveRecord*, Material*);
} // namespace xmn::zge
