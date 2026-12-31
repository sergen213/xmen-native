#include "world/sound_props.h"
#include "world/loaders.h"
#include "world/sound_program.h"
#include "zge/string.h"
#include "zge/text.h"

namespace xmn::world {
namespace {
namespace old = original;
void leave(zge::Link& l) {
    l.next->previous = l.previous;
    l.previous->next = l.next;
    l = {};
}
void append(zge::Link& list, zge::Link& l) {
    l = {to_ptr(&list), list.previous};
    list.previous->next = to_ptr(&l);
    list.previous = to_ptr(&l);
}
void clear(zge::Link& list) { list.next = list.previous = to_ptr(&list); }
bool has_sound(const NamedSound& sound) { return sound.kind() != NamedSound::Unknown; }
// From here on it goes by the name alone.
void resolve(Prop* p) {
    const uint32_t name = NamedSound::name(&p->sound);
    if (name) NamedSound::set(&p->sound, name, 0, 1);
    p->sound_name = name;
}
void delete_prop(Prop* p) {
    leave(p->link);
    zge::clear(&p->objects);
    NamedSound::destruct(&p->sound);
    zge::operator_delete(p);
}
}
// ---- sources
Source* Source::construct(Source* s, const NamedSound* sound, uint32_t name, uint8_t repeats) {
    VoiceSlot::construct(&s->slot);
    NamedSound::construct(&s->sound, 0);
    s->name = name;
    s->flags = uint8_t((s->flags & ~Repeats) | (repeats & 1 ? Repeats : 0) | Wanted);
    NamedSound::assign(&s->sound, sound);
    append(old::resting_sources(), s->link);
    return s;
}
void Source::start(Source* s, const Vec* place, const Vec* velocity, uint32_t choice, uint8_t wanted) {
    if (place) s->place = *place;
    if (!has_sound(s->sound)) return;
    VoiceSlot::play(&s->slot, &s->sound, &s->place, velocity, choice, 0, 1, -1);
    s->flags = uint8_t((s->flags & 0xfc) | (s->slot.flags & 1) << 1 | (wanted & 1));
    leave(s->link);
    append(old::playing_sources(), s->link);
}
void Source::change(Source* s, const NamedSound* sound, uint8_t restart) {
    if (!(s->slot.flags & VoiceSlot::Plays)) {
        NamedSound::assign(&s->sound, sound);
    } else if (NamedSound::is_same(&s->sound, sound)) {
        if (restart) stop(s);
        NamedSound::assign(&s->sound, sound);
        if (restart) start(s, nullptr, nullptr, 0, 1);
    } else {
        stop(s);
        NamedSound::assign(&s->sound, sound);
        start(s, nullptr, nullptr, 0, s->flags & Wanted);
    }
}
void Source::stop(Source* s) {
    VoiceSlot::stop(&s->slot);
    s->flags &= 0xfd;
    if (old::current_source() == guest::to_guest(&s->link)) old::current_source() = 0;
    leave(s->link);
    append(old::resting_sources(), s->link);
}
Source* Source::find(uint32_t name) {
    for (zge::Link* const list : {&old::playing_sources(), &old::resting_sources()})
        for (const zge::Link* l = list->next.get(); l != list; l = l->next.get())
            if (Source* const s = guest::ptr<Source>(guest::to_guest(l) - offsetof(Source, link)); s->name == name) return s;
    return nullptr;
}

// ---- props
Prop* Prop::construct(Prop* p, uint32_t geometry_name, const NamedSound* sound, int not_used) {
    NamedSound::construct(&p->sound, not_used);
    p->geometry_name = geometry_name;
    p->sound_name = 0;
    p->geometry = 0;
    NamedSound::assign(&p->sound, sound);
    p->sound_name = NamedSound::name(&p->sound);
    append(old::waiting_props(), p->link);
    zge::create(&p->objects, old::kAllocatePropLink, old::kReleaseHook);
    return p;
}
uint8_t Prop::start_at(const Prop* p, addr object, uint32_t name) {
    constexpr uint32_t kName = 0x10, kPlace = 0x90;
    auto* const s = guest::ptr<Source>(allocate_sound(sizeof(Source)));
    if (!s) return 0;
    Source::construct(s, &p->sound, name ? name : guest::ref<uint32_t>(object + kName), 1);
    Source::start(s, &guest::ref<Vec>(object + kPlace), nullptr, 0, 1);
    return 1;
}
zge::RingLink* allocate_prop_link() {
    constexpr uint32_t kProps = 0x305;                     // kind of memory
    return guest::ptr<zge::RingLink>(old::allocate_named(sizeof(zge::RingLink), kProps, guest::ptr<const char>(old::kPropLinkLabel)));
}
int note_object(void* object, addr geometry) {
    if (!geometry) return 1;
    zge::Link& all = old::found_props();
    for (zge::Link* l = all.next.get(); l != &all; l = l->next.get())
        if (Prop& p = *reinterpret_cast<Prop*>(l); p.geometry == geometry) {
            zge::append(&p.objects, object);
            break;
        }
    return 1;
}
int note_geometry(addr geometry) {
    constexpr uint32_t kName = 0x54;
    zge::Link& all = old::waiting_props();
    for (zge::Link* l = all.next.get(); l != &all; l = l->next.get())
        if (Prop& p = *reinterpret_cast<Prop*>(l); !p.geometry && p.geometry_name == guest::ref<uint32_t>(geometry + kName)) {
            p.geometry = geometry;
            leave(p.link);
            append(old::found_props(), p.link);
            break;
        }
    return 1;
}
uint8_t create_props() {
    clear(old::found_props());
    clear(old::waiting_props());
    auto* const s = guest::ptr<PropScope>(allocate_scope(sizeof(PropScope)));
    if (s) {
        s->table = old::kScopeTable;
        s->tag = zge::name_hash(0, "SoundProps");
        s->flags &= ~Loader::IsKnown;
        guest::ptr<zge::XmlScopes>(old::xml_loader_place())->add(s);
        s->table = old::kPropScopeTable;
    }
    old::prop_scope() = guest::to_guest(s);
    if (!s) return 0;
    old::exchange_geometry_call(old::kNoteGeometry);
    old::set_creation_call(old::kCreationCall);
    return 1;
}
uint8_t PropScope::read(PropScope*, zge::XmlDocument* xml, void*, void*) {
    if (!xml->into()) return 1;
    do {
        if (xml->hashed_name() != zge::name_hash(0, "PROP")) continue;
        Local<NamedSound> sound;
        NamedSound::construct(&*sound, 0);
        zge::TemporaryString text;
        xml->attribute(&*text, "geometry");
        const uint32_t geometry = zge::name_hash(0, text->text.get());
        {
            zge::TemporaryString name;
            xml->attribute(&*name, "sound");
            NamedSound::set_by_text(&*sound, name->text.get(), 1, 1);
        }
        Prop::construct(guest::ptr<Prop>(old::allocate(sizeof(Prop))), geometry, &*sound, 0);
        NamedSound::destruct(&*sound);
    } while (xml->next("Prop"));
    return 1;
}
void finish_props() {
    zge::Link& waiting = old::waiting_props();
    while (waiting.next.get() != &waiting) {
        auto* const p = reinterpret_cast<Prop*>(waiting.next.get());
        resolve(p);
        if (has_sound(p->sound))
            if (const addr object = old::find_any_object(p->geometry_name)) Prop::start_at(p, object, p->geometry_name);
        delete_prop(p);
    }
    zge::Link& found = old::found_props();
    while (found.next.get() != &found) {
        auto* const p = reinterpret_cast<Prop*>(found.next.get());
        resolve(p);
        if (has_sound(p->sound)) {
            const auto* const end = reinterpret_cast<const zge::RingLink*>(&p->objects);
            for (const zge::RingLink* l = p->objects.next.get(); l != end; l = l->next.get()) Prop::start_at(p, l->value.value, 0);
        }
        delete_prop(p);
    }
    if (const addr scope = old::prop_scope()) port::virtual_call<void>(guest::ptr(scope), 0, 1);
    old::prop_scope() = 0;
    old::exchange_geometry_call(0);
    old::set_creation_call(0);
}
} // namespace xmn::world
