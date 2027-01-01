// The walk over the declarations, and class tables with the type information of Visual C++ that our dynamic_cast reads
// (zge/runtime_types.cpp): a locator in front of the table, the list of all bases, and for each its type and place.
#include "image/start.h"
#include "core/log.h"
#include <deque>
#include <format>
#include <string>

namespace xmn::image {
namespace {
void not_there(guest::Call& c) {
    log::error(log::Cat::Compat, "the game called {}, which is not there (XMN_IMAGE=own), from {}", c.name, guest::describe(c.r.eip));
    guest::request_exit(4);
    guest::exit_thread(4);
}
// Every base of a type in the order of the list of bases, each followed by its own.
struct Listed { const Type* type; int32_t offset; uint32_t inside; };
uint32_t list(const Type& t, int32_t offset, std::vector<Listed>& out, bool& several) {
    const size_t at = out.size();
    out.push_back({&t, offset, 0});
    several |= t.bases.size() > 1;
    uint32_t inside = 0;
    for (const Base& b : t.bases) inside += 1 + list(*b.type, offset + b.offset, out, several);
    out[at].inside = inside;
    return inside;
}
} // namespace

void write_declared(Writer& w) {
    for (const Declared* d = Declared::first; d; d = d->next) d->write(*d, w);
}

addr Writer::type_of(const Type& t) {
    addr& at = types_[&t];
    if (at) return at;
    const auto size = uint32_t(std::strlen(t.name) + 1);
    at = t.at ? t.at : guest::alloc(8 + size);
    // Two words in front of the name: the table of type_info, which nothing calls, and the name as it is shown, made on first use.
    if (t.at) {
        differs(at, 4, "the table of type_info: no code of it is there");
        put(at + 8, t.name, size);
        std::memset(area(at, 8), 0, 8);
    } else std::memcpy(guest::ptr(at + 8), t.name, size);
    return at;
}
addr Writer::locator_of(const Type& t, uint32_t offset) {
    std::vector<Listed> bases;
    bool several = false;
    list(t, 0, bases, several);
    const auto count = uint32_t(bases.size());
    const addr all = guest::alloc(count * 4), hierarchy = guest::alloc(16), locator = guest::alloc(20);
    for (uint32_t i = 0; i < count; ++i) {
        const addr base = guest::alloc(24);
        // type, bases inside, offset in the object, no table of virtual bases, offset in that table, flags
        guest::ref<std::array<uint32_t, 6>>(base) = {type_of(*bases[i].type), bases[i].inside, uint32_t(bases[i].offset), ~0u, 0, 0};
        guest::ref<uint32_t>(all + 4 * i) = base;
    }
    guest::ref<std::array<uint32_t, 4>>(hierarchy) = {0, several ? 1u : 0u, count, all};
    guest::ref<std::array<uint32_t, 5>>(locator) = {0, offset, 0, type_of(t), hierarchy};
    return locator;
}

void Table::put(const Declared& d, Writer& w) {
    const auto& t = static_cast<const Table&>(d);
    if (t.type) {
        const addr locator = w.locator_of(*t.type, t.offset);
        w.put(t.at - 4, &locator, 4);
        w.tables_.push_back({t.at, locator});
    }
    for (uint32_t i = 0; i < t.functions.size(); ++i) {
        const Method& m = t.functions[i];
        const addr at = t.at + 4 * i, function = w.function(m, t.at, i);
        w.put(at, &function, 4);
        w.entries_.push_back({at, m.key, m.name});
    }
}
addr Writer::function(const Method& m, addr table, uint32_t index) {
    if (const std::vector<addr> found = bound_.at(m.key, m.name); !found.empty()) return found.front();
    if (m.key != pure.key && m.key != none.key)
        log::error(log::Cat::Compat, "image: entry {} of the table at {:#x} is a function that nothing binds", index, table);
    static std::deque<std::string> names;
    return guest::make_thunk(names.emplace_back(std::format("{} {} of the table at {:#x}", m.key == pure.key ? "the pure virtual function" : "function", index, table)).c_str(), &not_there, 0);
}
void Library::put(const Declared& d, Writer& w) {
    const auto& l = static_cast<const Library&>(d);
    addr at = l.at;
    for (uint32_t i = 0; i < l.rows.size(); ++i, at += 8) {
        const Row& row = l.rows[i];
        const std::array<addr, 2> pair{row.text, w.function(row.function, l.at, i)};
        w.put(row.text, row.name, uint32_t(std::strlen(row.name) + 1));
        w.put(at, pair.data(), 8);
        w.entries_.push_back({at + 4, row.function.key, row.function.name});
    }
    w.put(at, std::array<addr, 2>{}.data(), 8);
}
} // namespace xmn::image
