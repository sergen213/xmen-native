#pragma once
// What the files say about effects ("VFXElementDef", "VFXFunctionDef"): one structure for each kind of element, and the functions of time
// that move their numbers. heroes/effect_elements.h has the elements that are made from them.
#include "effects/parts.h"
#include "heroes/effect_bolts.h"
#include "heroes/effect_definitions.h"
#include "heroes/effect_functions.h"
#include "world/sound_slot.h"
#include "zge/draw_list.h"

namespace xmn::effects {
struct Making {                                            // what an element is made from
    uint8_t unknown_00[0x80];
    Ptr<Part> part;
    uint32_t unknown_84[2];
    Ptr<Definition> definition;                            // 8c
};
// ---- functions of time
struct FunctionDefinition {
    enum Flag : uint8_t { Public = 1, Idle = 2 };
    addr table;
    zge::HashEntry entry;                                  // key: the name
    float low, high, period, lifetime;                     // 14
    int32_t users;
    uint16_t flags, unknown_2a;                            // 28
    void hold() { ++users; }
    // The base of all of them: from 0 to 1 once a second, found by name while somebody uses it. The lifetime is left as it was.
    static FunctionDefinition* construct(FunctionDefinition*, uint32_t name);
    static void destruct(FunctionDefinition*);
    static FunctionDefinition* find(uint32_t name);        // 0: none that is in use
};
static_assert(sizeof(FunctionDefinition) == 0x2c);
struct AdsrDefinition : FunctionDefinition { float fades_in, fades_out; };
struct PerlinDefinition : FunctionDefinition { float persistence; uint32_t octaves; };
struct SineDefinition : FunctionDefinition {};
struct TemplateFunctionDefinition : FunctionDefinition {}; // the empty kind that new ones were copied from
struct CurveDefinition : FunctionDefinition { float order; };
struct SwitchDefinition : FunctionDefinition { float values[2], seconds[2], varies[2]; }; // varies: part of the seconds that is random
static_assert(sizeof(AdsrDefinition) == 0x34 && sizeof(PerlinDefinition) == 0x34 && sizeof(CurveDefinition) == 0x30 && sizeof(SwitchDefinition) == 0x44);

struct MovedNumber : zge::Link {                           // a number of an element that a function moves
    Ptr<const FunctionDefinition> function;
    uint32_t key, type;                                    // names of the number and of its type
    static MovedNumber* construct(MovedNumber*, const FunctionDefinition*, uint32_t key, uint32_t type); // its link is left alone
    static MovedNumber* make(const FunctionDefinition*, const char* key, const char* type);
};
static_assert(sizeof(MovedNumber) == 0x14);

// ---- elements
struct Definition {
    enum Flag : uint16_t { Endless = 0x8000 };
    addr table;
    zge::HashEntry entry;                                  // 04, key: the name
    int32_t users;                                         // 14
    float reach, delay, lifetime;
    uint16_t flags, unknown_26;                            // 24
    zge::List moved;                                       // 28: MovedNumber
    void hold() { ++users; }
    void let_go() { if (!--users) port::virtual_call<void>(this, 0, 1u); }
    static Definition* construct(Definition*, uint32_t name);
    static void destruct(Definition*);
    static Definition* find(uint32_t name);                // nullptr: none that is in use
    static void note_whether_endless(Definition*);
    static Part* make_plain_part(Definition*, EffectOfElement*, uint32_t);
};
static_assert(sizeof(Definition) == 0x34 && offsetof(Definition, reach) == 0x18);
struct Placement;
struct TransformDefinition : Definition {
    enum Relation : uint16_t { TurnsRelative = 1, PlacedRelative = 2, StartsRelative = 4, HasOwnPlace = 8 };
    Ptr<Definition> child;                                 // 34: hangs on this place
    uint32_t object, bone;                                 // names of what it follows
    float offset[3], angles[3], scales[3];                 // 40
    uint16_t relations;                                    // 64
    static TransformDefinition* construct(TransformDefinition*, uint32_t name);
    static TransformDefinition* place_for(const Placement&, uint32_t name); // nullptr without memory
    static Part* make_part(TransformDefinition*, EffectOfElement*, uint32_t);
    static void start(TransformDefinition*, Part*);
    static void finish(TransformDefinition*);
    static int differs(TransformDefinition*, TransformDefinition* other); // another kind, or what hangs on it is another
};
struct ActionDefinition : Definition {                     // starts an effect on objects in reach
    uint32_t action;
    float reach_of_action;
    zge::AnyPtr materials;                                 // of a class without members
    Ptr<Definition> effect;                                // 40
    float pause, varies, chance;
    uint32_t who;
    static ActionDefinition* construct(ActionDefinition*, uint32_t name);
};
struct DirectorDefinition : Definition {
    uint32_t scene;
    static DirectorDefinition* construct(DirectorDefinition*, uint32_t name);
};
struct LightDefinition : Definition {
    float color[3], direction[3], range, angle, hot_spot, attenuation; // 34
    uint32_t groups;                                       // 5c: bit for each of 16
    float intensity;
    static LightDefinition* construct(LightDefinition*, uint32_t name);
};
struct ModelDefinition : Definition {
    enum Flag : uint16_t { Shadow = 1, Dynamics = 2 };
    addr geometry;
    float opacity;
    uint8_t model_flags, unknown_3d, light_group, unknown_3f;
    uint32_t turns, layer;                                 // 40: turns: name of the way it faces the camera
    static ModelDefinition* construct(ModelDefinition*, uint32_t name);
};
struct VertexStore {                                       // vertices for the bolts of all elements of one definition
    struct Entry : zge::Link { Ptr<zge::DrawVertices> vertices; };
    zge::List used, unused;
    Ptr<Entry> entries;
    static VertexStore* create(VertexStore*, uint32_t count);
};
static_assert(sizeof(VertexStore) == 0x1c);
struct LightningDefinition : Definition {
    enum Flag : uint8_t { Skeleton = 1, Animated = 2, ScaledExtents = 4, SkeletonRandom = 8, InRadius = 0x10, InPlane = 0x20, Positive = 0x40, Negative = 0x80 };
    uint8_t bolt_flags, unknown_35[3];
    uint32_t target;                                       // 38: name
    float varies;                                          // of the lifetime
    addr texture;                                          // 40: material
    uint32_t pictures_u, pictures_v, texture_segments;
    float width, varies_width, color[4], noise_strength, noise_frequency; // 50
    uint32_t segments;                                     // 70
    float extent[2], bolt_lifetime, strike_frequency, jagged, target_radius, origin_radius;
    uint32_t fade_span, bolts, random_bolts, hotness, hot_percentage; // 90
    float near_limit;                                      // a4
    Ptr<Definition> impact;
    uint32_t most_instances;
    Ptr<VertexStore> store;                                // b0
    static LightningDefinition* construct(LightningDefinition*, uint32_t name);
    static LightningDefinition* release(LightningDefinition*, uint32_t how);
    static void destruct(LightningDefinition*);
    static EffectElement* make_element(LightningDefinition*, Making*); // nullptr: lightning runs over the character already
    static void make_vertices(LightningDefinition*);       // enough for the bolts that can be there at the same time
};
struct EmitterDefinition : Definition {
    static constexpr float kUnset = -12345.6787f;          // the number of the particles stays
    addr particles;
    float rate, varies_rate, speed, varies_speed, first_size, last_size, particle_life, varies_particle_life, spin_time, varies_spin_time; // 38
    float radius, box[3], fades_in, fades_out;             // 60
    float inherited_speed, most_change;
    uint32_t burst, bones;                                 // 80: bones: name of a set of them
    float bones_from, bones_to;
    static EmitterDefinition* construct(EmitterDefinition*, uint32_t name);
};
struct GroupDefinition : Definition {
    float pause;                                           // between the starts of two of its parts
    Ptr<heroes::NamedDefinitions> parts;
    static GroupDefinition* construct(GroupDefinition*, uint32_t name);
    static GroupDefinition* release(GroupDefinition*, uint32_t how);
    static void destruct(GroupDefinition*);
    static Part* make_part(GroupDefinition*, EffectOfElement*, uint32_t);
    static void finish(GroupDefinition* d) { d->flags &= uint16_t(~Endless); }
};
struct BeamDefinition : Definition {
    enum Flag : uint8_t { AlignsImpact = 1, Tessellated = 2, StaysUpright = 4 };
    uint32_t target;
    addr texture;                                          // 38: material
    float color[4];                                        // 3c
    uint32_t noise_kind;
    float noise_frequency, noise_strength;                 // 50
    uint32_t repeats;
    float radius, target_radius, length, size_u, size_v, rate_u, rate_v; // 5c
    uint32_t cross_sections, hotness, origin_fade, target_fade; // 78: fades: percent
    Ptr<Definition> impact;                                // 88
    uint8_t beam_flags, unknown_8d[3];
    uint32_t tracer;                                       // 90: name
    static BeamDefinition* construct(BeamDefinition*, uint32_t name);
    static BeamDefinition* release(BeamDefinition*, uint32_t how);
};
struct TargetDefinition : Definition {
    uint32_t target, unknown_38;
    static TargetDefinition* construct(TargetDefinition*, uint32_t name);
    static Part* make_part(TargetDefinition*, EffectOfElement*, uint32_t);
};
struct SoundDefinition : Definition {
    static constexpr uint32_t kSounds = 5;                 // two while it runs, one at the start, two at the end
    addr set_table;                                        // 34
    world::NamedSound sounds[kSounds];
    static SoundDefinition* construct(SoundDefinition*, uint32_t name);
    static SoundDefinition* release(SoundDefinition*, uint32_t how);
    static void destruct(SoundDefinition*);
};
struct ScorchMarkDefinition : Definition {                 // pictures on walls
    addr texture;                                          // material
    float seconds, fades_in, fades_out, size, least_pause, least_way; // 38
    uint8_t color[4];                                      // 50
    float scatter;
    static ScorchMarkDefinition* construct(ScorchMarkDefinition*, uint32_t name);
    static ScorchMarkDefinition* release(ScorchMarkDefinition*, uint32_t how);
};
struct TrailDefinition : Definition {                       // a ribbon behind what moves
    float max_length, min_length, shrink;                  // 34; shrink: per second, while it does not move
    addr texture;                                          // 40: material
    float start_width, end_width;                          // 44
    uint32_t repeats;                                      // 4c: of the picture
    float picture_right, picture_bottom;
    float color[4];                                        // 58
    uint32_t points, turns, passes;                        // 68: of the ribbon that is drawn
    float spacing;                                         // 74: one point is kept for each 60th of this
    static TrailDefinition* construct(TrailDefinition*, uint32_t name);
    static TrailDefinition* release(TrailDefinition*, uint32_t how);
};
struct TemplateDefinition : Definition {                    // shows nothing
    static TemplateDefinition* construct(TemplateDefinition*, uint32_t name);
};
struct MessageDefinition : Definition {                     // a text that nobody shows
    static constexpr uint32_t kLetters = 0x100;
    char text[kLetters];                                    // 34
    static MessageDefinition* construct(MessageDefinition*, uint32_t name);
};
struct BloomDefinition : Definition {
    uint8_t unknown_34[0x20];
    uint8_t light[4], blur_levels, extreme, strength, unknown_5b; // 54
    static BloomDefinition* construct(BloomDefinition*, uint32_t name);
};
struct SaturationDefinition : Definition {                  // other colours for the whole picture
    uint32_t blend, vertex_blend;                           // 34: names
    uint8_t blend_color[4], min_color[4], max_color[4];     // 3c
    float only_blurred, depth;                              // 48
    uint8_t passes, unknown_51[3];
    uint32_t kind;                                          // 54: name
    static SaturationDefinition* construct(SaturationDefinition*, uint32_t name);
};
struct MotionBlurLayer { float scale_x, scale_y, offset_x, offset_y; };
struct MotionBlurDefinition : Definition {                  // two layers of the last picture over this one
    uint8_t strength, unknown_35[3];                        // 34
    uint32_t blend;                                         // name
    uint8_t color[4];                                       // 3c
    MotionBlurLayer layer;                                  // 40
    uint8_t glow_strength, glow_color[4], unknown_55[3];    // 50
    MotionBlurLayer glow;                                   // 58
    static MotionBlurDefinition* construct(MotionBlurDefinition*, uint32_t name);
};
struct LensFlareDefinition : Definition {
    float color[4], brightness;                             // 34
    uint32_t size_x, size_y, occlusion_rate, layers;        // 48
    uint32_t uses_direction, spreads_occlusion;             // 58
    static LensFlareDefinition* construct(LensFlareDefinition*, uint32_t name);
};
static_assert(sizeof(MessageDefinition) == 0x134 && sizeof(BloomDefinition) == 0x5c && offsetof(BloomDefinition, light) == 0x54);
static_assert(sizeof(SaturationDefinition) == 0x58 && offsetof(SaturationDefinition, kind) == 0x54 && sizeof(MotionBlurDefinition) == 0x68);
static_assert(offsetof(MotionBlurDefinition, glow) == 0x58 && sizeof(LensFlareDefinition) == 0x60 && sizeof(TrailDefinition) == 0x78);
static_assert(sizeof(TransformDefinition) == 0x68 && sizeof(ActionDefinition) == 0x54 && sizeof(DirectorDefinition) == 0x38 && sizeof(LightDefinition) == 0x64);
static_assert(sizeof(ModelDefinition) == 0x48 && sizeof(LightningDefinition) == 0xb4 && offsetof(LightningDefinition, near_limit) == 0xa4 && sizeof(EmitterDefinition) == 0x90);
static_assert(offsetof(EmitterDefinition, burst) == 0x80 && sizeof(GroupDefinition) == 0x3c && sizeof(BeamDefinition) == 0x94 && offsetof(BeamDefinition, repeats) == 0x58);
static_assert(sizeof(TargetDefinition) == 0x3c && sizeof(SoundDefinition) == 0x60 && sizeof(ScorchMarkDefinition) == 0x58);

// ---- readers of attributes; like the original they answer 0: the attribute is missing, 1: read, 0xff: what it names does not exist
enum : uint32_t { kMissing = 0, kRead = 1, kNotFound = 0xff };
const FunctionDefinition* find_function(zge::XmlDocument*, const char* type, const char* key); // only numbers can be moved by functions
uint32_t read_choice(zge::XmlDocument*, const char* key, int32_t usual, int32_t* to);
uint32_t read_short(zge::XmlDocument*, const char* key, uint16_t usual, uint16_t* to);
uint32_t read_material(zge::XmlDocument*, const char* key, addr usual, addr* to); // makes one with the texture; usual -1: it must exist
uint32_t read_definition(zge::XmlDocument*, const char* key, addr usual, addr* to);
uint32_t read_group(zge::XmlDocument*, const char* key, addr usual, addr* to);
uint32_t read_material_list(zge::XmlDocument*, const char* key, addr usual, addr* to);
uint32_t read_particles(zge::XmlDocument*, const char* key, addr usual, addr* to);
uint32_t read_geometry(zge::XmlDocument*, const char* key, addr usual, addr* to);
// The place that any element can have beside its own attributes. It is then hung on a transform element of its own.
struct Placement {
    static constexpr uint32_t kMostMoved = 10;
    uint32_t is_given, object, bone;
    uint16_t relations, unknown_0e;
    float offset[3], scales[3], angles[3];                 // 10
    Ptr<MovedNumber> moved[kMostMoved];                    // 34
    uint32_t moved_count;
};
static_assert(sizeof(Placement) == 0x60);
uint32_t read_placement(Placement*, zge::XmlDocument*);    // whether the file gives any part of it

// ---- readers of whole definitions, for the loader of scenes; always 0
uint32_t define_transform(addr, zge::XmlDocument*);
uint32_t define_action(addr, zge::XmlDocument*);
uint32_t define_director(addr, zge::XmlDocument*);
uint32_t define_light(addr, zge::XmlDocument*);
uint32_t define_model(addr, zge::XmlDocument*);
uint32_t define_lightning(addr, zge::XmlDocument*);
uint32_t define_emitter(addr, zge::XmlDocument*);
uint32_t define_group(addr, zge::XmlDocument*);
uint32_t define_beam(addr, zge::XmlDocument*);
uint32_t define_target(addr, zge::XmlDocument*);
uint32_t define_sound(addr, zge::XmlDocument*);
uint32_t define_scorch_mark(addr, zge::XmlDocument*);
uint32_t define_template(addr, zge::XmlDocument*);
uint32_t define_message(addr, zge::XmlDocument*);
uint32_t define_bloom(addr, zge::XmlDocument*);
uint32_t define_saturation(addr, zge::XmlDocument*);
uint32_t define_motion_blur(addr, zge::XmlDocument*);
uint32_t define_lens_flare(addr, zge::XmlDocument*);
uint32_t define_trail(addr, zge::XmlDocument*);
uint32_t define_template_function(addr, zge::XmlDocument*);
uint32_t define_adsr(addr, zge::XmlDocument*);
uint32_t define_perlin(addr, zge::XmlDocument*);
uint32_t define_sine(addr, zge::XmlDocument*);
uint32_t define_curve(addr, zge::XmlDocument*);
uint32_t define_template(addr, zge::XmlDocument*), define_switch(addr, zge::XmlDocument*);
} // namespace xmn::effects
