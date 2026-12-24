// What is known about the program and the files of the game.
#include "installer/internal.h"
#include <algorithm>
#include <cstring>

namespace xmn::installer {
std::string_view to_string(Resource r) {
    static constexpr std::string_view kNames[] = {"program", "game data", "levels", "music and voices", "films", "manual", "unused files"};
    return kNames[size_t(r)];
}
std::string_view to_string(MediaKind k) {
    static constexpr std::string_view kNames[] = {"unknown", "disc drive", "disc image", "CUE/BIN image", "archive", "disc folder", "setup files", "setup program", "game folder"};
    return kNames[size_t(k)];
}

namespace detail {
namespace {
// No unmodified program has been available to this project, so none is listed.
constexpr KnownProgram kPrograms[] = {
    {"444ddaa60ee7a64806b20e4cb4cd025bae350e662d5d633d48400d5c0b96170c", "X-Men: The Official Game, program modified by third parties (444ddaa60ee7)"},
    {"42c9bc56bc42b8868e483c0d5519ea5d4800d9d2d4c518e06d66409277c3394d", "X-Men: The Official Game, another program modified by third parties (42c9bc56bc42)"},
};
constexpr KnownFile kFiles[] = {
#include "installer/known_files.inc"
};
constexpr Catalogue kCatalogue{kPrograms, kFiles};

int compare_lower(std::string_view known, std::string_view lower) {
    const auto low = [](char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; };
    for (size_t i = 0; i < std::min(known.size(), lower.size()); ++i)
        if (const char k = low(known[i]); k != lower[i]) return uint8_t(k) < uint8_t(lower[i]) ? -1 : 1;
    return known.size() < lower.size() ? -1 : known.size() > lower.size();
}

// Code and data addresses are only valid for this layout; both known programs have it. Copy protection adds sections.
struct Section { std::string_view name; uint32_t size, at; };
constexpr uint32_t kBase = 0x400000, kEntry = 0x375ba8, kImage = 0x47e1da6;
constexpr Section kSections[] = {{".text", 0x3a3e42, 0x1000}, {"PSFD00", 0x1b10, 0x3a5000}, {"PSFD_I", 0x470, 0x3a7000}, {"PSFD_P", 0x690, 0x3a8000},
    {"PSFD_B", 0x920, 0x3a9000}, {".rdata", 0x74205, 0x3aa000}, {".data", 0x43c04c4, 0x41f000}, {".rsrc", 0x1da6, 0x47e0000}};

bool same_layout(std::span<const uint8_t> d) {
    const auto word = [&](size_t at, int n) { uint32_t v = 0; for (int i = 0; i < n; ++i) v |= at + size_t(i) < d.size() ? uint32_t(d[at + size_t(i)]) << (8 * i) : 0; return v; };
    if (word(0, 2) != 0x5a4d) return false;
    const size_t pe = word(0x3c, 4);
    if (word(pe, 4) != 0x4550 || word(pe + 4, 2) != 0x14c || word(pe + 6, 2) != std::size(kSections)) return false;
    const size_t optional = pe + 24, table = optional + word(pe + 20, 2);
    if (word(optional + 16, 4) != kEntry || word(optional + 28, 4) != kBase || word(optional + 56, 4) != kImage) return false;
    for (size_t i = 0; i < std::size(kSections); ++i) {
        const size_t at = table + i * 40;
        if (at + 40 > d.size()) return false;
        char name[9]{};
        std::memcpy(name, d.data() + at, 8);
        if (kSections[i].name != name || word(at + 8, 4) != kSections[i].size || word(at + 12, 4) != kSections[i].at) return false;
    }
    return true;
}
} // namespace

const Catalogue* catalogue_override = nullptr;
const Catalogue& catalogue() { return catalogue_override ? *catalogue_override : kCatalogue; }

const KnownFile* known_file(std::string_view path) {
    const std::string lower = ascii_lower(path);
    const auto files = catalogue().files;
    const auto it = std::ranges::partition_point(files, [&](const KnownFile& f) { return compare_lower(f.path, lower) < 0; });
    return it != files.end() && compare_lower(it->path, lower) == 0 ? &*it : nullptr;
}

Program judge_program(std::string_view sha256, std::span<const uint8_t> head) {
    if (std::ranges::contains(catalogue().programs, sha256, &KnownProgram::digest)) return Program::Modified;
    return same_layout(head) ? Program::Unverified : Program::Foreign;
}

GameVersion version_of_program(std::string_view sha256, std::span<const uint8_t> head) {
    GameVersion v;
    v.exe_sha256 = sha256;
    v.program = judge_program(sha256, head);
    const std::string digits(sha256.substr(0, 12));
    switch (v.program) {
    case Program::Modified:
        v.id = "modified-" + digits;
        v.label = std::ranges::find(catalogue().programs, sha256, &KnownProgram::digest)->label;
        break;
    case Program::Unverified:
        v.id = "unverified-" + digits;
        v.label = std::format("X-Men: The Official Game, unverified program ({})", digits);
        break;
    default:
        v.id = "foreign-" + digits;
        v.label = std::format("X-Men: The Official Game, unsupported program ({})", digits);
    }
    v.supported = v.program == Program::Modified || v.program == Program::Unverified;
    return v;
}

bool is_required(Resource r) { return r == Resource::Program || r == Resource::GameData || r == Resource::Levels || r == Resource::Audio; }

Resource resource_of(std::string_view path) {
    const std::string p = ascii_lower(path);
    if (p.ends_with(".exe") || p.ends_with(".dll")) return Resource::Program;
    if (p.starts_with("assets/levels/") || p.starts_with("assets/levelsload/") || p.starts_with("assets/loading/")) return Resource::Levels;
    if (p.starts_with("assets/audio/")) return Resource::Audio;
    if (p.starts_with("assets/movie/")) return Resource::Movies;
    if (p.starts_with("docs/")) return Resource::Manual;
    if (p.starts_with("tagfiles/") || p.starts_with("usagefiles/") || p.ends_with("-excludes.txt") || p.ends_with(".ico")) return Resource::Leftover;
    return Resource::GameData;
}

bool belongs_to_game(std::string_view path) {
    const std::string p = ascii_lower(path);
    if (p.ends_with(".exe") || p.ends_with(".dll")) return p == ascii_lower(kExeName) || p == kRuntimeName;
    if (known_file(p)) return true;
    for (const std::string_view folder : {"assets/", "shaders/", "fonts/", "igui/", "docs/"})
        if (p.starts_with(folder)) return !p.ends_with(".bat") && !p.ends_with(".lnk") && !p.ends_with(".url");
    return !p.contains('/') && p.starts_with("dict_") && p.ends_with(".txt"); // other languages
}

std::vector<MissingResource> missing_resources(const std::function<bool(const std::string&)>& have) {
    std::vector<MissingResource> out;
    for (const auto& f : catalogue().files) {
        const Resource r = resource_of(f.path);
        if (r == Resource::Leftover || have(ascii_lower(f.path))) continue;
        auto it = std::ranges::find(out, r, &MissingResource::resource);
        if (it == out.end()) it = out.insert(out.end(), MissingResource{r, {}, is_required(r)});
        it->files.emplace_back(f.path);
    }
    std::ranges::sort(out, {}, &MissingResource::resource);
    return out;
}

std::string describe_missing(const std::vector<MissingResource>& all) {
    std::string out;
    for (const auto& m : all) out += std::format("{}{} ({} {})", out.empty() ? "" : ", ", to_string(m.resource), m.files.size(), m.files.size() == 1 ? "file" : "files");
    return out;
}

std::vector<std::string> languages_of(const std::function<bool(const std::string&)>& have) {
    std::vector<std::string> out;
    for (const std::string_view name : {"English", "French", "German", "Italian", "Spanish", "Dutch"})
        if (have("assets/strings/" + ascii_lower(name) + ".zst")) out.emplace_back(name);
    return out;
}
} // namespace detail
} // namespace xmn::installer
