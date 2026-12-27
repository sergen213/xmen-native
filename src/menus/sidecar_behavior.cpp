#include "menus/sidecar_behavior.h"
#include "menus/original_sidecar.h"
#include "zge/memory.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace xmn::menus::sidecar {
namespace {
float half_below(x87 size) { return -float(std::floor(double(size * 0.5f))); }
void measure_centred(Area* to, x87 width, x87 height) {
    to->left = half_below(width);
    to->top = half_below(height);
    to->right = float(width + to->left);
    to->bottom = float(height + to->top);
}
}
void Part::draw_children() {
    for (uint32_t i = 0, n = count(); i < n; ++i) port::virtual_call<void>(child(i), DrawIt);
}

bool Canvas::hear(Part* p, Event* e) {
    switch (e->code) {
    case Event::Draw: {
        RenderContext& c = *p->resources()->context();
        c.push_matrix();
        c.move(style->width * -0.5f, style->height * -0.5f, 0);
        if (style->fill.alpha > 0) {
            c.push_tint();
            c.multiply_tint(style->fill);
            c.fill(0, 0, style->width, style->height);
            c.pop_tint();
        }
        if (style->cuts) c.push_area(style->width, style->height);
        p->draw_children();
        if (style->cuts) c.pop_area();
        c.pop_matrix();
        return true;
    }
    case Event::Measure: {
        const x87 left = x87(style->width) * -0.5f, top = x87(style->height) * -0.5f;
        e->bounds = {float(left), float(top), float(left + style->width), float(top + style->height)};
        return true;
    }
    case Event::SetSize:
        style->width = e->place.x;
        style->height = e->place.y;
        return true;
    default: return false;
    }
}
bool Transform::hear(Part* p, Event* e) {
    constexpr float kFar = 99999;
    switch (e->code) {
    case Event::Draw: {
        RenderContext& c = *p->resources()->context();
        c.push_matrix();
        c.push_tint();
        c.move(style->x, style->y, 0);
        c.scale(style->across, style->down, 1);
        c.multiply_tint(style->tint);
        p->draw_children();
        c.pop_tint();
        c.pop_matrix();
        return true;
    }
    case Event::SetPlace:
        style->x = e->place.x;
        style->y = e->place.y;
        return true;
    case Event::GetPlace: e->place = {style->x, style->y}; return true;
    case Event::Measure: {
        Area& all = e->bounds;
        all = {kFar, kFar, -kFar, -kFar};
        // A part that does not answer leaves what the one before it has said; for the first one that is stack in the original.
        const port::Temporary<Event> of_child;
        for (uint32_t i = 0, n = p->count(); i < n; ++i) {
            of_child->code = Event::Measure;
            of_child->bytes = sizeof(Event);
            port::virtual_call<void>(p->child(i), Part::Tell, &*of_child);
            const Area& a = of_child->bounds;
            all = {std::min(all.left, a.left), std::min(all.top, a.top), std::max(all.right, a.right), std::max(all.bottom, a.bottom)};
        }
        all = {style->x + all.left, style->y + all.top, style->x + all.right, style->y + all.bottom};
        return true;
    }
    default: return false;
    }
}
bool Image::hear(Part* p, Event* e) {
    if (e->code != Event::Draw && e->code != Event::Measure) return false;
    Resource* const picture = p->resources()->resource(style->picture);
    if (e->code == Event::Draw) p->resources()->context()->draw(picture);
    else {
        const auto& d = *picture->call<const PictureData*>(Resource::Data);
        measure_centred(&e->bounds, d.number(PictureData::Width), d.number(PictureData::Height));
    }
    picture->call<void>(Resource::RemoveUser);
    return e->code == Event::Measure;
}
bool Scene::hear(Part*, Event* e) {
    if (e->code == Event::Measure) measure_centred(&e->bounds, style->width, style->height);
    else if (e->code == Event::SetSize) {
        style->width = e->place.x;
        style->height = e->place.y;
    } else return e->code == Event::Draw;
    return true;
}
bool Model::hear(Part*, Event* e) {
    if (e->code == Event::GetPlace) e->place = {0, 0};
    else if (e->code == Event::Measure) e->bounds = {0, 0, 0, 0};
    else return e->code == Event::SetPlace;
    return true;
}
bool FullFilm::hear(Part*, Event* e) { return e->code == Event::StartFilm || e->code == Event::StopFilm; }
bool WindowFilm::hear(Part*, Event* e) { return e->code == Event::StartFilm || e->code == Event::StopFilm || e->code == Event::Measure; }
bool Mesh::hear(Part*, Event* e) { return e->code == Event::Measure; }

// ---- texts ---------------------------------------------------------------------------------------------------------------------------------
Text* Text::construct(const TextStyle* s) {
    const auto alignment = [](int32_t v) { return v == TextLayout::Middle || v == TextLayout::End ? v : TextLayout::Start; };
    table = original::kText.table;
    own = {};
    of_table = {};
    layout.construct();
    style = zge::ptr_to(s);
    number = s->text;
    const bool wraps = s->width > 0;
    layout.set_format(alignment(s->across), alignment(s->down), wraps, wraps ? int32_t(std::floor(double(s->width))) : 0, 1);
    port::garbage(reinterpret_cast<const char*>(&layout.wraps) + 1, 3); // 0x6133a7 copies a whole register for this byte
    return this;
}
void Text::destruct() {
    table = original::kText.table;
    if (own) release(own.get(), original::kOwnTextAtEnd);
    layout.destruct();
    table = original::kNoBehaviorTable;
}
void Text::set_font(Part* p) {
    Resource* const font = p->resources()->resource(style->font);
    layout.set_font(guest::to_guest(font));
    font->call<void>(Resource::RemoveUser);
}
void Text::prepare(Part* p) {
    if (of_table || own) return;
    const uint32_t* const data = p->resources()->text(number); // places of the length and of the text, from the end of this table
    const auto* const at = reinterpret_cast<const char*>(data + 2);
    of_table = zge::ptr_to(reinterpret_cast<const char16_t*>(at + data[1]));
    if (of_table.get()[*reinterpret_cast<const uint32_t*>(at + data[0])]) return layout.clear_lines(); // not ended by a 0
    set_font(p);
    layout.set_text(of_table.get());
}
void Text::text(Part* p, Ptr<const char16_t>* to, int32_t* length) {
    prepare(p);
    *to = own ? Ptr<const char16_t>{own.value} : of_table;
    *length = 0;
    while (to->get()[*length]) ++*length;
}
void Text::draw(Part* p, float x, float y) {
    prepare(p);
    if (!layout.has_font()) return;
    auto* const font = guest::ptr<Resource>(layout.font);
    font->call<void>(Resource::AddUser);
    int32_t page = -1;
    Resource* picture = nullptr;
    for (const Line* l = layout.lines.first.get(); l; l = l->next.get())
        for (const PlacedGlyph* g = l->glyphs.first.get(); g; g = g->next.get()) {
            if (!g->glyph) continue;
            const Glyph& f = *g->glyph;
            RenderContext& c = *p->resources()->context();
            if (page != f.page) {
                if (picture) picture->call<void>(Resource::RemoveUser);
                picture = font->call<Resource*>(Resource::Part, uint32_t(f.page));
                page = f.page;
                c.use(picture);
            }
            const float left = float(x87(g->x) - int32_t(f.origin) + int32_t(f.left) + x), top = float(x87(int32_t(f.top) - f.origin_down + l->y) + y);
            const float u = f.left, v = f.top;
            c.draw_part({left, top, float(x87(int32_t(f.width)) + left), float(x87(int32_t(f.height)) + top)}, {u, v, float(x87(int32_t(f.width)) + u), float(x87(int32_t(f.height)) + v)}, false);
        }
    if (picture) picture->call<void>(Resource::RemoveUser);
    font->call<void>(Resource::RemoveUser);
}
bool Text::hear(Part* p, Event* e) {
    const auto drop_own = [&](const Place& from) {
        if (own) release(own.get(), from);
        own = {};
    };
    switch (e->code) {
    case Event::Draw: {
        RenderContext& c = *p->resources()->context();
        if (style->shadow.alpha > 0) {
            c.push_tint();
            c.multiply_tint(style->shadow);
            draw(p, style->shadow_x, style->shadow_y);
            c.pop_tint();
        }
        draw(p, 0, 0);
        return false;
    }
    case Event::SetTextNumber: {
        constexpr uint32_t kFirstHeading = 0x57, kPages = 3; // the headings of the pages for keys change with the page
        drop_own(original::kOwnTextForNumber);
        of_table = {};
        number = e->text_number;
        if (uint32_t& page = original::key_page_is_open()) {
            if (number - kFirstHeading < kPages) page = number - kFirstHeading + 1;
            original::show_page_of_keys(original::kKeyPages);
        }
        prepare(p);
        return true;
    }
    case Event::SetText: {
        of_table = {};
        drop_own(original::kOwnTextForText);
        const uint32_t bytes = uint32_t(e->text.length) * 2 + 2;
        own = {guest::to_guest(take(bytes, original::kOwnText))};
        zge::copy_bytes(own.get(), e->text.text.get(), bytes);
        set_font(p);
        layout.set_text(own.get());
        return true;
    }
    case Event::GetText: {
        Ptr<const char16_t> from;
        int32_t length;
        text(p, &from, &length);
        if (!from) {
            e->text.length = 0;
            return true;
        }
        e->text.length = e->text.length > length ? length : e->text.length - 1;
        zge::copy_bytes(e->text.text.get(), from.get(), uint32_t(e->text.length) * 2 + 2);
        return true;
    }
    case Event::Measure: {
        int32_t left, right, top, bottom;
        layout.edges(&left, &right);
        layout.rows(&top, &bottom);
        e->bounds = {float(left), float(top), float(right), float(bottom)};
        return true;
    }
    default: return false;
    }
}

// ---- factories -------------------------------------------------------------------------------------------------------------------------------
void Guid::read(const char* text) {
    std::fill(std::begin(bytes), std::end(bytes), uint8_t(0));
    uint32_t digits = 0;                                    // two in each byte, the last byte first
    for (; *text; ++text) {
        const char c = *text;
        if (c == '{' || c == '}' || c == '-') continue;
        const int value = c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (value >= 0) bytes[15 - digits / 2] |= uint8_t(value << (digits & 1 ? 0 : 4));
        ++digits;
    }
}
void register_behaviors() {
    uint32_t line = original::kFirstFactoryLine;
    for (const auto& [name, table] : original::kBehaviors) {
        const port::Temporary<Guid> guid;
        guid->read(name);
        auto* const f = static_cast<Factory*>(take(sizeof(Factory), {original::kContextSource, line++}));
        *f = {table, 0};
        port::virtual_call<void>(f, Factory::AddUser);
        port::virtual_call<void>(original::service(original::kViewService), original::RegisterFactory, &*guid, f);
        port::virtual_call<void>(f, Factory::RemoveUser);
    }
}
} // namespace xmn::menus::sidecar
