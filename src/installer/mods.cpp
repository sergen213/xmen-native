#include "installer/mods.h"
#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <set>
#include <stdio.h>
#include "core/atomic_file.h"
#include "core/log.h"
#include "installer/internal.h"
#include "version.h"

namespace fs = std::filesystem;
namespace xmn::mods {
using namespace installer::detail;
namespace {
using json = nlohmann::ordered_json;
constexpr std::string_view kInfo = "mod.json", kFiles = "files";

json load_json(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return json(json::value_t::discarded);
    return json::parse(std::string{std::istreambuf_iterator<char>(in), {}}, nullptr, false);
}
std::string text(const json& j, const char* key) {
    const auto it = j.is_object() ? j.find(key) : j.end();
    return it != j.end() && it->is_string() ? it->get<std::string>() : std::string();
}
bool good_id(const std::string& id) {
    return !id.empty() && id.size() <= 64 && id[0] != '.' && std::ranges::all_of(id, [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.'; });
}

Mod read_mod(const fs::path& folder) {
    Mod m;
    m.folder = folder;
    m.id = m.name = folder.filename().string();
    const json j = load_json(folder / kInfo);
    if (!j.is_object()) { m.problem = "mod.json is damaged."; return m; }
    if (!good_id(text(j, "id"))) { m.problem = "mod.json has no usable \"id\" (small letters, digits, \"-\", \"_\" and \".\")."; return m; }
    m.id = text(j, "id");
    m.name = text(j, "name").empty() ? m.id : text(j, "name");
    m.version = text(j, "version");
    m.author = text(j, "author");
    m.description = text(j, "description");
    m.native = text(j, "native");
    if (const auto it = j.find("requires"); it != j.end() && it->is_array())
        for (const auto& n : *it) m.needs.push_back(n.is_string() ? Need{n.get<std::string>(), {}} : Need{text(n, "id"), text(n, "version")});
    if (const auto it = j.find("conflicts"); it != j.end() && it->is_array())
        for (const auto& n : *it) if (n.is_string()) m.conflicts.push_back(n.get<std::string>());
    for (const auto& [lower, f] : list_folder(folder / kFiles)) {
        const std::string ext = extension_of(lower);
        if (ext == "exe" || ext == "dll") m.problem = std::format("It contains a program ({}), which mods may not replace.", f.path);
        m.files.push_back(lower);
        m.bytes += f.size;
    }
    if (m.files.empty()) m.problem = "Its folder \"files\" is missing or empty.";
    return m;
}
const Mod* find(const std::vector<Mod>& all, const std::string& id) { const auto it = std::ranges::find(all, id, &Mod::id); return it == all.end() ? nullptr : &*it; }
} // namespace

bool version_less(std::string_view a, std::string_view b) {
    const auto next = [](std::string_view& s) {
        int v = 0;
        const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
        s.remove_prefix(size_t(end - s.data()));
        s.remove_prefix(std::min(s.find('.') == s.npos ? s.size() : s.find('.') + 1, s.size()));
        return ec == std::errc{} ? v : 0;
    };
    while (!a.empty() || !b.empty())
        if (const int x = next(a), y = next(b); x != y) return x < y;
    return false;
}

std::vector<Mod> list(const Paths& paths) {
    std::vector<Mod> out;
    std::vector<fs::path> folders;
    std::error_code ec, ignored;
    for (fs::directory_iterator it(paths.data / "mods", ec), end; !ec && it != end; it.increment(ec))
        if (it->is_directory(ignored) && !it->path().filename().native().starts_with('.') && fs::exists(it->path() / kInfo, ignored)) folders.push_back(it->path());
    std::ranges::sort(folders);
    for (const auto& f : folders) {
        Mod m = read_mod(f);
        if (find(out, m.id)) { log::warn(log::Cat::Resources, "mod {} is there twice; {} is ignored", m.id, f.string()); continue; }
        out.push_back(std::move(m));
    }
    std::ranges::sort(out, {}, [](const Mod& m) { return std::pair(ascii_lower(m.name), m.id); });
    return out;
}

State load_state(const Paths& paths, const std::vector<Mod>& all) {
    State out;
    const json j = load_json(paths.config / "mods.json");
    if (const auto it = j.is_object() ? j.find("profiles") : j.end(); it != j.end() && it->is_object())
        for (const auto& [name, entries] : it->items()) {
            Profile& p = out.profiles[name];
            for (const auto& e : entries) {
                const std::string id = text(e, "id");
                const auto on = e.is_object() ? e.find("enabled") : e.end();
                if (find(all, id) && !std::ranges::contains(p, id, &Entry::id)) p.push_back({id, on != e.end() && on->is_boolean() && on->get<bool>()});
            }
        }
    if (const std::string active = text(j, "active"); out.profiles.contains(active)) out.active = active;
    for (auto& [name, p] : out.profiles)
        for (const auto& m : all) if (!std::ranges::contains(p, m.id, &Entry::id)) p.push_back({m.id, false});
    return out;
}

bool save_state(const Paths& paths, const State& s) {
    json profiles = json::object();
    for (const auto& [name, p] : s.profiles) {
        json entries = json::array();
        for (const auto& e : p) entries.push_back({{"id", e.id}, {"enabled", e.enabled}});
        profiles[name] = std::move(entries);
    }
    return write_file_atomic(paths.config / "mods.json", json{{"active", s.active}, {"profiles", std::move(profiles)}}.dump(1, ' ', false, json::error_handler_t::replace) + "\n");
}

std::vector<Issue> check(const std::vector<Mod>& all, const Profile& profile) {
    using Kind = Issue::Kind;
    std::vector<Issue> out;
    std::vector<std::string> on; // in load order, without those already found unusable
    for (const auto& e : profile) if (e.enabled) on.push_back(e.id);
    const auto drop = [&](Kind kind, const std::string& id, const std::string& other) { out.push_back({kind, id, other}); std::erase(on, id); };
    // A mod that is left out can take others with it, so this repeats until nothing changes.
    for (bool changed = true; changed;) {
        changed = false;
        for (const std::string& id : std::vector(on)) {
            const Mod* m = find(all, id);
            if (!m || !m->problem.empty()) { drop(Kind::Unusable, id, {}); changed = true; continue; }
            if (version_less(XMN_VERSION, m->native)) { drop(Kind::NeedsNative, id, m->native); changed = true; continue; }
            const auto lacks = std::ranges::find_if(m->needs, [&](const Need& n) { const Mod* o = find(all, n.id); return !o || version_less(o->version, n.version) || !std::ranges::contains(on, n.id); });
            if (lacks != m->needs.end()) {
                const Mod* o = find(all, lacks->id);
                drop(!o ? Kind::NeedsMissing : version_less(o->version, lacks->version) ? Kind::NeedsNewer : Kind::NeedsDisabled, id, lacks->id);
                changed = true;
                continue;
            }
            // Of two that exclude each other the first in the order stays.
            for (const std::string& before : on) {
                if (before == id) break;
                const Mod* o = find(all, before);
                if (!std::ranges::contains(m->conflicts, before) && !(o && std::ranges::contains(o->conflicts, id))) continue;
                drop(Kind::Conflict, id, before);
                changed = true;
                break;
            }
        }
    }
    for (size_t i = 0; i < on.size(); ++i)
        for (const auto& n : find(all, on[i])->needs)
            if (std::ranges::find(on, n.id) > on.begin() + std::ptrdiff_t(i)) out.push_back({Kind::WrongOrder, on[i], n.id});
    return out;
}

std::vector<Overlap> overlaps(const std::vector<Mod>& all, const Profile& profile) {
    std::map<std::string_view, std::vector<std::string>> users;
    for (const auto& e : profile)
        if (const Mod* m = e.enabled ? find(all, e.id) : nullptr) for (const auto& f : m->files) users[f].push_back(e.id);
    std::vector<Overlap> out;
    for (auto& [file, ids] : users) if (ids.size() > 1) out.push_back({std::string(file), std::move(ids)});
    return out;
}

void sort_by_needs(const std::vector<Mod>& all, Profile& profile) {
    Profile out;
    std::set<std::string> visited;
    const auto place = [&](const auto& self, const Entry& e) -> void {
        if (!visited.insert(e.id).second) return;
        if (const Mod* m = find(all, e.id))
            for (const auto& n : m->needs)
                if (const auto it = std::ranges::find(profile, n.id, &Entry::id); it != profile.end()) self(self, *it);
        out.push_back(e);
    };
    for (const auto& e : profile) place(place, e);
    profile = std::move(out);
}

std::vector<fs::path> overlays(const Paths& paths, const Settings& settings) {
    std::vector<fs::path> out;
    if (!settings.mods_enabled) return out;
    const auto all = list(paths);
    State state = load_state(paths, all);
    const auto issues = check(all, state.profile());
    for (const auto& e : state.profile()) {
        if (!e.enabled) continue;
        const auto bad = std::ranges::find_if(issues, [&](const Issue& i) { return i.id == e.id && i.kind != Issue::Kind::WrongOrder; });
        if (bad != issues.end()) { log::warn(log::Cat::Resources, "mod {} is left out ({}{})", e.id, bad->other.empty() ? "unusable" : "because of ", bad->other); continue; }
        out.push_back(find(all, e.id)->folder / kFiles);
    }
    std::ranges::reverse(out);
    return out;
}

Result install(const Paths& paths, const fs::path& from) {
    try {
        const fs::path root = paths.data / "mods";
        std::error_code ec;
        fs::create_directories(root, ec);
        std::string name = (root / ".incoming-XXXXXX").string();
        if (!::mkdtemp(name.data())) return {false, std::format("\"{}\" is not writable: {}.", root.string(), std::strerror(errno)), {}};
        struct Remove { fs::path path; ~Remove() { std::error_code e; fs::remove_all(path, e); } } const incoming{name};
        const fs::path fresh = incoming.path / "mod";
        const auto top = [](const auto& files) -> std::optional<std::string> { // where mod.json lies
            for (const auto& f : files) if (ascii_lower(base_name(f)) == kInfo && std::ranges::count(f, '/') <= 1) return folder_of(f);
            return std::nullopt;
        };
        std::vector<std::string> names;
        constexpr std::string_view kNone = "There is no mod.json, so this is not a mod for xmen-native.";
        if (fs::is_directory(from, ec)) {
            const auto files = list_folder(from);
            for (const auto& [lower, f] : files) names.push_back(f.path);
            const auto at = top(names);
            if (!at) return {false, std::string(kNone), {}};
            for (const auto& [lower, f] : files)
                if (f.path.starts_with(*at)) write_new_file(fresh / f.path.substr(at->size()), [&](const Sink& sink) { copy(*open_file(from / f.path), sink, {}); });
        } else {
            if (!looks_like_archive(from)) return {false, "Choose an archive or the folder of a mod.", {}};
            const auto members = list_archive(from, {});
            for (const auto& m : members) names.push_back(m.path);
            const auto at = top(names);
            if (!at) return {false, std::string(kNone), {}};
            std::vector<Target> targets;
            for (const auto& m : members) if (m.path.starts_with(*at)) targets.push_back({m, m.path.substr(at->size())});
            unpack_members(from, targets, fresh, installer::Stage::Extract, {});
        }
        const Mod m = read_mod(fresh);
        if (!m.problem.empty()) return {false, m.problem, {}};
        fs::path to = root / m.id;
        const auto all = list(paths);
        if (const Mod* old = find(all, m.id)) to = old->folder;
        const bool there = fs::exists(to, ec);
        if (there) fs::rename(to, incoming.path / "old");
        fs::rename(fresh, to, ec);
        if (ec) {
            if (there) fs::rename(incoming.path / "old", to);
            return {false, std::format("\"{}\" cannot be created: {}.", to.string(), ec.message()), {}};
        }
        return {true, std::format("\"{}\" was {}.", m.name, there ? "replaced" : "added. Enable it to use it"), m.id};
    } catch (const std::exception& e) {
        return {false, e.what(), {}};
    }
}

Result remove(const Paths& paths, const std::string& id) {
    const auto all = list(paths);
    const Mod* m = find(all, id);
    if (!m) return {false, "This mod is not there any more.", id};
    std::error_code ec;
    fs::remove_all(m->folder, ec);
    return ec ? Result{false, std::format("\"{}\" could not be deleted: {}.", m->folder.string(), ec.message()), id} : Result{true, std::format("\"{}\" was deleted.", m->name), id};
}
} // namespace xmn::mods
