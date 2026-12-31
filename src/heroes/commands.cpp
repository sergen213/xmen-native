#include "heroes/camera.h"
#include "heroes/hero.h"
#include "heroes/original.h"
#include "zge/memory.h"

namespace xmn::heroes {
using namespace original;
namespace {
const float kHalf = 0.5f, kMinusHalf = -0.5f;
struct Control {
    static constexpr Tuning<float> dead_zone{0x8cfbf0}, stale_camera_angle{0x8cfc08}, timeout{0x8cfc20}, revive_timeout{0x8cfc38};
};
constexpr Commands::Button kUsual[Commands::kButtons] = {{0, 22}, {0x80, 11}, {0x20, 9}, {0x20, 9}, {0x40, 10}, {0x100, 14}, {0x100, 14}, {0x2000, 19}, {0, 22}, {0x200, 15}, {0x200, 15}, {0x200, 15}, {0x40, 10},
    {0x2000, 19}, {0x400, 16}, {0x1000, 18}, {0x100, 14}, {0x200, 15}, {0x20, 9}, {0x10, 8}, {0x40, 10}, {0x40, 10}, {0x10, 8}, {0x10, 8}, {0x80, 11}, {0x100, 14}, {0x800, 17}, {0x200, 15}, {0x400, 16},
    {4, 4}, {8, 5}, {1, 6}, {2, 7}, {0x2000, 19}, {0x800, 17}, {0x800, 17}, {0x800, 17}};
constexpr uint8_t kAllBits = 32;
}

// ---- life ---------------------------------------------------------------------------------------------------------------------------
Commands* Commands::construct(Player* p) {
    table = kCommandsTable;
    std::memcpy(static_cast<void*>(buttons), kUsual, sizeof buttons);
    player = keep(p);
    pad = p->pad;
    for (uint32_t i = 0; i < 2; ++i) move_stick[i] = look_stick[i] = 0;
    for (uint32_t i = 0; i < kDirections; ++i) directions[i] = 0, since_direction[i] = since_new_direction[i] = 0;
    reset();
    before = {};
    direction_count = 0;
    still_since = 0;
    direction = 0;
    camera_angle = 0;
    flags = (flags & ~0x7du) | NewDirection;
    set_only_744 = 0;
    read_held();
    return this;
}
Commands* Commands::destroy(uint8_t frees) {
    table = kCommandsTable;
    if (frees & 1) zge::operator_delete(this);
    return this;
}
Mover& Commands::mover() { return *player->hero->mover; }

// ---- controls -----------------------------------------------------------------------------------------------------------------------
// 0: in the middle, 1: ahead, 2: ahead and to the left, 3: left, and so on.
uint32_t direction_of(float x, float y) {
    if (x > kHalf) return y > kHalf ? 4 : y < kMinusHalf ? 2 : 3;
    if (x < kMinusHalf) return y > kHalf ? 6 : y < kMinusHalf ? 8 : 7;
    return y > kHalf ? 5 : y < kMinusHalf ? 1 : 0;
}
void vector_of_direction(Vector* to, uint32_t direction) {
    constexpr float kDiagonal = 0.707106769f;
    constexpr float kAcross[9] = {0, 0, kDiagonal, 1, kDiagonal, 0, -kDiagonal, -1, -kDiagonal}, kAhead[9] = {0, 1, kDiagonal, 0, -kDiagonal, -1, -kDiagonal, 0, kDiagonal};
    *to = {};
    if (direction < std::size(kAhead)) *to = {kAcross[direction], 0, kAhead[direction], 0};
}
void Commands::read_sticks() {
    const float dead = Control::dead_zone;
    const float square = float(x87(dead) * dead);
    const auto read = [&](float (&stick)[2], uint32_t first) {
        for (uint32_t i = 0; i < 2; ++i) {
            stick[i] = float(axis_of(first + i, pad));
            if (zge::absolute(stick[i]) < float(Control::dead_zone)) stick[i] = 0;
        }
        if (!(x87(stick[1]) * stick[1] + x87(stick[0]) * stick[0] > square)) stick[0] = stick[1] = 0;
    };
    read(move_stick, 0);
    read(look_stick, 2);
}
uint32_t Commands::is_held(uint32_t button) { return is_held_down(buttons[button].mask, pad); }
uint32_t Commands::jump_camera_on_press() {
    constexpr uint32_t kResetView = 7;
    constexpr uint32_t kLeftShoulder = 0x100, kLeftTrigger = 0x400, kRightShoulder = 0x200, kRightTrigger = 0x800;
    const uint32_t mask = buttons[kResetView].mask;
    const auto just_pressed = [&](uint32_t which) { return is_pressed_now(which, pad) && is_held_down(which, pad); };
    // A shoulder button stands for the trigger below it, too.
    const bool wants = mask == kLeftShoulder ? just_pressed(kLeftShoulder) || just_pressed(kLeftTrigger)
        : mask == kRightShoulder ? just_pressed(kRightShoulder) || just_pressed(kRightTrigger) : just_pressed(mask);
    if (wants && player->camera) player->camera->jump();
    return 1;
}
void Commands::read_held() {
    std::memset(static_cast<void*>(held), 0, sizeof held);
    std::memset(static_cast<void*>(held_since), 0, sizeof held_since);
    for (uint32_t i = 1; i < kButtons; ++i)
        if (is_held(i)) held[i / kAllBits] |= 1u << (i % kAllBits);
}
void Commands::update_held(float seconds) {
    for (uint32_t i = 1; i < kButtons; ++i) {
        uint32_t& word = held[i / kAllBits];
        const uint32_t bit = 1u << (i % kAllBits);
        float (&times)[kDirections] = held_since[i];
        if (is_held(i) == uint32_t((word & bit) != 0)) {
            times[0] = float(x87(seconds) + times[0]);
            continue;
        }
        for (uint32_t k = kDirections - 1; k > 0; --k) times[k] = times[k - 1];
        times[1] = float(x87(seconds) + times[1]);
        times[0] = 0;
        word = is_held(i) ? word | bit : word & ~bit;
    }
}
// Remembers the last directions of the stick, for combinations. A new direction next to the last one, at once after it, is still the last one.
void Commands::update_directions(float seconds) {
    static const float kAtOnce = 0.0500000007f;
    uint32_t now = direction_of(move_stick[0], move_stick[1]);
    still_since = !now && direction ? 0 : float(x87(seconds) + still_since);
    direction = now;
    for (uint32_t i = 0; i < direction_count; ++i) {
        if (since_direction[i] > float(Control::timeout)) {
            direction_count = uint8_t(i);
            break;
        }
        since_direction[i] = float(x87(seconds) + since_direction[i]);
        since_new_direction[i] = float(x87(seconds) + since_new_direction[i]);
    }
    const auto compare = [&] { flags = (flags & ~uint32_t(NewDirection)) | (now != directions[0] ? uint32_t(NewDirection) : 0u); };
    if (flags & KeepsDirection) {
        if (!(flags & NewDirection)) compare();
        return;
    }
    if (now && direction_count && since_direction[0] < kAtOnce) {
        const int32_t last = int32_t(directions[0]), eighth = int32_t(now) % 8;
        if ((last + 1) % 8 == eighth || (last - 1) % 8 == eighth) {
            if (last % 2 == 0) now = directions[0];
            else directions[0] = now;
        }
    }
    if (!(flags & NewDirection)) compare();
    if (!now) return;
    if (flags & NewDirection) {
        if (since_direction[0] < float(Control::revive_timeout)) {
            for (uint32_t i = 1; i < direction_count && since_direction[0] == since_direction[i]; ++i) since_direction[i] = 0;
            since_direction[0] = 0;
        }
        for (uint32_t i = direction_count < kDirections ? direction_count : direction_count - 1u; i > 0; --i) {
            directions[i] = directions[i - 1];
            since_direction[i] = since_direction[i - 1];
            since_new_direction[i] = since_new_direction[i - 1];
        }
        directions[0] = now;
        since_direction[0] = since_new_direction[0] = 0;
        if (direction_count < kDirections) ++direction_count;
    }
    flags &= ~uint32_t(NewDirection);
}

// ---- another command -----------------------------------------------------------------------------------------------------------------
void Commands::advance(uint32_t level) {
    port::Frame::plain(4).next_call(7);
    change(level, doing().at[level] + 1u);
}
void Commands::change_from(uint32_t level, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e, uint32_t f) {
    const port::Frame frame = port::Frame::plain(0x1c);
    const uint8_t given[kLevels] = {uint8_t(a), uint8_t(b), uint8_t(c), uint8_t(d), uint8_t(e), uint8_t(f)};
    Doing* const next = frame.local<Doing>(0x10);
    for (uint32_t i = 0; i < kLevels; ++i) next->at[i] = i < level ? doing().at[i] : given[i - level];
    frame.inside(2, [&] { set(level, next); });
}
void Commands::set(uint32_t level, const Doing* next) {
    const port::Frame frame = port::Frame::plain(0xc);
    frame.next_call(2);
    port::virtual_call<void>(this, 10, level, next);
    if (!level) before = doing();
    doing() = *next;
    for (uint32_t i = level; i < kLevels; ++i) {
        since[i] = 0;
        for (uint32_t& note : notes[i]) note = 0;
    }
    frame.next_call(2);
    port::virtual_call<void>(this, 11, level, next);
}
// Every command has functions for its end and its begin.
void Commands::leave(uint32_t level, const Doing* next) {
    constexpr uint8_t kSlots[] = {17, 16, 14, 15, 18, 22, 20, 14, 21, 23};
    if (current >= std::size(kSlots)) return;
    port::call_at_depth(0);
    port::virtual_call<void>(this, current == Moving && action == InAir ? 14u : kSlots[current], level, next);
}
void Commands::enter(uint32_t level, const Doing* now) {
    constexpr uint8_t kSlots[] = {27, 26, 24, 25, 28, 32, 30, 24, 31, 33};
    if (current >= std::size(kSlots)) return;
    port::call_at_depth(0);
    port::virtual_call<void>(this, current == Moving && action == InAir ? 24u : kSlots[current], level, now);
}
uint32_t Commands::is_dying() {
    static const float kNothing = 9.99999975e-06f;
    return !(player->hero->health.current() > kNothing);
}

// ---- one step ------------------------------------------------------------------------------------------------------------------------
void Commands::update(float seconds) {
    constexpr uint32_t kNoCommands = 0x16;         // state of the mover
    constexpr uint8_t kStep[] = {3, 2, 0, 1, 4, 7, 5, 0, 6, 8, 9}; // slots for the commands
    static const float kMoved = 0.25f, kPerRadian = 10430.3779f, kPerDegree = 182.044449f;
    if (mover().state == kNoCommands) return;
    const port::Frame frame = port::Frame::plain(0x14);
    frame.inside(0, [&] { read_sticks(); });
    frame.inside(1, [&] { update_held(seconds); });
    frame.inside(1, [&] { update_directions(seconds); });
    frame.next_call(1);
    each_step(seconds);
    const auto step = [&](uint32_t slot) {
        frame.next_call(1);
        return port::virtual_call<uint32_t>(this, slot, seconds);
    };
    const auto go = [&](uint32_t command, uint32_t with) {
        frame.next_call(7);
        change(0, command, with);
    };
    // Other numbers: whatever fits to the state of his body.
    const auto step_of_state = [&]() -> uint32_t {
        switch (mover().state) {
        case 2: go(Moving, 0); return 1;
        case 4: case 17: case 25: case 26: case 27:
            if (current != Moving || action != InAir) go(Moving, InAir);
            return step(0);
        case 5: case 16: case 19: return step(0);
        case 13: case 14: return step(2);
        default: return 1;
        }
    };
    for (;;) {
        const uint32_t done = current >= std::size(kStep) ? step_of_state() : step(current == Moving && action == InAir ? 0 : kStep[current]);
        if (current != Dying) {
            frame.next_call(0);
            if (port::virtual_call<uint32_t>(this, 47)) {
                go(Dying, 0);
                continue;
            }
        }
        if (done) break;
    }
    frame.next_call(1);
    after_step(seconds);
    if (flags & KeepsStickMeaning) {
        bool stale = !(zge::absolute(move_stick[0]) > kMoved) && !(zge::absolute(move_stick[1]) > kMoved);
        if (!stale) {
            const int32_t angle = int16_t(int32_t(float(zge::arc_tangent(move_stick[1], move_stick[0]) * kPerRadian)));
            const int32_t off = angle - camera_angle;
            stale = (off < 0 ? -off : off) >= int16_t(int32_t(float(Control::stale_camera_angle) * kPerDegree));
        }
        if (stale) flags &= ~uint32_t(KeepsStickMeaning);
    }
    for (float& s : since) s = float(x87(seconds) + s);
    if (flags & ForgetsDirections) {
        flags &= ~uint32_t(ForgetsDirections);
        direction_count = 0;
    }
    if (flags & ForgetsButtons) {
        frame.inside(0, [&] { read_held(); });
        flags &= ~uint32_t(ForgetsButtons);
    }
}
} // namespace xmn::heroes
