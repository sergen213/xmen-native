#pragma once
// Tables of sounds and effects by a key: the material that is hit, a kind of attack, a voice. "Default" fills the gaps.
#include "world/sound_slot.h"
#include "zge/containers.h"

namespace xmn::zge { struct XmlDocument; }
namespace xmn::world {
struct SoundWithEffect {
    NamedSound sound;
    uint32_t effect;
    static SoundWithEffect* construct(SoundWithEffect*);                              // no sound, no effect
    static SoundWithEffect* assign(SoundWithEffect*, const SoundWithEffect*);
    static SoundWithEffect* construct_attack(SoundWithEffect*);                       // the three of an attack
    static SoundWithEffect* assign_attack(SoundWithEffect*, const SoundWithEffect*);
};
struct MatrixElement {
    enum Kind : uint8_t { None, Sound, WithEffect, Attack };         // Attack: three of them
    enum Of : uint8_t { Hit, Blocked, Missed };
    enum SetMode : uint32_t { Copy = 1, Move, FillGaps };            // what `set` does, a variable of the program
    uint32_t key;
    addr data;
    uint8_t kind, unknown_09[3];

    SoundWithEffect* effects() const { return guest::ptr<SoundWithEffect>(data); }
    int count() const { return kind == Attack ? 3 : 1; }
    static void release(MatrixElement*);
    static MatrixElement* set(MatrixElement*, const MatrixElement*);
    static uint8_t read(MatrixElement*, uint32_t key, uint32_t kind, zge::XmlDocument*, const char* matrix, const char* file); // true: it has something
};
static_assert(sizeof(MatrixElement) == 12 && sizeof(SoundWithEffect) == 12);
void exchange_elements(MatrixElement*, MatrixElement*);
void sort_elements(MatrixElement* items, uint32_t first, uint32_t end); // by key

struct SoundMatrix {
    uint32_t name;
    Ptr<MatrixElement> items;
    uint32_t count;
    zge::Link link;                                        // the matrices of one group

    static addr find_element(const SoundMatrix*, uint32_t key, uint32_t otherwise); // 0 where it has none, `otherwise` does nothing
};
static_assert(sizeof(SoundMatrix) == 0x14);
struct MatrixGroup : zge::HashEntry { zge::Link matrices; };
MatrixElement* find_sorted(MatrixElement* items, uint32_t count, const uint32_t* key);
zge::Link* matrices_of_group(uint32_t group);
SoundMatrix* find_matrix(uint32_t name, uint32_t group);
uint8_t read_matrix_sound(NamedSound*, zge::XmlDocument*, const char* key, const char* matrix, const char* file);
uint8_t read_matrix_effect(uint32_t* effect, zge::XmlDocument*, const char* key, const char* matrix, const char* file);
uint8_t create_matrices();
void delete_matrix_loader();
void forget_matrices();
struct MatrixScope { static uint8_t read(MatrixScope*, zge::XmlDocument*, const char* file, void*); };
} // namespace xmn::world
