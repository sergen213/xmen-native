#include "world/setters.h"
#include "world/director_events.h"
#include "world/definitions.h"
#include "world/original.h"
#include "world/event_attributes.h"
#include "world/original_director_events.h"
#include "world/physics_original.h"
#include "zge/animation.h"
#include "zge/animation_player.h"
#include "zge/bodies.h"
#include "zge/camera.h"
#include "zge/drawable.h"
#include "zge/emitter.h"
#include "zge/entity.h"
#include "zge/geometry.h"
#include "zge/graphic_object.h"
#include "zge/level_grid.h"
#include "zge/material.h"
#include "zge/ragdoll.h"
#include "zge/renderer.h"
#include "zge/scene.h"
#include <array>
#include <cstring>
#include <algorithm>
#include <cmath>

namespace xmn::world {
namespace old = original;
using zge::SceneObject;
// The object of the event's track in this director, or 0.
SceneObject* object_of(const SceneEvent* e, const zge::Director* d) {
    const auto* const objects = d->objects.get();
    return objects ? objects[guest::ref<zge::ScriptObject>(e->track).index].get() : nullptr;
}

namespace {
constexpr uint16_t kZoneUnseen = 0x10;                     // flag of zge::Zone that "visibility" clears

zge::ModelInstance* model_of(const SceneObject* o) { return static_cast<zge::ModelInstance*>(o->target.get()); }
// The script lasts at least until `end`.
void last_until(zge::Director* d, float end) {
    zge::Script* const s = d->script.get();
    if (end > s->duration) s->duration = end;
}
template <class T> T* new_of_pool() { return static_cast<T*>(take(guest::ref<Pool>(T::kPool))); }
template <class Event> Event* new_event(addr track, float frame, uint32_t name) {
    Event* const e = new_of_pool<Event>();
    e->prepare(track, frame, name, Event::kTable);
    return e;
}
// The level of detail that the object shows, or 0.
zge::Detail* shown_detail(const zge::GraphicObject* g) {
    return g && g->geometry ? zge::detail_of(g->geometry.get(), g->look & 15) : nullptr;
}
// The material of this name in the mesh that one level of detail uses, or 0.
zge::Material* material_in(const zge::GraphicObject* g, const zge::MeshUse* use, uint32_t name) {
    if (!use || !use->mesh) return nullptr;
    const void* const set = zge::material_set(guest::ptr<zge::Mesh>(use->mesh), g->look >> 4 & 0x3f);
    return zge::find_material(static_cast<const zge::MaterialSet*>(set), name);
}
zge::Zone* zone_named(uint32_t name) {
    const zge::Pool* const pool = guest::ptr<zge::Pool>(guest::ref<addr>(old::kZonePool));
    for (zge::Link* l = pool ? pool->used.first.get() : nullptr; l; l = l->next.get()) {
        auto* const zone = reinterpret_cast<zge::Zone*>(static_cast<zge::PoolLink*>(l) + 1);
        if (zone->name == name) return zone;
    }
    return nullptr;
}
// The newest request of the object's first pose, or 0.
zge::AnimationRequest* main_request(const zge::AnimatedObject* a) {
    auto* const r = a ? static_cast<zge::AnimationRequest*>(a->requests.last.get()) : nullptr;
    return r && r->pose->name == zge::Pose::kMain ? r : nullptr;
}
// How the file gives a turn: three angles in degrees.
zge::Quaternion turn_of_degrees(float x, float y, float z) {
    const auto steps = [](float degrees) { return int16_t(int32_t(degrees * kStepsPerDegree)); };
    return zge::quaternion_of(zge::Angles{steps(x), steps(y), steps(z)});
}
zge::Vector offset_in(zge::XmlDocument* xml) {
    const float x = number_in(xml, "offX"), y = number_in(xml, "offY"), z = number_in(xml, "offZ");
    return {x, y, z, 0};
}
uint8_t colour_channel(float part) {
    static const float kMost = 255.0f;
    return uint8_t(int32_t(float(zge::x87(part) * kMost)));
}
}

void* construct_nothing(void* object) { return object; }

// ---- SetLoop
LoopEvent* LoopEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame");
    const uint32_t loops = flag_in(xml, "state", 0);
    LoopEvent* const e = new_event<LoopEvent>(track, frame, name);
    e->loops = loops;
    return e;
}
void LoopEvent::fire(LoopEvent* e, zge::Director* d) {
    if (!d->objects) return;
    SceneObject* const object = object_of(e, d);
    enum : uint32_t { Loops = 1, OnlyWhenSeen = 2 };
    uint32_t flags = 0;
    if (const zge::AnimatedObject* const a = zge::find_animated(object))
        if (const zge::AnimationRequest* const r = main_request(a)) flags = (a->always ? 0u : OnlyWhenSeen) | (r->loop ? Loops : 0u);
    flags = e->loops ? flags | Loops : flags & ~uint32_t(Loops);
    zge::AnimatedObject* const a = zge::find_animated(object);
    if (zge::AnimationRequest* const r = main_request(a)) {
        a->always = !(flags & OnlyWhenSeen);
        r->loop = flags & Loops;
    }
}

// ---- SetMaterialVisibility
MaterialVisibilityEvent* MaterialVisibilityEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame");
    const uint32_t visible = flag_in(xml, "state", 0), material = name_in(xml, "material");
    MaterialVisibilityEvent* const e = new_event<MaterialVisibilityEvent>(track, frame, name);
    e->visible = visible;
    e->material = material;
    return e;
}
void MaterialVisibilityEvent::fire(MaterialVisibilityEvent* e, zge::Director* d) {
    SceneObject* const object = object_of(e, d);
    if (!object) return;
    zge::GraphicObject* const g = model_of(object)->root();
    const zge::Detail* const detail = shown_detail(g);
    if (!detail) return;
    if (zge::Material* const m = material_in(g, detail->uses[0].get(), e->material)) // the look bit 0x10: drawn into the mask
        m->look ^= (e->visible << 4 ^ m->look) & 0x10;
}

// ---- SwapTexture
SwapTextureEvent* SwapTextureEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame");
    const uint32_t material = name_in(xml, "material"), new_texture = name_in(xml, "newTexture");
    const uint32_t pass = uint32_t(whole_in(xml, "pass", 0));
    SwapTextureEvent* const e = new_event<SwapTextureEvent>(track, frame, name);
    e->material = material;
    e->new_texture = new_texture;
    e->pass = pass;
    return e;
}
void SwapTextureEvent::fire(SwapTextureEvent* e, zge::Director* d) {
    SceneObject* const object = object_of(e, d);
    if (!object || !e->new_texture) return;
    zge::Texture* const texture = zge::find_texture(e->new_texture);
    if (!texture) return;
    zge::GraphicObject* const g = model_of(object)->root();
    const zge::Detail* const detail = shown_detail(g);
    if (!detail) return;
    const Ptr<zge::MeshUse>* const uses = detail->uses;
    for (uint32_t i = 0, count = detail->count(); i < count; ++i)
        if (zge::Material* const m = material_in(g, uses[i].get(), e->material); m && e->pass < m->textures) zge::set_texture(m, e->pass, texture);
}

// ---- SetRenderLayer
RenderLayerEvent* RenderLayerEvent::construct(RenderLayerEvent* e, addr track, float frame, uint32_t name, uint32_t layer_name) {
    constexpr uint32_t kNormal = 0x534715c, kGui = 0x4c99, kOneTexture = 0x6346151, kPostShadow = 0x9790dc7; // hashes
    e->prepare(track, frame, name, kTable);
    e->layer = layer_name == kNormal ? Normal : layer_name == kGui ? Gui : layer_name == kOneTexture ? OneTexture : layer_name == kPostShadow ? PostShadow : Normal;
    return e;
}
RenderLayerEvent* RenderLayerEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame");
    const uint32_t layer = name_in(xml, "layer");
    return construct(new_of_pool<RenderLayerEvent>(), track, frame, name, layer);
}
void RenderLayerEvent::fire(RenderLayerEvent* e, zge::Director* d) {
    SceneObject* const object = object_of(e, d);
    if (!object) return;
    if (zge::GraphicObject* const g = model_of(object)->root()) zge::set_kind_15_to(g, e->layer);
}

// ---- SetBillboardMode, SetPriority
BillboardModeEvent* BillboardModeEvent::construct(BillboardModeEvent* e, addr track, float frame, uint32_t name, uint32_t mode_name) {
    constexpr uint32_t kNone = 0x53425, kNormal = 0x534715c, kY = 0x59; // hashes
    e->prepare(track, frame, name, kTable);
    e->mode = mode_name == kY ? AroundY : mode_name == kNone ? None : mode_name == kNormal ? Normal : None;
    return e;
}
BillboardModeEvent* BillboardModeEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame");
    const uint32_t mode = name_in(xml, "mode");
    return construct(new_of_pool<BillboardModeEvent>(), track, frame, name, mode);
}
PriorityEvent* PriorityEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame");
    const int32_t priority = whole_in(xml, "priority", 0);
    PriorityEvent* const e = new_event<PriorityEvent>(track, frame, name);
    e->priority = priority;
    return e;
}

void BillboardModeEvent::fire(BillboardModeEvent* e, zge::Director* d) {
    constexpr uint32_t kBillboard = 0x80, kAroundY = 0x100;     // of draw_flags
    SceneObject* const object = object_of(e, d);
    if (!object) return;
    zge::GraphicObject* const g = model_of(object)->root();
    if (!g) return;
    if (e->mode == Normal) g->draw_flags = (g->draw_flags & ~kAroundY) | kBillboard;
    else if (e->mode == AroundY) g->draw_flags |= kBillboard | kAroundY;
    else g->draw_flags &= ~(kBillboard | kAroundY);
}
void PriorityEvent::fire(PriorityEvent* e, zge::Director* d) {
    SceneObject* const object = object_of(e, d);
    if (!object) return;
    void* const target = object->target.get();
    const int type = *static_cast<const int8_t*>(target); // NOLINT(bugprone-signed-char-misuse): the byte is signed, as the original reads it
    if (type == int(SceneObject::Emitter)) static_cast<zge::Emitter*>(target)->priority = e->priority;
    else if (type == int(SceneObject::Model)) {
        constexpr uint32_t kPriorityBits = 0x3c00;              // of draw_flags, from bit 10
        zge::GraphicObject* const g = static_cast<zge::ModelInstance*>(target)->root();
        if (!g) return;
        const auto priority = uint32_t(std::clamp(e->priority, -5, 5));
        g->draw_flags ^= (priority << 10 ^ g->draw_flags) & kPriorityBits;
    }
}

// ---- DeleteObject
DeleteObjectEvent* DeleteObjectEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame");
    const uint32_t all = flag_in(xml, "deleteAll", 0), director = name_in(xml, "director");
    DeleteObjectEvent* const e = new_event<DeleteObjectEvent>(track, frame, name);
    e->from_all_directors = all;
    e->director = director;
    return e;
}
void DeleteObjectEvent::fire(DeleteObjectEvent* e, zge::Director* d) {
    SceneObject* const object = object_of(e, d);
    if (!object) return;
    const zge::Tree& directors = guest::ref<zge::Tree>(old::kTrackers);
    if (e->from_all_directors) zge::for_each(&directors, {old::kDropFromDirector}, object);
    else if (e->director) {
        guest::ref<uint32_t>(old::kNamedDirector) = e->director;
        zge::for_each(&directors, {old::kDropFromNamedDirector}, object);
    } else {
        d->drop_object(object, 1);
        d->objects.get()[guest::ref<zge::ScriptObject>(e->track).index] = {};
    }
}
int DeleteObjectEvent::drop_from_director(zge::TreeNode* tracker, SceneObject* object) {
    guest::ptr<zge::Director>(tracker->key)->drop_object(object, 1);
    return 1;
}
int DeleteObjectEvent::drop_from_named_director(zge::TreeNode* tracker, SceneObject* object) {
    auto* const d = guest::ptr<zge::Director>(tracker->key);
    if (d->script->key == guest::ref<uint32_t>(old::kNamedDirector)) d->drop_object(object, 1);
    return 1;
}

// ---- SetEmitterRate
EmitRateEvent* EmitRateEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame"), rate = number_in(xml, "rate");
    EmitRateEvent* const e = new_event<EmitRateEvent>(track, frame, name);
    e->rate = rate;
    return e;
}
void EmitRateEvent::fire(EmitRateEvent* e, zge::Director* d) {
    SceneObject* const object = object_of(e, d);
    if (!object) return;
    if (object->kind() != zge::EffectObject::Kind) {
        set_rate_of_emitters(object, &e->rate);
        return;
    }
    // An effect stands in the list with the part of its EffectObject that is like a scene object.
    auto* const whole = guest::ptr<zge::EffectObject>(guest::to_guest(object) - offsetof(zge::EffectObject, unknown_10));
    if (zge::Effect* const effect = whole->effect.get()) old::set_effect_value(effect, guest::ref<uint32_t>(old::kEmitRateName), e->rate);
}
int EmitRateEvent::set_rate_of_emitters(SceneObject* object, const float* rate) {
    zge::visit_children(object, {old::kSetRateOfEmitters}, const_cast<float*>(rate));
    if (object->kind() == SceneObject::Emitter)
        static_cast<zge::EmitterKind*>(static_cast<zge::Emitter*>(object->target.get())->settings.get())->settings.births = *rate;
    return 1;
}

// ---- values of the emitters of an object
namespace {
// An event with the frame, the name and one number.
template <class Event> Event* read_with_number(addr track, zge::XmlDocument* xml, const char* key, float Event::* to) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame"), value = number_in(xml, key);
    Event* const e = new_event<Event>(track, frame, name);
    e->*to = value;
    return e;
}
// The kind of the emitter that the object is; the original does not ask what the object is.
zge::EmitterKind* kind_of_emitter(const SceneObject* object) {
    return static_cast<zge::EmitterKind*>(static_cast<zge::Emitter*>(object->target.get())->settings.get());
}
constexpr addr kSetVariationOfEmitters = 0x491970, kSetColorOfEmitters = 0x491b90;
}
EmitRateVarEvent* EmitRateVarEvent::read(addr track, zge::XmlDocument* xml) { return read_with_number(track, xml, "ratevar", &EmitRateVarEvent::variation); }
void EmitRateVarEvent::fire(EmitRateVarEvent* e, zge::Director* d) {
    if (SceneObject* const object = object_of(e, d)) set_variation_of_emitters(object, &e->variation);
}
int EmitRateVarEvent::set_variation_of_emitters(SceneObject* object, const float* variation) {
    zge::visit_children(object, {kSetVariationOfEmitters}, const_cast<float*>(variation));
    if (object->kind() == SceneObject::Emitter) kind_of_emitter(object)->settings.births_vary = *variation;
    return 1;
}
EmitSpeedEvent* EmitSpeedEvent::read(addr track, zge::XmlDocument* xml) { return read_with_number(track, xml, "speed", &EmitSpeedEvent::speed); }
void EmitSpeedEvent::fire(EmitSpeedEvent* e, zge::Director* d) {
    const SceneObject* const object = object_of(e, d);
    if (zge::EmitterKind* const kind = object ? kind_of_emitter(object) : nullptr) kind->settings.speed = e->speed;
}
EmitSizeEvent* EmitSizeEvent::read(addr track, zge::XmlDocument* xml) { return read_with_number(track, xml, "size", &EmitSizeEvent::size); }
void EmitSizeEvent::fire(EmitSizeEvent* e, zge::Director* d) {
    const SceneObject* const object = object_of(e, d);
    if (zge::EmitterKind* const kind = object ? kind_of_emitter(object) : nullptr) kind->size_from = e->size;
}
EmitEndSizeEvent* EmitEndSizeEvent::read(addr track, zge::XmlDocument* xml) { return read_with_number(track, xml, "size", &EmitEndSizeEvent::size); }
void EmitEndSizeEvent::fire(EmitEndSizeEvent* e, zge::Director* d) {
    const SceneObject* const object = object_of(e, d);
    if (zge::EmitterKind* const kind = object ? kind_of_emitter(object) : nullptr) kind->size_to = e->size;
}
EmitColorEvent* EmitColorEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame");
    float parts[4];
    for (uint32_t i = 0; i < 4; ++i) parts[i] = number_in(xml, std::array{"r", "g", "b", "a"}[i]);
    const uint32_t index = uint32_t(whole_in(xml, "index", 0));
    EmitColorEvent* const e = new_event<EmitColorEvent>(track, frame, name);
    for (uint32_t i = 0; i < 4; ++i) e->color[i] = colour_channel(parts[i]);
    e->index = index;
    return e;
}
void EmitColorEvent::fire(EmitColorEvent* e, zge::Director* d) {
    SceneObject* const object = object_of(e, d);
    if (!object) return;
    guest::ref<uint32_t>(kIndex) = e->index;
    set_color_of_emitters(object, reinterpret_cast<const uint32_t*>(e->color));
}
int EmitColorEvent::set_color_of_emitters(SceneObject* object, const uint32_t* color) {
    zge::visit_children(object, {kSetColorOfEmitters}, const_cast<uint32_t*>(color));
    constexpr uint32_t kFirstColor = 0x11;                 // the numbers of the settings from here on are the colours
    if (object->kind() == SceneObject::Emitter) zge::set_kind_number(kind_of_emitter(object), guest::ref<uint32_t>(kIndex) + kFirstColor, *color);
    return 1;
}
GammaEvent* GammaEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float brightness = number_in(xml, "brightness", 1), contrast = number_in(xml, "contrast", 1), gamma = number_in(xml, "gamma", 1);
    GammaEvent* const e = new_event<GammaEvent>(track, 0, name); // it has no frame of its own
    e->brightness = brightness;
    e->contrast = contrast;
    e->gamma = gamma;
    return e;
}
void GammaEvent::fire(GammaEvent* e, zge::Director*) {
    constexpr addr kBrightness = 0x85cde4;                 // then contrast and gamma
    guest::ref<std::array<float, 3>>(kBrightness) = {e->brightness, e->contrast, e->gamma};
    zge::send_brightness();
}

// ---- SetCollision
CollisionEvent* CollisionEvent::read(addr track, zge::XmlDocument* xml) {
    const float frame = number_in(xml, "frame");
    const uint32_t collides = flag_in(xml, "state", 0), name = name_in(xml, "event");
    CollisionEvent* const e = new_event<CollisionEvent>(track, frame, name);
    e->collides = collides;
    return e;
}
void CollisionEvent::fire(CollisionEvent* e, zge::Director* d) {
    SceneObject* const object = object_of(e, d);
    if (!object) return;
    if (zge::GraphicObject* const g = model_of(object)->root()) zge::set_in_world(g, e->collides, 1);
}

// ---- PlayAnim, StopAnim
PlayAnimEvent* PlayAnimEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame");
    const uint32_t animation = name_in(xml, "animation"), plays_all = flag_in(xml, "playAll", 0);
    PlayAnimEvent* const e = new_event<PlayAnimEvent>(track, frame, name);
    e->animation = animation;
    e->plays_all = plays_all;
    return e;
}
void PlayAnimEvent::fire(PlayAnimEvent* e, zge::Director* d) {
    SceneObject* const object = object_of(e, d);
    if (!object) return;
    zge::Animation* const animation = zge::find_animation(e->animation);
    if (!animation) return;
    const uint32_t flags = object->kind() == SceneObject::Camera ? uint32_t(zge::PlayKeepsLast) : 0;
    zge::play(object, zge::Pose::kMain, animation, 0, flags, 0, nullptr);
    if (!e->plays_all) return;
    last_until(d, e->frame + zge::duration(animation));
    if (d->paused) zge::finish_animation(object);          // a director that is run to its end at once
}
void PlayAnimEvent::undo(PlayAnimEvent* e, zge::Director* d) {
    SceneObject* const object = object_of(e, d);
    if (object && zge::find_animation(e->animation)) zge::finish_animation(object);
}
StopAnimEvent* StopAnimEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame");
    return new_event<StopAnimEvent>(track, frame, name);
}
void StopAnimEvent::fire(StopAnimEvent* e, zge::Director* d) {
    if (SceneObject* const object = object_of(e, d))
        if (zge::AnimatedObject* const a = zge::find_animated(object)) zge::remove(a);
}

// ---- StopDirector, FrameChange
StopDirectorEvent* StopDirectorEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame");
    const uint32_t script = name_in(xml, "script"), all = flag_in(xml, "allObjects", 0);
    StopDirectorEvent* const e = new_event<StopDirectorEvent>(track, frame, name);
    e->script = script;
    e->all_objects = all;
    return e;
}
void StopDirectorEvent::fire(StopDirectorEvent* e, zge::Director* d) {
    if (SceneObject* const object = object_of(e, d)) zge::drop_directors_of(d, object, e->script, e->all_objects);
}
FrameChangeEvent* FrameChangeEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame");
    const int32_t number = whole_in(xml, "number", 0);
    FrameChangeEvent* const e = new_event<FrameChangeEvent>(track, frame, name);
    e->number = number;
    return e;
}
void FrameChangeEvent::fire(FrameChangeEvent* e, zge::Director* d) {       // another level of detail stands for another picture
    SceneObject* const object = object_of(e, d);
    if (!object || object->kind() != SceneObject::Model) return;
    zge::GraphicObject* const g = model_of(object)->root();
    if (g && g->geometry && uint32_t(e->number) < zge::count_details(g->geometry.get())) zge::set_detail(g, uint8_t(e->number));
}

// ---- AlphaBlend
AlphaBlendEvent* AlphaBlendEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame"), from = number_in(xml, "startAlpha"), to = number_in(xml, "endAlpha"), duration = number_in(xml, "duration");
    const uint32_t part = name_in(xml, "part");
    AlphaBlendEvent* const e = new_event<AlphaBlendEvent>(track, frame, name);
    e->from = from, e->to = to, e->duration = duration;
    e->part = part;
    return e;
}
void AlphaBlendEvent::fire(AlphaBlendEvent* e, zge::Director* d) {
    SceneObject* const object = object_of(e, d);
    if (!object) return;
    auto* const p = new_of_pool<AlphaBlendProcedure>();
    p->table = AlphaBlendProcedure::kTable;
    p->object = zge::ptr_to(object);
    p->part = e->part;
    p->begins = e->frame;
    p->from = e->from, p->to = e->to;
    p->duration = e->duration;
    zge::push_back(&d->running, &p->link);
    last_until(d, e->duration + e->frame);
}

int AlphaBlendProcedure::step(AlphaBlendProcedure* p, zge::Director*, float time) {
    SceneObject* const object = p->object.get();
    if (!object || object->kind() != SceneObject::Model || 0 >= p->duration) return 0;
    float t = (time - p->begins) / p->duration;
    if (0 > t) t = 0;
    else if (t > 1) t = 1;
    if (!p->part) {
        if (zge::GraphicObject* const g = model_of(object)->root()) {
            static const float kOne = 1.0f, kMost = 255.0f;
            const int32_t opacity = int32_t(float(((zge::x87(kOne) - t) * p->from + zge::x87(t) * p->to) * kMost));
            zge::set_opacity(g, uint32_t(opacity));
        }
    } else zge::visit_tree(model_of(object)->root(), {old::kSetOpacityOfPart}, p);
    return t != 1 ? 1 : 0;
}
int AlphaBlendProcedure::set_opacity_of_part(zge::GraphicObject* g, AlphaBlendProcedure* p) {
    if (!g->geometry || g->geometry->part_name != p->part) return 1;
    g->look = (g->look & 0xf00fffff) | uint32_t(p->part_opacity) << 20;
    return 0;
}

// ---- Impulse
ImpulseEvent* ImpulseEvent::construct(ImpulseEvent* e, addr track, float frame, uint32_t name, const zge::Vector* offset, uint32_t part, float radius, float strength) {
    e->prepare(track, frame, name, kTable);
    if (offset) e->offset.x = offset->x, e->offset.y = offset->y, e->offset.z = offset->z;
    else e->offset.x = e->offset.y = e->offset.z = 0;
    e->part = part;
    e->radius = radius;
    e->strength = strength;
    return e;
}
ImpulseEvent* ImpulseEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame");
    const uint32_t part = name_in(xml, "relPart");
    const float radius = number_in(xml, "radius"), strength = number_in(xml, "strength");
    const port::Temporary<zge::Vector> offset;
    *offset = offset_in(xml);
    return construct(new_of_pool<ImpulseEvent>(), track, frame, name, &*offset, part, radius, strength);
}
void ImpulseEvent::fire(ImpulseEvent* e, zge::Director* d) {
    // Without a model the matrix has no place of its own: the original reads what its stack held there.
    const port::AlignedFrame frame(32, 0x2e0);
    SceneObject* const object = object_of(e, d);
    if (!object) return;
    zge::Matrix& m = frame.at<zge::Matrix>(0x60);
    const zge::ModelPart* part = nullptr;
    if (object->kind() == SceneObject::Model) {
        const zge::ModelInstance* const model = model_of(object);
        part = e->part ? zge::find_part(model, e->part) : model->parts.get();
        if (part) {
            zge::bone_matrix(model, part, &m, 0);
            if (!zge::is_right_handed(&m)) zge::mirror_x(&m, &m);
        }
    }
    if (!part) zge::set_axes(&m, object->turn);
    const zge::Vector &o = e->offset, x = m.row[0], y = m.row[1], z = m.row[2], at = m.row[3];
    const float middle[3] = {o.x * x.x + o.y * y.x + (o.z * z.x + at.x), o.x * x.y + o.y * y.y + (o.z * z.y + at.y), o.x * x.z + o.y * y.z + (o.z * z.z + at.z)};
    const float radius = e->radius;
    const Local<zge::Box> box;
    box->low = {middle[0] + (0 - radius), middle[1] + (0 - radius), middle[2] + (0 - radius), 0 + (0 - radius)};
    box->high = {middle[0] + radius, middle[1] + radius, middle[2] + radius, 0 + radius};
    const Local<old::PhysicsArray> pairs;
    pairs->room = kForeignMemory;
    old::find_in_box(guest::ref<addr>(old::kPhysicsWorld), &*box, &*pairs);
    const Local<Vec> push;
    for (int32_t i = 0, count = pairs->count; i < count; ++i) {
        const addr handle = reinterpret_cast<const old::PlacePair*>(pairs->items.get())[i].second;
        const addr place = handle + guest::ref<int8_t>(handle + 5);
        if (!old::is_body(place)) continue;
        const addr body = old::owner_of(place);
        if (old::body_is_fixed(body)) continue;
        const Vec& there = old::place_of_motion(body);
        const Vec away{there.x - middle[0], there.y - middle[1], there.z - middle[2], there.w - 0};
        const float squared = away.z * away.z + (away.y * away.y + away.x * away.x);
        const float guess = zge::inverse_root_estimate(squared);
        const float inverse = 0.5f * guess * (3.0f - squared * guess * guess), distance = squared * inverse;
        if (!(radius >= distance)) continue;
        const float share = (radius - distance) * (radius - distance) / (radius * radius) * e->strength;
        *push = {share * (inverse * away.x), share * (inverse * away.y), share * (inverse * away.z), share * (inverse * away.w)};
        if (const int type = old::kind_of_motion(body); type <= 0 || type > 5) continue;
        old::wake_body(body);
        old::apply_impulse(body, &*push);
    }
    if (!(pairs->room & kForeignMemory)) old::release_physics(pairs->items.value, (pairs->room & 0x3fffffff) * sizeof(old::PlacePair));
}

// ---- AttachObject, MoveObject
AttachObjectEvent* AttachObjectEvent::construct(AttachObjectEvent* e, addr track, float frame, uint32_t name, const zge::Vector* offset, const zge::Quaternion* turn, uint32_t attached_name, uint32_t part, uint32_t attaches) {
    e->prepare(track, frame, name, kTable);
    e->attached = {};
    e->attached_name = attached_name;
    e->part = part;
    e->attaches = attaches;
    if (offset) e->offset.x = offset->x, e->offset.y = offset->y, e->offset.z = offset->z;
    else e->offset.x = e->offset.y = e->offset.z = 0;
    e->turn = turn ? *turn : zge::Quaternion{0, 0, 0, 1};
    return e;
}
AttachObjectEvent* AttachObjectEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame");
    const uint32_t attaches = flag_in(xml, "state", 0), attached = name_in(xml, "attachedObject"), part = name_in(xml, "part");
    const port::Temporary<zge::Vector> offset;
    *offset = offset_in(xml);
    const float x = number_in(xml, "rotX"), y = number_in(xml, "rotY"), z = number_in(xml, "rotZ");
    const port::Temporary<zge::Quaternion> turn;
    *turn = turn_of_degrees(x, y, z);
    return construct(new_of_pool<AttachObjectEvent>(), track, frame, name, &*offset, &*turn, attached, part, attaches);
}
void AttachObjectEvent::fire(AttachObjectEvent* e, zge::Director* d) {
    if (!d->objects) return;
    SceneObject* const parent = object_of(e, d);
    SceneObject* const child = d->objects.get()[e->attached->index].get();
    if (!parent || !child) return;
    if (!e->attaches) {
        zge::detach(child, 0);
        return;
    }
    zge::ModelPart* part = nullptr;
    if (parent->kind() == SceneObject::Model) {
        const zge::ModelInstance* const model = model_of(parent);
        part = e->part ? zge::find_part(model, e->part) : model->parts.get();
    }
    zge::move(child, &e->offset);
    zge::turn(child, &e->turn);
    zge::attach(child, parent, part);
    zge::update(parent);
    zge::bodies_follow(child, 0, 1);
}
MoveObjectEvent* MoveObjectEvent::construct(MoveObjectEvent* e, addr track, float frame, uint32_t name, const zge::Vector* offset, const zge::Quaternion* turn, uint32_t target_name, float duration, uint32_t ignores_target_turn) {
    e->prepare(track, frame, name, kTable);
    e->duration = duration;
    e->target = {};
    e->target_name = target_name;
    e->offset.x = offset->x, e->offset.y = offset->y, e->offset.z = offset->z;
    e->turn = *turn;
    e->ignores_target_turn = ignores_target_turn;
    return e;
}
MoveObjectEvent* MoveObjectEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame");
    const uint32_t target = name_in(xml, "target");
    const float duration = number_in(xml, "duration");
    const float x = number_in(xml, "x"), y = number_in(xml, "y"), z = number_in(xml, "z");
    const port::Temporary<zge::Vector> offset;
    *offset = {x, y, z, 0};
    const float turn_x = number_in(xml, "rotX"), turn_y = number_in(xml, "rotY"), turn_z = number_in(xml, "rotZ");
    const uint32_t ignores = flag_in(xml, "ignoreTargetOrientation", 0);
    const port::Temporary<zge::Quaternion> turn;
    *turn = turn_of_degrees(turn_x, turn_y, turn_z);
    return construct(new_of_pool<MoveObjectEvent>(), track, frame, name, &*offset, &*turn, target, duration, ignores);
}
void MoveObjectEvent::fire(MoveObjectEvent* e, zge::Director* d) {
    const auto* const objects = d->objects.get();
    if (!objects) return;
    SceneObject* const object = object_of(e, d);
    SceneObject* const target = objects[e->target->index].get();
    if (!object || !target) return;
    auto* const p = MoveObjectProcedure::construct(new_of_pool<MoveObjectProcedure>(), object, e->frame, &e->offset, target, e->duration, &e->turn, e->ignores_target_turn);
    zge::push_back(&d->running, p ? &p->link : nullptr);
    last_until(d, e->duration + e->frame);
}
MoveObjectProcedure* MoveObjectProcedure::construct(MoveObjectProcedure* p, SceneObject* object, float begins, const zge::Vector* offset, SceneObject* target, float duration,
                                                    const zge::Quaternion* turn, uint32_t ignores_target_turn) {
    p->table = kTable;
    p->begins = begins;
    p->object = zge::ptr_to(object);
    p->duration = duration;
    p->from = {offset->x, offset->y, offset->z, p->from.w};
    p->to = {offset->x, offset->y, offset->z, p->to.w};
    p->from_turn = p->to_turn = {0, 0, 0, 1};
    p->ignores_target_turn = ignores_target_turn;
    if (!object || !target) return p;
    p->from = {object->place.x, object->place.y, object->place.z, p->from.w};
    p->from_turn = object->turn;
    if (!ignores_target_turn) zge::rotate(&p->to, target->turn, p->to);
    p->to.x = target->place.x + p->to.x;
    p->to.y = target->place.y + p->to.y;
    p->to.z = target->place.z + p->to.z;
    p->to_turn = zge::multiply(ignores_target_turn ? object->turn : target->turn, *turn);
    return p;
}
int MoveObjectProcedure::step(MoveObjectProcedure* p, zge::Director*, float time) {
    SceneObject* const object = p->object.get();
    if (!object || object->kind() != SceneObject::Model || 0 >= p->duration) return 0;
    float t = (time - p->begins) / p->duration;
    if (0 > t) t = 0;
    else if (t > 1) t = 1;
    const zge::Vector& a = p->from;
    const zge::Vector& b = p->to;
    const port::Temporary<zge::Vector> place;
    *place = {(b.x - a.x) * t + a.x, (b.y - a.y) * t + a.y, (b.z - a.z) * t + a.z, 0};
    zge::move(object, &*place);
    const zge::Quaternion& q = p->from_turn;
    const zge::Quaternion& r = p->to_turn;
    const float dot = q.x * r.x + q.z * r.z + q.y * r.y + q.w * r.w;
    const float near = 1.0f - t, far = 0 > dot ? 0.0f - t : t;  // the shorter way round
    const float x = q.x * near + r.x * far, y = q.y * near + r.y * far, z = q.z * near + r.z * far, w = q.w * near + r.w * far;
    const float length = float(zge::square_root(zge::x87(std::fabs(w * w + z * z + y * y + x * x))));
    const float scale = 1.0f / length;
    const port::Temporary<zge::Quaternion> turned;
    *turned = {scale * x, scale * y, scale * z, scale * w};
    zge::turn(object, &*turned);
    return t != 1.0f;
}

// ---- SetFogParams
FogProcedure* FogProcedure::construct(FogProcedure* p, zge::Camera* camera, float frame, float duration, float near_to, float far_to, uint32_t colour_to, float far_from, uint32_t colour_from, uint32_t has_colour, uint32_t has_alpha, float near_from) {
    static const float kPerByte = 1 / 255.0f;
    p->table = kTable;
    p->unknown_10 = 0;
    p->camera = zge::ptr_to(camera);
    p->begins = frame;
    p->ends = frame + duration;
    p->near_from = near_from, p->near_to = near_to;
    p->far_from = far_from, p->far_to = far_to;
    p->has_colour = has_colour, p->has_alpha = has_alpha;
    const auto part = [](uint32_t colour, uint32_t i) { return float(colour >> 8 * i & 0xff) * kPerByte; };
    if (has_colour) for (uint32_t i = 0; i < 3; ++i) p->colour_from[i] = part(colour_from, i), p->colour_to[i] = part(colour_to, i);
    if (has_alpha) p->colour_from[3] = part(colour_from, 3), p->colour_to[3] = part(colour_to, 3);
    return p;
}
int FogProcedure::step(FogProcedure* p, zge::Director*, float time) {
    float t = 1;
    if (!(time >= p->ends)) {
        t = (time - p->begins) / (p->ends - p->begins);
        if (0 > t) return 1;                               // not yet
    }
    zge::Camera* const c = p->camera.get();
    if (p->near_to != -1.0f) {
        c->fog_near = (p->near_to - p->near_from) * t + p->near_from;
        c->flags |= zge::Camera::NewFog;
    }
    if (p->far_to != -1.0f) {
        c->fog_far = (p->far_to - p->far_from) * t + p->far_from;
        c->flags |= zge::Camera::NewFog;
    }
    if (p->has_colour || p->has_alpha) {
        const auto mixed = [&](uint32_t i) {
            const zge::x87 from = p->colour_from[i];
            static const float kMost = 255.0f;
            return uint32_t(uint8_t(int32_t(float(((p->colour_to[i] - from) * t + from) * kMost))));
        };
        uint32_t colour = c->fog_color;
        if (p->has_colour) colour = mixed(0) | mixed(1) << 8 | mixed(2) << 16 | (colour & 0xff000000);
        const uint32_t alpha = p->has_alpha ? mixed(3) : c->fog_color >> 24;
        c->fog_color = (colour & 0xffffff) | alpha << 24;
        c->flags |= zge::Camera::NewFog;
    }
    return 1.0f > t ? 1 : 0;
}
FogEvent* FogEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame"), duration = number_in(xml, "duration");
    const float near = number_in(xml, "nearZ", -1), far = number_in(xml, "farZ", -1);
    float colour[4];
    colour[0] = number_in(xml, "red", -1);
    colour[1] = number_in(xml, "green", -1);
    colour[2] = number_in(xml, "blue", -1);
    colour[3] = number_in(xml, "alpha", -1);
    const uint32_t reverts = flag_in(xml, "revert", 0);
    uint32_t has_colour = 0, has_alpha = 0;
    for (int i = 0; i < 3; ++i) {
        if (colour[i] != -1.0f) has_colour = 1;
        else colour[i] = 0;
    }
    if (colour[3] == -1.0f) colour[3] = 1;
    else has_alpha = 1;
    uint8_t bytes[4];
    for (int i = 0; i < 4; ++i) bytes[i] = colour_channel(colour[i]);
    FogEvent* const e = new_event<FogEvent>(track, frame, name);
    e->duration = duration;
    e->near = near, e->far = far;
    std::memcpy(e->colour, bytes, 4);
    e->has_colour = has_colour, e->has_alpha = has_alpha;
    e->reverts = reverts;
    return e;
}
void FogEvent::fire(FogEvent* e, zge::Director* d) {
    SceneObject* const object = object_of(e, d);
    if (!object) return;
    auto* const c = static_cast<zge::Camera*>(object->target.get());
    const float near_now = c->fog_near, far_now = c->fog_far;
    const uint32_t colour_now = c->fog_color;
    if (e->reverts) {                                      // the event itself keeps what it goes back to
        e->near = c->kept_fog_near;
        e->far = c->kept_fog_far;
        std::memcpy(e->colour, &c->kept_fog_color, 4);
    }
    if (e->duration != 0) {
        uint32_t colour;
        std::memcpy(&colour, e->colour, 4);
        auto* const p = FogProcedure::construct(new_of_pool<FogProcedure>(), c, e->frame, e->duration, e->near, e->far, colour, far_now, colour_now, e->has_colour, e->has_alpha, near_now);
        zge::push_back(&d->running, &p->link);
        last_until(d, e->duration + e->frame);
        return;
    }
    if (e->near != -1.0f) {
        c->fog_near = e->near;
        c->flags |= zge::Camera::NewFog;
    }
    if (e->far != -1.0f) {
        c->fog_far = e->far;
        c->flags |= zge::Camera::NewFog;
    }
    if (!e->has_colour && !e->has_alpha) return;
    const uint32_t current = c->fog_color;
    if (!e->has_alpha) e->colour[3] = uint8_t(current >> 24);
    if (!e->has_colour) for (uint32_t i = 0; i < 3; ++i) e->colour[i] = uint8_t(current >> 8 * i);
    std::memcpy(&c->fog_color, e->colour, 4);
    c->flags |= zge::Camera::NewFog;
}

// ---- SetShadow
ShadowEvent* ShadowEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame");
    const uint32_t throws = flag_in(xml, "state", 0), part = name_in(xml, "part");
    ShadowEvent* const e = new_event<ShadowEvent>(track, frame, name);
    e->throws = throws;
    e->part = part;
    return e;
}
void ShadowEvent::fire(ShadowEvent* e, zge::Director* d) {
    SceneObject* const object = object_of(e, d);
    if (!object || object->kind() == SceneObject::Light) return;
    const uint32_t mode = e->throws ? 3 : 0;
    if (!e->part) {
        if (zge::GraphicObject* const g = model_of(object)->root()) zge::set_mode_of(g, mode);
    } else if (object->kind() == SceneObject::Model) zge::set_mode_of(model_of(object)->root(), mode);
}

// ---- CallDirector
CallDirectorEvent* CallDirectorEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame");
    const uint32_t script = name_in(xml, "director"), library = name_in(xml, "library");
    flag_in(xml, "track", 1);
    CallDirectorEvent* const e = new_event<CallDirectorEvent>(track, frame, name);
    e->script = script;
    e->library = library;
    e->track_of_call = 0;
    return e;
}
void CallDirectorEvent::fire(CallDirectorEvent* e, zge::Director* d) {
    const zge::ScriptLibrary* const library = e->library ? zge::find<zge::ScriptLibrary>(guest::ref<zge::Tree>(old::kScriptLibraries), e->library)
                                                        : d->script->library.get();
    if (!library) return;
    zge::Script* const script = zge::find_script_in(library, e->script);
    if (!script) return;
    if (auto* const child = port::virtual_call<zge::Director*>(d, zge::Director::CallScript, script, e->track_of_call))
        port::virtual_call<void>(child, zge::Director::Start, 0u);
}

// ---- AnimPosition
AnimPositionEvent* AnimPositionEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame");
    const uint32_t animation = name_in(xml, "animation"), stream = name_in(xml, "stream");
    AnimPositionEvent* const e = new_event<AnimPositionEvent>(track, frame, name);
    e->animation = animation;
    e->stream = stream;
    return e;
}
void AnimPositionEvent::fire(AnimPositionEvent* e, zge::Director* d) {
    SceneObject* const object = object_of(e, d);
    if (!object) return;
    const zge::Animation* const animation = zge::find_animation(e->animation);
    if (!animation || !e->stream) return;
    const port::Temporary<zge::BoneTracks> tracks;
    zge::find_tracks(animation, &*tracks, e->stream);
    const port::Temporary<zge::Quaternion> turn;
    if (zge::sample_turn(&*tracks, 0, &*turn)) zge::turn(object, &*turn);
    const port::Temporary<zge::Vector> place;
    if (zge::sample_place(&*tracks, 0, &*place)) zge::move(object, &*place);
}

// ---- EnableVisBox
VisibilityBoxEvent* VisibilityBoxEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame");
    const uint32_t open = flag_in(xml, "state", 1), visible = flag_in(xml, "visibility", 1), region = name_in(xml, "regionName");
    VisibilityBoxEvent* const e = new_event<VisibilityBoxEvent>(track, frame, name);
    e->region = region;
    e->visible = visible;
    e->open = open;
    return e;
}
// The object of the track is the camera: from its place the rooms are searched again.
void VisibilityBoxEvent::fire(VisibilityBoxEvent* e, zge::Director* d) {
    SceneObject* const object = object_of(e, d);
    if (!object) return;
    auto* const camera = static_cast<zge::Camera*>(object->target.get());
    zge::Zone* const zone = zone_named(e->region);
    camera->derived |= 1u << zge::Camera::InWorld;
    if (!zone) return;
    zone->flags = uint16_t((zone->flags & ~uint32_t(kZoneUnseen)) | (e->visible ? 0u : uint32_t(kZoneUnseen)));
    zge::set_zone_left_out(zone, e->open, &camera->matrices[zge::Camera::InWorld].row[3]);
}
addr spawn_effect_of_director(zge::Director*, uint32_t name, zge::SceneObject*, uint32_t instance, uint32_t, const char*) {
    const port::Temporary<EffectOrder> order;
    *order = {};
    order->table = original::kEffectOrderTable;
    order->matrix = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
    order->entry[2] = name;
    order->name = instance;
    order->flags = 0x22;
    const addr effect = create_effect(&*order);
    if (order->owner) port::virtual_call<void>(guest::ptr(order->owner), 0, 1u);
    return effect;
}
} // namespace xmn::world
