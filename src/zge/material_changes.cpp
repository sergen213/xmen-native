// What moves on a material: pictures that follow each other, textures that slide or turn, waves and blinking.
#include "zge/textures.h"
#include "zge/bodies.h"
#include "zge/engine.h"
#include "zge/graphic_object.h"
#include "zge/level.h"
#include "zge/level_grid.h"
#include "zge/material.h"
#include "zge/math.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/random.h"
#include "zge/text.h"
#include <algorithm>
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
constexpr addr kReady = 0x49cf038, kLists = 0x49cf03c, kItems = 0x49cf040, kSpeed = 0x4bdf174, kTextures = 0x4a9cea4, kWantedTexture = 0x4a9ceac, kFoundTexture = 0x4a9ceb0;
addr g_speed = kSpeed, g_random = original::kRandomState; // of update_material()
Pool* pool(addr at) { return ptr<Pool>(ref<addr>(at)); }
constexpr Matrix kUnit{{{1.0f, 0, 0, 0}, {0, 1.0f, 0, 0}, {0, 0, 1.0f, 0}, {0, 0, 0, 1.0f}}};
MaterialChange* put_change(Material* m, uint32_t i, uint8_t kind) { // what was there before is forgotten, not given back
    add_changes(m);
    MaterialChanges& all = *m->changes;
    if (all.count <= i) all.count = uint8_t(i + 1);
    auto* const c = static_cast<MaterialChange*>(take(pool(kItems)));
    all.items[i] = ptr_to(c);
    std::memset(static_cast<void*>(c), 0, sizeof(MaterialChange));
    c->kind = kind;
    return c;
}
} // namespace

// ---- textures of a material --------------------------------------------------------------------------------------------------------------
Texture* find_texture(uint32_t name) {
    ref<uint32_t>(kWantedTexture) = name;
    ref<addr>(kFoundTexture) = 0;
    for (Link* l = pool(kTextures) ? pool(kTextures)->used.first.get() : nullptr; l; l = l->next.get()) {
        auto* const t = reinterpret_cast<Texture*>(static_cast<PoolLink*>(l) + 1);
        if (t->name != name) continue;
        ref<addr>(kFoundTexture) = guest::to_guest(t);
        return t;
    }
    return nullptr;
}
void set_texture(Material* m, uint32_t layer, Texture* t) {
    constexpr uint8_t kSetIsOld = 8;
    Texture* const old = m->layers[layer].texture.get();
    if (old == t) return;
    if (old) drop_texture(old);
    m->layers[uint8_t(layer)].texture = ptr_to(t);
    m->look |= Material::ChooseKind;
    if (!t) return;
    if (const Texture* const first = m->layers[0].texture.get(); !layer && first) {
        m->flags = uint16_t(first->flags & 1 ? m->flags | 4 : m->flags & ~4);
        if (m->set) m->set->flags |= kSetIsOld;
    }
    ++ref<uint16_t>(guest::to_guest(t) + 6);
}
void set_texture_matrix(const Matrix* from, uint32_t layer, Material* m) {
    if (layer >= 2) return;
    const float u = m->scale_u[layer], v = m->scale_v[layer];
    if (!m->matrices[layer]) m->matrices[layer].value = guest::to_guest(engine_heap().allocate(16, sizeof(Matrix)));
    Matrix* const to = m->matrices[layer].get();
    const auto put = [](Vector& a, const Vector& b, float s) { a.x = b.x * s; a.y = b.y * s; a.z = b.z * s; };
    put(to->row[0], from->row[0], u);
    put(to->row[1], from->row[1], v);
    for (int i = 2; i < 4; ++i) std::memmove(&to->row[i], &from->row[i], 12);
}

// ---- making and releasing ----------------------------------------------------------------------------------------------------------------
int start_material_changes() {
    ref<uint32_t>(kReady) = 1;
    ref<addr>(kLists) = guest::to_guest(create_pool(sizeof(MaterialChanges), 0x40, 0, 0, 0));
    ref<addr>(kItems) = guest::to_guest(create_pool(sizeof(MaterialChange), 0x40, 0, 0, 0));
    ref<float>(kSpeed) = 1.0f;
    return 1;
}
int end_material_changes() {
    if (!ref<uint32_t>(kReady)) return 1;
    destroy(pool(kLists));
    destroy(pool(kItems));
    ref<uint32_t>(kReady) = 0;
    return 1;
}
void set_material_speed(float speed) { ref<float>(kSpeed) = speed; }
float material_speed() { return ref<float>(kSpeed); }
int add_changes(Material* m) {                           // 0: it has some
    if (m->changes) return 0;
    auto* const all = static_cast<MaterialChanges*>(take(pool(kLists)));
    *all = {};
    all->material = ptr_to(m);
    all->visible = 1;
    m->changes = ptr_to(all);
    return 1;
}
MaterialChange* change_of(const Material* m, uint32_t i) { return m->changes ? m->changes->items[i].get() : nullptr; }
int take_object_of_slide(GraphicObject* o, MaterialChanges* all) {
    for (uint32_t i = 0; i < all->count; ++i) {
        MaterialChange* const c = all->items[i].get();
        if (!c || o->name != c->moving.object_name) continue;
        c->moving.object = ptr_to(o);
        return 0;
    }
    return 1;
}
void* moving_part(MaterialChange* c) { return c->kind == MaterialChange::MovingWithPalette || c->kind == MaterialChange::Moving ? &c->moving : nullptr; }

void add_pictures(uint32_t i, Material* m, const PictureSettings* s) {
    MaterialChange* const c = put_change(m, i, MaterialChange::Pictures);
    auto& p = c->pictures;
    p.picture_kind = s->kind;
    if (s->kind != 1) {
        p.last = uint8_t(s->count - 1);
        p.each = s->each;
        p.pause = s->pause;
        p.mode = s->mode;
        p.names_are_new = 1;
        std::memcpy(p.names, s->names, s->count * 4u);
    } else {                                             // fire is part of the program
        p.last = 9;
        p.each = 0.05f;
        p.pause = 0.05f;
        p.mode = 1;
        p.names_are_new = 1;
        for (uint32_t k = 0; k < 10; ++k) p.names[k] = name_hash(0, ptr<const char>(0x7fa9a4 - k * 8)); // "FireA00" to "FireA09"
    }
    p.forwards = 1;
    p.now = 0;
    p.left = p.each;
}
void set_moving(MaterialChanges* all, uint32_t i, const MovingSettings* s);
void add_moving_with_palette(Material* m, uint32_t place, const PaletteSettings* s) {
    constexpr uint32_t kRecordBytes = 0x11b0;            // all that the original clears
    add_changes(m);
    MaterialChanges* const all = m->changes.get();
    if (all->count <= place) all->count = uint8_t(place + 1);
    auto* const c = static_cast<MaterialChange*>(take(pool(kItems)));
    all->items[place] = ptr_to(c);
    std::memset(static_cast<void*>(c), 0, kRecordBytes);
    c->kind = MaterialChange::MovingWithPalette;
    set_moving(all, place, s);
    const addr record = guest::to_guest(c);
    c->moving.duration = s->duration;
    ref<uint32_t>(record + 0x7c) = s->unknown_2c;
    std::memcpy(guest::ptr<void>(record + 0x88), s->colours, sizeof s->colours);
    uint32_t& flags = ref<uint32_t>(record + 0x74);
    flags = (flags & ~1u) | (s->flags & 1);
    c->moving.time = 0;
}
void set_moving(MaterialChanges* all, uint32_t i, const MovingSettings* s) {
    auto& m = all->items[i]->moving;
    m.mode = s->mode;
    m.strength = 1.0f;
    const auto as_given = [&] {
        m.speed_u = s->speed_u;
        m.speed_v = s->speed_v;
        m.pause = s->pause;
        m.end = s->end;
    };
    const auto usual = [&](float u, float v) {
        m.in_steps = 0;
        m.speed_u = u;
        m.speed_v = v;
        m.pause = 0;
        m.end = MaterialChange::StartsAgain;
    };
    switch (s->mode) {
    case 1: m.in_steps = 1; as_given(); m.strength = s->strength; break;
    case 2: usual(0, -5.0f); break;
    case 3: usual(0, -2.0f); break;
    case 4: usual(0.15f, 0.15f); break;
    case 5: usual(0.1f, 0.1f); break;
    case 6:
        m.in_steps = 0;
        as_given();
        m.tree_name = s->tree_name;
        m.object_name = s->object_name;
        m.object = {};
        m.axis_u = s->axis_u;
        m.axis_v = s->axis_v;
        break;
    case 7: as_given(); m.strength = s->strength; m.in_steps = m.pause != 0; break;
    default: m.in_steps = 0; as_given(); m.strength = s->strength;
    }
    m.most_u = m.end == MaterialChange::TurnsBack ? s->most_u : 1.0f;
    m.most_v = m.end == MaterialChange::TurnsBack ? s->most_v : 1.0f;
    m.wait = m.u = m.v = m.shown_u = m.shown_v = 0;
}
void add_moving(Material* m, uint32_t i, const MovingSettings* s) {
    put_change(m, i, MaterialChange::Moving);
    set_moving(m->changes.get(), i, s);
}
void set_waves(uint32_t i, MaterialChanges* all, const WaveDescription* s) {
    WaveSettings& w = all->items[i]->waves;
    w.count = s->count;
    w.steepness = s->steepness;
    w.at = 0;
    w.left = s->time;
    w.time = s->time;
    w.round = s->round;
    for (uint8_t k = 0; k < w.count; ++k) {
        w.height[k] = s->height[k];
        w.speed[k] = s->speed[k];
        w.length[k] = s->length[k];
        if (w.round) {
            w.x[k] = s->x[k];
            w.y[k] = s->y[k];
            continue;
        }
        const float angle = float(x87(int16_t(int32_t(s->degrees[k] * 182.04444885253906f))) * 9.5873799e-05f), c1 = float(cosine(angle)), s1 = float(sine(angle));
        w.x[k] = c1 * 0.0f + s1;
        w.y[k] = s1 * 0.0f + c1;
    }
}
void add_waves(Material* m, const WaveDescription* s) {
    constexpr uint32_t kPlace = 4;
    put_change(m, kPlace, MaterialChange::Waves);
    set_waves(kPlace, m->changes.get(), s);
}
void add_blinking(Material* m, uint32_t i, const float* s) {
    auto& b = put_change(m, i, MaterialChange::Blinking)->blinking;
    b.on = s[0];
    b.first = s[1];
    b.off = s[2];
    b.time = 0;
    b.state = 0;
}
void restart_changes(Material* m) {
    if (!m || !m->changes) return;
    MaterialChanges& all = *m->changes;
    for (uint32_t i = 0; i < all.count; ++i) {
        MaterialChange* const c = all.items[i].get();
        if (!c) continue;
        switch (c->kind) {
        case MaterialChange::Pictures:
            c->pictures.forwards = 1;
            c->pictures.now = 0;
            c->pictures.left = c->pictures.each;
            if (Texture* const t = c->pictures.pictures[0].get()) set_texture(all.material.get(), 0, t);
            break;
        case MaterialChange::MovingWithPalette: c->moving.time = 0; [[fallthrough]];
        case MaterialChange::Moving: c->moving.wait = c->moving.u = c->moving.v = c->moving.shown_u = c->moving.shown_v = 0; break;
        case MaterialChange::Waves: c->waves.left = c->waves.time; break;
        }
    }
}
void restart_changes_of(const GraphicObject* o) {
    const Detail* const d = detail_of(o->geometry.get(), 0);
    const auto* const sets = ptr<PointerArray>(part_of(ptr<const Mesh>(d->uses[0]->mesh), Mesh::Materials));
    for (int32_t k = 0; k < sets->count; ++k) {
        const auto* const s = static_cast<const MaterialSet*>(at(sets, k));
        for (uint32_t i = 0; s && i < s->count; ++i) restart_changes(ptr<Material>(ref<addr>(guest::to_guest(s) + 8 + i * 4)));
    }
}
void copy_changes(const Material* from, Material* to) {
    if (!from || !from->changes) return;
    auto* const all = static_cast<MaterialChanges*>(take(pool(kLists)));
    to->changes = ptr_to(all);
    *all = *from->changes;
    all->material = ptr_to(to);
    for (uint32_t i = 0; i < all->count; ++i) {
        const MaterialChange* const old = all->items[i].get();
        if (!old) continue;
        auto* const c = static_cast<MaterialChange*>(take(pool(kItems)));
        all->items[i] = ptr_to(c);
        std::memcpy(static_cast<void*>(c), old, sizeof(MaterialChange));
    }
    restart_changes(to);
}
void release_changes(Material* m) {
    MaterialChanges* const all = m->changes.get();
    if (!all) return;
    for (uint32_t i = 0; i < all->count; ++i) if (all->items[i]) give_back(pool(kItems), all->items[i].get());
    give_back(pool(kLists), all);
}

// ---- every frame -------------------------------------------------------------------------------------------------------------------------
void flatten(MaterialChanges* all, uint32_t i, float seconds) {
    MaterialChange* const c = all->items[i].get();
    WaveSettings& f = c->waves;
    f.at += f.speed[0];
    if (f.time == 0) {
        f.part = 1.0f;
        all->visible = 1;
        return;
    }
    f.left = f.left - seconds;
    if (0 >= f.left) {
        f.left = 0;
        all->visible = 0;
        return;
    }
    f.part = f.left / (f.time + 1.0f);
    if (!(f.part > 0)) f.part = 0;
    all->visible = 1;
}
namespace {
void blink(MaterialChange& c, float seconds) {
    auto& b = c.blinking;
    b.time = b.time + seconds;
    const float limit = !(b.state & 2) ? b.on : b.state & 1 ? b.off : b.first;
    if (!(b.time > limit)) return;
    b.time = b.time - limit;
    b.state = (b.state ^ 1) | 2;
}
void show_pictures(MaterialChange& c, Material* m, float seconds) {
    auto& p = c.pictures;
    if (p.names_are_new) {
        p.names_are_new = 0;
        for (uint32_t k = 0; k <= p.last; ++k) p.pictures[k] = ptr_to(p.names[k] ? find_texture(p.names[k]) : nullptr);
    }
    if (!(p.left > 0)) return;
    p.left = p.left - seconds;
    if (!(0 >= p.left)) return;
    const auto rest = [&] { p.left = p.pause != 0 ? p.pause : p.each; };
    if (p.forwards) {
        if (++p.now > p.last) p.now = 0;
        if (p.now != p.last) p.left = p.each;
        else if (p.mode == 1) rest();
        else if (p.mode == 2) { p.forwards = 0; rest(); }
    } else if (!--p.now) {
        p.forwards = 1;
        rest();
    } else p.left = p.each;
    set_texture(m, 0, p.pictures[p.now].get());
}
} // namespace
void set_material_clock(addr speed, addr random_state) {
    g_speed = speed;
    g_random = random_state;
}
uint32_t update_material(Material* m, Matrix* last) {
    if (!level_grid() || !m) return 1;
    MaterialChanges* const all = m->changes.get();
    const uint32_t frame = level_grid()->frame;
    if (all->frame == frame) return all->visible;
    const float seconds = frame_time() * ref<float>(g_speed);
    all->frame = frame;
    if (all->changed) all->changed.at_depth(port::AlignedFrame(32, 0xcc0).depth(8), m, all->context.get());
    bool turned = false;                                 // it stays set for the next change if that one is Random
    for (uint32_t i = 0; i < all->count; ++i) {
        MaterialChange* const c = all->items[i].get();
        if (!c) continue;
        auto& s = c->moving;
        switch (c->kind) {
        case MaterialChange::Blinking: blink(*c, seconds); continue;
        case MaterialChange::Waves: flatten(all, i, seconds); continue;
        case MaterialChange::Pictures: show_pictures(*c, m, seconds); continue;
        case MaterialChange::MovingWithPalette:          // the original mixes the colours, too, but nothing reads them
            s.time = seconds + s.time;
            if (s.time >= s.duration) s.time = s.time - s.duration;
            break;
        case MaterialChange::Moving: break;
        default: continue;
        }
        const AlignedTemporary<Matrix> matrix;
        *matrix = kUnit;
        Vector& at = matrix->row[3];
        if (s.mode == 6) {                               // it slides as far as an object moves
            if (s.tree_name) {
                if (GraphicObject* const o = find_graphic_object(s.tree_name, 0, 0)) { // its callback gets the address of a pointer in the original, too; no mission comes here
                    const port::Temporary<Ptr<MaterialChanges>> context;
                    *context = ptr_to(all);
                    visit_tree(o, VisitGraphic{0x43e030}, &*context);
                }
            } else if (s.object_name) {
                if (GraphicObject* const o = find_graphic_object(s.object_name, 0, 0)) s.object = ptr_to(o);
            }
            const Vector& now = s.object->world.row[3];
            const auto way = [&](uint8_t axis) { return axis == 0 ? now.x - s.place.x : axis == 1 ? now.y - s.place.y : now.z - s.place.z; };
            const float u = way(s.axis_u), v = way(s.axis_v);
            s.u = s.speed_u * u + s.u;
            s.v = s.speed_v * v + s.v;
            s.place.x = now.x;
            s.place.y = now.y;
            s.place.z = now.z;
            at.x = s.u;
            at.y = s.v;
            set_texture_matrix(&*matrix, i, m);
            if (last) *last = *matrix;
            continue;
        }
        if (s.wait > seconds) { s.wait = s.wait - seconds; continue; }
        if (s.end == MaterialChange::Random) {
            const float most = 1.0f / float(m->layers[0].texture->width) * s.strength * s.strength;
            auto* const random = ptr<uint32_t>(g_random);
            s.u = (random_part(random) - 0.5f) * most;
            s.v = (random_part(random) - 0.5f) * most;
        } else {
            const float u = s.in_steps ? s.speed_u : s.speed_u * seconds, v = s.in_steps ? s.speed_v : s.speed_v * seconds;
            s.u = s.u + u;
            s.shown_u = s.shown_u + u;
            s.v = s.v + v;
            s.shown_v = s.shown_v + v;
            if (s.in_steps) s.wait = s.pause;
            const bool back = s.end == MaterialChange::TurnsBack;
            const auto wrap = [back](float& x, float& shown, float most) {
                bool over = false;
                if (x > most) { x = x - most; if (back) shown = most; over = true; }
                if (0 - most > x) { x = most + x; if (back) shown = 0; over = true; }
                return over;
            };
            const bool over_u = wrap(s.u, s.shown_u, s.most_u), over_v = wrap(s.v, s.shown_v, s.most_v);
            turned = (over_v && (over_u || s.speed_u == 0)) || (over_u && (over_v || s.speed_v == 0));
        }
        const bool back = s.end == MaterialChange::TurnsBack;
        if (s.mode == 7) {                               // round its middle
            at.x = at.y = -0.5f;
            turn_z(&*matrix, &*matrix, int16_t(int32_t((back ? s.shown_u : s.u) * 65536.0f)));
            at.x = at.x + 0.5f;
            at.y = at.y + 0.5f;
        } else {
            at.x = back ? s.shown_u : s.u;
            at.y = back ? s.shown_v : s.v;
        }
        if (i < 2) {
            set_texture_matrix(&*matrix, i, m);
            if (last) *last = *matrix;
        }
        if (!turned) continue;
        s.reached |= 1;
        if (s.end == MaterialChange::Stops) s.speed_u = s.speed_v = 0;
        else if (s.end == MaterialChange::StartsAgain) s.wait = s.pause;
        else if (back) {
            s.speed_u = 0 - s.speed_u;
            s.speed_v = 0 - s.speed_v;
            s.wait = s.pause;
        }
    }
    return all->visible;
}
} // namespace xmn::zge
