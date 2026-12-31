#include "zge/memory.h"
#include "zge/vfx_element.h"
#include "port/port.h"

namespace xmn::zge {
using port::virtual_call;
namespace {
constexpr addr kElementTable = 0x7fb384, kEffectHeap = 0x4a56800;
struct Effect;
struct EffectOwner { uint32_t unknown_00[68]; List modifiers; }; // +110: what changes the whole effect
struct ModifierLink : Link { AnyPtr source; };
struct ElementFile { uint32_t unknown_00[10]; List modifiers; }; // +28: ModifierLink
VfxModifier* modifier(Link* l) { return reinterpret_cast<VfxModifier*>(reinterpret_cast<char*>(l) - offsetof(VfxModifier, link)); }
}
struct VfxElementSource {
    uint32_t unknown_00[3];
    AnyPtr kind;                                         // +c: an object that knows how to draw it
    addr table;                                          // +10: a second class inside
    uint32_t unknown_14[3];
    Ptr<EffectOwner> effect;                             // +20
    Ptr<ElementFile> file;
    uint32_t unknown_28[2];
    uint32_t flags;                                      // +30
};

VfxElement* VfxElement::create(const void* made_from) {
    table = kElementTable;
    source = static_cast<const Ptr<VfxElementSource>*>(made_from)[32];
    modifiers = {};
    virtual_call<void>(&source->table, 6);
    return this;
}
void VfxElement::end() {
    table = kElementTable;
    for (Link* l = modifiers.first.get(); l;) {
        Link* const next = l->next.get();
        virtual_call<void>(modifier(l), 0, 1u);
        l = next;
    }
}
void VfxElement::make_modifiers() {
    for (Link* l = source->file->modifiers.first.get(); l; l = l->next.get()) {
        auto* const made = virtual_call<VfxModifier*>(static_cast<ModifierLink*>(l)->source.get(), 1, this, l);
        push_front(&modifiers, &made->link);
    }
}
void VfxElement::update_modifiers(float seconds) {
    for (Link* l = modifiers.first.get(); l; l = l->next.get()) virtual_call<void>(modifier(l), 1, seconds);
}
VfxModifier* VfxElement::running_modifier(uint32_t kind) const {
    for (Link* l = source->effect->modifiers.first.get(); l; l = l->next.get()) if (modifier(l)->kind == kind) return modifier(l);
    return nullptr;
}
uint32_t VfxElement::ask_4() const { return virtual_call<uint32_t>(source->kind.get(), 4, source.get()); }
uint32_t VfxElement::ask_3(uint32_t a) const { return virtual_call<uint32_t>(source->kind.get(), 3, a, source.get()); }
uint32_t VfxElement::ask_5() const { return virtual_call<uint32_t>(source->kind.get(), 5, source.get()); }
void* VfxElement::destroy(uint32_t with_memory) {
    end();
    if (with_memory & 1) guest::ptr<Heap>(kEffectHeap)->release(this);
    return this;
}
uint32_t VfxElement::file_of_source() const { return guest::ref<uint32_t>(guest::to_guest(source.get()) + 0x24); }
uint32_t VfxElement::source_flag_16() const { return source->flags & 0x10; }
void VfxElement::ask_2(uint32_t a) const { virtual_call<void>(source->kind.get(), 2, a, source.get()); }
void VfxElement::hand_on_2(uint32_t a, uint32_t b) const { virtual_call<void>(source->kind.get(), 2, a, b); }
void VfxElement::hand_on_3(uint32_t a, uint32_t b) const { virtual_call<void>(source->kind.get(), 3, a, b); }
uint32_t VfxElement::ask_7() const { return source->flags & 1 ? virtual_call<uint32_t>(source->kind.get(), 7) : 0; }
} // namespace xmn::zge
