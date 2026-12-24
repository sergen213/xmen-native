#include "editor/level.h"

#include <algorithm>

namespace xmn::editor {
using namespace formats;
namespace {
template <class T> Target target_of(const std::vector<T>& list, std::size_t index) {
    Target t{list[index].id, 0};
    for (std::size_t i = 0; i < index; ++i) t.copy += list[i].id == t.id;
    return t;
}
template <class T> std::unordered_map<std::uint32_t, std::size_t> index_of(const std::vector<T>& list) {
    std::unordered_map<std::uint32_t, std::size_t> out;
    for (std::size_t i = 0; i < list.size(); ++i) out.try_emplace(list[i].id, i);
    return out;
}
} // namespace

Look look_of(const Material& m) {
    Look look;
    look.two_sided = m.flags & 0x00020000;
    look.decal = m.flags & 0x100;
    if (m.shader.size() > 2) {
        constexpr Blending modes[] = {Blending::Faint, Blending::Add, Blending::Subtract, Blending::Mix};
        if (m.shader[2] < 4) look.blending = modes[m.shader[2]];
    }
    return look;
}

Target Scene::target_of_instance(std::size_t i) const { return target_of(instances.instances, i); }
Target Scene::target_of_light(std::size_t i) const { return target_of(data.lights, i); }
Target Scene::target_of_point(std::size_t i) const { return target_of(data.points, i); }
Target Scene::target_of_particle(std::size_t i) const { return target_of(data.particle_instances, i); }
Target Scene::target_of_texture(std::size_t i) const { return target_of(textures.textures, i); }
Target Scene::target_of_material(std::size_t i) const { return target_of(textures.materials, i); }

// ---- collision -------------------------------------------------------------------------------------------------------
namespace {
struct Place { Vec3 position; Quat rotation{0, 0, 0, 1}; };
Place operator*(const Place& a, const Place& b) { return {rotate(a.rotation, b.position) + a.position, multiply(a.rotation, b.rotation)}; }

Quat from_axes(const Vec3& x, const Vec3& y, const Vec3& z) {
    const float trace = x.x + y.y + z.z;
    if (trace > 0) return normalized({y.z - z.y, z.x - x.z, x.y - y.x, 1 + trace});
    if (x.x > y.y && x.x > z.z) return normalized({1 + x.x - y.y - z.z, x.y + y.x, z.x + x.z, y.z - z.y});
    if (y.y > z.z) return normalized({x.y + y.x, 1 + y.y - x.x - z.z, y.z + z.y, z.x - x.z});
    return normalized({z.x + x.z, y.z + z.y, 1 + z.z - x.x - y.y, x.y - y.x});
}

Result<Mesh> mesh_of(Bytes tgpt) { // the parser reads meshes only as part of a geometry
    Writer header;
    header.out.resize(68);
    Writer w;
    w.chunk(tag("TGHD"), header.out).chunk(tag("TGPT"), tgpt);
    auto geometry = read_geometry(w.out);
    if (!geometry) return std::unexpected(geometry.error());
    if (geometry->levels.empty()) return fail("no mesh");
    return std::move(geometry->levels[0]);
}

void read_shapes(Bytes data, Place place, std::vector<Body>& out, int depth) {
    const auto list = split_chunks(data);
    if (!list || depth > 8) return;
    for (const auto& [name, chunk] : list->chunks) {
        Reader in(chunk);
        Body body;
        body.kind = name;
        body.position = place.position, body.rotation = place.rotation;
        switch (name) {
        case tag("HR1D"): { // properties of the body, with its place
            in.skip(4);
            const Place own{in.get<Vec3>(), normalized(in.get<Quat>())};
            if (in.ok()) place = place * own;
            break;
        }
        case tag("HRBD"):
        case tag("HMOS"):
        case tag("HTMS"):
        case tag("HLIS"):
        case tag("HCLS"):
        case tag("HCFS"):
        case tag("HCTS"): read_shapes(chunk, place, out, depth + 1); break;
        case tag("HC1S"): { // moves the shape behind it
            const auto offset = in.get<Vec3>();
            if (in.ok()) place = place * Place{offset, {0, 0, 0, 1}};
            break;
        }
        case tag("HC2S"): { // turns and moves it: where the three axes go, then the place
            const auto x = in.get<Vec3>(), y = in.get<Vec3>(), z = in.get<Vec3>(), offset = in.get<Vec3>();
            if (in.ok()) place = place * Place{offset, from_axes(x, y, z)};
            break;
        }
        case tag("HBOS"):
            body.half = in.get<Vec3>();
            if (in.ok()) out.push_back(std::move(body));
            break;
        case tag("HSPS"):
            body.radius = in.f32();
            if (in.ok()) out.push_back(std::move(body));
            break;
        case tag("HCAS"):
        case tag("HCYS"):
            body.from = in.get<Vec3>(), body.to = in.get<Vec3>(), body.radius = in.f32();
            if (in.ok()) out.push_back(std::move(body));
            break;
        case tag("HCOS"): {
            const std::size_t points = in.u16(), planes = in.u16();
            in.skip(4);
            body.points = in.array<Vec3>(points);
            struct Plane { Vec3 normal; float distance; };
            const auto sides = in.array<Plane>(planes);
            if (!in.ok()) break;
            for (const auto& side : sides) { // the corners of each side, in order around its middle
                std::vector<std::uint32_t> on;
                Vec3 middle;
                for (std::uint32_t i = 0; i < body.points.size(); ++i)
                    if (std::abs(dot(side.normal, body.points[i]) + side.distance) < 0.01f) on.push_back(i), middle = middle + body.points[i];
                if (on.size() < 3) continue;
                middle = xmn::editor::operator*(middle, 1 / float(on.size()));
                const Vec3 u = unit(body.points[on[0]] - middle), v = cross(side.normal, u);
                std::ranges::sort(on, {}, [&](std::uint32_t i) { return std::atan2(dot(body.points[i] - middle, v), dot(body.points[i] - middle, u)); });
                for (std::size_t i = 2; i < on.size(); ++i) body.faces.push_back({on[0], on[i - 1], on[i]});
            }
            out.push_back(std::move(body));
            break;
        }
        case tag("HBVS"): // with Havok's search tree
        case tag("HT2S"): // with a surface number for each face
            body.mesh = in.u32();
            if (in.ok()) out.push_back(std::move(body));
            break;
        case tag("HT1S"): read_shapes(chunk, place, out, depth + 1); break;
        case tag("TGPT"): { // a mesh only for collision
            const auto mesh = mesh_of(chunk);
            if (!mesh) break;
            body.points = mesh->positions;
            for (const auto& f : mesh->faces) body.faces.push_back({f.vertex[0], f.vertex[1], f.vertex[2]});
            out.push_back(std::move(body));
            break;
        }
        default: break;
        }
    }
}
} // namespace

Result<std::vector<std::vector<Body>>> read_bodies(Bytes geo) {
    const auto form = open_container(geo, tag("FORM"));
    if (!form) return std::unexpected(form.error());
    const auto list = split_chunks(form->body);
    if (!list) return std::unexpected(list.error());
    std::vector<std::vector<Body>> out;
    for (const auto& [name, data] : list->chunks) {
        if (name != tag("TGEO")) continue;
        auto& bodies = out.emplace_back();
        const auto parts = split_chunks(data);
        if (!parts) continue;
        for (const auto& part : parts->chunks)
            if (part.tag == tag("HRBM")) read_shapes(part.data, {}, bodies, 0);
    }
    return out;
}

// ---- levels ----------------------------------------------------------------------------------------------------------
namespace {
// Reads one file of a scene. Files with only an empty FORM are normal.
std::string read_file(Scene& s, Scene::File kind, Overlay& overlay) {
    const std::string& path = s.files[kind];
    s.marks[kind] = overlay.fingerprint(path);
    ++s.versions[kind];
    const auto data = overlay.load(path);
    if (!data) return data.error();
    const auto take = [&](auto result, auto& into) -> std::string {
        if (!result) return path + ": " + result.error();
        into = std::move(*result);
        return {};
    };
    switch (kind) {
    case Scene::Textures: {
        auto error = take(read_texture_file(data->bytes), s.textures);
        s.texture_index = index_of(s.textures.textures);
        return error;
    }
    case Scene::Geometry: {
        auto error = take(read_geometry_file(data->bytes), s.geometry);
        if (error.empty()) error = take(read_bodies(data->bytes), s.bodies);
        s.geometry_index = index_of(s.geometry.geometry);
        return error;
    }
    case Scene::Instances: return take(read_instance_file(data->bytes), s.instances);
    case Scene::Values: {
        auto error = take(read_scene_data(data->bytes), s.data);
        if (error.empty()) error = take(read_light_reach(data->bytes), s.light_reach);
        s.light_reach.resize(s.data.lights.size());
        return error;
    }
    case Scene::Navigation: return take(read_navigation_file(data->bytes), s.grids);
    case Scene::Animations: return take(read_animation_file(data->bytes), s.animations);
    default: return {};
    }
}

Result<Scene> read_scene(const Library& library, Overlay& overlay, const std::string& zit, std::vector<std::string>& problems) {
    const auto data = overlay.load(zit);
    if (!data) return std::unexpected(data.error());
    const auto names = read_scene_file(data->bytes);
    if (!names) return fail("{}: {}", zit, names.error());
    Scene s;
    s.path = zit;
    s.name = leaf_part(zit).substr(0, leaf_part(zit).rfind('.'));
    const std::array<const std::string*, Scene::FileCount> list{&names->textures, &names->geometry, &names->instances, &names->data, &names->navigation, &names->animations};
    for (std::size_t i = 0; i < Scene::FileCount; ++i) {
        if (list[i]->empty()) continue;
        const auto* item = library.find(folder_part(zit) + "/" + leaf_part(normal_path(*list[i])));
        if (!item) {
            problems.push_back(std::format("{} names {}, which is missing", zit, *list[i]));
            continue;
        }
        s.files[i] = item->path;
        if (auto error = read_file(s, Scene::File(i), overlay); !error.empty()) problems.push_back(error);
    }
    return s;
}

// Where most objects are. Skies and distant mountains would make a level look tiny.
void find_bounds(Level& level) {
    std::array<std::vector<float>, 3> low, high;
    for (const auto& s : level.scenes) {
        if (s.support) continue;
        for (const auto& i : s.instances.instances) {
            if (!is_visible(i) || is_helper(i.type) || level.geometry(std::size_t(&s - level.scenes.data()), i.geometry).scene < 0) continue;
            for (std::size_t a = 0; a < 3; ++a) low[a].push_back((&i.bounds.min.x)[a]), high[a].push_back((&i.bounds.max.x)[a]);
        }
    }
    level.bounds = {{-10, -10, -10}, {10, 10, 10}};
    if (low[0].empty()) return;
    for (std::size_t a = 0; a < 3; ++a) {
        std::ranges::sort(low[a]), std::ranges::sort(high[a]);
        const std::size_t cut = low[a].size() / 12;
        (&level.bounds.min.x)[a] = low[a][cut], (&level.bounds.max.x)[a] = std::max(high[a][high[a].size() - 1 - cut], low[a][cut] + 1);
    }
}
} // namespace

bool is_helper(std::uint32_t type) {
    static const auto helpers = [] {
        std::vector<std::uint32_t> out;
        for (const char* name : {"Trigger", "AISpawn", "Spawn", "MobSpawn", "StormSpawn", "TriggerHurt", "TriggerDoor", "TriggerNotify", "TriggerDeathPlane", "TriggerTeleport", "TriggerLevel", "TriggerWater",
                                 "EnableSplineTriggerCamera", "Oob180Trigger", "Floor", "Wall", "Ceiling", "AIOperationalRegion", "PointSound", "Objective", "CameraPoint", "AttachPt", "sound", "Sensor",
                                 "AIMeleeAttackGroup"})
            out.push_back(name_hash(name));
        return out;
    }();
    return std::ranges::contains(helpers, type);
}

Level::Found Level::geometry(std::size_t scene, std::uint32_t id) const {
    if (!id) return {};
    if (const auto it = scenes[scene].geometry_index.find(id); it != scenes[scene].geometry_index.end()) return {std::int32_t(scene), it->second};
    for (std::size_t s = 0; s < scenes.size(); ++s)
        if (const auto it = scenes[s].geometry_index.find(id); it != scenes[s].geometry_index.end()) return {std::int32_t(s), it->second};
    return {};
}
Level::Found Level::texture(std::size_t scene, std::uint32_t id) const {
    if (!id) return {};
    if (const auto it = scenes[scene].texture_index.find(id); it != scenes[scene].texture_index.end()) return {std::int32_t(scene), it->second};
    for (std::size_t s = 0; s < scenes.size(); ++s)
        if (const auto it = scenes[s].texture_index.find(id); it != scenes[s].texture_index.end()) return {std::int32_t(s), it->second};
    return {};
}

Result<Level> load_level(const Library& library, Overlay& overlay, const LevelInfo& info) {
    Level level;
    level.info = info;
    // The program loads the scene of the stage, Design.zit and VFX.zit.
    const std::string folder = normal_path(info.folder) + "/", stage = normal_path(info.folder.substr(info.folder.rfind('/') + 1)) + ".zit";
    std::vector<std::string> paths;
    for (const auto& item : library.items())
        if (item.kind == Kind::Scene && normal_path(item.path).starts_with(folder) && item.path.find('/', folder.size()) == item.path.npos) paths.push_back(item.path);
    std::ranges::stable_sort(paths, {}, [&](const std::string& p) { return lower(leaf_part(p)) != stage; });
    for (const auto& path : paths) {
        auto scene = read_scene(library, overlay, path, level.problems);
        if (scene) level.scenes.push_back(std::move(*scene));
        else level.problems.push_back(scene.error());
    }
    if (level.scenes.empty()) return fail("{} has no scene that can be read", info.name);
    // Things to pick up, weapons and the like lie in the scenes of assets/levels/Common.
    bool missing = false;
    for (std::size_t s = 0; s < level.scenes.size() && !missing; ++s)
        missing = std::ranges::any_of(level.scenes[s].instances.instances, [&](const Instance& i) { return i.geometry && level.geometry(s, i.geometry).scene < 0; });
    if (missing)
        for (const auto& item : library.items()) {
            if (item.kind != Kind::Scene || !normal_path(item.path).starts_with("assets/levels/common/")) continue;
            std::vector<std::string> ignored;
            if (auto scene = read_scene(library, overlay, item.path, ignored)) {
                scene->support = true;
                level.scenes.push_back(std::move(*scene));
            }
        }
    find_bounds(level);
    return level;
}

bool refresh_level(Level& level, Overlay& overlay) {
    bool changed = false;
    for (auto& s : level.scenes)
        for (std::size_t i = 0; i < Scene::FileCount; ++i) {
            if (s.files[i].empty() || overlay.fingerprint(s.files[i]) == s.marks[i]) continue;
            if (auto error = read_file(s, Scene::File(i), overlay); !error.empty()) level.problems.push_back(error);
            changed = true;
        }
    if (changed) find_bounds(level);
    return changed;
}

// ---- models ----------------------------------------------------------------------------------------------------------
bool is_model(Kind kind) { return kind == Kind::Geometry || kind == Kind::Character || kind == Kind::Scene; }

const Texture* Model::texture(std::uint32_t id) const {
    const auto it = std::ranges::find(textures, id, &Texture::id);
    return id && it != textures.end() ? &*it : nullptr;
}
const Skeleton* Model::skeleton(std::size_t g, std::size_t level) const {
    if (g >= geometry.size() || level >= geometry[g].levels.size()) return nullptr;
    const auto& mesh = geometry[g].levels[level];
    if (!mesh.skeleton.bones.empty()) return &mesh.skeleton;
    if (mesh.weights.empty()) return nullptr;
    for (const auto& other : geometry[g].levels)
        if (!other.skeleton.bones.empty()) return &other.skeleton;
    for (const auto& s : skeletons)
        if (s.model == geometry[g].id && s.bones.size() >= mesh.bone_pivots.size()) return &s;
    for (const auto& s : skeletons)
        if (s.bones.size() == mesh.bone_pivots.size()) return &s;
    return nullptr;
}

Result<Model> load_model(const Library& library, Overlay& overlay, std::string_view path) {
    const auto* item = library.find(path);
    if (!item) return fail("{} is not in the installation", path);
    const auto data = overlay.load(item->path);
    if (!data) return std::unexpected(data.error());
    Model model;
    model.path = item->path;
    if (item->kind == Kind::Character) {
        auto c = read_character(data->bytes);
        if (!c) return fail("{}: {}", path, c.error());
        model.geometry = std::move(c->geometry);
        model.textures = std::move(c->textures);
        model.instances = std::move(c->instances);
        return model;
    }
    std::array<std::string, 3> files; // textures, geometry, instances
    if (item->kind == Kind::Scene) {
        const auto names = scene_files(library, item->path);
        if (!names) return std::unexpected(names.error());
        files = *names;
    } else {
        files[1] = item->path;
        const std::string stem = item->path.substr(0, item->path.rfind('.'));
        for (const auto& [slot, extension] : {std::pair(0u, ".txr"), std::pair(2u, ".ins")})
            if (const auto* other = library.find(stem + extension)) files[slot] = other->path;
    }
    const auto geometry_data = overlay.load(files[1]);
    if (!geometry_data) return std::unexpected(geometry_data.error());
    auto geometry = read_geometry_file(geometry_data->bytes);
    if (!geometry) return fail("{}: {}", files[1], geometry.error());
    model.geometry = std::move(geometry->geometry);
    if (auto bodies = read_bodies(geometry_data->bytes)) model.bodies = std::move(*bodies);
    if (!files[0].empty())
        if (const auto d = overlay.load(files[0]))
            if (auto t = read_texture_file(d->bytes)) model.textures = std::move(t->textures), model.materials = std::move(t->materials);
    if (!files[2].empty())
        if (const auto d = overlay.load(files[2]))
            if (auto i = read_instance_file(d->bytes)) model.instances = std::move(i->instances), model.skeletons = std::move(i->skeletons);
    return model;
}

// ---- skeletons -------------------------------------------------------------------------------------------------------
Pose rest_pose(const Skeleton& skeleton) {
    Pose pose(skeleton.bones.size());
    for (std::size_t i = 0; i < pose.size(); ++i) pose[i].position = skeleton.bones[i].offset;
    return pose;
}

namespace {
std::vector<std::int32_t> bones_of(const Animation& animation, const Skeleton& skeleton) {
    std::unordered_map<std::uint32_t, std::int32_t> by_id;
    for (std::size_t i = 0; i < skeleton.bones.size(); ++i) {
        by_id.try_emplace(skeleton.bones[i].id, std::int32_t(i));
        by_id.try_emplace(name_hash(skeleton.bones[i].name), std::int32_t(i));
    }
    std::vector<std::int32_t> out;
    for (const auto& node : animation.nodes) {
        const auto it = by_id.find(name_hash(node.name));
        out.push_back(it == by_id.end() ? -1 : it->second);
    }
    return out;
}
Quat blended(const Quat& a, Quat b, float t) {
    if (a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0) b = {-b.x, -b.y, -b.z, -b.w};
    return normalized({a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t});
}
} // namespace

std::size_t driven_bones(const Animation& animation, const Skeleton& skeleton) {
    const auto bones = bones_of(animation, skeleton);
    return std::size_t(std::ranges::count_if(bones, [](auto b) { return b >= 0; }));
}

Pose pose_at(const Animation& animation, const Skeleton& skeleton, float seconds) {
    Pose pose = rest_pose(skeleton);
    const auto bones = bones_of(animation, skeleton);
    for (const auto& track : animation.tracks) {
        if (track.kind == TrackKind::Value || track.keys.empty() || bones[track.node] < 0) continue;
        const auto after = std::ranges::upper_bound(track.keys, seconds, {}, &Key::time);
        const Key& b = after == track.keys.end() ? track.keys.back() : *after;
        const Key& a = after == track.keys.begin() ? b : *(after - 1);
        const float t = b.time > a.time ? std::clamp((seconds - a.time) / (b.time - a.time), 0.f, 1.f) : 0;
        Local& bone = pose[std::size_t(bones[track.node])];
        const Vec3 v{a.value[0] + (b.value[0] - a.value[0]) * t, a.value[1] + (b.value[1] - a.value[1]) * t, a.value[2] + (b.value[2] - a.value[2]) * t};
        if (track.kind == TrackKind::Rotation) bone.rotation = blended({a.value[0], a.value[1], a.value[2], a.value[3]}, {b.value[0], b.value[1], b.value[2], b.value[3]}, t);
        else if (track.kind == TrackKind::Scale) bone.scale = v;
        else bone.position = v;
    }
    return pose;
}

Pose mix(const Pose& a, const Pose& b, float weight) {
    Pose out = a;
    for (std::size_t i = 0; i < std::min(a.size(), b.size()); ++i) {
        out[i].position = a[i].position + (b[i].position - a[i].position) * weight;
        out[i].scale = a[i].scale + (b[i].scale - a[i].scale) * weight;
        out[i].rotation = blended(a[i].rotation, b[i].rotation, weight);
    }
    return out;
}

std::vector<Matrix> bone_places(const Skeleton& skeleton, const Pose& pose) {
    std::vector<Matrix> out(skeleton.bones.size());
    for (std::size_t i = 0; i < out.size(); ++i) {
        const Matrix own = Matrix::place(pose[i].position, pose[i].rotation, pose[i].scale);
        const auto parent = skeleton.bones[i].parent; // always before the bone
        out[i] = parent < 0 ? own : out[std::size_t(parent)] * own;
    }
    return out;
}

void deform(const Mesh& mesh, const Skeleton& skeleton, const std::vector<Matrix>& bones, std::vector<Vec3>& positions, std::vector<Vec3>& normals) {
    const auto rest = bone_places(skeleton, rest_pose(skeleton));
    positions.assign(mesh.positions.size(), {});
    normals.assign(mesh.normals.size(), {});
    for (std::size_t v = 0; v < mesh.positions.size(); ++v) {
        float sum = 0;
        for (const auto& [bone, weight] : mesh.weights[v]) {
            if (!weight || bone >= bones.size()) continue;
            const Vec3 pivot = bone < mesh.bone_pivots.size() ? mesh.bone_pivots[bone] : Vec3{rest[bone].m[12], rest[bone].m[13], rest[bone].m[14]};
            const float w = float(weight) / 255;
            positions[v] = positions[v] + bones[bone].point(mesh.positions[v] - pivot) * w;
            if (v < normals.size()) normals[v] = normals[v] + bones[bone].direction(mesh.normals[v]) * w;
            sum += w;
        }
        if (sum == 0) positions[v] = mesh.positions[v];
    }
}
} // namespace xmn::editor
