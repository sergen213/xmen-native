#include "editor/project.h"

#include "common/export.h"

#include "core/atomic_file.h"
#include "editor/model_import.h"
#include "editor/picture.h"
#include "formats/interface.h"
#include "version.h"

#include <algorithm>
#include <atomic>
#include <charconv>
#include <cmath>
#include <fstream>
#include <iterator>
#include <zlib.h>

namespace xmn::editor {
using namespace formats;
namespace {
constexpr std::pair<EditKind, std::string_view> kinds[] = {
    {EditKind::XmlValue, "value"}, {EditKind::XmlText, "xml"}, {EditKind::Texture, "texture"}, {EditKind::Material, "material"},
    {EditKind::Instance, "object"}, {EditKind::InstanceCopy, "object-copy"}, {EditKind::InstanceRemove, "object-remove"},
    {EditKind::Light, "light"}, {EditKind::LightCopy, "light-copy"}, {EditKind::LightRemove, "light-remove"},
    {EditKind::Point, "place"}, {EditKind::Particle, "particle"}, {EditKind::Model, "model"}, {EditKind::File, "file"}};

std::string read_text(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
bool below(const fs::path& path, const fs::path& folder) {
    std::error_code error;
    const auto a = fs::weakly_canonical(path, error), b = fs::weakly_canonical(folder, error);
    return std::ranges::mismatch(b, a).in1 == b.end();
}
bool same(const Vec3& a, const Vec3& b) { return a.x == b.x && a.y == b.y && a.z == b.z; }
bool same(const Quat& a, const Quat& b) { return a.x == b.x && a.y == b.y && a.z == b.z && a.w == b.w; }
template <class T> bool same(const std::optional<T>& a, const std::optional<T>& b) {
    return a.has_value() == b.has_value() && (!a || same(*a, *b));
}
// Files in a project are named by the user or by project.json, which may come from someone else.
bool inside(const std::string& name) {
    const fs::path path(name);
    return !name.empty() && path.is_relative() && std::ranges::find(path, fs::path("..")) == path.end();
}
} // namespace

std::string_view kind_name(EditKind kind) { return std::ranges::find(kinds, kind, &std::pair<EditKind, std::string_view>::first)->second; }

// ---- edits as text ---------------------------------------------------------------------------------------------------
bool Edit::same_place(const Edit& o) const {
    if (kind != o.kind || normal_path(file) != normal_path(o.file)) return false;
    switch (kind) {
    case EditKind::XmlValue: return element == o.element && name == o.name;
    case EditKind::XmlText:
    case EditKind::File: return true;
    case EditKind::InstanceCopy:
    case EditKind::LightCopy:
    case EditKind::Model: return lower(name) == lower(o.name);
    default: return target == o.target;
    }
}

bool Edit::operator==(const Edit& o) const {
    return kind == o.kind && file == o.file && target == o.target && label == o.label && element == o.element && name == o.name && value == o.value && before == o.before &&
           collision == o.collision && scale == o.scale && inner_angle == o.inner_angle && outer_angle == o.outer_angle && range == o.range && strength == o.strength && color == o.color &&
           texture == o.texture && same(position, o.position) && same(direction, o.direction) && same(rotation, o.rotation);
}

json to_json(const Edit& e) {
    json j{{"kind", kind_name(e.kind)}, {"file", e.file}};
    if (e.target.id) j["id"] = std::format("{:08x}", e.target.id);
    if (e.target.copy) j["copy"] = e.target.copy;
    const auto text = [&](const char* key, const std::string& value) {
        if (!value.empty()) j[key] = value;
    };
    text("label", e.label), text("element", e.element), text("name", e.name), text("collision", e.collision);
    if (!e.value.empty() || e.kind == EditKind::XmlValue) j["value"] = e.value;
    text("before", e.before);
    if (e.position) j["position"] = tools::to_json(*e.position);
    if (e.direction) j["direction"] = tools::to_json(*e.direction);
    if (e.rotation) j["rotation"] = tools::to_json(*e.rotation);
    const auto number = [&](const char* key, const std::optional<float>& value) {
        if (value) j[key] = *value;
    };
    number("scale", e.scale), number("inner_angle", e.inner_angle), number("outer_angle", e.outer_angle), number("range", e.range), number("strength", e.strength);
    if (e.color) j["color"] = std::format("{:08x}", std::byteswap(*e.color)); // rrggbbaa
    if (e.texture) j["texture"] = std::format("{:08x}", *e.texture);
    return j;
}

Result<Edit> edit_from_json(const json& j) {
    if (!j.is_object()) return fail("a change is not an object");
    std::string error;
    const auto text = [&](const char* key) -> std::string {
        const auto it = j.find(key);
        if (it == j.end()) return {};
        if (!it->is_string()) error = std::format("\"{}\" is not a text", key);
        return it->is_string() ? it->get<std::string>() : "";
    };
    const auto hash = [&](const char* key) -> std::optional<std::uint32_t> {
        const std::string value = text(key);
        if (value.empty()) return std::nullopt;
        std::uint32_t n = 0;
        const auto [end, code] = std::from_chars(value.data(), value.data() + value.size(), n, 16);
        if (code != std::errc{} || end != value.data() + value.size()) error = std::format("\"{}\" is not a hexadecimal number", key);
        return n;
    };
    const auto numbers = [&]<std::size_t N>(const char* key, std::array<float, N>& out) {
        const auto it = j.find(key);
        if (it == j.end()) return false;
        if (!it->is_array() || it->size() != N || !std::ranges::all_of(*it, [](const json& v) { return v.is_number(); })) {
            error = std::format("\"{}\" does not have {} numbers", key, N);
            return false;
        }
        for (std::size_t i = 0; i < N; ++i) out[i] = (*it)[i].template get<float>();
        if (!std::ranges::all_of(out, [](float v) { return std::isfinite(v); })) error = std::format("\"{}\" has an unusable number", key);
        return true;
    };
    const auto vector = [&](const char* key) -> std::optional<Vec3> {
        std::array<float, 3> v{};
        return numbers(key, v) ? std::optional(Vec3{v[0], v[1], v[2]}) : std::nullopt;
    };
    const auto number = [&](const char* key) -> std::optional<float> {
        const auto it = j.find(key);
        if (it == j.end()) return std::nullopt;
        if (!it->is_number()) error = std::format("\"{}\" is not a number", key);
        return it->is_number() ? std::optional(it->get<float>()) : std::nullopt;
    };
    Edit e;
    const std::string kind = text("kind");
    const auto known = std::ranges::find(kinds, kind, &std::pair<EditKind, std::string_view>::second);
    if (known == std::end(kinds)) return fail("unknown kind of change \"{}\"", kind);
    e.kind = known->first;
    e.file = text("file");
    e.target.id = hash("id").value_or(0);
    if (const auto it = j.find("copy"); it != j.end() && it->is_number_unsigned()) e.target.copy = it->get<std::uint32_t>();
    e.label = text("label"), e.element = text("element"), e.name = text("name"), e.value = text("value"), e.before = text("before"), e.collision = text("collision");
    e.position = vector("position"), e.direction = vector("direction");
    if (std::array<float, 4> q{}; numbers("rotation", q)) e.rotation = Quat{q[0], q[1], q[2], q[3]};
    e.scale = number("scale"), e.inner_angle = number("inner_angle"), e.outer_angle = number("outer_angle"), e.range = number("range"), e.strength = number("strength");
    if (const auto c = hash("color")) e.color = std::byteswap(*c);
    e.texture = hash("texture");
    if (error.empty() && e.file.empty()) error = "a change names no file";
    if (!error.empty()) return std::unexpected(error);
    return e;
}

namespace {
json state_to_json(const ProjectState& s) {
    json edits = json::array();
    for (const auto& e : s.edits) edits.push_back(to_json(e));
    return {{"format", 1}, {"id", s.id}, {"name", s.name}, {"version", s.version}, {"author", s.author}, {"description", s.description}, {"level", s.level}, {"edits", std::move(edits)}};
}
Result<ProjectState> state_from_file(const fs::path& path) {
    const json j = json::parse(read_text(path), nullptr, false);
    if (!j.is_object()) return fail("{} is damaged", path.string());
    if (j.value("format", 0) != 1) return fail("{} was made by another version of the editor", path.string());
    ProjectState s;
    const auto text = [&](const char* key, std::string& out) {
        if (const auto it = j.find(key); it != j.end() && it->is_string()) out = it->get<std::string>();
    };
    text("id", s.id), text("name", s.name), text("version", s.version), text("author", s.author), text("description", s.description), text("level", s.level);
    if (const auto it = j.find("edits"); it != j.end() && it->is_array())
        for (const auto& e : *it) {
            auto edit = edit_from_json(e);
            if (!edit) return fail("{}: {}", path.string(), edit.error());
            s.edits.push_back(std::move(*edit));
        }
    return s;
}
constexpr std::string_view project_name = "project.json", autosave_name = "project.autosave.json";
} // namespace

// ---- project ---------------------------------------------------------------------------------------------------------
Result<std::unique_ptr<Project>> Project::create(const fs::path& folder, const ProjectState& state, const Library* library) {
    std::error_code error;
    if (library && below(folder, library->root())) return fail("the project must not lie in the folder of the game, which is never changed");
    if (fs::exists(folder / project_name, error)) return fail("{} already holds a project", folder.string());
    fs::create_directories(folder, error);
    if (error) return fail("{} cannot be created: {}", folder.string(), error.message());
    auto project = std::make_unique<Project>();
    project->folder_ = fs::absolute(folder).lexically_normal();
    project->state_ = state;
    if (auto problem = project->save(); !problem.empty()) return std::unexpected(problem);
    return project;
}

Result<std::unique_ptr<Project>> Project::open(const fs::path& folder) {
    std::error_code error;
    auto saved = state_from_file(folder / project_name);
    if (!saved) return std::unexpected(saved.error());
    auto project = std::make_unique<Project>();
    project->folder_ = fs::absolute(folder).lexically_normal();
    project->state_ = project->saved_ = std::move(*saved);
    const fs::path autosave = folder / autosave_name;
    if (fs::exists(autosave, error))
        if (auto state = state_from_file(autosave); state && !(*state == project->saved_)) {
            project->past_.push_back({"Recovery", project->state_, 0});
            project->state_ = std::move(*state);
            project->recovered_ = true;
        }
    return project;
}

void Project::discard_recovery() {
    if (!recovered_) return;
    state_ = saved_;
    past_.clear(), future_.clear();
    recovered_ = false;
    ++revision_;
    std::error_code ignored;
    fs::remove(folder_ / autosave_name, ignored);
}

int Project::new_gesture() {
    static std::atomic<int> last{0};
    return ++last;
}

void Project::change(std::string text, const std::function<void(ProjectState&)>& f, int gesture) {
    ProjectState next = state_;
    f(next);
    if (next == state_) return;
    if (!gesture || past_.empty() || past_.back().gesture != gesture) past_.push_back({std::move(text), std::move(state_), gesture});
    if (past_.size() > max_undo) past_.erase(past_.begin());
    state_ = std::move(next);
    future_.clear();
    ++revision_;
}

void Project::put(std::string text, Edit edit, int gesture) {
    change(std::move(text), [&](ProjectState& s) {
        const auto it = std::ranges::find_if(s.edits, [&](const Edit& e) { return e.same_place(edit); });
        if (it == s.edits.end()) s.edits.push_back(std::move(edit));
        else *it = std::move(edit);
    }, gesture);
}
void Project::take(const Edit& edit) {
    change("Take back: " + edit.label, [&](ProjectState& s) { std::erase_if(s.edits, [&](const Edit& e) { return e.same_place(edit); }); });
}
const Edit* Project::find(const Edit& edit) const {
    const auto it = std::ranges::find_if(state_.edits, [&](const Edit& e) { return e.same_place(edit); });
    return it == state_.edits.end() ? nullptr : &*it;
}

bool Project::undo() {
    if (past_.empty()) return false;
    std::swap(state_, past_.back().state);
    past_.back().gesture = 0;
    future_.push_back(std::move(past_.back()));
    past_.pop_back();
    ++revision_;
    return true;
}
bool Project::redo() {
    if (future_.empty()) return false;
    std::swap(state_, future_.back().state);
    past_.push_back(std::move(future_.back()));
    future_.pop_back();
    ++revision_;
    return true;
}

std::string Project::save() {
    if (!write_file_atomic(folder_ / project_name, state_to_json(state_).dump(1, ' ', false, json::error_handler_t::replace) + "\n")) return std::format("{} cannot be written", (folder_ / project_name).string());
    saved_ = state_;
    recovered_ = false;
    autosaved_ = revision_;
    std::error_code ignored;
    fs::remove(folder_ / autosave_name, ignored);
    return {};
}
std::string Project::autosave() {
    if (autosaved_ == revision_) return {};
    autosaved_ = revision_;
    std::error_code ignored;
    if (!modified()) {
        fs::remove(folder_ / autosave_name, ignored);
        return {};
    }
    if (write_file_atomic(folder_ / autosave_name, state_to_json(state_).dump(1, ' ', false, json::error_handler_t::replace) + "\n")) return {};
    return std::format("{} cannot be written", (folder_ / autosave_name).string());
}

Result<std::string> Project::write_file(std::string_view name, std::string_view content) {
    if (!inside(std::string(name))) return fail("unusable name {}", name);
    std::error_code error;
    fs::create_directories((folder_ / name).parent_path(), error);
    if (!write_file_atomic(folder_ / name, content)) return fail("{} cannot be written", (folder_ / name).string());
    return std::string(name);
}

Result<std::string> Project::import_file(const fs::path& from) {
    std::error_code error;
    if (!fs::is_regular_file(from, error)) return fail("{} is not a file", from.string());
    if (below(from, folder_)) return fs::weakly_canonical(from, error).lexically_relative(fs::weakly_canonical(folder_, error)).generic_string();
    // A model brings the files it names, so it gets a folder of its own.
    const std::string extension = lower(from.extension().string());
    const bool model = extension == ".obj" || extension == ".gltf";
    const std::string stem = tools::safe_name(from.stem().string());
    fs::path folder = model ? fs::path("models") / stem : fs::path(extension == ".glb" ? "models" : "files");
    std::string name = stem + extension;
    const std::string content = read_text(from);
    for (int n = 2; fs::exists(folder_ / folder / name, error) && read_text(folder_ / folder / name) != content; ++n) {
        if (model) folder = fs::path("models") / std::format("{}-{}", stem, n);
        else name = std::format("{}-{}{}", stem, n, extension);
    }
    fs::create_directories(folder_ / folder, error);
    if (error) return fail("{} cannot be created: {}", (folder_ / folder).string(), error.message());
    if (model)
        for (fs::directory_iterator it(from.parent_path(), error), end; !error && it != end; it.increment(error)) {
            const std::string e = lower(it->path().extension().string());
            if (e == ".mtl" || e == ".bin" || e == ".png" || e == ".tga") fs::copy_file(it->path(), folder_ / folder / it->path().filename(), fs::copy_options::overwrite_existing, error);
        }
    fs::copy_file(from, folder_ / folder / name, fs::copy_options::overwrite_existing, error);
    if (error) return fail("{} cannot be copied: {}", from.string(), error.message());
    return (folder / name).generic_string();
}

// ---- XML -------------------------------------------------------------------------------------------------------------
std::string readable_selector(std::string_view selector) {
    std::string out;
    for (std::size_t at = 0; at <= selector.size();) {
        const auto end = std::min(selector.find(" > ", at), selector.size());
        std::string_view part = selector.substr(at, end - at);
        if (const auto open = part.find('='); part.ends_with(']') && open != part.npos) part = part.substr(open + 1, part.size() - open - 2);
        if (!out.empty()) out += " > ";
        out += part;
        at = end + 3;
    }
    return out;
}
std::vector<std::string> selectors(const std::vector<XmlNode>& nodes) {
    std::vector<std::string> out;
    std::vector<std::string> open;
    std::map<std::string, int> seen;
    for (const auto& node : nodes) {
        std::string text = node.name;
        for (const auto& [key, value] : node.attributes)
            if (const std::string k = lower(key); k == "name" || k == "id") {
                text += std::format("[{}={}]", key, value);
                break;
            }
        open.resize(node.depth);
        const std::string full = (open.empty() ? "" : open.back() + " > ") + text;
        const int number = ++seen[full];
        out.push_back(number == 1 ? full : std::format("{}#{}", full, number));
        open.push_back(out.back());
    }
    return out;
}

std::string to_text(const std::vector<XmlNode>& nodes) {
    const auto escaped = [](std::string_view text) {
        std::string out;
        for (const char c : text) {
            if (c == '&') out += "&amp;";
            else if (c == '<') out += "&lt;";
            else if (c == '>') out += "&gt;";
            else if (c == '"') out += "&quot;";
            else out += c;
        }
        return out;
    };
    std::string out = "<?xml version=\"1.0\"?>\n";
    std::vector<std::string> open;
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        for (; open.size() > nodes[i].depth; open.pop_back()) out += std::string(2 * (open.size() - 1), ' ') + "</" + open.back() + ">\n";
        out += std::string(std::size_t{2} * nodes[i].depth, ' ') + "<" + nodes[i].name;
        for (const auto& [key, value] : nodes[i].attributes) out += " " + key + "=\"" + escaped(value) + "\"";
        const bool leaf = i + 1 == nodes.size() || nodes[i + 1].depth <= nodes[i].depth;
        out += leaf ? "/>\n" : ">\n";
        if (!leaf) open.push_back(nodes[i].name);
    }
    for (; !open.empty(); open.pop_back()) out += std::string(2 * (open.size() - 1), ' ') + "</" + open.back() + ">\n";
    return out;
}

// ---- building --------------------------------------------------------------------------------------------------------
Result<std::array<std::string, 3>> scene_files(const Library& library, std::string_view zit) {
    const auto data = library.load(zit);
    if (!data) return std::unexpected(data.error());
    const auto scene = read_scene_file(data->bytes);
    if (!scene) return fail("{}: {}", zit, scene.error());
    std::array<std::string, 3> out;
    const std::array<const std::string*, 3> names{&scene->textures, &scene->geometry, &scene->instances};
    for (std::size_t i = 0; i < 3; ++i) {
        const auto* item = library.find(folder_part(zit) + "/" + leaf_part(normal_path(*names[i])));
        if (!item) return fail("{} names {}, which is missing", zit, *names[i]);
        out[i] = item->path;
    }
    return out;
}

namespace {
// The program opens the .xml (seen in a run); the .xbf beside it is the compiled form. A mod gets both, and changes name the .xml.
std::string with_extension(std::string_view path, std::string_view extension) { return std::string(path.substr(0, path.rfind('.'))) + std::string(extension); }
bool is_xbf(std::string_view path) { return lower(path).ends_with(".xbf"); }
} // namespace

std::vector<const Edit*> Overlay::edits_of(std::string_view path) const {
    std::string wanted = normal_path(path);
    if (is_xbf(wanted)) wanted = with_extension(wanted, ".xml");
    std::vector<const Edit*> out;
    for (const auto& e : edits_) {
        const std::string file = normal_path(e.file);
        bool mine = file == wanted;
        if (e.kind == EditKind::Model) {
            mine = false;
            if (folder_part(file) == folder_part(wanted))
                if (const auto files = scene_files(library_, e.file)) mine = std::ranges::any_of(*files, [&](const std::string& f) { return normal_path(f) == wanted; });
        }
        if (mine) out.push_back(&e);
    }
    return out;
}

bool Overlay::changes(std::string_view path) const { return !edits_of(path).empty(); }

std::string Overlay::fingerprint(std::string_view path) const {
    std::string out;
    for (const Edit* e : edits_of(path)) {
        out += to_json(*e).dump(-1, ' ', false, json::error_handler_t::replace);
        const bool names_file = e->kind == EditKind::Texture || e->kind == EditKind::Model || e->kind == EditKind::File || e->kind == EditKind::XmlText;
        std::error_code error;
        if (names_file) out += std::format("@{}", fs::last_write_time(folder_ / e->value, error).time_since_epoch().count());
    }
    return out;
}

std::set<std::string> Overlay::changed_files() const {
    std::set<std::string> out;
    for (const auto& e : edits_) {
        if (e.kind == EditKind::Model) {
            if (const auto files = scene_files(library_, e.file)) out.insert(files->begin(), files->end());
            continue;
        }
        const auto* item = library_.find(file_part(e.file));
        const std::string file = item ? item->path : file_part(e.file);
        out.insert(file);
        if (e.kind == EditKind::XmlValue || e.kind == EditKind::XmlText) {
            const std::string compiled = with_extension(file, ".xbf");
            const auto* other = library_.find(compiled);
            out.insert(other ? other->path : compiled);
        }
    }
    return out;
}

Result<Data> Overlay::load(std::string_view path) {
    const auto edits = edits_of(path);
    if (edits.empty()) {
        // An archive changes with its entries.
        const std::string prefix = normal_path(path) + "|";
        std::map<std::size_t, Blob> entries;
        std::string mark;
        const bool any = path.find('|') == path.npos && std::ranges::any_of(edits_, [&](const Edit& e) { return normal_path(e.file).starts_with(prefix); });
        if (!any) return library_.load(path);
        for (const auto& e : edits_) {
            if (!normal_path(e.file).starts_with(prefix)) continue;
            const auto* item = library_.find(e.file);
            if (!item) return fail("{} is not in the installation", e.file);
            const auto content = load(item->path);
            if (!content) return content;
            entries[item->entry] = {content->bytes.begin(), content->bytes.end()};
            mark += fingerprint(item->path);
        }
        auto& cached = cache_[normal_path(path)];
        if (cached.fingerprint == mark && cached.data.owner) return cached.data;
        const auto original = library_.load(path);
        if (!original) return original;
        auto built = replace_entries(original->bytes, entries);
        if (!built) return fail("{}: {}", path, built.error());
        cached = {mark, Data::of(std::move(*built))};
        return cached.data;
    }
    const std::string key = normal_path(path), mark = fingerprint(path);
    if (const auto it = cache_.find(key); it != cache_.end() && it->second.fingerprint == mark) return it->second.data;
    auto data = build(path, edits);
    if (!data) return data;
    cache_[key] = {mark, *data};
    return data;
}

Result<std::vector<Picture>> Overlay::picture(const std::string& file, PixelFormat format, bool keep_format) {
    if (!inside(file)) return fail("the picture {} is not in the project", file);
    std::error_code error;
    const auto time = fs::last_write_time(folder_ / file, error);
    auto& cached = pictures_[std::format("{}/{}/{}", file, int(format), keep_format)];
    if (!cached.second.empty() && cached.first == time) return cached.second;
    const auto image = read_picture(folder_ / file);
    if (!image) return std::unexpected(image.error());
    const Image ready = power_of_two(*image);
    const auto needed = format_for(ready);
    // A picture without transparency gains nothing from the larger formats; DXT3 stays when the original has it.
    const auto chosen = !keep_format || needed == PixelFormat::Dxt1 || format == PixelFormat::Dxt1 ? needed : format;
    auto levels = make_levels(ready, chosen);
    if (!levels) return fail("{}: {}", file, levels.error());
    cached = {time, *levels};
    return cached.second;
}

std::string Overlay::add_models(std::string_view path, const std::vector<const Edit*>& edits, Blob& file) {
    // A model uses numbers of materials that depend on the .txr, so all three files are made together.
    const Edit* first = nullptr;
    for (const Edit* e : edits)
        if (e->kind == EditKind::Model && !first) first = e;
    if (!first) return {};
    const auto files = scene_files(library_, first->file);
    if (!files) return files.error();
    SceneFiles scene;
    Blob* const parts[] = {&scene.textures, &scene.geometry, &scene.instances};
    std::size_t mine = 0;
    for (std::size_t i = 0; i < 3; ++i) {
        const auto data = library_.load((*files)[i]);
        if (!data) return data.error();
        parts[i]->assign(data->bytes.begin(), data->bytes.end());
        if (normal_path((*files)[i]) == normal_path(path)) mine = i;
    }
    *parts[mine] = std::move(file); // with its other changes; they never touch the number of materials
    for (const Edit* e : edits) {
        if (e->kind != EditKind::Model) continue;
        if (!inside(e->value)) return std::format("the model {} is not in the project", e->value);
        auto model = import_model(folder_ / e->value, e->scale.value_or(1));
        if (!model) return model.error();
        model->name = e->name;
        const auto collision = e->collision == "box" ? Collision::Box : e->collision == "hull" ? Collision::Hull : Collision::None;
        if (auto error = add_model(scene, *model, e->position.value_or(Vec3{}), e->rotation.value_or(Quat{0, 0, 0, 1}), collision); !error.empty()) return std::format("{}: {}", e->name, error);
    }
    file = std::move(*parts[mine]);
    return {};
}

Result<Data> Overlay::build(std::string_view path, const std::vector<const Edit*>& edits) {
    const auto located = [&](std::string_view error) { return fail("{}: {}", path, error); };
    // The user's own version of the file comes first.
    Blob file;
    const Edit* whole = nullptr;
    for (const Edit* e : edits)
        if (e->kind == EditKind::File || e->kind == EditKind::XmlText) whole = e;
    const std::string extension = lower(path.substr(std::min(path.rfind('.'), path.size())));
    const bool xml = extension == ".xml" || extension == ".xbf";
    const std::string source = xml ? with_extension(path, ".xml") : std::string(path);
    if (whole) {
        if (!inside(whole->value)) return located("the file of the change is not in the project");
        const std::string content = read_text(folder_ / whole->value);
        if (content.empty()) return located(std::format("{} is empty or missing", whole->value));
        file.assign(content.begin(), content.end());
    } else {
        const auto original = library_.load(source);
        if (!original) return std::unexpected(original.error());
        file.assign(original->bytes.begin(), original->bytes.end());
    }
    if (xml) {
        const std::string_view text(reinterpret_cast<const char*>(file.data()), file.size());
        auto nodes = read_xml(text);
        if (!nodes) return located(nodes.error());
        const auto names = selectors(*nodes);
        bool changed = false;
        for (const Edit* e : edits) {
            if (e->kind != EditKind::XmlValue) continue;
            const auto at = std::ranges::find(names, e->element);
            if (at == names.end()) return located(std::format("there is no element {}", e->element));
            auto& attributes = (*nodes)[static_cast<std::size_t>(at - names.begin())].attributes;
            const auto it = std::ranges::find(attributes, e->name, &std::pair<std::string, std::string>::first);
            if (it == attributes.end()) attributes.emplace_back(e->name, e->value);
            else it->second = e->value;
            changed = true;
        }
        if (extension == ".xml") {
            if (!changed) return Data::of(std::move(file));
            const std::string out = to_text(*nodes);
            return Data::of({out.begin(), out.end()});
        }
        auto compiled = write_xbf(*nodes);
        if (!compiled) return located(compiled.error());
        return Data::of(std::move(*compiled));
    }
    for (const Edit* e : edits) {
        std::string error;
        const InstanceChange instance{e->position, e->rotation, std::nullopt};
        const LightChange light{e->position, e->direction, e->inner_angle, e->outer_angle, e->range, e->strength, e->color};
        switch (e->kind) {
        case EditKind::Texture: {
            // The format of the picture that is replaced decides between DXT3 and DXT5.
            PixelFormat format = PixelFormat::Dxt5;
            bool keep = false;
            if (const auto old = tools::identify(file, leaf_part(path)) == Kind::Texture ? read_texture_file(file) : Result<TextureFile>(TextureFile{}); old)
                for (const auto& t : old->textures)
                    if (t.id == e->target.id && !t.levels.empty()) format = t.levels[0].format, keep = format == PixelFormat::Dxt3 || format == PixelFormat::Dxt5;
            const auto levels = picture(e->value, format, keep);
            error = levels ? replace_texture(file, e->target, *levels) : levels.error();
            break;
        }
        case EditKind::Material: error = change_material(file, e->target, {e->color, e->texture}); break;
        case EditKind::Instance:
        case EditKind::InstanceCopy: {
            InstanceChange change = instance;
            // The bounds follow the object; without its geometry in this scene they move along.
            const auto parsed = read_instance_file(file);
            if (!parsed) return located(parsed.error());
            std::uint32_t copy = 0;
            for (const auto& i : parsed->instances) {
                if (i.id != e->target.id || copy++ != e->target.copy) continue;
                const Vec3 p = e->position.value_or(i.position);
                const Quat q = e->rotation.value_or(i.rotation);
                std::optional<Box> box;
                if (const auto geo = library_.load(with_extension(path, ".geo")))
                    if (const auto shapes = read_geometry_file(geo->bytes))
                        for (const auto& g : shapes->geometry)
                            if (g.id == i.geometry) box = placed_bounds(g, p, q);
                if (!box) {
                    const Vec3 half{(i.bounds.max.x - i.bounds.min.x) / 2, (i.bounds.max.y - i.bounds.min.y) / 2, (i.bounds.max.z - i.bounds.min.z) / 2};
                    // A turned box fits into a sphere around its centre.
                    const float r = e->rotation ? std::sqrt(half.x * half.x + half.y * half.y + half.z * half.z) : 0;
                    const Vec3 h{std::max(half.x, r), std::max(half.y, r), std::max(half.z, r)};
                    const Vec3 c{i.bounds.min.x + half.x + p.x - i.position.x, i.bounds.min.y + half.y + p.y - i.position.y, i.bounds.min.z + half.z + p.z - i.position.z};
                    box = Box{{c.x - h.x, c.y - h.y, c.z - h.z}, {c.x + h.x, c.y + h.y, c.z + h.z}};
                }
                change.bounds = box;
            }
            error = e->kind == EditKind::Instance ? change_instance(file, e->target, change) : copy_instance(file, e->target, e->name, change);
            break;
        }
        case EditKind::InstanceRemove: error = hide_instance(file, e->target); break;
        case EditKind::Light: error = change_light(file, e->target, light); break;
        case EditKind::LightCopy: error = copy_light(file, e->target, e->name, light); break;
        case EditKind::LightRemove: error = remove_light(file, e->target); break;
        case EditKind::Point: error = change_point(file, e->target, {e->position, e->rotation}); break;
        case EditKind::Particle: error = change_particle_instance(file, e->target, {e->position, e->rotation}); break;
        default: break;
        }
        if (!error.empty()) return located(error);
    }
    if (const auto error = add_models(path, edits, file); !error.empty()) return located(error);
    return Data::of(std::move(file));
}

// ---- checks ----------------------------------------------------------------------------------------------------------
namespace {
bool good_id(const std::string& id) { // as mods.cpp wants it
    return !id.empty() && id.size() <= 64 && id[0] != '.' &&
           std::ranges::all_of(id, [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.'; });
}
std::optional<double> as_number(std::string_view text) {
    double value = 0;
    if (text.starts_with('+')) text.remove_prefix(1);
    const auto [end, code] = std::from_chars(text.data(), text.data() + text.size(), value);
    return code == std::errc{} && end == text.data() + text.size() ? std::optional(value) : std::nullopt;
}
// Reads a file with the parser for its kind.
std::string parse_error(Bytes data, const fs::path& name) {
    static const tools::Names names;
    const Kind kind = tools::identify(data, name);
    if (!tools::has_parser(kind)) return {};
    const auto result = tools::describe(kind, data, names, false);
    return result ? "" : result.error();
}
} // namespace

std::vector<Problem> validate(const Library& library, const Project& project) {
    std::vector<Problem> out;
    const auto& state = project.state();
    const auto error = [&](const std::string& file, std::string text) { out.push_back({true, file, std::move(text)}); };
    const auto warning = [&](const std::string& file, std::string text) { out.push_back({false, file, std::move(text)}); };
    if (!good_id(state.id)) error("", "The id of the mod may have only small letters, digits, \"-\", \"_\" and \".\".");
    if (state.edits.empty()) warning("", "The project changes nothing yet.");
    Overlay overlay(library, project.folder());
    overlay.set(state.edits);
    std::map<std::string, std::vector<XmlNode>> documents;
    for (const auto& e : state.edits) {
        const Library::Item* item = library.find(e.file);
        if (!item) {
            if (e.kind == EditKind::File) warning(e.file, "The game has no file of this name, so it may never be read.");
            else error(e.file, "The installation has no such file.");
            continue;
        }
        if (e.kind == EditKind::XmlValue) {
            auto [it, fresh] = documents.try_emplace(normal_path(e.file));
            if (fresh)
                if (const auto data = library.load(*item))
                    if (auto nodes = read_xml({reinterpret_cast<const char*>(data->bytes.data()), data->bytes.size()})) it->second = std::move(*nodes);
            const auto names = selectors(it->second);
            const auto at = std::ranges::find(names, e.element);
            if (at == names.end()) continue; // building reports it
            const auto& node = it->second[static_cast<std::size_t>(at - names.begin())];
            const auto text = [&](std::string_view key) -> std::optional<std::string> {
                for (const auto& [k, v] : node.attributes)
                    if (k == key) return v;
                return std::nullopt;
            };
            const auto old = text(e.name);
            if (!old) warning(e.file, std::format("{}: the game's file has no attribute {} there.", e.element, e.name));
            const auto was = old ? as_number(*old) : std::nullopt, now = as_number(e.value);
            if (was && !now) error(e.file, std::format("{}: {} was the number {} and is now \"{}\".", e.element, e.name, *old, e.value));
            if (now && e.name == "Value") {
                const auto low = text("Min"), high = text("Max");
                const auto l = low ? as_number(*low) : std::nullopt, h = high ? as_number(*high) : std::nullopt;
                if ((l && *now < *l) || (h && *now > *h)) warning(e.file, std::format("{}: {} is outside of {} to {}, which the game's menu allows.", e.element, e.value, low.value_or("?"), high.value_or("?")));
            }
        }
        if (e.kind == EditKind::Texture) {
            const auto image = read_picture(project.folder() / e.value);
            if (!image) continue;
            if (!std::has_single_bit(image->width) || !std::has_single_bit(image->height))
                warning(e.file, std::format("{}: {}x{} becomes {}x{}, because sides must be powers of two.", e.value, image->width, image->height, power_of_two(*image).width, power_of_two(*image).height));
        }
    }
    for (const auto& file : overlay.changed_files()) {
        const auto data = overlay.load(file);
        if (!data) {
            error(file, data.error());
            continue;
        }
        if (const auto text = parse_error(data->bytes, file); !text.empty()) error(file, "The finished file cannot be read back: " + text);
    }
    return out;
}

std::vector<Problem> validate_mod(const fs::path& folder, const Library* library) {
    std::vector<Problem> out;
    const auto error = [&](const std::string& file, std::string text) { out.push_back({true, file, std::move(text)}); };
    const auto warning = [&](const std::string& file, std::string text) { out.push_back({false, file, std::move(text)}); };
    const json info = json::parse(read_text(folder / "mod.json"), nullptr, false);
    if (!info.is_object()) error("mod.json", "It is missing or damaged.");
    else if (const auto id = info.find("id"); id == info.end() || !id->is_string() || !good_id(id->get<std::string>()))
        error("mod.json", "It has no usable \"id\": small letters, digits, \"-\", \"_\" and \".\".");
    std::error_code code;
    std::vector<fs::path> files;
    for (fs::recursive_directory_iterator it(folder / "files", code), end; !code && it != end; it.increment(code))
        if (it->is_regular_file(code)) files.push_back(it->path());
    std::ranges::sort(files);
    if (files.empty()) error("files", "The folder is missing or empty.");
    for (const auto& path : files) {
        const std::string name = path.lexically_relative(folder / "files").generic_string(), extension = lower(path.extension().string());
        if (extension == ".exe" || extension == ".dll") {
            error(name, "A mod may not replace programs.");
            continue;
        }
        const auto data = tools::MappedFile::open(path);
        if (!data) {
            error(name, data.error());
            continue;
        }
        if (const auto text = parse_error(data->bytes(), path); !text.empty()) error(name, text);
        if (library && !library->find(name)) warning(name, "The game has no file of this name.");
        if (extension == ".xbf" && std::ranges::none_of(files, [&](const fs::path& f) { return normal_path(f.string()) == normal_path(with_extension(path.string(), ".xml")); }))
            warning(name, "The game reads the .xml beside it, which is missing here.");
        if (extension == ".xml") {
            fs::path compiled;
            for (const auto& other : files)
                if (normal_path(other.string()) == normal_path(with_extension(path.string(), ".xbf"))) compiled = other;
            if (compiled.empty()) continue;
            const auto xbf = tools::MappedFile::open(compiled);
            const auto a = xbf ? read_xbf(xbf->bytes()) : fail("unreadable");
            const auto b = read_xml({reinterpret_cast<const char*>(data->bytes().data()), data->bytes().size()});
            if (a && b)
                if (const auto difference = compare_xml(*a, *b); !difference.empty()) warning(name, "The compiled .xbf beside it differs: " + difference);
        }
    }
    return out;
}

// ---- export ----------------------------------------------------------------------------------------------------------
std::string write_zip(const fs::path& to, const std::vector<std::pair<std::string, Blob>>& files) {
    Writer out, directory;
    for (const auto& [name, data] : files) {
        if (data.size() > 0x7fffffff || out.out.size() > 0xf0000000) return "the mod is too large for a .zip";
        uLongf size = compressBound(data.size());
        Blob packed(size);
        z_stream z{};
        if (deflateInit2(&z, 6, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY) != Z_OK) return "zlib does not work";
        z.next_in = const_cast<Bytef*>(data.data()), z.avail_in = static_cast<uInt>(data.size());
        z.next_out = packed.data(), z.avail_out = static_cast<uInt>(packed.size());
        const int code = deflate(&z, Z_FINISH);
        packed.resize(z.total_out);
        deflateEnd(&z);
        if (code != Z_STREAM_END) return name + " cannot be compressed";
        const auto offset = static_cast<std::uint32_t>(out.out.size());
        const auto common = [&](Writer& w) { // from the needed version to the length of the extra field
            w.put(std::uint16_t{20}).put(std::uint16_t{0x800}).put(std::uint16_t{8}).put(std::uint32_t{0x5a210000}); // UTF-8, deflate, 1 January 2025
            w.put(static_cast<std::uint32_t>(crc32(0, data.data(), static_cast<uInt>(data.size()))));
            w.put(static_cast<std::uint32_t>(packed.size())).put(static_cast<std::uint32_t>(data.size())).put(static_cast<std::uint16_t>(name.size())).put(std::uint16_t{0});
        };
        const Bytes text{reinterpret_cast<const std::uint8_t*>(name.data()), name.size()};
        out.put(std::uint32_t{0x04034b50});
        common(out);
        out.bytes(text).bytes(packed);
        directory.put(std::uint32_t{0x02014b50}).put(std::uint16_t{20});
        common(directory);
        directory.put(std::uint16_t{0}).put(std::uint16_t{0}).put(std::uint16_t{0}).put(std::uint32_t{0}).put(offset).bytes(text);
    }
    const auto start = static_cast<std::uint32_t>(out.out.size()), count = static_cast<std::uint32_t>(files.size());
    out.bytes(directory.out);
    out.put(std::uint32_t{0x06054b50}).put(std::uint32_t{0}).put(static_cast<std::uint16_t>(count)).put(static_cast<std::uint16_t>(count));
    out.put(static_cast<std::uint32_t>(directory.out.size())).put(start).put(std::uint16_t{0});
    if (!write_file_atomic(to, {reinterpret_cast<const char*>(out.out.data()), out.out.size()})) return std::format("{} cannot be written", to.string());
    return {};
}

Result<std::vector<std::string>> export_mod(const Library& library, const Project& project, const fs::path& to) {
    std::error_code error;
    if (below(to, library.root())) return fail("the mod must not lie in the folder of the game, which is never changed");
    const auto& state = project.state();
    if (!good_id(state.id)) return fail("the id of the mod is not usable");
    if (state.edits.empty()) return fail("the project changes nothing yet");
    Overlay overlay(library, project.folder());
    overlay.set(state.edits);
    std::vector<std::pair<std::string, Blob>> files;
    json info{{"id", state.id}, {"name", state.name}, {"version", state.version}, {"author", state.author}, {"description", state.description}, {"native", XMN_VERSION}};
    const std::string text = info.dump(2, ' ', false, json::error_handler_t::replace) + "\n";
    files.emplace_back("mod.json", Blob(text.begin(), text.end()));
    for (const auto& file : overlay.changed_files()) {
        const auto data = overlay.load(file);
        if (!data) return std::unexpected(data.error());
        files.emplace_back("files/" + file, Blob(data->bytes.begin(), data->bytes.end()));
    }
    std::vector<std::string> names;
    for (const auto& [name, data] : files) names.push_back(name);
    if (lower(to.extension().string()) == ".zip") {
        if (auto problem = write_zip(to, files); !problem.empty()) return std::unexpected(problem);
        return names;
    }
    // An older export of the same mod is replaced; any other folder with content is left alone.
    if (fs::exists(to, error) && !fs::is_empty(to, error)) {
        const json old = json::parse(read_text(to / "mod.json"), nullptr, false);
        if (!old.is_object() || old.value("id", "") != state.id) return fail("{} is not empty", to.string());
        fs::remove_all(to / "files", error);
    }
    for (const auto& [name, data] : files) {
        fs::create_directories((to / name).parent_path(), error);
        if (!write_file_atomic(to / name, {reinterpret_cast<const char*>(data.data()), data.size()})) return fail("{} cannot be written", (to / name).string());
    }
    return names;
}
} // namespace xmn::editor
