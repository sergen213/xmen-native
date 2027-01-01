// The walk over the declarations: values, class tables and tables of names and functions. Type information is not written
// (image/classes.h).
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
} // namespace

void write_declared(Writer& w) {
    for (const Declared* d = Declared::first; d; d = d->next) d->write(*d, w);
}

void Table::put(const Declared& d, Writer& w) {
    const auto& t = static_cast<const Table&>(d);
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
