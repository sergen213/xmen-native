#pragma once
// Parts of effects that reach from their own place to others: beams, bolts of lightning, and actions, which put another effect on objects.
#include "heroes/effect_elements.h"
#include "heroes/lightning_strip.h"
#include "heroes/tracers.h"

namespace xmn::heroes {
constexpr uint32_t kMostTargets = 5;
struct TargetQuery { uint32_t count; Ptr<Ptr<EffectPart>> to; float reach; Ptr<EffectPart> from; };
struct ValueList { struct Node { uint32_t value; Ptr<Node> next; }; Ptr<Node> first; };
void for_each_value(const ValueList*, uint32_t visitor, void* argument); // until the visitor returns something else than 1
uint32_t add_target_in_reach(EffectElement*, TargetQuery*);       // these return 0 when there is no more room
uint32_t add_effect_in_reach(EffectOfElement*, TargetQuery*);

struct ActionElement : EffectElement {             // every now and then it starts an effect on each object that is near
    uint32_t definition;                           // 14: of the effect
    float reach;
    uint32_t effect_name;                          // 1c
    float pause, varies, chance, time, next;       // 20: chance: 0 to 1
    uint32_t who;                                  // 34
    ActionElement* create(const void* from);
    ActionElement* release(uint32_t how);
    void update(float seconds);
    uint32_t act_on(Entity*);
private:
    void act();
};
static_assert(sizeof(ActionElement) == 0x38);
uint32_t act_on_object(Entity*, ActionElement*);

// The pictures at the ends, one for each target.
struct EndPictures {
    Ptr<EffectOfElement>* pictures;
    uint32_t* count;
    void forget_old() const;
    void drop() const;
    void adjust(uint32_t wanted, const void* definition, uint16_t flags) const;
};
struct BeamElement : EffectElement {
    uint8_t color[4];                              // 14
    Ptr<EffectOfElement> pictures[kMostTargets];
    uint32_t picture_count;                        // 2c
    float alpha, time;                             // 30
    float shift_u, shift_v;                        // 38: 0 to 1
    float width, far_width, far;                   // 40: at its start; at the distance `far`
    Ptr<SpriteStrip> strip;                        // 4c
    uint32_t points, target_count;
    Ptr<EffectPart> targets[kMostTargets];         // 58
    Ptr<uint8_t> chosen;                           // 6c: modifier with the targets
    zge::List named;                               // 70: parts of the same effect
    Ptr<Tracer> tracer;                            // 7c: instead of the strip
    float mark_time, unknown_84[3];                // 80
    Vector last_mark;                              // 90
    uint32_t mark;                                 // a0: material; always 0
    BeamElement* create(const void* from);
    void destroy();
    BeamElement* release(uint32_t how);
    void update(float seconds);
    void draw();
    void forget_pictures();
    void abandon_pictures();                       // lets go of them without ending them
    float* number(uint32_t name);
private:
    void find_all_targets();
    void place_picture(EffectOfElement*, EffectElement* target, const Vector& from, const Vector& to);
};
static_assert(offsetof(BeamElement, targets) == 0x58 && offsetof(BeamElement, last_mark) == 0x90 && offsetof(BeamElement, mark) == 0xa0);
struct LightningElement : EffectElement {
    enum Flag : uint16_t { NewSize = 1, NewRate = 2, Stopping = 4, Finished = 8, HadBolts = 0x10 };
    struct Bone { uint32_t bone, other; };         // the number of the one it is connected with
    struct Ring { Ptr<LightningStrip> first, last; }; // ends point to the ring itself
    float time, next, rate;                        // 14: rate: times in a second
    uint32_t picture_count;
    Ptr<EffectOfElement> pictures[kMostTargets];   // 24
    uint32_t target_count;                         // 38
    Ptr<EffectPart> targets[kMostTargets];
    uint8_t color[4];                              // 50
    Ring bolts, unused;                            // 54
    float pulse_frequency, pulse_strength, alpha;  // 64
    Ptr<uint8_t> chosen;                           // 70
    zge::List named;                               // 74
    Ptr<Bone> bones;                               // 80
    uint32_t bone_count, bolt_count;
    uint16_t flags;                                // 8c
    float size[2], new_rate;                       // 90
    uint32_t is_noted;                             // 9c: the effects of the character know that lightning runs over it
    uint32_t hidden;                               // a0: too near to the camera
    void abandon_pictures();
    LightningElement* create(const void* from);
    void destroy();
    LightningElement* release(uint32_t how);
    void update(float seconds);
    void draw();
    void stop();
    uint32_t finished() const { return flags >> 3 & 1; }
    void forget_pictures();
    float* number(uint32_t name);
    void find_bones();
    LightningStrip* start_bolt(const void* definition, uint32_t pictures_);
    uint32_t find_ends(const void* definition, LightningStrip*, Vector* own, Vector* other, Vector* own_middle, Vector* other_middle); // 0: gone
private:
    void take_note_back();
    void find_all_targets();
    void update_bolts(float seconds);
    void start_bolts();
    void recycle(LightningStrip*);
};
static_assert(offsetof(LightningElement, color) == 0x50 && offsetof(LightningElement, named) == 0x74 && offsetof(LightningElement, flags) == 0x8c && sizeof(LightningElement) == 0xa4);
} // namespace xmn::heroes
