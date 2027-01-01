#include "image/classes.h"
#include "image/start.h"
#include "core/log.h"
#include <atomic>
#include <cstring>
#include <format>
#include <map>
#include <mutex>
#include <string>
#include <unordered_map>

namespace xmn::image {
namespace {
using guest::ref;

std::atomic<Classes> mode{Classes::Program};

uint32_t list(const Type& t, int32_t offset, std::vector<Part>& out) {
    const size_t at = out.size();
    out.push_back({t.name, offset, 0});
    uint32_t inside = 0;
    for (const Base& b : t.bases) inside += 1 + list(*b.type, offset + b.offset, out);
    out[at].inside = inside;
    return inside;
}
const std::unordered_map<addr, Class>& declared_classes() {
    static const auto all = [] {
        std::unordered_map<addr, Class> out;
        for (const Table* t = Table::first_table; t; t = t->next_table)
            if (t->type) {
                Class& c = out[t->at];
                c.table = t;
                c.parts.clear();
                list(*t->type, 0, c.parts);
            }
        return out;
    }();
    return all;
}
const char* named(addr type) {
    static const auto all = [] {
        std::unordered_map<addr, const char*> out;
        for (const Type* t = Type::first_named; t; t = t->next_named) out.emplace(t->at, t->name);
        return out;
    }();
    const auto it = all.find(type);
    return it == all.end() ? nullptr : it->second;
}
// __RTDynamicCast over the list of bases: with the subobject that the pointer points to, the base of the wanted type that holds it,
// else the first base of the wanted type.
void* walk(const Class& c, void* object, const char* from, const char* to) {
    const addr at = guest::to_guest(object), complete = at - c.table->offset;
    const int32_t from_offset = int32_t(at - complete);
    const Part* first = nullptr;
    for (size_t i = 0; i < c.parts.size(); ++i) {
        const Part& wanted = c.parts[i];
        if (std::strcmp(wanted.name, to) != 0) continue;
        if (!first) first = &wanted;
        for (size_t j = i; j <= i + wanted.inside; ++j)
            if (c.parts[j].offset == from_offset && !std::strcmp(c.parts[j].name, from)) return guest::ptr(complete + uint32_t(wanted.offset));
    }
    return first ? guest::ptr(complete + uint32_t(first->offset)) : nullptr;
}

struct Tally {
    std::mutex lock;
    uint64_t compared = 0, differing = 0;
    std::map<std::string, uint64_t> undeclared;     // what is missing -> casts
};
Tally& tally() {
    static Tally t;
    return t;
}
// The class of the object and the types as the loaded program names them.
const char* program_name(addr type) { return guest::ptr<const char>(type + 8); }
const char* program_class(void* object) {
    const addr locator = ref<addr>(ref<addr>(guest::to_guest(object)) - 4);
    return program_name(ref<addr>(locator + 12));
}
} // namespace

void use_classes(Classes c) { mode = c; }
Classes classes() { return mode.load(std::memory_order_relaxed); }

const Class* class_of(addr table) {
    const auto& all = declared_classes();
    const auto it = all.find(table);
    return it == all.end() ? nullptr : &it->second;
}

std::string_view plain_name(const char* decorated) {
    std::string_view s = decorated;
    if (s.starts_with(".?AV")) s.remove_prefix(4);
    if (s.ends_with("@@")) s.remove_suffix(2);
    return s;
}

void* cast(void* object, addr from, addr to) {
    const addr table = ref<addr>(guest::to_guest(object));
    const Class* const c = class_of(table);
    const char* const source = named(from);
    const char* const target = named(to);
    if (c && source && target) return walk(*c, object, source, target);
    log::error(log::Cat::Compat, "image: a cast of an object with the table at {:#x} ({}) from the type at {:#x} ({}) to the type at {:#x} ({}): not declared",
               table, c ? c->parts.front().name : "not declared", from, source ? source : "not declared", to, target ? target : "not declared");
    guest::request_exit(4);
    guest::exit_thread(4);
}

void compare_cast(void* object, addr from, addr to, void* answer) {
    const addr table = ref<addr>(guest::to_guest(object));
    const Class* const c = class_of(table);
    const char* const source = named(from);
    const char* const target = named(to);
    Tally& t = tally();
    const std::lock_guard guard(t.lock);
    if (!c || !source || !target) {
        if (!c) ++t.undeclared["class " + std::string(program_class(object)) + ", table " + std::format("{:#x}", table)];
        if (!source) ++t.undeclared["type " + std::string(program_name(from)) + " at " + std::format("{:#x}", from)];
        if (!target) ++t.undeclared["type " + std::string(program_name(to)) + " at " + std::format("{:#x}", to)];
        return;
    }
    ++t.compared;
    if (void* const ours = walk(*c, object, source, target); ours != answer && ++t.differing <= 20)
        log::error(log::Cat::Compat, "image: a cast of {} from {} to {} gives {} by the declarations and {} by the program", c->parts.front().name, source, target,
                   ours ? int64_t(guest::to_guest(ours)) - guest::to_guest(object) : int64_t(-1),
                   answer ? int64_t(guest::to_guest(answer)) - guest::to_guest(object) : int64_t(-1));
}

void report_casts() {
    if (classes() != Classes::Compare) return;
    Tally& t = tally();
    const std::lock_guard guard(t.lock);
    log::info(log::Cat::App, "image casts: {} compared with the program, {} differ; {} missing declarations", t.compared, t.differing, t.undeclared.size());
    for (const auto& [what, count] : t.undeclared) log::info(log::Cat::App, "image casts: not declared: {} ({} casts)", what, count);
}
} // namespace xmn::image
