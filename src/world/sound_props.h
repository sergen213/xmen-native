#pragma once
// Sounds that belong to things of a level by the name of their geometry, and those that stand at a place: sources.
#include "world/sound_slot.h"
#include "zge/containers.h"
#include "zge/xml.h"

namespace xmn::world {
struct Source {                                            // a sound at a place
    enum Flag : uint8_t { Wanted = 1, WasWanted = 2, Repeats = 4 }; // INFERENCE
    VoiceSlot slot;
    NamedSound sound;
    uint32_t name;                                         // of the object
    zge::Link link;                                        // with those that play, or those that rest
    uint32_t padding_1c;
    Vec place;
    uint8_t flags, unknown_31[15];

    static Source* construct(Source*, const NamedSound*, uint32_t name, uint8_t repeats);
    static void start(Source*, const Vec* place, const Vec* velocity, uint32_t choice, uint8_t wanted); // place 0: where it is
    static void stop(Source*);
    static void change(Source*, const NamedSound*, uint8_t restart); // another sound; one that plays goes on with it, from the start when asked for the same one
    static Source* find(uint32_t name);
};
static_assert(sizeof(Source) == 0x40 && offsetof(Source, link) == 0x14 && offsetof(Source, place) == 0x20 && offsetof(Source, flags) == 0x30);
struct Prop {                                              // the sound of all things with one geometry
    zge::Link link;
    NamedSound sound;
    uint32_t sound_name, geometry_name;
    addr geometry;                                         // once it was loaded
    zge::Ring objects;

    static Prop* construct(Prop*, uint32_t geometry_name, const NamedSound*, int);
    static uint8_t start_at(const Prop*, addr object, uint32_t name); // name 0: that of the object
};
static_assert(sizeof(Prop) == 0x2c && offsetof(Prop, objects) == 0x1c);
uint8_t create_props();
void finish_props();                                       // everything is loaded: makes the sources
int note_geometry(addr geometry);                          // called by the engine
int note_object(void* object, addr geometry);              // the same
zge::RingLink* allocate_prop_link();
struct PropScope : zge::XmlScope { static uint8_t read(PropScope*, zge::XmlDocument*, void* target, void* context); };
} // namespace xmn::world
