#pragma once
// What is left where Nightcrawler vanishes, and how he comes back. The game has two ways: scenes and sounds of his voice file (used whenever
// that has the event), and older particles with a distorting picture.
#include "heroes/effects.h"

namespace xmn::heroes {
struct TeleportSmoke {
    enum Flag : uint32_t { Follows = 1, HasParticles = 2, FillsScreen = 4 };
    enum Kind : uint32_t { Teleport, Combat, Third };
    uint32_t flags, kind;
    float time;                                    // since it follows him
    Ptr<ParticleEffect> particles;                 // 0c: three
    uint32_t distortion;                           // model
    float set_only_14;
    uint32_t material;                             // 18: of the distortion
    Ptr<Entity> hero;
    Ptr<ParticleEffect> bursts;                    // 20: six
    Ptr<uint8_t> picture;                          // 24
    TeleportSmoke* create();
    void destroy();
    void start_particles(Hero*), end_particles(Hero*);
    void stand_at(Hero*, Matrix&);
    void update(float seconds);
    void* release_smoke(uint8_t how);              // 1: frees, 2: an array
};
static_assert(sizeof(TeleportSmoke) == 0x28);
Ptr<ParticleEffect> make_teleport_bursts();         // six
void delete_particles(const Ptr<ParticleEffect>&); // with their number in front
void make_teleport_smoke(), destroy_teleport_smoke();
void update_teleport_smoke(float seconds);
void vanish(Hero*, uint32_t particles, uint32_t screen, uint32_t kind);
void appear(Hero*);
} // namespace xmn::heroes
