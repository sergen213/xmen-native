#include "world/sound_matrix.h"
#include "world/loaders.h"
#include "world/original.h"
#include "world/original_sound.h"
#include "world/sound_program.h"
#include "zge/memory.h"
#include "zge/text.h"
#include "zge/xml.h"
#include <algorithm>

namespace xmn::world {
namespace {
namespace old = original;
bool has_text(zge::XmlDocument* xml, const char* key, uint32_t* hash) {
    zge::TemporaryString text;
    xml->attribute(&*text, key);
    if (!text->length) return false;
    *hash = zge::name_hash(0, text->text.get());
    return true;
}
bool is_unknown(const NamedSound& s) { return s.kind() == NamedSound::Unknown; }
bool has_effect(const MatrixElement& e) { return e.kind == MatrixElement::WithEffect || e.kind == MatrixElement::Attack; }
addr new_data(uint32_t kind) {
    if (kind == MatrixElement::Sound) {
        const addr data = allocate_sound(sizeof(NamedSound));
        if (data) NamedSound::construct(guest::ptr<NamedSound>(data), 0);
        return data;
    }
    const bool attack = kind == MatrixElement::Attack;
    const addr data = allocate_sound((attack ? 3 : 1) * sizeof(SoundWithEffect));
    if (data) (attack ? SoundWithEffect::construct_attack : SoundWithEffect::construct)(guest::ptr<SoundWithEffect>(data));
    return data;
}
void release_data(addr data, uint32_t kind) {
    if (!data) return;
    for (int i = kind == MatrixElement::Attack ? 3 : 1; i--;) NamedSound::destruct(&guest::ptr<SoundWithEffect>(data)[i].sound);
    release_sound(guest::ptr(data));
}
}
// ---- elements
SoundWithEffect* SoundWithEffect::construct(SoundWithEffect* e) {
    NamedSound::construct(&e->sound, 0);
    e->effect = 0;
    return e;
}
SoundWithEffect* SoundWithEffect::assign(SoundWithEffect* e, const SoundWithEffect* from) {
    NamedSound::assign(&e->sound, &from->sound);
    e->effect = from->effect;
    return e;
}
SoundWithEffect* SoundWithEffect::construct_attack(SoundWithEffect* three) {
    for (int i = 0; i < 3; ++i) construct(three + i);
    return three;
}
SoundWithEffect* SoundWithEffect::assign_attack(SoundWithEffect* three, const SoundWithEffect* from) {
    for (int i = 0; i < 3; ++i) assign(three + i, from + i);
    return three;
}
void MatrixElement::release(MatrixElement* e) {
    if (e->kind >= Sound && e->kind <= Attack) release_data(e->data, e->kind);
    e->data = 0;
    e->kind = None;
}
MatrixElement* MatrixElement::set(MatrixElement* e, const MatrixElement* from) {
    const uint32_t mode = old::matrix_set_mode();
    const bool known = from->kind >= Sound && from->kind <= Attack;
    if (mode == FillGaps) {
        for (int i = 0; known && i < from->count(); ++i) {
            SoundWithEffect& to = e->effects()[i];
            const SoundWithEffect& other = from->effects()[i];
            if (is_unknown(to.sound)) NamedSound::assign(&to.sound, &other.sound);
            if (has_effect(*from) && !to.effect) to.effect = other.effect;
        }
        if (!e->key) e->key = from->key;
    } else if (mode == Move) {
        e->data = from->data;
        e->key = from->key;
        e->kind = e->data ? from->kind : uint8_t(None);
    } else if (mode == Copy) {
        release(e);
        if (known) {
            e->data = new_data(from->kind);
            if (from->kind == Sound) NamedSound::assign(&e->effects()->sound, &from->effects()->sound);
            else (from->kind == Attack ? SoundWithEffect::assign_attack : SoundWithEffect::assign)(e->effects(), from->effects());
        }
        if (e->data) e->key = from->key;
        e->kind = e->data ? from->kind : uint8_t(None);
    }
    return e;
}
uint8_t read_matrix_sound(NamedSound* to, zge::XmlDocument* xml, const char* key, const char*, const char*) {
    uint32_t name;
    if (!has_text(xml, key, &name)) return 0;
    NamedSound::set(to, name, 0, 1);
    return !is_unknown(*to);
}
uint8_t read_matrix_effect(uint32_t* effect, zge::XmlDocument* xml, const char* key, const char*, const char*) { return has_text(xml, key, effect); }
uint8_t MatrixElement::read(MatrixElement* e, uint32_t key, uint32_t kind, zge::XmlDocument* xml, const char* matrix, const char* file) {
    e->key = key;
    if (kind < Sound || kind > Attack) return 0;
    const addr data = e->data ? e->data : new_data(kind);
    auto* const to = guest::ptr<SoundWithEffect>(data);
    uint8_t any = 0;
    const auto sound = [&](const char* name, int i) { any |= read_matrix_sound(&to[i].sound, xml, name, matrix, file); };
    const auto effect = [&](const char* name, int i) { any |= read_matrix_effect(&to[i].effect, xml, name, matrix, file); };
    if (kind == Attack) {
        effect("vfxMissed", Missed);
        effect("vfxBlocked", Blocked);
        sound("soundMissed", Missed);
        effect("vfxHit", Hit);
        sound("soundBlocked", Blocked);
        sound("soundHit", Hit);
    } else {
        if (kind == WithEffect) effect("vfx", 0);
        sound("sound", 0);
    }
    any |= e->data != 0;
    if (any) {
        e->kind = uint8_t(kind);
        e->data = data;
    } else release_data(data, kind);
    return any;
}
void exchange_elements(MatrixElement* a, MatrixElement* b) {
    Local<MatrixElement> between;
    between->key = between->data = 0;
    between->kind = MatrixElement::None;
    MatrixElement::set(&*between, a);
    MatrixElement::set(a, b);
    MatrixElement::set(b, &*between);
    if (old::matrix_set_mode() != MatrixElement::Move) MatrixElement::release(&*between);
}
void sort_elements(MatrixElement* items, uint32_t first, uint32_t end) {
    while (end > first + 1) {
        const uint32_t pivot = items[first].key;
        uint32_t i = first + 1, j = end;
        while (i < j) {
            if (items[i].key <= pivot) ++i;
            else exchange_elements(&items[i], &items[--j]);
        }
        exchange_elements(&items[i - 1], &items[first]);
        sort_elements(items, first, i - 1);
        first = j;
    }
}

// ---- matrices
MatrixElement* find_sorted(MatrixElement* items, uint32_t count, const uint32_t* key) {
    for (uint32_t first = 0, last = count - 1; first <= last;) {   // no element: ends at the first look or reads what lies there
        const uint32_t middle = (first + last) >> 1;
        MatrixElement& e = items[middle];
        if (*key == e.key) return &e;
        if (*key > e.key) first = middle + 1;
        else if (middle) last = middle - 1;
        else break;
    }
    return nullptr;
}
addr SoundMatrix::find_element(const SoundMatrix* m, uint32_t key, uint32_t) {
    port::Temporary<uint32_t> wanted;
    *wanted = key;
    return guest::to_guest(find_sorted(m->items.get(), m->count, &*wanted)); // sic: the original looks for the same key once more instead of the other one
}
zge::Link* matrices_of_group(uint32_t group) {
    zge::HashTable& groups = old::matrix_groups();
    if (auto* const known = static_cast<MatrixGroup*>(zge::find(&groups, group))) return &known->matrices;
    auto* const g = static_cast<MatrixGroup*>(zge::operator_new(sizeof(MatrixGroup)));
    zge::create(g);
    g->key = old::matrix_group();                          // sic: not `group`; the caller has set both alike
    g->matrices = {to_ptr(&g->matrices), to_ptr(&g->matrices)};
    zge::insert(&groups, g);
    return &g->matrices;
}
SoundMatrix* find_matrix(uint32_t name, uint32_t group) {
    const zge::Link* const all = matrices_of_group(group);
    for (const zge::Link* l = all->next.get(); l != all; l = l->next.get())
        if (auto* const m = guest::ptr<SoundMatrix>(guest::to_guest(l) - offsetof(SoundMatrix, link)); m->name == name) return m;
    return nullptr;
}
uint8_t create_matrices() {
    constexpr uint32_t kGroups = 20;
    zge::create(&old::matrix_groups(), kGroups);
    auto* const s = guest::ptr<zge::XmlScope>(allocate_scope(sizeof(zge::XmlScope)));
    if (s) add_scope(s, zge::name_hash(0, "SoundMatrices"), old::kMatrixScopeTable);
    old::matrix_scope() = guest::to_guest(s);
    return 1;
}
void delete_matrix_loader() {
    if (const addr s = old::matrix_scope()) port::virtual_call<void>(guest::ptr(s), 0, 1);
    old::matrix_scope() = 0;
}
void forget_matrices() {
    zge::HashTable& groups = old::matrix_groups();
    for (zge::HashEntry* e = zge::first(&groups); e;) {
        zge::Link& all = static_cast<MatrixGroup*>(e)->matrices;
        while (all.next.get() != &all) {
            zge::Link* const l = all.next.get();
            l->next->previous = l->previous;
            l->previous->next = l->next;
            *l = {};
            old::release_memory(guest::ptr(guest::to_guest(l) - offsetof(SoundMatrix, link)));
        }
        zge::HashEntry* const following = zge::following(&groups, e);
        zge::operator_delete(e);
        e = following;
    }
    zge::destroy(&groups);
}

// ---- file
namespace {
constexpr uint32_t kRoom = 64;                             // elements of a matrix; nobody counts
uint32_t kind_of_element(uint32_t name, uint32_t otherwise) {
    if (name == zge::name_hash(0, "SoundElement")) return MatrixElement::Sound;
    if (name == zge::name_hash(0, "ATTACK")) return MatrixElement::Attack;
    if (name == zge::name_hash(0, "Element") || name == zge::name_hash(0, "SoundVFX")) return MatrixElement::WithEffect;
    return otherwise;
}
uint32_t read_elements(MatrixElement* items, uint32_t count, zge::XmlDocument* xml, const char* matrix, const char* file) {
    const MatrixElement* standard = nullptr;
    do {
        const uint32_t name = xml->hashed_name();
        uint32_t key;
        if (!has_text(xml, "key", &key)) continue;
        const uint32_t i = uint32_t(std::find_if(items, items + count, [key](const MatrixElement& e) { return e.key == key; }) - items);
        MatrixElement& e = items[i];
        const bool is_new = i == count;
        const uint32_t kind = kind_of_element(name, i);    // sic: another name counts as the kind with the number of its place
        if (!is_new && kind != e.kind) continue;
        if (!MatrixElement::read(&e, key, kind, xml, matrix, file)) continue;
        if (standard) {
            old::matrix_set_mode() = MatrixElement::FillGaps;
            MatrixElement::set(&e, standard);
            old::matrix_set_mode() = MatrixElement::Copy;
        } else if (e.key == zge::name_hash(0, "Default")) standard = &e;
        count += is_new;
    } while (xml->next(nullptr));
    return count;
}
void keep_matrix(uint32_t name, MatrixElement* items, uint32_t count) {
    old::matrix_set_mode() = MatrixElement::Move;
    sort_elements(items, 0, count);
    old::matrix_set_mode() = MatrixElement::Copy;
    constexpr uint32_t kTag = 0x306;
    if (const addr block = old::allocate_named(uint32_t(sizeof(SoundMatrix) + count * sizeof(MatrixElement)), kTag, guest::ptr<const char>(old::kMatrixLabel))) {
        auto* const m = guest::ptr<SoundMatrix>(block);
        auto* const kept = reinterpret_cast<MatrixElement*>(m + 1);
        for (uint32_t i = 0; i < count; ++i) {
            kept[i].key = kept[i].data = 0;
            kept[i].kind = MatrixElement::None;
            MatrixElement::set(&kept[i], &items[i]);
        }
        m->name = name;
        m->items = to_ptr(kept);
        m->count = count;
        zge::Link& all = *matrices_of_group(old::matrix_group());
        m->link = {to_ptr(&all), all.previous};
        all.previous->next = to_ptr(&m->link);
        all.previous = to_ptr(&m->link);
    }
    while (count) MatrixElement::release(&items[--count]);
}
}
uint8_t MatrixScope::read(MatrixScope*, zge::XmlDocument* xml, const char* file, void*) {
    struct Elements { MatrixElement items[kRoom]; };
    Local<Elements> room;
    MatrixElement* const items = room->items;
    for (MatrixElement& e : room->items) e.key = e.data = 0, e.kind = MatrixElement::None;
    if (!has_text(xml, "name", &old::matrix_group())) old::matrix_group() = zge::name_hash(0, "global");
    if (xml->into()) {
        do {
            if (xml->hashed_name() != zge::name_hash(0, "Matrix")) continue;
            zge::TemporaryString matrix;
            xml->attribute(&*matrix, "name");
            const uint32_t name = zge::name_hash(0, matrix->text.get());
            uint32_t count = 0, parent;
            if (has_text(xml, "inherit", &parent))
                if (const SoundMatrix* const from = find_matrix(parent, old::matrix_group()))
                    for (; count < from->count; ++count) MatrixElement::set(&items[count], &from->items.get()[count]);
            if (find_matrix(name, old::matrix_group())) continue; // the first one counts
            if (xml->into()) {
                count = read_elements(items, count, xml, matrix->text.get(), file);
                xml->out_of();
            }
            if (count) keep_matrix(name, items, count);
        } while (xml->next("Matrix"));
        xml->out_of();
    }
    if (old::matrix_set_mode() != MatrixElement::Move) for (uint32_t i = kRoom; i--;) MatrixElement::release(&items[i]);
    return 1;
}
} // namespace xmn::world
