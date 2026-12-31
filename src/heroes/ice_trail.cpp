#include "zge/graphic_object.h"
#include "zge/node_looks.h"
#include <algorithm>
#include "heroes/ice_trail.h"
#include "heroes/character_effects.h"
#include "heroes/geometry.h"
#include "heroes/iceman.h"
#include "heroes/original.h"
#include "heroes/original_scenes.h"
#include "port/frame.h"
#include "core/c_library.h"
#include <cstdio>

namespace xmn::heroes {
using namespace original;
using namespace geometry;
namespace {
struct TrailTuning { static constexpr Tuning<float> appears{0x8c8164}, vanishes{0x8c817c}; };
const float kFull = 255, kDegrees = 0.00549316406f, kBinaryAngle = 10430.3779f;
template <class T> T& at(void* object, uint32_t offset) { return guest::ref<T>(guest::to_guest(object) + offset); }
uint32_t allocate(uint32_t bytes) { return guest::to_guest(zge::operator_new(bytes)); }
uint32_t whole(x87 v) { return uint32_t(int64_t(v)); }
void hide_node(uint32_t node) { show_node(node, 0, 1); }
void next_in(uint32_t* n, uint32_t count) { if (++*n >= count) *n = 0; }
float way_between(const Vector& from, const Vector& to) {
    const x87 x = x87(to.x) - from.x, y = x87(to.y) - from.y, z = x87(to.z) - from.z;
    return float(zge::square_root(z * z + y * y + x * x));
}
void copy(Matrix* to, const Matrix& from) { *to = from; }
}

// ---- pieces ---------------------------------------------------------------------------------------------------------------------------
void IcePiece::create(uint32_t geometry, uint32_t index_, IceTrail* trail_) {
    constexpr uint32_t kMeshKind = 0xfc8003ff, kIce = 0x800000;
    const port::Frame frame = port::Frame::plain(0x50); // bodies keep padding from the stack
    index = index_;
    age = 0;
    frame.next_call(2);
    const uint32_t node = make_mesh_node(geometry, 1);
    const StackObject<char[64]> name;
    const char* const kind = guest::ptr<const char>(kIceBoulderKind);
    std::snprintf(*name.get(), sizeof *name.get(), "%s_IceTrail%d", kind, int(index));
    uint8_t* const registry = guest::ref<Ptr<uint8_t>>(guest::to_guest(the_level()) + 0xc).get() + 4;
    frame.next_call(3);
    body.value = make_component(registry, kind, *name.get(), node);
    at<uint32_t>(body.get(), 0x520) = guest::to_guest(this);
    frame.next_call(3);
    hide_node(node);
    frame.next_call(6);
    enable_node(node, 0, 1);
    guest::ref<uint32_t>(node) = (guest::ref<uint32_t>(node) & kMeshKind) | kIce;
    frame.inside(2, [&] { body->set_listener(kBreakPiece, guest::to_guest(this)); });
    at<uint32_t>(body.get(), 0x520) = guest::to_guest(this);
    trail = keep(trail_);
}
bool IcePiece::apply_opacity() {
    zge::set_opacity(guest::ptr<zge::GraphicObject>(model_of(body.get())), whole(opacity));
    if (opacity > 0) return true;
    state = Rests;
    shown = lives = 0;
    body->hide();
    return false;
}
void IcePiece::ask_body(uint32_t request) {
    constexpr uint32_t kOwn = 0xf;
    if (body->state & IceBoulder::Appears) body->state = (body->state & kOwn) | request;
}
namespace {
constexpr uint32_t kFixed = 0x20, kMoves = 0x10;
void fix(IcePiece* p) {
    constexpr uint32_t kLoose = 6;
    void* const body = guest::ref<Ptr<uint8_t>>(body_of_entity(p->body.get()) + 0x50).get();
    if (port::virtual_call<uint32_t>(body, 2) != kLoose) p->ask_body(kFixed);
}
}
void IcePiece::appear(Matrix* place, float) {
    static const float kSmall = 0.75f, kSeconds = 0.100000001f;
    shown = lives = solid = 1;
    state = Appears;
    opacity = 1;
    for (float& s : scale) s = 1;
    age = time = 0;
    seconds = kSeconds;
    has_anchor = 0;
    anchor = {};
    scale_now[0] = scale_now[1] = kSmall;
    const Vector& ahead = place->row[2];
    scale_now[2] = float(zge::square_root(x87(ahead.x) * ahead.x + x87(ahead.y) * ahead.y + x87(ahead.z) * ahead.z));
    body->place_at(place, reinterpret_cast<const Vector*>(scale_now));
    apply_opacity();
    fix(this);
}
void IcePiece::vanish(float) {
    static const float kSeconds = 0.200000003f;
    const uint32_t model = model_of(body.get());
    seconds = time = kSeconds;
    state = Vanishes;
    has_anchor = solid = 0;
    opacity = kFull;
    zge::set_opacity(guest::ptr<zge::GraphicObject>(model), uint32_t(kFull));
    for (uint32_t i = 0; i < std::size(scale); ++i) scale_now[i] = scale[i];
}
void IcePiece::fade_anchor() {
    static const float kSeconds = 0.5f;
    constexpr uint32_t kFades = 2;
    IceAnchor* const a = anchor.get();
    a->left = a->seconds = kSeconds;
    a->state = kFades;
    a->opacity_before = a->opacity;
}
void IceTrail::drop_all_pieces() {
    for (uint32_t i = 0; i < kPieces; ++i) {
        IcePiece& p = pieces.get()[i];
        if (p.has_anchor) p.fade_anchor();
        p.lives = p.solid = p.has_anchor = 0;
        if (p.body->state & IceBoulder::Appears) {
            p.shown = 0;
            fix(&p);
            p.body->hide();
        }
        p.age = 0;
    }
    on = 0;
    next_piece = oldest = last_gone = 0;
    newest = {};
    is_first = 1;
}
namespace {
enum : uint32_t { AnchorAppears = 1, AnchorFades = 2 };
}
void put_anchor(IceAnchor* a, const Vector* place, float seconds) {
    const Matrix m{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {place->x, place->y, place->z, 1}}};
    const port::Temporary<Matrix> at;
    *at = m;
    zge::set_matrix(guest::ptr<zge::GraphicObject>(a->node), &*at);
    show_node(a->node, 1, 1);
    a->shown = 1;
    a->opacity = 0;
    a->state = AnchorAppears;
    a->left = seconds;
    a->seconds = 0;
}
void update_anchor(IceAnchor* a, float seconds) {
    static const float kOne = 1, kLeast = 0.00999999978f;
    if (a->state == AnchorAppears) {
        const x87 time = x87(seconds) + a->seconds;
        a->seconds = float(time);
        x87 size = x87(kOne) / a->left * time;
        if (!(size < kOne)) size = kOne;
        a->opacity = float(size);
        if (!(size < kOne)) a->state = 0;
    } else if (a->state == AnchorFades) {
        const x87 time = x87(a->seconds) - seconds;
        a->seconds = float(time);
        x87 size = time / a->left * a->opacity_before;
        const bool gone = !(size > kLeast);
        if (gone) size = kLeast;
        a->opacity = float(size);
        if (gone) {
            a->shown = 0;
            show_node(a->node, 0, 1);
            a->state = 0;
            return;
        }
    } else return;
    // The node gets the size that the anchor has now.
    const port::Temporary<Matrix> m;
    *m = guest::ref<Matrix>(a->node + 0x20);
    const auto length = [](const Vector& v) { return zge::square_root(x87(v.z) * v.z + x87(v.y) * v.y + x87(v.x) * v.x); };
    const float first = std::max(float(length(m->row[0])), kLeast), second = std::max(float(length(m->row[1])), kLeast);
    x87 third = length(m->row[2]);
    if (third < kLeast) third = kLeast;
    const x87 factors[3] = {x87(a->opacity) / first, float(x87(a->opacity) / second), float(x87(a->opacity) / third)};
    for (uint32_t i = 0; i < 3; ++i) {
        Vector& row = m->row[i];
        row.x = float(row.x * factors[i]);
        row.y = float(row.y * factors[i]);
        row.z = float(row.z * factors[i]);
    }
    zge::set_matrix(guest::ptr<zge::GraphicObject>(a->node), &*m);
}
void IcePiece::fall() {
    state = Falls;
    time = 0;
    shown = 0;
    play_voice(&at<Voice>(trail->iceman.get(), 0xe34), guest::to_guest(body->position()), 0, 0, 1);
    solid = 0;
    ask_body(kMoves);
}
bool IcePiece::release(bool also_newest) {
    if (!also_newest && own_trail->newest.get() == this) return false;
    if (has_anchor) fade_anchor();
    lives = solid = has_anchor = 0;
    if (body->state & IceBoulder::Appears) {
        shown = 0;
        fix(this);
        body->hide();
    }
    age = 0;
    return true;
}
bool IcePiece::update(float passed) {
    static const float kOldest = 1.70000005f, kFalls = 3, kOne = 1;
    if (next_random() % 10 > 5) age = float(x87(passed) + age);
    if (age > kOldest && state == Rests) {
        if (has_anchor) fade_anchor();
        solid = has_anchor = 0;
        fall();
        return true;
    }
    switch (state) {
    case Appears: {
        const x87 now = x87(passed) + time;
        time = float(now);
        const x87 exact = now / seconds, light = exact * kFull;
        const float part = float(exact);
        opacity = float(light);
        if (!(light < kFull)) {
            opacity = kFull;
            state = Rests;
        }
        if (opacity < kOne) opacity = 1;
        const x87 wide = x87(part) * scale[0];
        const float high = float(x87(part) * scale[1]);
        scale_now[0] = wide < scale[0] ? float(wide) : scale[0];
        scale_now[1] = high < scale[1] ? high : scale[1];
        return apply_opacity();
    }
    case Vanishes: {
        const x87 left = x87(time) - passed, light = left / seconds * kFull;
        time = float(left);
        opacity = float(light);
        if (!(light > 0)) {
            opacity = 0;
            state = Rests;
        }
        return apply_opacity();
    }
    case Falls: {
        const x87 now = x87(passed) + time;
        time = float(now);
        if (!(now < kFalls)) vanish(TrailTuning::vanishes);
        return true;
    }
    default: return true;
    }
}
void break_piece(IcePiece* p) {
    static const float kLong = 0.94805944f, kShort = 0.392699093f, kNear = 3;
    if (const uint32_t camera = find_camera(0)) {
        const StackObject<Vector> sphere;
        *sphere = *p->body->position();
        sphere->w = 2;
        if (is_out_of_view(guest::ptr<void>(camera), sphere.get()) != 1)
            if (const void* const scene = find_director("IceTrail_Frag"_id)) {
                Director* const made = new_free_director(scene);
                made->is_kept = 0;
                made->model = p->body->model();
                made->start();
            }
    }
    if (p->has_anchor) {
        IceAnchor* const a = p->anchor.get();
        a->shown = 0;
        hide_node(a->node);
        a->state = 0;
    }
    if (!p->release(false)) return;
    const StackObject<IcePiece::Breaks> what;
    *what = {p->own_trail, p->index};
    port::Original<void(const IcePiece::Breaks*)>{"xmen", p->on_break, port::Convention::Cdecl}(what.get());
    Iceman* const iceman = p->trail->iceman.get();
    const Vector& here = *p->body->position();
    const Vector& he = *iceman->position();
    const float x = float(x87(he.x) - here.x), y = float(x87(he.y) - here.y), z = float(x87(he.z) - here.z);
    // About the length: the longer side counts more.
    const auto length = [](float a, float b) {
        const float first = float(zge::absolute(a));
        const x87 second = zge::absolute(b);
        return first > second ? first * x87(kLong) + second * kShort : first * x87(kShort) + second * kLong;
    };
    if (length(float(length(x, y)), z) > kNear) play_voice(&at<Voice>(iceman, 0xe2c), guest::to_guest(p->body->position()), 0, 0, 1);
    else cry(&at<uint8_t>(iceman, 0xe18), at<float>(at<Ptr<uint8_t>>(iceman, 0xd0).get(), 0x1b0), iceman->position(), 0);
}
void drop_broken(const IcePiece::Breaks* b) { b->trail->drop_loose(b->index); }

// ---- sled -----------------------------------------------------------------------------------------------------------------------------
void IceSled::create() {
    static const float kSpacing = 0.75f;
    bone_count = model = node = 0;
    spacing = kSpacing;
    set_only_10 = 0;
    set_only_14 = set_only_18 = follows_now = waits = melts = 0;
    wait = 0;
    opacity = int32_t(kFull);
}
void IceSled::forget() {
    if (bones) {
        zge::operator_delete(bones.get());
        bones = {};
    }
    bone_count = model = 0;
    set_only_10 = 0;
    set_only_14 = set_only_18 = follows_now = waits = 0;
    wait = 0;
}
bool IceSled::appear() {
    if (!model) return false;
    last_place = -1;
    wait = set_only_10 = 0;
    set_only_14 = set_only_18 = follows_now = waits = melts = 0;
    opacity = int32_t(kFull);
    hide_model(model, 0);
    zge::set_opacity(guest::ptr<zge::GraphicObject>(node), uint32_t(kFull));
    return true;
}
bool IceSled::hide(uint32_t hidden) {
    if (!model) return false;
    hide_model(model, hidden);
    return true;
}
uint32_t IceSled::follow(TrailPlace* places, uint32_t first, uint32_t next, uint32_t count, float seconds) {
    static const Tuning<float> kMelts{0x82d99c};
    static const float kNothing = 9.99999975e-06f, kMinusFull = -255;
    constexpr uint32_t kLayer = 0xcc2d324;
    if (waits) {
        const x87 left = x87(wait) - seconds;
        wait = float(left);
        if (!(left > 0)) {
            wait = 0;
            waits = 0;
            follows_now = 1;
            hide_model(model, 1);
            show_node(node, 1, 1);
        }
    }
    if (melts) {
        opacity = std::max(opacity + int32_t(whole(x87(seconds) / float(kMelts) * kMinusFull)), 0);
        zge::set_opacity(guest::ptr<zge::GraphicObject>(node), uint8_t(opacity));
        if (!opacity) hide_node(node);
    }
    refresh_pose(model);
    const uint32_t layer = find_layer(model, kLayer);
    constexpr int32_t kLast = IceTrail::kPlaces - 1;
    int32_t i = int32_t(next) - 1;
    if (i < 0) i = kLast;
    const StackObject<Matrix> frame, before, back, step;
    const StackObject<Quaternion> turned;
    float way = spacing, whole_way = 0;            // way: what is left of it at the place i
    bool at_end = false;
    for (uint32_t b = 0; b < bone_count; ++b) {
        if (b == bone_count - 2) last_place = i;
        const uint32_t bone = bone_of_layer(layer, bones.get()[b]);
        if (i == int32_t(first)) *frame = places[i].frame;
        else {
            x87 left = way;
            bool found = true;
            if (left < spacing) {
                x87 sum = whole_way;
                do {
                    left += places[i].way;
                    sum += places[i].way;
                    if (at_end) {                  // the bones that are left stay where the last one is
                        found = false;
                        break;
                    }
                    if (--i < 0) i = kLast;
                    if (i == int32_t(first)) at_end = true;
                } while (left < spacing);
                whole_way = float(sum);
            }
            if (found) {
                left -= spacing;
                *frame = places[i].frame;
            }
            way = float(left);
        }
        if (!b) {
            turn_of_matrix(turned.get(), frame.get());
            set_model_turn(model, turned.get());
            move_model(model, &frame->row[3]);
        } else {
            invert_matrix(back.get(), before.get());
            zge::multiply(step.get(), *frame, *back);
            turn_of_matrix(turned.get(), step.get());
            set_turn(bone, turned.get());
            set_bone_place(bone, &step->row[3]);
        }
        *before = *frame;
    }
    // The picture on it runs with the flight.
    uint8_t* const mesh = guest::ptr<uint8_t>(zge::node_material(node));
    if (count_materials(mesh)) {
        float* const run = run_of_material(first_material(guest::ref<uint32_t>(guest::to_guest(mesh) + 8), 0));
        run[3] = zge::absolute(seconds) < kNothing || zge::absolute(whole_way) < kNothing ? 0 : float(x87(places[(next - 1) % count].way) / seconds / whole_way);
        run[2] = 0;
    }
    mark_changed(model);
    refresh_pose(model);
    follows_now = 0;
    return 1;
}

// ---- trail ----------------------------------------------------------------------------------------------------------------------------
IceTrail* IceTrail::create(Iceman* of) {
    cold_target = cold = joint = {};
    on = wants_anchor = 0;
    next_piece = next_anchor = oldest = last_gone = place_count = next_place = first_place = 0;
    pieces = {};
    anchors = {};
    is_first = 1;
    iceman = keep(of);
    port::Frame::plain(4).inside(0, [&] { load(); });
    return this;
}
bool IceTrail::load() {
    const port::Frame frame = port::Frame::aligned(0xe0, 32);
    constexpr uint32_t kGeometries = 10, kLevelGeometries = 5, kHeader = 16;
    static const float kLead = 2;
    just_began = 1;
    sled = {};
    set_only_c8 = end_node = 0;
    lead = kLead;
    if (pieces || anchors) clear();
    auto* const s = static_cast<IceSled*>(zge::operator_new(sizeof(IceSled)));
    s->create();
    sled = keep(s);
    frame.next_call(2);
    if (const uint32_t skeleton = find_skeleton("Skin_IcemanSled"_id, 0)) {
        frame.next_call(1);
        const uint32_t mesh = mesh_of_skeleton(skeleton);
        frame.next_call(2);
        s->model = make_from_files(mesh);
        frame.next_call(4);
        hide_model(s->model, 0);
        s->bone_count = count_skeleton_bones(skeleton);
        s->bones.value = allocate(s->bone_count * 4);
        bone_names(skeleton, s->bones.get());
        s->node = mesh_of_skeleton(skeleton);
    } else {
        s->last_place = -1;
        s->forget();
        zge::operator_delete(s);
        sled = {};
    }
    next_piece = oldest = 0;
    pieces = {};
    if (const uint32_t room = allocate(kHeader + kPieces * sizeof(IcePiece))) {
        guest::ref<uint32_t>(room) = kPieces;
        pieces = {room + kHeader};
        for (uint32_t i = 0; i < kPieces; ++i) {
            IcePiece& p = pieces.get()[i];
            p.shown = p.lives = p.has_anchor = 0;
            p.solid = 1;
            p.index = p.on_break = 0;
            p.state = IcePiece::Rests;
            p.seconds = p.time = p.opacity = 0;
            p.anchor = {};
            p.own_trail = p.trail = {};
        }
    }
    anchors = {};
    if (const uint32_t room = allocate(4 + kAnchors * sizeof(IceAnchor))) {
        guest::ref<uint32_t>(room) = kAnchors;
        anchors = {room + 4};
        for (uint32_t i = 0; i < kAnchors; ++i) {
            IceAnchor& a = anchors.get()[i];
            a.shown = 0;
            a.state = a.node = 0;
            a.opacity = a.left = a.seconds = 0;
            a.opacity_before = 1;
        }
    }
    places.value = allocate(kPlaces * sizeof(TrailPlace));
    set_only_d8 = 0;
    uint32_t geometries[kGeometries];
    for (uint32_t i = 0; i < kGeometries; ++i) {
        frame.next_call(2 + i);
        geometries[i] = select_geometry("DestructibleIceTrailDef_IceTrailA"_id + i);
    }
    for (uint32_t i = 0; i < kAnchors; ++i) {
        frame.next_call(1);
        const uint32_t geometry = select_geometry("PropDef_IceAnchor"_id);
        if (!geometry) continue;
        frame.next_call(2);
        const uint32_t node = make_mesh_node(geometry, 5);
        anchors.get()[i].node = node;
        frame.next_call(5);
        hide_node(node);
        frame.next_call(8);
        enable_node(node, 0, 1);
    }
    // Never the same shape twice in a row, and behind a high one always a low one.
    for (uint32_t i = 0, before = ~0u; i < kPieces; ++i) {
        IcePiece& p = pieces.get()[i];
        uint32_t kind;
        do {
            const bool high = next_random() % 10 < 7;
            const uint32_t number = next_random();
            kind = high ? number % 10 : number % kLevelGeometries + kLevelGeometries;
            if (i && !pieces.get()[i - 1].is_low) kind = next_random() % kLevelGeometries + kLevelGeometries;
            p.is_low = kind >= kLevelGeometries;
        } while (kind == before);
        p.is_gap = 0;
        before = kind;
        frame.inside(3, [&] { p.create(geometries[kind], i, this); });
        p.on_break = kDropBroken;
        p.own_trail = keep(this);
    }
    keep_picture(&cold, new_picture("IcemanCondensationEffect"));
    keep_picture(&cold_target, new_picture("IcemanCondensationTarget"));
    keep_picture(&joint, new_picture("IcemanSkinJunctionEffect"));
    return true;
}
bool IceTrail::clear() {
    drop_picture(&cold);
    drop_picture(&cold_target);
    drop_picture(&joint);
    if (IceSled* const s = sled.get()) {
        s->forget();
        zge::operator_delete(s);
        sled = {};
    }
    if (pieces) {
        constexpr uint32_t kHeader = 16;
        zge::operator_delete(guest::ptr<uint8_t>(pieces.value - kHeader));
        next_piece = 0;
        pieces = {};
    }
    if (IceAnchor* const all = anchors.get()) {
        uint32_t* const count = reinterpret_cast<uint32_t*>(all) - 1;
        for (uint32_t i = *count; i--;) {
            destroy_node(all[i].node, 1);
            all[i].node = 0;
        }
        zge::operator_delete(count);
    }
    is_first = 1;
    on = 0;
    if (places) {
        zge::operator_delete(places.get());
        places = {};
    }
    return true;
}
void IceTrail::destroy() {
    clear();
    forget_picture(&joint);
    forget_picture(&cold);
    forget_picture(&cold_target);
}
void IceTrail::begin(Hero*) {
    if (sled) sled->appear();
    is_first = on = 1;
    wants_anchor = 0;
    just_began = 1;
    for (uint8_t* const p : {cold.get(), cold_target.get(), joint.get()})
        if (p) show_picture(p, 1);
    forget_ice_boulders();
    newest = {};
}
void IceTrail::pause() {
    on = 0;
    if (IceSled* const s = sled.get(); s && s->model) {
        s->melts = 1;
        s->opacity = int32_t(kFull);
    }
    disarm_ice_boulders();
    newest = {};
    place_count = next_place = first_place = 0;
    for (uint8_t* const p : {cold.get(), cold_target.get(), joint.get()})
        if (p) show_picture(p, 0);
}
void IceTrail::show(uint32_t on_) {
    if (sled->model) hide_model(sled->model, on_);
    for (uint32_t i = 0; i < kPieces; ++i)
        if (IcePiece& p = pieces.get()[i]; p.shown) show_node(model_of(p.body.get()), on_, 1);
    for (uint8_t* const p : {cold.get(), cold_target.get(), joint.get()})
        if (p) show_picture(p, on_);
    if (end_node) show_node(end_node, on_, 1);
}
bool IceTrail::is_held(uint32_t index, bool backwards) const {
    for (int32_t i = int32_t(index);;) {
        const IcePiece& p = pieces.get()[i];
        // Backwards from the first one the original looked at what lies in front of the ring in the heap (docs/parity.md).
        if (backwards) i = i ? i - 1 : int32_t(kPieces) - 1;
        else if (uint32_t(++i) >= kPieces) i = 0;
        if (i == int32_t(index)) return false;
        if (p.is_gap) continue;
        if (newest && p.index == newest->index) return true;
        if (p.has_anchor) return true;
        if (!p.solid) return false;
    }
}
bool IceTrail::drop_loose(uint32_t index) {
    IcePiece& p = pieces.get()[index];
    if (p.is_gap || !p.shown || is_held(index, true) || is_held(index, false)) return false;
    p.fall();
    return true;
}
void IceTrail::drop_oldest() {
    constexpr int32_t kMost = 65;
    if (oldest == next_piece) return;
    if (int32_t(oldest < next_piece ? oldest - next_piece + kPieces : oldest - next_piece) > kMost) return; // free ones
    IcePiece* p;
    do {
        p = &pieces.get()[oldest];
        next_in(&oldest, kPieces);
    } while (p->is_gap);
    if (!p->shown) return;
    if (p->has_anchor) p->fade_anchor();
    p->vanish(TrailTuning::vanishes);
}
bool IceTrail::update(float seconds) {
    struct Part { uint32_t first, last; };
    static constexpr Part kParts[] = {{0, 31}, {31, 62}, {62, 94}};  // one of them each time
    constexpr uint32_t kGoesOn = 22;               // percent
    if (sled && place_count) sled->follow(places.get(), first_place, next_place, place_count, seconds);
    const Part part = kParts[std::min<uint32_t>(*checked_part, 2)];
    *checked_part = (*checked_part + 1) % std::size(kParts);
    bool fell = false, gone = false;
    for (uint32_t i = 0; i < kPieces; ++i) {
        IcePiece& p = pieces.get()[i];
        if (p.shown && i >= part.first && i <= part.last && drop_loose(p.index)) {
            fell = true;
            if (p.index)
                for (uint32_t k = p.index - 1; next_random() % 100 > kGoesOn && k; --k) drop_loose(k);
        }
        if (p.lives && !p.update(seconds)) {
            last_gone = i;
            gone = true;
        }
    }
    if (gone && on) next_random();                 // for two places that nobody uses
    for (uint32_t i = 0; i < kAnchors; ++i)
        if (IceAnchor& a = anchors.get()[i]; a.shown) update_anchor(&a, seconds);
    return fell;
}
void tilt_of(Matrix* m, float* degrees) {
    static const double kSteep = 88, kMinusSteep = -88;
    float& height = m->row[2].y;
    if (height > 1) height = 1;
    if (height < -1) height = -1;
    const x87 rise = -(x87(int32_t(int16_t(whole(c_library::arc_sine(x87(height)) * kBinaryAngle)))) * kDegrees);
    if (rise > kSteep || rise < kMinusSteep) *degrees = 0;
    else *degrees = float(x87(int32_t(int16_t(whole(zge::arc_tangent(m->row[0].y, m->row[1].y) * kBinaryAngle)))) * kDegrees);
}
// Steep flight only takes low pieces.
IcePiece* IceTrail::next_that_fits(float tilt, bool hides) {
    static const float kLevel = 12;
    while (true) {
        IcePiece* const p = &pieces.get()[next_piece];
        next_in(&next_piece, kPieces);
        p->is_gap = 0;
        if (p->is_low || tilt < kLevel) return p;
        drop_oldest();
        p->is_gap = 1;
        p->shown = p->solid = p->lives = 0;
        if (hides) p->body->hide();
    }
}
void IceTrail::put_piece(IcePiece* p, Matrix* at, const Matrix* flight) {
    p->appear(at, TrailTuning::appears);
    newest = keep(p);
    if (wants_anchor) {
        wants_anchor = 0;
        IceAnchor* const a = &anchors.get()[next_anchor];
        put_anchor(a, &flight->row[3], TrailTuning::appears);
        p->anchor = keep(a);
        p->has_anchor = 1;
        next_in(&next_anchor, kAnchors);
    }
    copy(&last, *flight);
}
void IceTrail::add(Matrix* flight) {
    static const float kTilted = 10, kPart = 0.340000004f, kLength = 2;
    float tilt = 0;
    if (!is_first) {
        const StackObject<float> degrees;
        tilt_of(flight, degrees.get());
        tilt = float(zge::absolute(*degrees));
        if (tilt > kTilted) {
            const StackObject<Quaternion> now, before, between_;
            turn_of_matrix(now.get(), flight);
            turn_of_matrix(before.get(), &last);
            blend_turns(between_.get(), now.get(), before.get(), kPart);
            zge::set_axes(flight, *between_);
        }
    }
    if (is_first == 1) {
        drop_oldest();
        put_piece(next_that_fits(tilt, true), flight, flight);
        is_first = 0;
        return;
    }
    const x87 x = x87(flight->row[3].x) - last.row[3].x, y = x87(flight->row[3].y) - last.row[3].y, z = x87(flight->row[3].z) - last.row[3].z;
    const float way = float(zge::square_root(x * x + z * z + y * y));
    if (way < kLength) return;
    IcePiece* const p = next_that_fits(tilt, false);
    const StackObject<Matrix> place;
    Vector&side = place->row[0], &up = place->row[1], &ahead = place->row[2];
    ahead = between(last.row[3], flight->row[3]);
    make_unit(&ahead);
    put(&up, flight->row[1]);
    make_unit(&up);
    side = cross(up, ahead);
    up = cross(ahead, side);
    make_unit(&up);
    drop_oldest();
    if (!is_first) scale(&ahead, way);
    put(&place->row[3], flight->row[3]);
    put_piece(p, place.get(), flight);
}
void IceTrail::move(const Matrix* to, float) {
    if (just_began) {
        just_began = 0;
        return;
    }
    if (!on) return;
    const StackObject<Vector> ahead;
    zge::add_scaled(ahead.get(), &to->row[3], &to->row[2], lead);
    if (IceSled* const s = sled.get()) {
        s->hide(1);
        if (place_count && s->last_place >= 0) {
            if (joint) move_picture(joint.get(), &places.get()[s->last_place].frame);
            add(&places.get()[s->last_place].frame);
        }
    }
    for (uint32_t i = 0; i < 3; ++i) end.row[i] = to->row[i];
    put(&end.row[3], *ahead);
    if (cold) move_picture(cold.get(), &end);
    if (cold_target) move_picture(cold_target.get(), &end);
    TrailPlace& place = places.get()[next_place];
    const TrailPlace& before = places.get()[next_place ? next_place - 1 : kPlaces - 1];
    if (place_count == kPlaces) {
        next_in(&first_place, kPlaces);
        copy(&place.frame, *to);
        place.way = way_between(before.frame.row[3], place.frame.row[3]);
        next_in(&next_place, place_count);
        return;
    }
    copy(&place.frame, *to);
    place.way = !next_place && !first_place ? 0 : way_between(before.frame.row[3], place.frame.row[3]);
    next_in(&next_place, kPlaces);
    ++place_count;
}
} // namespace xmn::heroes
