#include "world/character_states.h"

namespace xmn::world {
namespace {
namespace old = original;
void enter(void* context, CharacterState::Kind next, const original::CharacterInput* in, Vec* velocity) { old::change_character_state(context, next, in, velocity); }
void steer(const CharacterState* s, const original::CharacterInput* in, Vec* velocity) {
    const float fall = guest::ref<float>(in->user);
    velocity->x = in->x * x87(s->speed);
    velocity->y = fall;
    velocity->z = in->z * x87(s->speed);
    velocity->w = 0;
}
void add(Vec* to, float factor, const Vec& v) { for (uint32_t i = 0; i < 4; ++i) (*to)[i] += factor * const_cast<Vec&>(v)[i]; }
}
CharacterState* CharacterState::destroy(CharacterState* s, uint32_t with_memory) {
    s->table = old::kCharacterStateTable;
    if (with_memory & 1) old::release_physics_block(guest::to_guest(s), s->bytes, 0x31);
    return s;
}
CharacterState* CharacterState::construct_in_air(CharacterState* s) {
    old::construct_in_air(s);
    s->table = old::kEnemyInAirTable;
    return s;
}
CharacterState* CharacterState::construct_on_ground(CharacterState* s) {
    old::construct_on_ground(s);
    s->table = old::kEnemyOnGroundTable;
    s->time_to_fall = old::time_to_fall();
    return s;
}
void CharacterState::move_in_air(CharacterState* s, void* context, const original::CharacterInput* in, Vec* velocity) {
    if (in->supported) enter(context, OnGround, in, velocity);
    else if (in->at_ladder) enter(context, Climbing, in, velocity);
    else steer(s, in, velocity);
}
void CharacterState::move_on_ground(CharacterState* s, void* context, const original::CharacterInput* in, Vec* velocity) {
    if (in->jumps) return enter(context, Jumping, in, velocity);
    if (in->at_ladder) return enter(context, Climbing, in, velocity);
    if (in->supported) s->time_to_fall = old::time_to_fall();
    else if (s->time_to_fall <= 0) {
        if (s->holds_ground) {                             // it falls without the speed it had upwards
            const Vec& up = in->up;
            const Vec& now = in->velocity;
            const float rises = now.z * up.z + (now.y * up.y + now.x * up.x);
            add(velocity, -rises, up);
        }
        return enter(context, InAir, in, velocity);
    } else s->time_to_fall = s->time_to_fall - x87(in->dt);
    if (guest::ref<float>(in->user) < -0.100000001f) {
        add(velocity, -1, in->gravity);
        return enter(context, InAir, in, velocity);
    }
    steer(s, in, velocity);
}
} // namespace xmn::world
