#pragma once
// Base of the parts of a visual effect that is running ("VFXElementInst"). Each has modifiers that change it from frame to frame.
#include "zge/containers.h"

namespace xmn::zge {
struct VfxModifier { addr table; Link link; uint32_t kind; }; // slots: 0 destroy, 1 update
struct VfxElement;
struct VfxElementSource;                                 // the element as its file describes it
struct VfxElement {
    addr table;
    List modifiers;
    Ptr<VfxElementSource> source;

    VfxElement* create(const void* made_from);
    void end();
    void* destroy(uint32_t with_memory);
    void make_modifiers();
    void update_modifiers(float seconds);
    VfxModifier* running_modifier(uint32_t kind) const;
    // what the kind of the element answers
    uint32_t ask_4() const;
    uint32_t ask_3(uint32_t) const;
    uint32_t ask_5() const;
    uint32_t file_of_source() const;
    uint32_t source_flag_16() const;
    void ask_2(uint32_t) const;
    void hand_on_2(uint32_t, uint32_t) const;            // slots that pass their arguments on
    void hand_on_3(uint32_t, uint32_t) const;
    uint32_t ask_7() const;                              // 0 without the source's flag 1
};
} // namespace xmn::zge
