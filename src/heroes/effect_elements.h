#pragma once
// The parts of a visual effect: pictures, models, lights, sounds, scenes, marks on walls and particles, and the places they hang on.
// The engine holds the effects ("VFX"), these are the kinds of parts that this game adds to it.
#include "heroes/effects.h"
#include "zge/vfx_element.h"

namespace xmn::heroes {
struct EffectPart;
struct EffectOfElement {                           // the running effect; also what a picture is
    uint8_t unknown_00[0x40];
    Matrix place;                                  // 40
    uint8_t unknown_80[0x10];
    enum Flag : uint16_t { NeedsHolder = 0x10, HasPlace = 0x200, Forgotten = 0x800, Ending = 0x4000 };
    uint16_t flags;                                // 90
    uint8_t unknown_92[0x1a];
    zge::AnyPtr holder;                              // ac: what it moves with
    port::addr attached;                                 // b0: a class of its own
    uint8_t unknown_b4[0x54];
    uint32_t is_ready;
    int32_t users;                                 // 10c: it is over when there are none
    zge::List modifiers;                           // 110
    Ptr<EffectPart> root;                          // 11c
};
static_assert(offsetof(EffectOfElement, holder) == 0xac && offsetof(EffectOfElement, users) == 0x10c && offsetof(EffectOfElement, root) == 0x11c);
struct ElementDefinition {
    uint8_t unknown_00[0xc];
    uint32_t name;
    uint8_t unknown_10[8];
    float reach;                                   // 18
    uint8_t unknown_1c[9], flags, unknown_26[0xe];
};
static_assert(sizeof(ElementDefinition) == 0x34);
struct EffectElement;
struct EffectPart {
    enum Flag : uint32_t { On = 1, Over = 0x10, Lasts = 0x40, SoundOver = 0x400 };
    uint32_t unknown_00[3];
    zge::AnyPtr giver;                               // 0c: of the place
    port::addr attached;                                 // 10: a class of its own
    uint32_t unknown_14[3];
    Ptr<EffectOfElement> effect;                   // 20
    Ptr<ElementDefinition> definition;
    Ptr<EffectElement> element;
    uint32_t unknown_2c, flags;                    // 2c
    uint32_t is_on();
    uint32_t model() { return port::virtual_call<uint32_t>(&attached, 11); }
};
static_assert(offsetof(EffectPart, flags) == 0x30);
struct EffectValue { uint8_t unknown_00[0x14]; float number; uint32_t unknown_18[2]; float vector[3]; }; // what a function of the effect was given

struct EffectElement : zge::VfxElement {
    EffectPart* part() const { return reinterpret_cast<EffectPart*>(source.get()); }
    EffectOfElement* effect() const { return part()->effect.get(); }
    template <class T> const T& defined_as() const { return *static_cast<const T*>(part()->definition.get()); }
    uint8_t* modifier(uint32_t kind) { return port::virtual_call<uint8_t*>(this, 4, kind); }
    const Matrix* matrix() { return port::virtual_call<const Matrix*>(this, 13); }
    void get_place(Vector* to) { port::virtual_call<void>(this, 14, to); }
    const Vector* where() { return port::virtual_call<const Vector*>(this, 15); }
    void drop_pictures() { port::virtual_call<void>(this, 22); }
};

const EffectValue* value_of(uint8_t* modifier, uint32_t name); // nullptr when it has none
struct DirectorElement : EffectElement {           // plays a scene
    Ptr<Director> director;                        // 14
    uint8_t is_over;                               // bit 0
    DirectorElement* create(const void* from);
    DirectorElement* release(uint32_t how);
    void update(float seconds);
    void stop();
    uint32_t finished() const { return is_over & 1; }
};
struct TargetElement : EffectElement {             // a place for beams and bolts of other effects
    zge::Link link;                                // 14
    uint32_t name;
    TargetElement* create(const void* from);
    TargetElement* release(uint32_t how);
};
uint32_t find_targets(uint32_t name, const Vector* place, float reach, port::addr unused, Ptr<EffectPart>* to, uint32_t most); // how many
struct SoundElement : EffectElement {
    uint8_t sounds[0x2c];                          // 14: a set of them
    uint8_t slots[0x30];                           // 40: what plays
    Vector place;                                  // 70
    SoundElement* create(const void* from);
    void destroy();
    SoundElement* release(uint32_t how);
    void update(float seconds);
    void restart(uint32_t);
};
static_assert(sizeof(SoundElement) == 0x80);
struct MarkElement : EffectElement {               // leaves pictures on walls
    uint8_t leaves;                                // 14
    uint32_t material;
    float time;                                    // 1c: since the last one
    Vector last, from;                             // 20
    MarkElement* create(const void* from_);
    MarkElement* release(uint32_t how);
    void update(float seconds);
};
static_assert(offsetof(MarkElement, last) == 0x20 && sizeof(MarkElement) == 0x40);
struct LightElement : EffectElement {
    struct Light {
        uint8_t unknown_00[0x10];
        uint32_t number, name;
        uint8_t unknown_18[4];
        uint32_t extra_bytes, extra, kind, last_search;
        float reach;                               // 2c
        uint16_t groups, flags;                // 32
        uint8_t unknown_34[0xc];
        Vector place, direction, color;           // 40
        float numbers[4];
        float spot[4];
        float intensity;                           // 90
    };
    static_assert(offsetof(Light, intensity) == 0x90 && offsetof(Light, place) == 0x40);
    Ptr<Light> light;                              // 14
    uint32_t changes, unknown_1c;
    Vector last;                                   // 20
    LightElement* create(const void* from);
    LightElement* release(uint32_t how);
    void update(float seconds);
    float* number(uint32_t name);
};
static_assert(sizeof(LightElement) == 0x30);
struct ModelElement : EffectElement {
    enum Phase : uint8_t { New = 1, Placed = 2, Flies = 4 }; // one that flies away gets the speed that the effect had
    uint32_t node;                                 // 14
    float opacity;
    uint8_t phase, unknown_1d[3];
    Vector place, last_place, corner, last_corner; // 20
    float placed_at, time;                         // 60
    ModelElement* create(const void* from);
    ModelElement* release(uint32_t how);
    void update(float seconds);
    void turn();                                   // some always turn to the camera
    float* number(uint32_t name);
};
static_assert(offsetof(ModelElement, corner) == 0x40 && offsetof(ModelElement, time) == 0x64);
struct TransformElement : EffectElement {          // a place that others hang on
    enum Flag : uint16_t { Moves = 1, Turns = 2, Follows = 4, LetGo = 8, Fixed = 0x2000, OwnsHolder = 0x4000, OwnsBone = 0x8000 };
    uint8_t unknown_14[0xc];
    Matrix own, now;                               // 20
    zge::AnyPtr giver, holder;                       // a0
    uint16_t flags, until_fixed;                   // a8
    float angles[3], scales[3];                    // ac
    TransformElement* create(const void* from);
    void destroy();
    TransformElement* release(uint32_t how);
    void update(float seconds);
    float* number(uint32_t name);
    const Matrix* own_matrix() const { return &now; }
    void fix();
    void let_go();
    void get_matrix(Matrix* to) const { *to = now; }
    void* place_giver() const;
    void place_now(Matrix* to, uint32_t);
    void get_last_place(Vector* to) const;
    void get_position_now(Vector* to, uint32_t passed_on); // of its own place under what it hangs on
private:
    void set_own();
};
static_assert(offsetof(TransformElement, own) == 0x20 && offsetof(TransformElement, giver) == 0xa0 && offsetof(TransformElement, angles) == 0xac);
void stop_effect_of(void*, const TransformElement*);
struct SkeletonEmitter {                           // particles that start along the bones
    struct Joint { Vector place; uint32_t bone; float part; uint32_t unknown_18[2]; }; // part: 0 at the first, 1 at the last
    uint8_t ready;
    uint32_t skeleton;
    Ptr<Joint> joints;
    uint32_t count, definition;                    // 0c
    float start, end;                              // 14
    uint32_t kind_is_fresh;
    float set_only_20;
    uint8_t unknown_24[0xc];
    uint32_t set_only_30[4];
    int32_t set_only_40, set_only_44;
    uint32_t step;                                 // 48: in which the places were read
    SkeletonEmitter* create();
    bool set_up(uint32_t node, uint32_t definition_, uint32_t bones, float start_, float end_);
    void update(float) {}                          // the original has two other ways, but nothing ever chooses one
    void joint(uint32_t i, Vector* to);
    bool between(uint32_t from, uint32_t to, float part, Vector* place);
    void find(float part, uint32_t* from, float* rest);
};
static_assert(offsetof(SkeletonEmitter, step) == 0x48);
uint32_t place_particle(uint32_t definition);      // 0: where it was
struct EmitterElement : EffectElement {
    enum Flag : uint32_t { Over = 1, Stopped = 2 };
    enum Change : uint32_t { Rate = 1, Speed = 2, Radius = 4, BoxX = 8, BoxY = 0x10, BoxZ = 0x20, Bones = 0x40 };
    uint32_t flags;                                // 14
    Ptr<uint8_t> particles;
    uint32_t shown, definition, had_particles, changes; // 1c
    float rate, speed, radius, box[3];             // 2c
    float bones_from, bones_to;                    // 44
    uint32_t unknown_4c;
    Vector last_velocity, velocity;                // 50
    float usual_rate, most;                        // 70: most: the change of the speed at which it gives almost nothing
    uint32_t depends_on_speed;                     // 78
    Ptr<SkeletonEmitter> bones;
    EmitterElement* create(const void* from);
    void destroy();
    EmitterElement* release(uint32_t how);
    bool start();
    void update(float seconds);
    void stop();
    void restart(uint32_t);
    void take_value(const uint32_t* message);      // a value of the running effect: the rate
    uint32_t finished() const { return flags & Over; }
    float* number(uint32_t name);
};
static_assert(offsetof(EmitterElement, last_velocity) == 0x50 && sizeof(EmitterElement) == 0x80);
} // namespace xmn::heroes
