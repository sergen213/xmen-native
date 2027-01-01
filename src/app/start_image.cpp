#include "app/start_image.h"
#include "core/log.h"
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

// The type information behind the pointer in front of a class table, in the words that dynamic_cast reads.
bool same_types(addr ours, addr theirs) {
    const auto name = [](addr type) { return std::string_view(guest::ptr<const char>(type + 8)); };
    using Locator = std::array<uint32_t, 5>;            // signature, offset, construction offset, type, hierarchy
    using Hierarchy = std::array<uint32_t, 4>;          // signature, flags, count, list
    using Base = std::array<uint32_t, 6>;               // type, bases inside, three offsets, flags
    const Locator a = ref<Locator>(ours), b = ref<Locator>(theirs);
    if (a[1] != b[1] || a[2] != b[2] || name(a[3]) != name(b[3])) return false;
    const Hierarchy h = ref<Hierarchy>(a[4]), i = ref<Hierarchy>(b[4]);
    if (h[1] != i[1] || h[2] != i[2]) return false;
    for (uint32_t n = 0; n < h[2]; ++n) {
        const Base x = ref<Base>(ref<addr>(h[3] + 4 * n)), y = ref<Base>(ref<addr>(i[3] + 4 * n));
        if (name(x[0]) != name(y[0]) || !std::equal(x.begin() + 1, x.end(), y.begin() + 1)) return false;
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
    uint32_t differ = 0, explained = 0, missing = 0;
    for (const image::ClassTable& t : w.tables()) {
        mark(t.at - 4, 4, 2);
        if (!same_types(t.locator, ref<addr>(t.at - 4))) {
            log::error(log::Cat::App, "image: the type information of the table at {:#x} differs", t.at);
            ++differ;
        }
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
    log::info(log::Cat::App, "image compare: {} values, {} bytes, {} class tables, {} entries ({} without a function of ours): {} differences without a reason, {} bytes with one",
              w.ranges().size(), bytes, w.tables().size(), w.entries().size(), missing, differ, explained);
    munmap(own, image::kSize);
}
} // namespace xmn::app
