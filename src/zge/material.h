#pragma once
// Materials as far as they are rewritten: their textures, and what moves on them.
#include "zge/geometry.h"

namespace xmn::zge {
struct Texture { uint8_t type, unknown_01[3]; uint32_t flags; uint32_t name; uint32_t unknown_0c; uint16_t width, height; }; // flags 1: needs a material of its own
struct MaterialChanges;
struct Material {
    uint8_t type, unknown_01[5];
    uint16_t users;
    uint16_t flags;                                      // 0x400: every object needs one for itself
    uint16_t textures;
    Ptr<MaterialSet> set;
    uint32_t unknown_10;
    Ptr<Buffer> values;
    Ptr<MaterialChanges> changes;                        // +18
    uint32_t unknown_1c[5];
    uint32_t dirty;                                      // +30
    uint32_t unknown_34;
    Ptr<Matrix> matrices[2];                             // +38: of the first two textures
    float scale_u[2], scale_v[2];
    uint32_t unknown_50[18];
    struct { Ptr<Texture> texture; uint32_t unknown_04; } layers[4]; // +98
};
static_assert(sizeof(Material) == 0xb8 && offsetof(Material, dirty) == 0x30 && offsetof(Material, matrices) == 0x38 && offsetof(Material, layers) == 0x98);

struct MaterialChange {                                  // one of five kinds
    enum Kind : uint8_t { Pictures = 1, Moving = 2, MovingWithPalette = 3, Fading = 4, Blinking = 5 };
    enum End : uint32_t { Stops = 0, StartsAgain = 1, TurnsBack = 2, Random = 3 };
    uint8_t kind, unknown_01[15];
    union {
        struct {                                         // Pictures
            uint8_t unknown_10, last, now;               // last: the number of the last picture
            uint8_t unknown_13;
            float each, left, pause;
            uint32_t mode, unknown_24, names_are_new;    // mode 1: again and again, 2: there and back; unknown_24: forwards
            uint32_t names[32];
            Ptr<Texture> pictures[32];                   // +ac
        } pictures;
        struct {                                         // Moving
            uint8_t mode, reached;                       // mode 6: with an object, 7: turns
            uint16_t unknown_12;
            uint32_t in_steps;
            float speed_u, speed_v, u, v, shown_u, shown_v, pause, wait, most_u, most_v; // shown: where it turned, for TurnsBack
            uint8_t axis_u, axis_v, unknown_42[2];
            uint32_t end;
            uint32_t unknown_48[2];
            Vector place;                                // +50: of the object, the last time
            uint32_t tree_name, object_name;
            Ptr<GraphicObject> object;
            float strength;                              // +6c
            float time;                                  // of the palette
            uint32_t unknown_74[3];
            float duration;                              // +80
        } moving;
        struct { float time, left, part; } fading;
        struct { uint32_t state; float on, first, off, time; } blinking; // state 1: off, 2: no longer the first time
        uint8_t bytes[0x11a0];
    };
};
static_assert(sizeof(MaterialChange) == 0x11b0 && offsetof(MaterialChange, pictures.names) == 0x2c && offsetof(MaterialChange, pictures.pictures) == 0xac && offsetof(MaterialChange, moving.end) == 0x44);
static_assert(offsetof(MaterialChange, moving.place) == 0x50 && offsetof(MaterialChange, moving.strength) == 0x6c && offsetof(MaterialChange, moving.duration) == 0x80);
struct MaterialChanges {
    uint8_t count, visible, unknown_02[2];
    uint32_t frame;                                      // of the level, when it was last brought up to date
    Callback<void(Material*, void*)> changed;
    AnyPtr context;
    Ptr<Material> material;
    Ptr<MaterialChange> items[5];
};
static_assert(sizeof(MaterialChanges) == 0x28);

int add_changes(Material*);                              // an empty list; 0: it has one
int start_material_changes();                            // always 1, like the next one
int end_material_changes();
uint32_t update_material(Material*, Matrix* last);       // 0: it does not show now. last: gets the matrix that was made last, or 0
void restart_changes(Material*);
void copy_changes(const Material* from, Material* to);
void release_changes(Material*);
void set_texture(Material*, uint32_t layer, Texture*);
void set_texture_matrix(const Matrix*, uint32_t layer, Material*); // only the first two layers have one
Texture* find_texture(uint32_t name);
void drop_texture(void*);                                // one user less
} // namespace xmn::zge
