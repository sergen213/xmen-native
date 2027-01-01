#pragma once
// Materials as far as they are rewritten: their textures, and what moves on them.
#include "zge/geometry.h"

namespace xmn::zge {
struct Texture {
    static constexpr uint8_t kType = 6;
    enum Kind : uint8_t { Flat = 0, Cube = 1 };
    enum Flag : uint16_t { NeedsMaterial = 1, Unknown2 = 2 };
    uint8_t type, unknown_01[3];
    uint16_t flags;
    uint16_t users;
    uint32_t name;                                       // name_hash of the text below
    uint8_t kind, unknown_0d[3];
    uint16_t unknown_10, width, height;
    uint8_t bits;                                        // of a point; 0 if Direct3D's library read the file
    uint8_t levels : 4, unknown_17 : 4;                  // levels: how often it got a picture, or how many levels the file has; 0: none yet. unknown_17: kept from the file, read by nothing
    char text[32];                                       // its name
    uint32_t faces_loaded;                               // for a cube the face that comes next
    uint32_t wanted;                                     // +3c: bits that are noted when it is used
    addr picture;                                        // IDirect3DTexture9*
    uint32_t keeps_edges;                                // the picture does not repeat, whatever the material says
    uint32_t scale_is_one;
    uint32_t unknown_4c;
};
static_assert(sizeof(Texture) == 0x50 && offsetof(Texture, width) == 0x12 && offsetof(Texture, wanted) == 0x3c && offsetof(Texture, picture) == 0x40);
struct ChunkReader;
struct MaterialKinds;
struct MaterialLayer {
    // Bits of `flags`. The numbers are signed but for the first and the last one.
    enum Bits : uint32_t { Alpha = 0, Source = 8, Mix = 14, WrapU = 19, WrapV = 22, Target = 25 };
    enum SourceOf : int32_t { FirstOther = 5, Made = 6, Picture1 = 7, Picture2 = 8, Picture3 = 9, AnyTarget = 10 }; // below 5: the texture
    enum MixOf : int32_t { Add = 2, Subtract = 3, Merge = 4 };
    Ptr<Texture> texture;
    uint32_t flags;
    uint8_t alpha() const { return uint8_t(flags); }
    int32_t source() const { return int32_t(flags << 18) >> 26; }
    int32_t mix() const { return int32_t(flags << 13) >> 27; }
    int32_t wrap_u() const { return int32_t(flags << 10) >> 29; } // 0: repeats, 1: keeps the edge, 2: mirrors
    int32_t wrap_v() const { return int32_t(flags << 7) >> 29; }
    uint32_t target() const { return flags >> 25; }
};
struct MaterialChanges;
struct Material {
    enum Flag : uint16_t { SeeThrough = 0xc, BothSides = 0x10, CullShift = 5, Adds = 0x80, Bright = 0x800 }; // Bright: for a picture with a high range
    enum Look : uint32_t { ChooseKind = 1, TestDepth = 2, WriteDepth = 4, SoftEdges = 8, InMask = 0x10, InFog = 0x40, IsParticle = 0x80, Cutout = 0x100, PlainChrome = 0x1000, InvertedChrome = 0x2000, HasNormals = 0x4000 };
    uint8_t type, unknown_01[5];
    uint16_t users;
    uint16_t flags;                                      // 0x400: every object needs one for itself
    uint16_t textures;
    Ptr<MaterialSet> set;
    uint32_t name;
    Ptr<Buffer> values;
    Ptr<MaterialChanges> changes;                        // +18
    uint8_t specular[4], diffuse[4], second_colour[4];   // +1c
    float shine_power;
    float unknown_2c;
    uint32_t look;                                       // +30, bits by Look
    uint8_t glow, ripple_kind, blend, unknown_37;   // glow: with the flag Bright, 64 if the file has none. blend: see BlendOf in xbox_material.cpp
    Ptr<Matrix> matrices[2];                             // +38: of the first two textures
    float scale_u[2], scale_v[2];
    Ptr<MaterialKinds> kinds;                            // +50
    uint32_t order;                                      // the upper 8 bits: the type in the file
    uint8_t alpha, picture_change, pictures, columns;     // pictures: of a particle, side by side in the texture
    float picture_rate;                                   // of a particle: pictures in a second; the fading kind keeps another number here
    float near, far;                                     // +60: where it fades
    float shine;
    float unknown_6c, unknown_70;
    uint32_t unknown_74[2], unknown_7c;
    // Of the kind IceMan: how solid it is where it faces the eye least, and from which cosine to the eye on it grows more solid.
    float edge_alpha, edge_cosine;
    uint32_t unknown_88[4];
    MaterialLayer layers[4];                             // +98
};
static_assert(sizeof(Material) == 0xb8 && offsetof(Material, look) == 0x30 && offsetof(Material, kinds) == 0x50 && offsetof(Material, shine) == 0x68 && offsetof(Material, matrices) == 0x38 && offsetof(Material, layers) == 0x98);

struct WaveSettings {                                    // of the material kinds Wave and RippleMeshDistortion
    float time, left, part;                              // it flattens in this time; 0: never. part: what is left of its height
    uint8_t count, unknown_0d[3];
    float height[3], length[3], speed[3], steepness, at; // at: where it is, for a ripple
    uint8_t round, unknown_3d[3];                        // 1: from a place, else in a direction
    float x[3], y[3];
};
static_assert(sizeof(WaveSettings) == 0x58);
struct ColourChannel { uint32_t on; float a, b; };     // of the colours of a moving picture, which nothing reads
struct MaterialChange {                                  // one of five kinds
    enum Kind : uint8_t { Pictures = 1, Moving = 2, MovingWithPalette = 3, Waves = 4, Blinking = 5 };
    enum End : uint32_t { Stops = 0, StartsAgain = 1, TurnsBack = 2, Random = 3 };
    uint8_t kind, unknown_01[15];
    union {
        struct {                                         // Pictures
            uint8_t picture_kind, last, now;              // last: the number of the last picture
            uint8_t unknown_13;
            float each, left, pause;
            uint32_t mode, forwards, names_are_new;      // mode 1: again and again, 2: there and back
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
            uint32_t unknown_84;
            ColourChannel channels[3];                   // +88
        } moving;
        struct { uint32_t state; float on, first, off, time; } blinking; // state 1: off, 2: no longer the first time
        WaveSettings waves;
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

struct WaveDescription {                                 // as add_waves() takes it
    float time;
    uint8_t count, unknown_05[3];
    float height[3], length[3], speed[3], steepness;
    uint8_t round, unknown_31[3];
    float degrees[3];                                    // the direction, unless it is round
    float x[3], y[3];                                    // else the place
};
static_assert(sizeof(WaveDescription) == 0x58);
struct PictureSettings { uint8_t kind, count, mode, unknown_03; float each, pause; uint32_t names[32]; }; // kind 1: fire
struct MovingSettings { uint8_t mode, end, axis_u, axis_v; float speed_u, speed_v, pause, most_u, most_v; uint32_t tree_name, object_name; float strength; };
struct PaletteSettings {                                  // a moving picture whose colours change
    MovingSettings moving;
    uint32_t unknown_24, flags;                          // only bit 0 of flags is used
    uint32_t unknown_2c;
    float duration;
    ColourChannel channels[3];
};
void add_palette(Material*, uint32_t place, const PaletteSettings*);
void add_pictures(uint32_t place, Material*, const PictureSettings*); // place: in MaterialChanges::items
void add_moving(Material*, uint32_t place, const MovingSettings*);
void add_blinking(Material*, uint32_t place, const float* on_first_off);
void add_waves(Material*, const WaveDescription*);       // always at place 4
void set_waves(uint32_t place, MaterialChanges*, const WaveDescription*);

int add_changes(Material*);                              // an empty list; 0: it has one
static_assert(sizeof(PaletteSettings) == 0x58);
// The visitor of graphic objects for a picture that slides as far as an object moves: the change that names `o` gets it; 0 then.
int take_object_of_slide(GraphicObject* o, MaterialChanges*);
int start_material_changes();                            // always 1, like the next one
int end_material_changes();
// Pictures that come more often than steps must neither make the materials faster nor use up random numbers of the simulation: from now on both
// are at these addresses, the factor on the time of a frame and the state of the random numbers.
void set_material_clock(guest::addr speed, guest::addr random_state);
uint32_t update_material(Material*, Matrix* last);       // 0: it does not show now. last: gets the matrix that was made last, or 0
void restart_changes(Material*);
void copy_changes(const Material* from, Material* to);
void release_changes(Material*);
void set_texture(Material*, uint32_t layer, Texture*);
void set_texture_matrix(const Matrix*, uint32_t layer, Material*); // only the first two layers have one
Texture* find_texture(uint32_t name);
int start_materials();                                   // always 1, like the next one
int end_materials();                                     // always 1
Material* create_material();
Material* copy(const Material*);                         // shares its textures
int release(Material*);                                  // 1: that was the last user
int delete_material(Material*);                          // at once; always 1
int read_material_chunk(ChunkReader*, Material*);        // always 1
int read_material_chunks(ChunkReader*, void* context);   // a new material out of the chunks inside, told to whoever wants one; 0 without it
int read_texture_layer(ChunkReader*, Material*);         // its use of one texture; always 1
void add_texture(Material*, Texture*);                   // as one more layer; may be 0
Material* find_material(uint32_t name, uint32_t index);  // the index-th with this name, or 0
Material* find_material_with(uint32_t texture, uint32_t index); // by the name of its first texture
Material* find_material(const MaterialSet*, uint32_t name);
uint16_t material_count(const MaterialSet*);
void set_material_state(Material*, uint32_t state, uint32_t value, uint8_t layer);
// How much of a material shows, kind 1: its second layer, value 0 to 255 is the alpha of it; 2: the whole material. 0: no material
// or another kind.
int set_material_opacity(Material*, uint32_t unused, uint32_t kind, uint32_t value);
// Kind 1 gives the material's own alpha, any other kind 0, both in the same number; 0: no material.
uint32_t* material_opacity(const Material*, uint32_t unused, uint32_t kind);
int read_material_rows(ChunkReader*, Material*);         // "MTLT"
void set_added_particles(float);                         // of flat pictures, by how their material is mixed into the picture
void set_subtracted_particles(float);
void set_merged_particles(float);
void set_flat_states();

} // namespace xmn::zge
