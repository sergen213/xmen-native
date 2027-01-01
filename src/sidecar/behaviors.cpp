#include "image/start.h"
#include "sidecar/behaviors.h"
#include "sidecar/package.h"
#include "sidecar/runtime.h"
#include "sidecar/services.h"
#include "sidecar/ui.h"
#include "zge/math.h"
#include "zge/text.h"
#include "core/c_library.h"
#include <cmath>

namespace xmn::sidecar {
using zge::x87;

namespace {
constexpr Place kNewAnimation{0x7f60b8, 0x23}, kOldAnimation{0x7f60b8, 0x30}, kOldAnimationFactory{0x7f60b8, 0x23}, kNewDrawable{0x7f6110, 0x1f}, kOldDrawable{0x7f6110, 0x2c},
    kOldDrawableFactory{0x7f6110, 0x1f};
inline const image::Text kNoFloatTarget{0x7f6ae4, "unknown target for float ... id %d\n"};
inline const image::Text kNoIntegerTarget{0x7f6b08, "unknown target for integer ... id %d\n"};
inline const image::Text kFailedToLoad{0x7f6b3c, "failed to load package '%s'\n"};
inline const image::Text kFailedToLink{0x7f6b5c, "failed to link package '%s'\n"};
inline const image::Text kFailedToCreate{0x7f6b7c, "failed to create UI from package '%s'\n"};

enum class Track : uint32_t { Numbers = 0, Bits = 1, Events = 2, Rotations = 3 };

const float* numbers(const uint8_t* list) { return reinterpret_cast<const float*>(list); }
const int32_t* integers(const uint8_t* list) { return reinterpret_cast<const int32_t*>(list); }
float number(const uint8_t* at) { return *numbers(at); }
// The whole frame that the time is in, of a track with `rate` frames a second.
uint32_t frame_at(x87 frames) { return uint32_t(zge::whole_towards_zero(x87(std::floor(double(frames))))); }

void warn(addr format, Element* e) { log_message(Log::Warning, guest::ptr<const char>(format), e->id_number()); }

// A value of a track with keys, straight between two keys. Outside of them: the first or the last one.
float value_at(float time, const float* keys, const float* values, uint32_t count) {
    if (time >= keys[count - 1]) return values[count - 1];
    if (time <= keys[0]) return values[0];
    float key = keys[0], value = values[0];
    for (uint32_t i = 0; i < count; ++i) {
        if (keys[i] == time) return values[i];
        if (keys[i] > time) {
            const x87 share = (x87(time) - key) / (x87(keys[i]) - key);
            return float((x87(values[i]) - value) * share + value);
        }
        key = keys[i];
        value = values[i];
    }
    return 0;
}
// The same for whole numbers, which the original works out in another order.
int32_t value_at(float time, const float* keys, const int32_t* values, uint32_t count) {
    x87 result = 0;
    if (time >= keys[count - 1]) result = values[count - 1];
    else if (time <= keys[0]) result = values[0];
    else {
        float key = keys[0], value = float(values[0]);
        for (uint32_t i = 0; i < count; ++i) {
            if (keys[i] == time) {
                result = values[i];
                break;
            }
            if (keys[i] > time) {
                result = (x87(values[i]) - value) / (x87(keys[i]) - key) * (x87(time) - key) + value;
                break;
            }
            key = keys[i];
            value = float(values[i]);
        }
    }
    return int32_t(zge::whole_towards_zero(result));
}
} // namespace

uint8_t* animated_word(Element* e, const uint8_t* target) {
    auto* const found = static_cast<Element*>(e->follow(reinterpret_cast<const ElementPath*>(part(target, 0, 0xc))));
    if (!found) return nullptr;
    uint8_t* const data = found->data_of(word(part(target, 1, 0xc), 0));
    return data ? data + word(part(target, 2, 0xc), 0) : nullptr;
}

void between_rotations(const float* from, const float* to, float share, float* out) {
    static const float kSame = guest::ref<float>(0x8009a8), kOne = 1;
    const x87 dot = x87(to[3]) * from[3] + x87(to[2]) * from[2] + x87(from[0]) * to[0] + x87(to[1]) * from[1];
    float cosine = float(dot);
    float end[4] = {to[0], to[1], to[2], to[3]};
    if (dot < 0) {
        for (float& v : end) v = -v;
        cosine = -cosine;
    }
    const x87 angle = c_library::arc_cosine(x87(cosine));
    const float theta = float(angle);
    if (angle < kSame) {
        for (uint32_t i = 0; i < 4; ++i) out[i] = float((x87(end[i]) - from[i]) * share + from[i]);
        return;
    }
    const x87 scale = x87(kOne) / zge::sine(theta);
    const x87 first = zge::sine((x87(kOne) - share) * theta) * scale;
    const x87 second = zge::sine(x87(theta) * share) * scale;
    for (uint32_t i = 0; i < 4; ++i) out[i] = float(first * from[i] + second * end[i]);
}

// ---- animation ----------------------------------------------------------------------------------------------------------------------------
AnimationBehavior* AnimationBehavior::construct(addr, AnimationData* block) {
    data = zge::ptr_to(block);
    table = kTable;
    time = 0;
    timer = 0;
    return this;
}
void AnimationBehavior::release_self() {
    destruct();
    release(this, kOldAnimation);
}

void AnimationBehavior::stop(Element* e) {
    if (!timer) return;
    e->owner()->timers.remove(guest::to_guest(e), timer);
    timer = 0;
}

void AnimationBehavior::start(Element* e, int32_t animation) {
    Resource* const resource = e->owner()->resource_of(data->resource);
    const uint8_t* const block = resource->data();
    const uint8_t* const animations = part(block, 0, 4);
    if (animation >= 0 && animation < int32_t(word(animations, 0))) {
        time = 0;
        data->current = animation;
        stop(e);
        timer = e->owner()->timers.add(0, guest::to_guest(e));
        step(e, part(animations, uint32_t(data->current) + 1, 4), 0);
    }
    resource->remove_user();
}

bool AnimationBehavior::hear(Element* e, ElementEvent* event) {
    switch (event->code) {
    case ElementEvent::Loaded:
        if (data->current != -1) start(e, data->current);
        return true;
    case ElementEvent::Destroy:
    case ElementEvent::StopAnimation: stop(e); return true;
    case ElementEvent::PlayAnimation: start(e, event->animation); return true;
    case ElementEvent::Timer: {
        if (timer != event->timer.number) return false;
        Resource* const resource = e->owner()->resource_of(data->resource);
        const uint8_t* const block = resource->data();
        const uint8_t* const animations = part(block, 0, 4);
        if (data->current >= 0 && data->current < int32_t(word(animations, 0))) step(e, part(animations, uint32_t(data->current) + 1, 4), event->timer.seconds);
        resource->remove_user();
        return true;
    }
    default: return false;
    }
}

void AnimationBehavior::step(Element* e, const uint8_t* animation, float seconds) {
    const x87 passed = x87(seconds) * data->speed;
    const float passed_stored = float(passed);
    const x87 now = passed + time;
    time = float(now);
    const auto duration = [&] { return number(part(animation, 0, 8)); };
    if (now >= duration()) {
        const port::Temporary<ElementEvent> ended;
        ended->code = ElementEvent::AnimationEnded;
        ended->bytes = 0xc;
        ended->animation = data->current;
        e->send(&*ended);
        if (ended->animation == -1) {
            e->owner()->timers.remove(guest::to_guest(e), timer);
            timer = 0;
            time = duration();
        } else time = float(x87(time) - duration());
    }
    for (uint32_t t = 0; t < word(part(animation, 1, 8), 0); ++t) {
        const uint8_t* const track = part(part(animation, 1, 8), t + 1, 4);
        const auto kind = Track(word(part(track, 0, 0xc), 0));
        if (kind == Track::Numbers) {
            const float rate = number(part(track, 1, 0xc));
            const uint8_t* const v = part(track, 2, 0xc);
            float value = 0;
            if (rate != 0) {
                const x87 frames = x87(time) * rate;
                const float frames_stored = float(frames);
                const uint32_t frame = frame_at(frames);
                const x87 share = x87(frames_stored) - zge::unsigned_number(frame);
                const uint32_t count = word(part(v, 1, 0x10), 0);
                const uint32_t i = frame % count, next = i + 1 < count ? i + 1 : count - 1;
                const float* const values = numbers(part(v, 3, 0x10));
                value = float((x87(values[next]) - values[i]) * share + values[i]);
            } else value = value_at(time, numbers(part(v, 2, 0x10)), numbers(part(v, 3, 0x10)), word(part(v, 1, 0x10), 0));
            if (uint8_t* const to = animated_word(e, part(v, 0, 0x10))) *reinterpret_cast<float*>(to) = value;
            else warn(kNoFloatTarget, e);
        } else if (kind == Track::Bits) {
            const uint8_t* const v = part(track, 2, 0xc);
            const int32_t value = value_at(time, numbers(part(v, 4, 0x18)), integers(part(v, 5, 0x18)), word(part(v, 1, 0x18), 0));
            if (uint8_t* const to = animated_word(e, part(v, 0, 0x18))) {
                uint32_t& target = *reinterpret_cast<uint32_t*>(to);
                target = uint32_t(value) << (word(part(v, 3, 0x18), 0) & 31) | (target & ~word(part(v, 2, 0x18), 0));
            } else warn(kNoIntegerTarget, e);
        } else if (kind == Track::Events) {
            const uint8_t* const v = part(track, 2, 0xc);
            const uint32_t count = word(part(v, 1, 0x10), 0);
            if (!count) continue;
            const float before = float(x87(time) - passed_stored);
            const float* const keys = numbers(part(v, 2, 0x10));
            for (uint32_t i = 0; i < count; ++i) {
                if (!(before <= keys[i] && keys[i] <= time)) continue; // only the first one that was passed rings
                if (auto* const to = static_cast<Element*>(e->follow(reinterpret_cast<const ElementPath*>(part(v, 0, 0x10))))) {
                    const port::Temporary<ElementEvent> passed_key;
                    passed_key->code = ElementEvent::AnimationKey;
                    passed_key->bytes = 0x14;
                    passed_key->key = {data->current, time, integers(part(v, 3, 0x10))[i]};
                    to->send(&*passed_key);
                }
                break;
            }
        } else if (kind == Track::Rotations) {
            const float rate = number(part(track, 1, 0xc));
            const uint8_t* const v = part(track, 2, 0xc);
            if (rate == 0) continue;
            const x87 frames = x87(time) * rate;
            const float frames_stored = float(frames);
            const uint32_t frame = frame_at(frames);
            const float share = float(x87(frames_stored) - zge::unsigned_number(frame));
            const uint32_t count = word(part(v, 1, 0x10), 0);
            const uint32_t i = frame % count, next = (i + 1) % count;
            const float* const samples = numbers(part(v, 3, 0x10));
            float turned[4];
            between_rotations(samples + i * 4, samples + next * 4, share, turned);
            auto* const to = reinterpret_cast<float*>(animated_word(e, part(v, 0, 0x10)));
            for (uint32_t k = 0; k < 4; ++k) to[k] = turned[k];
        }
    }
}

// ---- a picture inside an element ----------------------------------------------------------------------------------------------------------
DrawableBehavior* DrawableBehavior::construct(addr, char* block) {
    table = kTable;
    package = zge::ptr_to(block);
    child = {};
    return this;
}
void DrawableBehavior::destruct() {
    table = kTable;
    if (child) {
        port::virtual_call<void>(child.get(), UserInterface::Release);
        child = {};
    }
    table = kInterfaceTable;
}
void DrawableBehavior::release_self() {
    destruct();
    release(this, kOldDrawable);
}

int32_t DrawableBehavior::load(Element* e) {
    if (child) return 0;
    if (!*package.get()) return 1;
    Package* found = package_manager()->find(package.get());
    if (!found) {
        const port::Temporary<Ptr<Package>> made;
        if (package_manager()->load(package.get(), &*made, nullptr) != 1) {
            log_message(Log::Error, guest::ptr<const char>(kFailedToLoad), static_cast<const char*>(package.get()));
            return 0;
        }
        if (package_manager()->finish() != 1) {
            log_message(Log::Error, guest::ptr<const char>(kFailedToLink), static_cast<const char*>(package.get()));
            return 0;
        }
        found = made->get();
    }
    Resource* const picture = found->resource(0);
    UserInterface* const parent = e->owner();
    child = zge::ptr_to(runtime()->create_ui(port::virtual_call<addr>(parent, UserInterface::Context), picture, parent));
    picture->remove_user();
    found->remove_user();
    if (!child) {
        log_message(Log::Error, guest::ptr<const char>(kFailedToCreate), static_cast<const char*>(package.get()));
        return 0;
    }
    child->is_ticked = 0;                                   // the parent's tree draws and tells it
    return 1;
}

bool DrawableBehavior::hear(Element* e, ElementEvent* event) {
    switch (event->code) {
    case ElementEvent::Loaded: return load(e) == 1;
    case ElementEvent::Destroy: return false;
    case ElementEvent::SetPackage:
        if (child) {
            port::virtual_call<void>(child.get(), UserInterface::Release);
            child = {};
        }
        zge::copy_text(package.get(), event->property.path.get());
        load(e);
        return true;
    default:
        if (!child) return false;
        return port::virtual_call<bool>(port::virtual_call<Element*>(child.get(), UserInterface::Root), Element::Send, event);
    }
}

// ---- factories ----------------------------------------------------------------------------------------------------------------------------
void release_animation_factory(BehaviorFactory* f) {
    if (!--f->users) release(f, kOldAnimationFactory);
}
void release_drawable_factory(BehaviorFactory* f) {
    if (!--f->users) release(f, kOldDrawableFactory);
}
AnimationBehavior* create_animation(BehaviorFactory*, addr entry, AnimationData* block) {
    auto* const made = static_cast<AnimationBehavior*>(take(sizeof(AnimationBehavior), kNewAnimation));
    return made ? made->construct(entry, block) : nullptr;
}
DrawableBehavior* create_drawable(BehaviorFactory*, addr entry, char* block) {
    auto* const made = static_cast<DrawableBehavior*>(take(sizeof(DrawableBehavior), kNewDrawable));
    return made ? made->construct(entry, block) : nullptr;
}
} // namespace xmn::sidecar
