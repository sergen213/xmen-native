#include "app/start_image.h"
#include "core/log.h"
#include "image/classes.h"
#include "image/start.h"
#include <cstdlib>
#include <string_view>
#include <sys/mman.h>
#include <algorithm>
#include <vector>

// Tables that are computed; the other start values are declared beside their use.
namespace xmn::heroes { void start_tables(image::Writer&); }
namespace xmn::menus {
void start_tables(image::Writer&);
void start_key_font(image::Writer&, const std::filesystem::path& game);
} // namespace xmn::menus

namespace xmn::app {
namespace {
using guest::addr;
using guest::ref;
constexpr addr kCodeFrom = 0x401000, kCodeTo = 0x7aa000;    // the program's code, and the video decoder's sections

image::Bound bound_functions(std::span<const std::span<const port::Binding>> tables) {
    image::Bound out;
    for (const auto table : tables)
        for (const port::Binding& b : table)
            if (b.module) {
                if (b.function) out.keys.emplace(b.function, b.at);
                out.names.emplace(b.name, b.at);
            }
    return out;
}
void write_all(image::Writer& w, const std::filesystem::path& game) {
    image::write_declared(w);
    heroes::start_tables(w);
    menus::start_tables(w);
    menus::start_key_font(w, game);
}

// The class of a declared table against the type information that the program has in front of it: the class, its subobject and
// the list of its bases. A class may state no bases if none of them is a type that a cast names.
bool same_class(const image::Class& ours) {
    const auto name = [](addr type) { return std::string_view(guest::ptr<const char>(type + 8)); };
    const addr locator = ref<addr>(ours.table->at - 4);
    using Locator = std::array<uint32_t, 5>;            // signature, offset, construction offset, type, hierarchy
    using Hierarchy = std::array<uint32_t, 4>;          // signature, flags, count, list
    using Base = std::array<uint32_t, 6>;               // type, bases inside, three offsets, flags
    if (locator < 0x7aa000 || locator >= 0x81e200) return false;
    const Locator l = ref<Locator>(locator);
    if (l[1] != ours.table->offset || l[2] != 0 || name(l[3]) != ours.parts.front().name) return false;
    const Hierarchy h = ref<Hierarchy>(l[4]);
    if (ours.parts.size() == 1) {
        for (uint32_t n = 1; n < h[2]; ++n) {
            const std::string_view base = name(ref<Base>(ref<addr>(h[3] + 4 * n))[0]);
            for (const image::Type* t = image::Type::first_named; t; t = t->next_named)
                if (base == t->name) return false;
        }
        return true;
    }
    if (h[2] != ours.parts.size()) return false;
    for (uint32_t n = 0; n < h[2]; ++n) {
        const Base b = ref<Base>(ref<addr>(h[3] + 4 * n));
        const image::Part& part = ours.parts[n];
        if (name(b[0]) != part.name || b[1] != part.inside || int32_t(b[2]) != part.offset || int32_t(b[3]) >= 0 || b[5]) return false;
    }
    return true;
}
} // namespace

ImageSource image_source() {
    const char* const wish = std::getenv("XMN_IMAGE");
    const std::string_view s = wish ? wish : "";
    return s == "own" ? ImageSource::Own : s == "compare" ? ImageSource::Compare : ImageSource::Program;
}

std::optional<guest::Module> make_own_image(const std::filesystem::path& game, std::span<const std::span<const port::Binding>> tables, std::string& error) {
    const auto module = guest::reserve_module(game / "Xmen.exe", image::kBase, image::kSize, error);
    if (!module) return std::nullopt;
    image::use_classes(image::Classes::Own);
    // Where code stood and nothing replaces it, the processor stops (hlt) and the report names the address.
    std::memset(guest::ptr(kCodeFrom), 0xf4, kCodeTo - kCodeFrom);
    const image::Bound bound = bound_functions(tables);
    image::Writer w(guest::ptr<uint8_t>(image::kBase), bound);
    write_all(w, game);
    log::warn(log::Cat::App, "own image, NOT FINISHED: {} values written, nothing read from the program; what is not converted starts as zero", w.ranges().size());
    return module;
}

void compare_own_image(const std::filesystem::path& game, std::span<const std::span<const port::Binding>> tables) {
    auto* const own = static_cast<uint8_t*>(mmap(nullptr, image::kSize, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
    if (own == MAP_FAILED) return log::error(log::Cat::App, "XMN_IMAGE=compare: no memory");
    const image::Bound bound = bound_functions(tables);
    image::Writer w(own, bound);
    write_all(w, game);
    const uint8_t* const theirs = guest::ptr<uint8_t>(image::kBase);
    std::vector<uint8_t> meant(image::kSize);              // 1: differs with a reason, 2: compared by meaning below
    const auto mark = [&](addr at, uint32_t size, uint8_t how) { std::fill_n(meant.begin() + (at - image::kBase), size, how); };
    for (const image::Difference& d : w.differences()) mark(d.at, d.size, 1);
    uint32_t differ = 0, explained = 0, missing = 0, classes = 0;
    image::use_classes(image::Classes::Compare);
    for (const image::Table* t = image::Table::first_table; t; t = t->next_table)
        if (const image::Class* const c = image::class_of(t->at)) {
            ++classes;
            if (same_class(*c)) continue;
            log::error(log::Cat::App, "image: the class of the table at {:#x} ({}) differs from the program's", t->at, c->parts.front().name);
            ++differ;
        }
    for (const image::Type* t = image::Type::first_named; t; t = t->next_named)
        if (std::string_view(guest::ptr<const char>(t->at + 8)) != t->name) {
            log::error(log::Cat::App, "image: the type at {:#x} is not {}", t->at, t->name);
            ++differ;
        }
    for (const image::Entry& e : w.entries()) {
        mark(e.at, 4, 2);
        const addr program = ref<addr>(e.at);
        if (e.key == image::pure.key || e.key == image::none.key) { ++missing; continue; }
        const std::vector<addr> ours = bound.at(e.key, e.name);
        if (std::find(ours.begin(), ours.end(), program) == ours.end()) {
            log::error(log::Cat::App, "image: the table entry at {:#x} is not the program's function {:#x}", e.at, program);
            ++differ;
        }
    }
    uint32_t bytes = 0;
    for (const image::Range& r : w.ranges()) {
        bytes += r.size;
        uint32_t wrong = 0, first = 0;
        for (uint32_t i = r.at - image::kBase; i < r.at - image::kBase + r.size; ++i) {
            if (meant[i] == 2 || own[i] == theirs[i]) continue;
            if (meant[i]) { ++explained; continue; }
            if (!wrong++) first = i;
        }
        differ += wrong;
        if (wrong)
            log::error(log::Cat::App, "image: {:#x}+{}: {} bytes differ, first at {:#x}: own {:#04x}, program {:#04x}", r.at, r.size, wrong,
                       first + image::kBase, own[first], theirs[first]);
    }
    for (const image::Difference& d : w.differences()) log::debug(log::Cat::App, "image: {:#x}+{} differs on purpose: {}", d.at, d.size, d.reason);
    log::info(log::Cat::App, "image compare: {} values, {} bytes, {} classes, {} table entries ({} without a function of ours): {} differences without a reason, {} bytes with one",
              w.ranges().size(), bytes, classes, w.entries().size(), missing, differ, explained);
    munmap(own, image::kSize);
}
} // namespace xmn::app
