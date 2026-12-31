// Pictures under the feet, pictures that fade, and the tuning values of the picture as a whole.
#include "heroes/character_effects.h"
#include "heroes/fury_pictures.h"
#include "heroes/geometry.h"
#include "heroes/original.h"
#include "world/anim_object.h"
#include "zge/animation_player.h"
#include "zge/graphic_object.h"
#include "zge/math.h"
#include "zge/screen.h"

namespace xmn::heroes {
using namespace original;
namespace {
void remove_fade(int32_t* i) {                     // the last one takes its place. At the front the original forgets to look at that one
    PhysicsArray<Ptr<PictureFade>>& all = *picture_fades;
    zge::operator_delete(all.data.get()[*i].get());
    all.data.get()[*i] = {};
    --all.count;
    all.data.get()[*i] = all.data.get()[all.count];
    *i = std::max(*i - 1, 0);
}
}
PictureRequest* request_defined_picture(PictureRequest* r, const void* definition, uint32_t* holder) {
    request_picture(r, guest::ref<uint32_t>(guest::to_guest(definition) + 0xc), 0);
    r->definition = guest::to_guest(definition);
    r->holder = keep(holder);
    r->entry.key = 0;
    return r;
}
bool show_footprint(const Vector* place, uint32_t ground, uint32_t who) {
    struct Kind { uint32_t ground, picture; };
    static constexpr Kind kKinds[] = {{"Sand"_id, "GRND_Sand"_id}, {"Dirt"_id, "GRND_Dirt"_id}, {"Snow"_id, "GRND_Snow"_id}, {"WaterShallow"_id, "GRND_WaterShallow"_id}, {"Grass"_id, "GRND_Grass"_id}};
    static_assert("Sand"_id == 0x57624 && "Dirt"_id == 0x48e74 && "Snow"_id == 0x58347 && "Grass"_id == 0x4c6683);
    if (who != "Wolverine"_id && who != "NightCrawler"_id) return false;
    const Kind* const kind = std::ranges::find(kKinds, ground, &Kind::ground);
    if (kind == std::end(kKinds)) return false;
    if (const void* const definition = find_picture(kind->picture)) {
        const StackObject<PictureRequest> r;
        request_defined_picture(r.get(), definition, nullptr);
        geometry::put(&r->place.row[3], *place);
        r->flags |= 0x200;
        make_picture(r.get());
        r->table = kPictureRequestTable;
        if (uint32_t* const holder = r->holder.get()) port::virtual_call<void>(holder, 0, 1u);
    }
    return true;
}
void add_picture_fade(const PictureFadeOrder* order) {
    PhysicsArray<Ptr<PictureFade>>& all = *picture_fades;
    auto* const f = static_cast<PictureFade*>(zge::operator_new(sizeof(PictureFade)));
    *f = {order->picture, order->seconds, order->from, order->from, order->to};
    if (uint32_t(all.count) == all.most()) grow_array(&all, sizeof(Ptr<PictureFade>));
    all.data.get()[all.count++] = keep(f);
}
void remove_picture_fades() {
    PhysicsArray<Ptr<PictureFade>>& all = *picture_fades;
    for (int32_t i = 0; i < all.count; ++i)
        if (all.data.get()[i]) remove_fade(&i);
}
void update_picture_fades(float seconds) {
    static const float kFull = 1;
    PhysicsArray<Ptr<PictureFade>>& all = *picture_fades;
    for (int32_t i = 0; i < all.count; ++i) {
        PictureFade* const f = all.data.get()[i].get();
        if (!(f->left > 0)) {
            remove_fade(&i);
            continue;
        }
        x87 part = x87(seconds) / f->left;
        if (part > kFull) part = kFull;
        x87 now = (x87(f->to) - f->from) * part + f->now;
        f->now = float(now);
        now = now < kFull ? now < 0 ? x87(0) : now : x87(kFull);
        f->now = float(now);
        guest::ref<float>(guest::to_guest(f->picture.get()) + 0x178) = f->now;
        f->left = float(x87(f->left) - seconds);
    }
}
// ---- FuryMode -------------------------------------------------------------------------------------------------------
void FuryPicture::start(zge::Animation* a) {
    previous = {0, 0, 0, 0};
    identity(&turned);
    zge::time_of(port::virtual_call<zge::SceneObject*>(this, 6), &started);
    last_time = started;
    port::virtual_call<void>(this, 18, a, 0.100000001f, 0u, kFuryPictureStepped, this);
    run = zge::last_run(port::virtual_call<zge::SceneObject*>(this, 6));
    zge::show(object(), 1, 1);
    zge::set_opacity(object(), opacity_now);
}
void FuryPicture::update(float seconds) {
    const x87 time = x87(seconds) + elapsed;
    elapsed = float(time);
    // Fading in the whole sum is cut to a whole number, fading out only what is added.
    if (time < fade_in) opacity_now = uint8_t(zge::whole_towards_zero(x87(opacity - first_opacity) * (time / fade_in) + x87(int32_t(first_opacity))));
    else if (x87(lasts) - time < fade_out) opacity_now = uint8_t(zge::whole_towards_zero(x87(last_opacity - opacity) * (time / lasts)) + opacity);
    else opacity_now = opacity;
    zge::set_opacity(object(), opacity_now);
    if (elapsed > lasts) {
        flags &= uint8_t(~Shown);
        zge::show(object(), 0, 1);
    }
    uint8_t* const slots = sounds;
    if ((slots[4] & 1) || (slots[0xc] & 1)) {
        const xmn::world::Vec* const where = xmn::world::voice_place(this, voice_bone);
        if (sound) xmn::world::update_sound(slots, sound, seconds, where, 0);
    }
    has_moved = 1;
}
void FuryPicture::follow(uint32_t, uint32_t, uint32_t run_, float time) {
    if (run != run_) return;
    if (time <= last_time) {                       // the animation starts over
        previous = {0, 0, 0, 0};
        identity(&turned);
    }
    const StackMatrix axes;
    port::virtual_call<void>(this, 14, axes.get());
    const port::Temporary<Quaternion> turn, sample, back;
    port::virtual_call<void>(this, 15, &*turn);
    *sample = {0, 0, 0, 0}; // without a turning animation the original leaves here what the stack held (docs/parity.md)
    const port::Temporary<zge::BoneTracks> tracks;
    zge::find_tracks(animation.get(), &*tracks, "Root"_id);
    zge::start_of_main(port::virtual_call<zge::SceneObject*>(this, 6), &started);
    if (tracks->rotation) {
        zge::sample_turn(&*tracks, float(x87(time) - started), &*sample);
        if (tracks->rotation_key) {
            // What it has turned since the last step, on top of where it looks now.
            zge::invert(&*back, &turned);
            *back = zge::multiply(*sample, *back);
            turned = *sample;
            *turn = zge::multiply(*back, *turn);
            port::virtual_call<void>(this, 4, &*turn);
        }
    }
    if (tracks->position) {
        const port::Temporary<Vector> now, step;
        *now = {0, 0, 0, 0};
        *step = {0, 0, 0, 0};
        zge::sample_place(&*tracks, float(x87(time) - started), &*now);
        if (tracks->position_key) {
            *step = {float(x87(now->x) - previous.x), float(x87(now->y) - previous.y), float(x87(now->z) - previous.z), 0};
            previous.x = now->x;
            previous.y = now->y;
            previous.z = now->z;
            if (tracks->rotation) {                // out of the turn of the animation
                zge::sample_turn(&*tracks, float(x87(time) - started), &*back);
                if (tracks->rotation_key) {
                    zge::invert(&*back, &*back);
                    zge::rotate(&*step, *back, *step);
                }
            }
            const Vector d = *step;                // into the axes it had before this step
            const Vector &a = axes.get()->row[0], &b = axes.get()->row[1], &c = axes.get()->row[2];
            step->x = float((x87(c.x) * d.z + x87(a.x) * d.x) + x87(b.x) * d.y);
            step->y = float((x87(a.y) * d.x + x87(c.y) * d.z) + x87(b.y) * d.y);
            step->z = float((x87(b.z) * d.y + x87(a.z) * d.x) + x87(c.z) * d.z);
            const port::Temporary<Vector> at;      // the original builds it where the sampled turn was
            *at = {sample->x, sample->y, sample->z, sample->w};
            if (const Vector* const p = port::virtual_call<const Vector*>(this, 13)) std::memcpy(static_cast<void*>(&*at), p, 12);
            at->x = float(x87(at->x) + step->x);
            at->y = float(x87(at->y) + step->y);
            at->z = float(x87(at->z) + step->z);
            port::virtual_call<void>(this, 2, &*at);
        }
    }
    last_time = time;
}
void shoot_fury_picture(const FuryShot* shot) {
    FuryPicture* picture = nullptr;
    for (int32_t i = 0; i < all_fury_pictures->count; ++i) {
        FuryPicture* const p = all_fury_pictures->data.get()[i].get();
        if (p->name != shot->picture) continue;
        picture = p;
        p->flags |= FuryPicture::Shown;
        p->first_opacity = shot->first_opacity;
        p->last_opacity = shot->last_opacity;
        p->opacity = shot->opacity;
        p->fade_in = shot->fade_in;
        p->fade_out = shot->fade_out;
        p->lasts = shot->lasts;
        p->elapsed = 0;
        p->opacity_now = shot->first_opacity;
    }
    if (!picture) return; // no picture of this name in the level: the original ends with a fault here
    zge::Animation* const animation = zge::find_animation(shot->animation);
    const port::Temporary<Vector> place;
    *place = {shot->figure->place.x, shot->figure->place.y, shot->figure->place.z, 0}; // no fourth number in the original (docs/parity.md)
    const port::Temporary<Quaternion> turn;
    *turn = shot->figure->turn;
    port::virtual_call<void>(picture, 2, &*place);
    port::virtual_call<void>(picture, 4, &*turn);
    picture->start(animation);
}
void fury_picture_stepped(uint32_t first, uint32_t second, uint32_t run, float time, FuryPicture* p) { p->follow(first, second, run, time); }
void update_fury_pictures(float seconds) {
    for (int32_t i = 0; i < all_fury_pictures->count; ++i)
        if (FuryPicture* const p = all_fury_pictures->data.get()[i].get(); p->flags & FuryPicture::Shown) p->update(seconds);
}
void forget_fury_pictures() { clear_array(&*all_fury_pictures); }
// The game was made for the Xbox; there its pictures need other strengths.
void apply_picture_tuning() {
    using Set = port::Original<void(float)>;
    struct Value { Tuning<float> from; Set set; };
    zge::draw_single_picture(0, 0);
    zge::draw_single_picture(0, 0);
    constexpr Tuning<float> brightness{0x8d0ff4}, contrast{0x8d100c}, gamma{0x8d1024};
    static constexpr Value kBefore[] = {{{0x8d0f64}, set_bloom_strength}, {{0x8d0f7c}, set_bloom_extreme}, {{0x8d0f94}, set_bloom_light}, {{0x8d0fac}, set_saturation_color}, {{0x8d0fc4}, set_saturation_alpha}, {{0x8d0fdc}, set_saturation_added}};
    static constexpr Value kAfter[] = {{{0x8d103c}, set_added_particles}, {{0x8d1054}, set_merged_particles}, {{0x8d106c}, set_subtracted_particles}};
    for (const Value& v : kBefore) v.set(v.from);
    set_picture_curve(brightness, contrast, gamma);
    for (const Value& v : kAfter) v.set(v.from);
    constexpr Tuning<float> added{0x8d1084}, subtracted{0x8d109c};
    *added_meshes = added;
    *subtracted_meshes = subtracted;
}
} // namespace xmn::heroes
