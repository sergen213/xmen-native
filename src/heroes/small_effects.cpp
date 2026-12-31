// Pictures under the feet, pictures that fade, and the tuning values of the picture as a whole.
#include "heroes/character_effects.h"
#include "heroes/geometry.h"
#include "heroes/original.h"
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
void update_beams(float seconds) {
    for (int32_t i = 0; i < all_beams->count; ++i)
        if (void* const b = all_beams->data.get()[i].get(); guest::ref<uint8_t>(guest::to_guest(b) + 0x70) & 1) update_beam(b, seconds);
}
void forget_beams() { clear_array(&*all_beams); }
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
