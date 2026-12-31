#pragma once
// Buttons and levers (xmenButton), and what sprays particles (xmenEmitter).
#include "world/destructible.h"
#include "world/target.h"

namespace xmn::world {
struct Button : Target {
    struct Listeners { Ptr<addr> items; int32_t count; uint32_t room; }; // told when somebody uses it
    struct Point { float place[4], turn[4]; };             // where the hero stands for it
    uint32_t unknown_4a8[2];
    addr use_interface;                                    // 4b0
    RadarBlip blip;
    Ptr<const Point> point;                                // 4bc
    Listeners listeners;
    uint32_t unknown_4cc;

    static Button* construct(Button*, const char* name, const void* source);
    static Button* create(const char* name, const void* source);
    static void destruct(Button*);
    static Button* destroy(Button*, uint32_t with_memory);
    static int message(Button*, uint32_t name, void* data);
    static void cancel(addr use_interface);                // the hero leaves it: its listeners and an effect
    static void add_listener(Button*, addr);
    static void remove_listener(Button*, addr);
    // of the inner object that heroes use
    static uint8_t kind(addr use_interface, uint32_t);
    static uint32_t animation(addr use_interface, uint32_t);
    static void begin(addr use_interface);
    static void finish(addr use_interface);
    static bool stand_at(addr use_interface, float* place);
    static bool stand_like(addr use_interface, float* turn);
    // of the mark on the radar
    static void radar_place(addr blip, float* to);
    static uint32_t is_on_radar(addr blip);
    static uint32_t radar_kind(addr blip);
};
static_assert(offsetof(Button, use_interface) == 0x4b0 && offsetof(Button, listeners) == 0x4c0 && sizeof(Button) == 0x4d0);

struct AttachedSound {                                     // plays where somebody is
    addr table;
    SoundSlot slot;
    addr to;
    addr next, previous;                                   // ring of all that play
    uint32_t sound[2];
};
void start_attached(AttachedSound*, const uint32_t* sound, const Vec* where, uint32_t, uint32_t voice, uint32_t, uint32_t);
struct Emitter {
    addr table;
    uint8_t unknown_04[0x28 - 4];
    SoundSlots sound;
    AttachedSound sources[2];                              // 40
    uint8_t is_heard, unknown_81[3];
    zge::Entity* entity() { return static_cast<zge::Entity*>(static_cast<void*>(this)); }
    static Emitter* construct(Emitter*, const char* name, zge::Emitter*);
    static Emitter* create(const char* name, const zge::EntitySource*);
    static Emitter* destroy(Emitter*, uint32_t with_memory);
    static int activate(Emitter*);
    static void start_sounds(Emitter*);
    static void stop_sounds(Emitter*);
    static const zge::Vector* place(Emitter*);
    static int message(Emitter*, uint32_t name, uint32_t value);
};
static_assert(sizeof(Emitter) == 0x84);
void create_emitter_pool();
void destroy_emitter_pool();
int emitter_removed(zge::SceneObject*);                    // the scene deletes the figure of an emitter: always 0
void delete_emitter(Emitter*);                             // without telling the scene
} // namespace xmn::world
