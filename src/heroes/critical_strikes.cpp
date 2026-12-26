#include "heroes/critical_strikes.h"
#include "heroes/original.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/xml.h"

namespace xmn::heroes {
using namespace original;
namespace {
constexpr int32_t kL1 = 4;                         // from here on two characters
class Attribute {
    const zge::TemporaryString text_;
public:
    Attribute(const zge::XmlDocument& xml, const char* name) { xml.attribute(&*text_, name); }
    const char* text() const { return text_->text.get(); }
    float number() const {
        const port::Temporary<float> value;
        if (text_->length) zge::original::c_sscanf(text(), guest::ptr<const char>(zge::original::kFloatFormat), &*value);
        return *value;
    }
};
template <class T> void append(PhysicsArray<Ptr<T>>* to, T* what) {
    if (uint32_t(to->count) == to->most()) grow_array(to, sizeof(Ptr<T>));
    to->data.get()[to->count++] = keep(what);
}
template <class T> T* object_with(port::addr table) { // with an empty array behind the other fields
    auto* const made = static_cast<T*>(zge::operator_new(sizeof(T)));
    if (made) made->table = table;
    return made;
}
template <class F> void for_elements(zge::XmlDocument* xml, uint32_t name, F&& f) { // elements of this name within the current one
    if (!xml->into()) return;
    do if (xml->hashed_name() == name) f();
    while (xml->next(nullptr));
    xml->out_of();
}
}

int32_t button_number(const char* text) {
    constexpr const char* kShoulders[] = {"L1", "L2", "R1", "R2"};
    switch (*text) {
    case 'X': return 0;
    case 'Y': return 1;
    case 'A': return 2;
    case 'B': return 3;
    }
    for (int32_t i = 0; i < 4; ++i)
        if (!std::strncmp(text, kShoulders[i], 2)) return kL1 + i;
    return 0;
}
CriticalButtons* CriticalButtons::create(const char* text_, float time_, float seconds_) {
    time = time_;
    seconds = seconds_;
    std::strncpy(text, text_, 7);                 // the eighth stays as it is
    text[6] = 0;
    count = 0;
    for (const char* c = text; *c; ++c) {
        const int32_t button = button_number(c);
        buttons[count++] = uint32_t(button);
        if (button >= kL1) ++c;
    }
    return this;
}
void CriticalSection::destroy() {
    table = kCriticalSectionTable;
    for (int32_t i = steps.count; i--;) zge::operator_delete(steps.data.get()[i].get());
    free_array(steps);
}
void CriticalSet::destroy() {
    table = kCriticalSetTable;
    for (int32_t i = sections.count; i--;)
        if (CriticalSection* const s = sections.data.get()[i].get()) port::virtual_call<void>(s, 0, 1u);
    free_array(sections);
}
void CriticalTimes::destroy() {
    table = kCriticalTimesTable;
    for (int32_t i = sets.count; i--;)
        if (CriticalSet* const s = sets.data.get()[i].get()) port::virtual_call<void>(s, 0, 1u);
    free_array(sets);
}
namespace {
template <class T> T* released(T* object, uint8_t frees) {
    object->destroy();
    if (frees & 1) zge::operator_delete(object);
    return object;
}
}
CriticalSection* CriticalSection::release(uint8_t frees) { return released(this, frees); }
CriticalSet* CriticalSet::release(uint8_t frees) { return released(this, frees); }
CriticalTimes* CriticalTimes::release(uint8_t frees) { return released(this, frees); }

CriticalTimes* CriticalTimes::load(const char* file) {
    table = kCriticalTimesTable;
    sets = {{}, 0, decltype(sets)::kBorrowed};
    const port::Temporary<zge::XmlDocument> document;
    zge::XmlDocument* const xml = &*document;
    xml->create();
    xml->load(file);
    xml->next("CriticalStrikeTimings");
    for_elements(xml, "CriticalStrikeSet"_id, [&] {
        const Attribute boss(*xml, "boss");
        CriticalSet* const set = object_with<CriticalSet>(kCriticalSetTable);
        set->sections = {{}, 0, decltype(set->sections)::kBorrowed};
        set->name = zge::name_hash(0, boss.text());
        append(&sets, set);
        for_elements(xml, "Section"_id, [&] {
            const float damage = Attribute(*xml, "damage").number();
            CriticalSection* const section = object_with<CriticalSection>(kCriticalSectionTable);
            section->steps = {{}, 0, decltype(section->steps)::kBorrowed};
            section->damage = damage;
            append(&set->sections, section);
            for_elements(xml, "Button"_id, [&] {
                const Attribute type(*xml, "type"), time(*xml, "time"), duration(*xml, "duration");
                const float from = time.number(), seconds = duration.number();
                append(&section->steps, static_cast<CriticalButtons*>(zge::operator_new(sizeof(CriticalButtons)))->create(type.text(), from, seconds));
            });
        });
    });
    xml->destroy();
    return this;
}
} // namespace xmn::heroes
