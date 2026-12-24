#pragma once
// A small synthetic game and writers for the media it can come on. Nothing here is taken from the real game.
#include <algorithm>
#include <archive.h>
#include <archive_entry.h>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>
#include <zlib.h>
#include "installer/internal.h"

namespace fixture {
namespace fs = std::filesystem;
using namespace xmn;
using namespace xmn::installer;
using Files = std::map<std::string, std::string>;

inline void put(const fs::path& p, std::string_view s) { fs::create_directories(p.parent_path()); std::ofstream(p, std::ios::binary) << s; }
inline std::string get(const fs::path& p) { std::ifstream in(p, std::ios::binary); return {std::istreambuf_iterator<char>(in), {}}; }
inline std::span<const uint8_t> bytes(std::string_view s) { return {reinterpret_cast<const uint8_t*>(s.data()), s.size()}; }

inline void word(std::string& out, uint64_t v, int n) { for (int i = 0; i < n; ++i) out += char(v >> (8 * i)); }
inline void patch(std::string& out, size_t at, uint64_t v, int n) { for (int i = 0; i < n; ++i) out[at + size_t(i)] = char(v >> (8 * i)); }

// Content that does not compress to nothing and differs for every seed.
inline std::string noise(size_t n, uint32_t seed) {
    std::string out(n, '\0');
    for (char& c : out) { seed = seed * 1664525 + 1013904223; c = char(seed >> 24 & 0x3f); }
    return out;
}

// Headers of a program laid out like the real one, and nothing else of it.
inline std::string laid_out_program() {
    std::string d(0x400, '\0');
    d.replace(0, 2, "MZ");
    patch(d, 0x3c, 0x80, 4);
    d.replace(0x80, 2, "PE");
    patch(d, 0x84, 0x14c, 2); patch(d, 0x86, 8, 2); patch(d, 0x94, 0xe0, 2);
    patch(d, 0x98 + 16, 0x375ba8, 4); patch(d, 0x98 + 28, 0x400000, 4); patch(d, 0x98 + 56, 0x47e1da6, 4);
    struct Section { const char* name; uint32_t size, at; };
    size_t at = 0x98 + 0xe0;
    for (const Section& s : {Section{".text", 0x3a3e42, 0x1000}, {"PSFD00", 0x1b10, 0x3a5000}, {"PSFD_I", 0x470, 0x3a7000}, {"PSFD_P", 0x690, 0x3a8000}, {"PSFD_B", 0x920, 0x3a9000}, {".rdata", 0x74205, 0x3aa000}, {".data", 0x43c04c4, 0x41f000}, {".rsrc", 0x1da6, 0x47e0000}}) {
        d.replace(at, std::string_view(s.name).size(), s.name);
        patch(d, at + 8, s.size, 4); patch(d, at + 12, s.at, 4);
        at += 40;
    }
    return d;
}

// What an installation holds, by path.
inline Files game() {
    return {{"Xmen.exe", "synthetic program"}, {"msvcr71.dll", "synthetic runtime"}, {"dict_en.txt", "texts"}, {"assets/Tuning.xml", "<Tuning/>"}, {"assets/Strings/english.zst", "e"}, {"assets/Strings/french.zst", "f"},
        {"assets/levels/Alk/one.DAT", noise(5'000, 4)}, {"assets/levels/Alk/hidden.GEO", noise(70'000, 5)}, {"assets/levels/Alk/split.GEO", noise(200'000, 3)}, {"assets/audio/common.zsd", noise(150'000, 1)},
        {"assets/Movie/intro.sfd", noise(90'000, 8)}, {"assets/Movie/Logan/cs10.sfd", noise(3'000, 9)}, {"shaders/PShader_1.txt", "ps.1.1"}, {"Docs/eng/manual.pdf", noise(900, 7)}, {"tagfiles/alk-tag", ""}};
}

// ---- InstallShield ---------------------------------------------------------------------------------------------
struct SetupFiles { std::string header, cab1, cab2; Files loose; };

// Films lie loose on the disc, everything else in data1.cab and data2.cab. One file is split between them, one is
// obfuscated and one is stored, so that every way of packing occurs.
inline SetupFiles make_setup(const Files& files) {
    struct Group { std::string name, source, target, prefix; std::vector<std::string> paths; };
    std::vector<Group> groups{{"Program Files", "", "<TARGETDIR>", "", {}}, {"Levels", "", "<TARGETDIR>\\assets\\levels", "assets/levels/", {}}, {"Movies", "movies", "<TARGETDIR>\\assets\\Movie", "assets/Movie/", {}},
        {"Windows", "", "<WINDIR>", "", {}}, {"<Support>Script", "", "<SUPPORTDIR>", "", {}}};
    std::vector<std::string> folders{""};
    const auto folder_index = [&](const std::string& folder) {
        const auto it = std::ranges::find(folders, folder);
        if (it == folders.end()) { folders.push_back(folder); return folders.size() - 1; }
        return size_t(it - folders.begin());
    };
    const auto folder_in = [](const std::string& rest) { std::string f = rest.substr(0, rest.rfind('/') == rest.npos ? 0 : rest.rfind('/')); std::ranges::replace(f, '/', '\\'); return f; };
    for (const auto& [path, content] : files) {
        const size_t g = path.starts_with(groups[1].prefix) ? 1 : path.starts_with(groups[2].prefix) ? 2 : 0;
        groups[g].paths.push_back(path);
        folder_index(folder_in(path.substr(groups[g].prefix.size())));
    }
    SetupFiles out;
    std::string table(folders.size() * 4, '\0'), strings, descriptors;
    size_t count = 3; // the last ones are for the groups an import must leave alone
    for (const auto& g : groups) count += g.paths.size();
    const size_t second = table.size(), text_at = second + count * 0x57;
    const auto text = [&](const std::string& s) { const size_t at = text_at + strings.size(); strings += s + '\0'; return at; };
    for (size_t i = 0; i < folders.size(); ++i) patch(table, i * 4, text(folders[i]), 4);

    std::string volumes[2] = {std::string(84, '\0'), std::string(84, '\0')};
    for (auto& v : volumes) { patch(v, 0, 0x28635349, 4); patch(v, 4, 0x0100600c, 4); patch(v, 12, 0x200, 4); }
    struct Range { size_t first, last; };
    std::vector<Range> ranges;
    size_t index = 0;
    const auto add = [&](const std::string& path, const std::string& content, bool loose, size_t folder) {
        const size_t slash = path.rfind('/');
        const std::string name = path.substr(slash + 1);
        uint16_t flags = 0;
        std::string packed = content;
        size_t volume = path.starts_with("assets/") ? 1 : 0, at = 0;
        if (!loose) {
            const bool stored = path == "msvcr71.dll", hidden = path.ends_with("hidden.GEO");
            if (!stored) {
                flags |= 4;
                packed.clear();
                for (size_t i = 0; i < content.size(); i += 0x10000) {
                    const std::string part = content.substr(i, 0x10000);
                    std::string z(part.size() + 1000, '\0');
                    z_stream s{};
                    deflateInit2(&s, 9, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
                    s.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(part.data())); s.avail_in = uInt(part.size());
                    s.next_out = reinterpret_cast<Bytef*>(z.data()); s.avail_out = uInt(z.size());
                    deflate(&s, i == 0 ? Z_SYNC_FLUSH : Z_FINISH); // real cabinets have both endings
                    z.resize(z.size() - s.avail_out);
                    deflateEnd(&s);
                    word(packed, z.size(), 2);
                    packed += z;
                }
            }
            if (hidden) {
                flags |= 2;
                for (size_t i = 0; i < packed.size(); ++i) { const auto t = uint8_t(uint8_t(packed[i]) + i % 0x47); packed[i] = char(uint8_t(t << 2 | t >> 6) ^ 0xd5); }
            }
            if (path.ends_with("split.GEO")) {
                flags |= 1;
                volume = 0;
                const size_t half = packed.size() / 2;
                const auto part = [&](std::string& v, size_t field, size_t index_field, const std::string& data) {
                    patch(v, 20 + index_field, index, 4); patch(v, 20 + field, v.size(), 8); patch(v, 28 + field, content.size() / 2, 8); patch(v, 36 + field, data.size(), 8);
                    v += data;
                };
                at = volumes[0].size();
                part(volumes[0], 40, 12, packed.substr(0, half));
                part(volumes[1], 16, 8, packed.substr(half));
            } else {
                at = volumes[volume].size();
                volumes[volume] += packed;
            }
        }
        detail::Hasher md5(detail::Digest::Md5);
        md5.add(bytes(content));
        const std::string hex = md5.hex();
        std::string d;
        word(d, flags, 2); word(d, content.size(), 8); word(d, packed.size(), 8); word(d, at, 8);
        for (size_t i = 0; i < 16; ++i) d += char(std::stoi(hex.substr(i * 2, 2), nullptr, 16));
        d += std::string(16, '\0');
        word(d, text(name), 4); word(d, folder, 2);
        d += std::string(12, '\0');
        word(d, 0, 4); word(d, 0, 4); word(d, 0, 1); word(d, volume + 1, 2);
        descriptors += d;
        ++index;
    };
    for (const auto& g : groups) {
        const size_t first = index;
        for (const auto& p : g.paths) {
            const bool loose = !g.source.empty();
            const std::string rest = p.substr(g.prefix.size());
            add(p, files.at(p), loose, folder_index(folder_in(rest)));
            if (loose) out.loose[g.source + "/" + rest] = files.at(p);
        }
        if (g.name == "Windows") add("xmen.ini", "settings", false, 0);
        if (g.name.starts_with('<')) { add("setup.inx", "script", false, 0); add("isrt.dll", "runtime", false, 0); }
        ranges.push_back({first, index - 1});
    }
    table += descriptors + strings;

    // Descriptor: fixed fields, 71 group lists, 71 component lists, then what they point to.
    std::string body(0x276, '\0'), extra;
    const auto store = [&](const std::string& s) { const size_t at = body.size() + extra.size(); extra += s; return at; };
    size_t next = 0;
    for (size_t i = groups.size(); i-- > 0;) {
        std::string g(0x60, '\0');
        patch(g, 0x16, ranges[i].first, 4); patch(g, 0x1a, ranges[i].last, 4);
        if (!groups[i].source.empty()) patch(g, 0x1e, store(groups[i].source + '\0'), 4);
        patch(g, 0x3a, store(groups[i].target + '\0'), 4);
        const size_t at = store(g);
        std::string node;
        word(node, store(groups[i].name + '\0'), 4); word(node, at, 4); word(node, next, 4);
        next = store(node);
    }
    patch(body, 0x3e + 4 * 5, next, 4);
    body += extra;
    patch(body, 0x0c, body.size(), 4); patch(body, 0x1c, folders.size(), 4); patch(body, 0x28, count, 4); patch(body, 0x2c, second, 4);
    out.header = std::string(0x200, '\0');
    patch(out.header, 0, 0x28635349, 4); patch(out.header, 4, 0x0100600c, 4); patch(out.header, 12, 0x200, 4); patch(out.header, 16, body.size(), 4);
    out.header += body + table;
    out.cab1 = volumes[0];
    out.cab2 = volumes[1];
    return out;
}

inline Files disc(const Files& installed) {
    const SetupFiles s = make_setup(installed);
    Files out = s.loose;
    out["data1.hdr"] = s.header;
    out["data1.cab"] = s.cab1;
    out["data2.cab"] = s.cab2;
    out["Setup.exe"] = "setup program";
    out["directx.cab"] = "unrelated";
    return out;
}

// ---- disc images -----------------------------------------------------------------------------------------------
// ISO 9660 with short upper-case names, and Joliet with the real ones.
inline std::string make_iso(const Files& files, bool joliet = true) {
    std::map<std::string, std::vector<std::string>> tree{{"", {}}}; // folder -> files
    std::vector<std::string> folders{""};
    for (const auto& [path, content] : files) {
        const size_t slash = path.rfind('/');
        const std::string folder = slash == path.npos ? "" : path.substr(0, slash);
        for (size_t at = folder.find('/'); !folder.empty(); at = folder.find('/', at + 1)) {
            const std::string f = folder.substr(0, at);
            if (tree.try_emplace(f).second) folders.push_back(f);
            if (at == folder.npos) break;
        }
        tree[folder].push_back(path);
    }
    const int trees = joliet ? 2 : 1;
    size_t next = 20;
    std::map<std::string, size_t> folder_at[2], file_at;
    for (int t = 0; t < trees; ++t) for (const auto& f : folders) folder_at[t][f] = next++;
    for (const auto& [path, content] : files) { file_at[path] = next; next += content.size() / 2048 + 1; }
    std::string out(next * 2048, '\0');
    const auto record = [&](std::string name, size_t sector, size_t size, bool folder) {
        std::string r(33, '\0');
        patch(r, 2, sector, 4); patch(r, 10, size, 4); r[25] = folder ? 2 : 0; r[32] = char(name.size());
        r += name;
        if (r.size() % 2) r += '\0';
        r[0] = char(r.size());
        return r;
    };
    const auto base = [](const std::string& p) { return p.substr(p.rfind('/') + 1); };
    for (int t = 0; t < trees; ++t) {
        int serial = 0;
        const auto spelled = [&](const std::string& path, bool folder) {
            std::string n = base(path);
            if (t == 1) { std::string wide; for (const char c : n + (folder ? "" : ";1")) { wide += '\0'; wide += c; } return wide; }
            for (char& c : n) c = char(std::toupper(c));
            if (const size_t dot = n.find('.'); !folder && (dot > 8 || n.size() - dot > 4)) n = n.substr(0, 5) + "~" + std::to_string(++serial) + n.substr(dot, 4);
            return n + (folder ? "" : ";1");
        };
        for (const auto& f : folders) {
            std::string d = record(std::string(1, '\0'), folder_at[t][f], 2048, true) + record("\1", folder_at[t][f.substr(0, f.rfind('/') == f.npos ? 0 : f.rfind('/'))], 2048, true);
            for (const auto& sub : folders) if (!sub.empty() && (sub.rfind('/') == sub.npos ? "" : sub.substr(0, sub.rfind('/'))) == f) d += record(spelled(sub, true), folder_at[t][sub], 2048, true);
            for (const auto& path : tree[f]) d += record(spelled(path, false), file_at[path], files.at(path).size(), false);
            if (d.size() > 2048) throw std::logic_error("fixture folder too large");
            out.replace(folder_at[t][f] * 2048, d.size(), d);
        }
        std::string v(2048, '\0');
        v[0] = t == 0 ? 1 : 2;
        v.replace(1, 5, "CD001");
        if (t == 1) v.replace(88, 3, "%/E");
        patch(v, 80, next, 4); patch(v, 128, 2048, 2);
        v.replace(156, 34, record(std::string(1, '\0'), folder_at[t][""], 2048, true));
        out.replace((16 + size_t(t)) * 2048, 2048, v);
    }
    const size_t end = (16 + size_t(trees)) * 2048;
    out[end] = char(255);
    out.replace(end + 1, 5, "CD001");
    for (const auto& [path, content] : files) out.replace(file_at[path] * 2048, content.size(), content);
    return out;
}

inline std::string raw_sectors(const std::string& iso) {
    std::string out;
    for (size_t i = 0; i < iso.size(); i += 2048) {
        out += std::string("\0\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\0", 12) + std::string("\0\2\0\1", 4) + iso.substr(i, 2048) + std::string(288, '\x55');
    }
    return out;
}
// ---- archives --------------------------------------------------------------------------------------------------
inline void make_archive(const fs::path& to, const Files& files, bool seven_zip = false) {
    fs::create_directories(to.parent_path());
    const auto old = ::uselocale(::newlocale(LC_CTYPE_MASK, "C.UTF-8", nullptr));
    ::archive* a = ::archive_write_new();
    seven_zip ? ::archive_write_set_format_7zip(a) : ::archive_write_set_format_zip(a);
    if (::archive_write_open_filename(a, to.c_str()) != ARCHIVE_OK) throw std::runtime_error("cannot write archive");
    for (const auto& [name, content] : files) {
        ::archive_entry* e = ::archive_entry_new();
        ::archive_entry_set_pathname_utf8(e, name.c_str());
        ::archive_entry_set_size(e, int64_t(content.size()));
        ::archive_entry_set_filetype(e, AE_IFREG);
        ::archive_entry_set_perm(e, 0644);
        ::archive_write_header(a, e);
        ::archive_write_data(a, content.data(), content.size());
        ::archive_entry_free(e);
    }
    ::archive_write_close(a);
    ::archive_write_free(a);
    ::freelocale(::uselocale(old));
}

// ---- catalogue -------------------------------------------------------------------------------------------------
// The synthetic game as the known one.
class Originals {
public:
    Originals() {
        const Files all = game();
        for (const auto& [path, content] : all) files_.push_back({texts_.emplace_back(path), content.size(), texts_.emplace_back(detail::sha256_text(content))});
        std::ranges::sort(files_, {}, [](const detail::KnownFile& f) { return detail::ascii_lower(f.path); });
        programs_ = {{texts_.emplace_back(detail::sha256_text(all.at("Xmen.exe"))), "Synthetic game"}};
        catalogue_ = {programs_, files_};
        detail::catalogue_override = &catalogue_;
    }
    ~Originals() { detail::catalogue_override = nullptr; }
    Originals(const Originals&) = delete;
    Originals& operator=(const Originals&) = delete;
private:
    std::deque<std::string> texts_;
    std::vector<detail::KnownFile> files_;
    std::vector<detail::KnownProgram> programs_;
    detail::Catalogue catalogue_;
};
} // namespace fixture
