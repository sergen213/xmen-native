#pragma once
// XMN_PHYSICS_COUNTS=FILE: what a player could notice of the physics over a whole run, counted alike with Havok's step and with ours. The game's
// code calls count(); look_at_bodies() before every step of the game.
#include <cstdint>

namespace xmn::bodies {
enum class Told : uint8_t { BodyContact, RagdollContact, Damage, Broken, ImpactSound, Trigger, Ragdoll, Count };
void count(Told);                                          // nothing without the variable
// While a contact is being told: what is hurt meanwhile counts as damage by a contact (count_damage).
struct InContact {
    InContact();
    ~InContact();
    InContact(const InContact&) = delete;
    InContact& operator=(const InContact&) = delete;
};
void count_damage();                                       // Told::Damage, only inside an InContact
void look_at_bodies();
void report_counts();
} // namespace xmn::bodies
