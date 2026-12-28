#include "app/picture_check.h"
#include "core/log.h"
#include "port/port.h"
#include "runtime/guest.h"
#include "zge/device.h"
#include "zge/picture_textures.h"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace xmn::app {
namespace {
using guest::addr;
using zge::PictureUse;

constexpr addr kLoadPointerPictures = 0x622b80, kFromMemory = 0x66f873, kFromFile = 0x66fca1, kWholeFromFile = 0x66fd35, kDevice = 0x8e0b30;
constexpr uint32_t kUntouched = 0xcdcdcdcd;              // what stands where nothing has been written
constexpr uint32_t kDefault = uint32_t(-1), kAsStored = uint32_t(-2), kManaged = 1, kArgb = 21, kArgb4 = 26, kNoFilter = 1;
enum TextureMethod : uint32_t { Release = 2, LevelCount = 13, LevelDescription = 17 };
struct LevelDesc { uint32_t format, type, usage, pool, samples, quality, width, height; };

uint32_t method(addr object, uint32_t n, std::initializer_list<uint32_t> more = {}) {
    const addr f = guest::ref<addr>(guest::ref<addr>(object) + n * 4);
    std::array<uint32_t, 3> a{object};
    std::ranges::copy(more, a.begin() + 1);
    return more.size() == 2 ? guest::call(f, {a[0], a[1], a[2]}) : more.size() == 1 ? guest::call(f, {a[0], a[1]}) : guest::call(f, {a[0]});
}
uint32_t bytes_of(uint32_t format) { return format == 21 || format == 22 ? 4 : format == 23 || format == 25 || format == 26 ? 2 : format == 41 || format == 50 ? 1 : 0; }

// Everything that shows of a texture: how its levels were asked for and what lies in them.
struct Seen {
    uint32_t result = 0;
    zge::PictureInfo info{};
    std::vector<LevelDesc> levels;
    std::vector<std::vector<uint8_t>> bytes;
    addr left = 0;                           // in the place of the texture, if there is none
};
Seen look(uint32_t result, addr texture, const zge::PictureInfo& info) {
    Seen s{result, info, {}, {}, texture};
    if (result || !texture) return s;
    const uint32_t count = method(texture, LevelCount);
    const addr room = guest::alloc(sizeof(LevelDesc));
    for (uint32_t level = 0; level < count; ++level) {
        method(texture, LevelDescription, {level, room});
        const LevelDesc d = guest::ref<LevelDesc>(room);
        s.levels.push_back(d);
        auto& pixels = s.bytes.emplace_back();
        const size_t row = size_t(d.width) * bytes_of(d.format);
        if (!row) continue;
        const auto rows = zge::device::lock_level(texture, level);
        for (uint32_t y = 0; y < d.height; ++y) {
            const uint8_t* const from = guest::ptr<uint8_t>(rows.first + y * rows.distance);
            pixels.insert(pixels.end(), from, from + row);
        }
        zge::device::unlock_level(texture, level);
    }
    guest::free(room);
    method(texture, Release);
    return s;
}
std::string describe(const Seen& s) {
    if (s.result) return std::format("error {:#x}", s.result);
    std::string levels;
    if (!s.levels.empty()) {
        const LevelDesc& d = s.levels.front();
        levels = std::format("{}x{} format {} usage {} pool {} levels {}", d.width, d.height, d.format, d.usage, d.pool, s.levels.size());
    }
    return std::format("{} (file {}x{}x{} levels {} format {} kind {} type {})", levels, s.info.width, s.info.height, s.info.depth, s.info.levels, s.info.format, s.info.kind, s.info.file);
}
std::string difference(const Seen& a, const Seen& b) {
    if (a.result != b.result) return std::format("result {:#x} against {:#x}", b.result, a.result);
    if (a.result) return a.left != b.left ? "what is left in the place of the texture" : std::memcmp(&a.info, &b.info, sizeof a.info) != 0 ? "what is told about the file" : "";
    if (std::memcmp(&a.info, &b.info, sizeof a.info) != 0) return "what is told about the file";
    if (a.levels.size() != b.levels.size()) return "number of levels";
    for (size_t i = 0; i < a.levels.size(); ++i) {
        if (std::memcmp(&a.levels[i], &b.levels[i], sizeof(LevelDesc)) != 0) return std::format("how level {} was made", i);
        if (a.bytes[i] != b.bytes[i]) {
            size_t n = 0, first = ~size_t(0);
            for (size_t k = 0; k < a.bytes[i].size(); ++k) if (a.bytes[i][k] != b.bytes[i][k]) ++n, first = std::min(first, k);
            return std::format("{} bytes of level {}, the first at {}: {:02x} in place of {:02x}", n, i, first, b.bytes[i][first], a.bytes[i][first]);
        }
    }
    return {};
}

Seen with_library(const std::vector<uint8_t>& file, PictureUse use) {
    const addr data = guest::alloc(file.size()), out = guest::alloc(4), info = guest::alloc(sizeof(zge::PictureInfo));
    std::memcpy(guest::ptr(data), file.data(), file.size());
    const bool stored = use == PictureUse::AsStored;
    const uint32_t side = stored ? kAsStored : kDefault, levels = stored ? 1 : kDefault, format = stored ? kArgb : use == PictureUse::Font ? kArgb4 : 0;
    const uint32_t filter = stored ? kNoFilter : kDefault;
    const uint32_t result = guest::call(kFromMemory, {guest::ref<addr>(kDevice), data, uint32_t(file.size()), side, side, levels, 0, format, kManaged, filter, filter, 0, info, 0, out});
    const Seen s = look(result, guest::ref<addr>(out), guest::ref<zge::PictureInfo>(info));
    for (const addr a : {data, out, info}) guest::free(a);
    return s;
}
Seen with_ours(const std::vector<uint8_t>& file, PictureUse use) {
    const addr out = guest::alloc(4), info = guest::alloc(sizeof(zge::PictureInfo));
    const uint32_t result = uint32_t(zge::make_picture_texture(guest::ref<addr>(kDevice), file, use, guest::ptr<addr>(out), guest::ptr<zge::PictureInfo>(info)));
    const Seen s = look(result, guest::ref<addr>(out), guest::ref<zge::PictureInfo>(info));
    for (const addr a : {out, info}) guest::free(a);
    return s;
}

// The two entries that take a file name, for the files of the game, and one file that is not there.
Seen from_file(const std::string& name, PictureUse use, bool ours) {
    const addr file = guest::strdup(name), out = guest::alloc(4), info = guest::alloc(sizeof(zge::PictureInfo));
    guest::ref<addr>(out) = kUntouched;
    std::memset(guest::ptr(info), 0xcd, sizeof(zge::PictureInfo));
    const addr device = guest::ref<addr>(kDevice);
    uint32_t result;
    if (ours) result = uint32_t(zge::make_picture_texture_from_file(device, name.c_str(), use, guest::ptr<addr>(out), guest::ptr<zge::PictureInfo>(info)));
    else if (use == PictureUse::Whole) result = guest::call(kWholeFromFile, {device, file, out});
    else result = guest::call(kFromFile, {device, file, kAsStored, kAsStored, 1, 0, kArgb, kManaged, kNoFilter, kNoFilter, 0, info, 0, out});
    zge::PictureInfo told = guest::ref<zge::PictureInfo>(info);
    if (use == PictureUse::Whole) told = {};                 // that entry does not tell
    const Seen s = look(result, guest::ref<addr>(out), told);
    for (const addr a : {file, out, info}) guest::free(a);
    return s;
}
void check_names(const std::filesystem::path& game) {
    std::vector<std::string> names{"IGUI\\there_is_no_such_picture.png"};
    for (const auto& e : std::filesystem::recursive_directory_iterator(game)) {
        std::string kind = e.path().extension().string();
        std::ranges::transform(kind, kind.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        if (kind != ".png" && kind != ".tga" && kind != ".zmp") continue;
        std::string name = e.path().lexically_relative(game).string();
        std::ranges::replace(name, '/', '\\');
        names.push_back(std::move(name));
    }
    size_t same = 0, different = 0, refused = 0;
    for (const std::string& name : names)
        for (const auto use : {PictureUse::AsStored, PictureUse::Whole}) {
            const Seen library = from_file(name, use, false), ours = from_file(name, use, true);
            if (ours.result && !library.result) ++refused;
            else if (const std::string d = difference(library, ours); !d.empty()) {
                ++different;
                log::warn(log::Cat::App, "picture check: file {}: DIFFERENT {}; library {} {:#x}; ours {} {:#x}", name, d, describe(library), library.left, describe(ours), ours.left);
            } else ++same;
        }
    log::info(log::Cat::App, "picture check: {} names of {} by name: {} equal, {} refused by ours, {} different", names.size(), game.string(), same, refused, different);
}

void check(const std::filesystem::path& folder) {
    if (std::filesystem::is_directory(folder / "game")) check_names(folder / "game");
    std::vector<std::filesystem::path> files;
    for (const auto& e : std::filesystem::recursive_directory_iterator(folder, std::filesystem::directory_options::follow_directory_symlink))
        if (e.is_regular_file()) files.push_back(e.path());
    std::ranges::sort(files);
    size_t pictures = 0, same = 0, refused = 0, different = 0;
    for (const auto& path : files) {
        std::string kind = path.extension().string();
        std::ranges::transform(kind, kind.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        if (kind != ".png" && kind != ".tga" && kind != ".zmp" && kind != ".bmp") continue;
        std::ifstream in(path, std::ios::binary);
        const std::vector<uint8_t> file{std::istreambuf_iterator<char>(in), {}};
        for (const auto& [use, name] : {std::pair{PictureUse::AsStored, "as stored"}, std::pair{PictureUse::Whole, "whole"}, std::pair{PictureUse::Font, "font"}}) {
            const Seen library = with_library(file, use), ours = with_ours(file, use);
            ++pictures;
            log::debug(log::Cat::App, "picture check: {} {}: {}", path.string(), name, describe(library));
            if (ours.result && !library.result) {
                ++refused;
                log::info(log::Cat::App, "picture check: {} {}: refused; the library makes {}", path.string(), name, describe(library));
            } else if (const std::string d = difference(library, ours); !d.empty()) {
                ++different;
                log::warn(log::Cat::App, "picture check: {} {}: DIFFERENT {}; library {}; ours {}", path.string(), name, d, describe(library), describe(ours));
            } else ++same;
        }
    }
    log::info(log::Cat::App, "picture check: {} textures of {}: {} equal, {} refused by ours, {} different", pictures, folder.string(), same, refused, different);
}
} // namespace

void install_picture_check() {
    const char* const folder = std::getenv("XMN_PICTURE_CHECK");
    if (!folder) return;
    if (port::mode_from_environment() != port::Mode::Original) {
        log::error(log::Cat::App, "XMN_PICTURE_CHECK needs XMN_PORT=original: the library of the original must be in place");
        return;
    }
    static std::filesystem::path where;
    where = folder;
    // The first textures of the program that come from files: the device exists. The first instructions are two pushes, 7 bytes.
    guest::hook_before(kLoadPointerPictures, "picture check", [](guest::Call&) {
        static bool done = false;
        if (std::exchange(done, true)) return;
        check(where);
    }, 7);
}
} // namespace xmn::app
