#include "editor/write.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <unordered_map>
#include <zlib.h>

namespace xmn::editor {
using namespace formats;
namespace {
using Triangle = std::array<std::uint32_t, 3>;

// One strip for all triangles of a surface. Neighbours follow each other; elsewhere repeated corners lead to the next triangle.
std::vector<std::uint16_t> make_strip(const std::vector<Triangle>& faces) {
    std::unordered_multimap<std::uint64_t, std::size_t> by_edge; // directed edges
    const auto edge = [](std::uint32_t a, std::uint32_t b) { return std::uint64_t{a} << 32 | b; };
    for (std::size_t f = 0; f < faces.size(); ++f)
        for (std::size_t i = 0; i < 3; ++i) by_edge.emplace(edge(faces[f][i], faces[f][(i + 1) % 3]), f);
    std::vector<bool> used(faces.size());
    const auto across = [&](std::uint32_t a, std::uint32_t b) -> std::ptrdiff_t { // an unused triangle with this edge
        const auto [first, last] = by_edge.equal_range(edge(a, b));
        for (auto it = first; it != last; ++it)
            if (!used[it->second]) return static_cast<std::ptrdiff_t>(it->second);
        return -1;
    };
    std::vector<std::uint16_t> out;
    const auto push = [&](std::uint32_t v) { out.push_back(static_cast<std::uint16_t>(v)); };
    for (std::size_t start = 0; start < faces.size(); ++start) {
        if (used[start]) continue;
        used[start] = true;
        // Begin with the corner that lets the strip go on.
        Triangle t = faces[start];
        for (int turn = 0; turn < 3 && across(t[2], t[1]) < 0; ++turn) std::ranges::rotate(t, t.begin() + 1);
        if (!out.empty()) {
            push(out.back());
            push(t[0]);
            if (out.size() % 2) push(t[0]); // the strip has to start in step
        }
        for (const auto v : t) push(v);
        for (;;) {
            // The next triangle shares the last two corners; every second one is turned.
            const std::uint32_t a = out[out.size() - 2], b = out.back();
            const auto next = out.size() % 2 ? across(b, a) : across(a, b);
            if (next < 0) break;
            const Triangle& n = faces[static_cast<std::size_t>(next)];
            used[static_cast<std::size_t>(next)] = true;
            for (const auto v : n)
                if (v != a && v != b) {
                    push(v);
                    break;
                }
        }
    }
    return out;
}

Vec3 minus(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 cross(const Vec3& a, const Vec3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

Box bounds_of(const std::vector<Vec3>& points) {
    Box box{points[0], points[0]};
    for (const auto& p : points) {
        box.min = {std::min(box.min.x, p.x), std::min(box.min.y, p.y), std::min(box.min.z, p.z)};
        box.max = {std::max(box.max.x, p.x), std::max(box.max.y, p.y), std::max(box.max.z, p.z)};
    }
    return box;
}

// Havok body that never moves, with one shape.
Blob fixed_body(std::uint32_t id, const Vec3& centre, std::uint32_t kind, Bytes shape) {
    Writer properties;
    properties.put(id).put(centre).put(Quat{0, 0, 0, -1});
    properties.put(0.f).put(0.f).put(0.05f).put(0.5f).put(0.4f); // mass, ?, ?, friction, restitution, as in the fixed bodies of the game
    properties.out.resize(100);
    properties.put(std::uint32_t{0xffff0107});
    Writer body;
    body.chunk(tag("HR1D"), properties.out).chunk(kind, shape);
    Writer list;
    list.chunk(tag("HRBD"), body.out);
    return std::move(list.out);
}

Result<Blob> hull_shape(const NewModel& model) {
    std::vector<Vec3> corners;
    for (const auto& p : model.positions)
        if (std::ranges::none_of(corners, [&](const Vec3& c) { return dot(minus(c, p), minus(c, p)) < 1e-8f; })) corners.push_back(p);
    if (corners.size() > 64) return fail("it has {} corners; a hull can have 64", corners.size());
    const Box box = bounds_of(corners);
    const float size = std::sqrt(dot(minus(box.max, box.min), minus(box.max, box.min)));
    struct Plane { Vec3 normal; float distance; };
    std::vector<Plane> planes;
    for (const auto& surface : model.surfaces)
        for (const auto& f : surface.faces) {
            Vec3 n = cross(minus(model.positions[f[1]], model.positions[f[0]]), minus(model.positions[f[2]], model.positions[f[0]]));
            const float length = std::sqrt(dot(n, n));
            if (length <= 0) continue;
            n = {n.x / length, n.y / length, n.z / length};
            const float d = -dot(n, model.positions[f[0]]);
            for (const auto& c : corners)
                if (dot(n, c) + d > 1e-3f * size) return fail("it is not convex, or its faces point inwards");
            if (std::ranges::none_of(planes, [&](const Plane& p) { return dot(p.normal, n) > 0.9999f && std::abs(p.distance - d) < 1e-3f * size; })) planes.push_back({n, d});
        }
    if (planes.size() < 4) return fail("it is flat");
    Writer w;
    w.put(static_cast<std::uint16_t>(corners.size())).put(static_cast<std::uint16_t>(planes.size())).put(std::uint32_t{0});
    for (const auto& c : corners) w.put(c);
    for (const auto& p : planes) w.put(p);
    return std::move(w.out);
}

struct Added {
    std::vector<std::uint16_t> materials;
};

Result<Added> add_materials(Blob& txr, const NewModel& model) {
    auto parts = read_parts(txr, tag("FORM"));
    if (!parts) return std::unexpected(parts.error());
    Parts list;
    std::uint32_t count = 0;
    Part* materials = find_part(*parts, tag("SMTL"));
    if (materials) {
        auto read = read_parts(materials->data);
        if (!read) return std::unexpected(read.error());
        list = std::move(*read);
        count = static_cast<std::uint32_t>(std::ranges::count(list, tag("MTL2"), &Part::tag));
    } else {
        list.push_back({tag("SMTH"), Blob(4)});
    }
    Added added;
    std::vector<Part> textures;
    for (std::size_t i = 0; i < model.surfaces.size(); ++i) {
        const auto& surface = model.surfaces[i];
        // 31 letters fit; the number at the end keeps names apart that are equal up to there.
        const std::string name = std::format("{}_{}_{}", model.name.substr(0, 14), surface.name.substr(0, 10), i);
        std::uint32_t texture = 0;
        if (!surface.texture.empty()) {
            texture = name_hash(name);
            auto data = write_texture(texture, name, surface.texture);
            if (!data) return std::unexpected(data.error());
            textures.push_back({tag("TXRC"), std::move(*data)});
        }
        Writer material;
        material.put(std::uint32_t{0}).put(std::uint32_t{0}).put(name_hash(name + "_m")).put(texture).put(surface.color);
        Writer body;
        body.chunk(tag("MTLD"), material.out);
        list.push_back({tag("MTL2"), std::move(body.out)});
        if (count >= 0xffff) return fail("the scene has no room for more materials");
        added.materials.push_back(static_cast<std::uint16_t>(count++));
    }
    Part* header = find_part(list, tag("SMTH"));
    if (!header || header->data.size() < 4) return fail("the materials of the scene have no header");
    std::memcpy(header->data.data(), &count, 4);
    if (materials) materials->data = write_parts(list);
    else parts->push_back({tag("SMTL"), write_parts(list)});
    // Textures come before the materials that name them.
    parts->insert(parts->begin(), std::make_move_iterator(textures.begin()), std::make_move_iterator(textures.end()));
    txr = write_parts(*parts, tag("FORM"));
    return added;
}
} // namespace

std::string add_model(SceneFiles& files, const NewModel& model, const Vec3& position, const Quat& rotation, Collision collision) {
    if (model.name.empty() || model.name.size() > 31) return "the name of a model has 1 to 31 letters";
    if (model.positions.empty() || model.positions.size() > max_model_vertices) return "the model has no vertices or too many";
    if (model.surfaces.empty() || model.surfaces.size() > max_model_surfaces) return "the model has no surfaces or too many";
    const std::size_t vertices = model.positions.size();
    if (model.normals.size() != vertices || model.uvs.size() != vertices || model.colors.size() != vertices) return "the model is not complete";

    const std::uint32_t id = name_hash(model.name);
    const auto geometry = read_geometry_file(files.geometry);
    if (!geometry) return geometry.error();
    const auto instances = read_instance_file(files.instances);
    if (!instances) return instances.error();
    if (std::ranges::contains(geometry->geometry, id, &Geometry::id) || std::ranges::contains(instances->instances, id, &Instance::id)) return std::format("the scene already has something with the name {}", model.name);

    std::size_t faces = 0;
    for (const auto& s : model.surfaces) faces += s.faces.size();
    if (faces > 0xffff) return std::format("the model has {} triangles; 65535 are possible", faces);

    // The whole mesh; bounds come from it.
    const std::uint32_t checksum = static_cast<std::uint32_t>(crc32(0, reinterpret_cast<const Bytef*>(model.positions.data()), static_cast<uInt>(vertices * sizeof(Vec3)))) ^ id;
    Writer face_normals, face_list, strips;
    std::uint16_t strip_count = 0;
    for (std::size_t slot = 0; slot < model.surfaces.size(); ++slot) {
        for (const auto& f : model.surfaces[slot].faces) {
            if (std::ranges::max(f) >= vertices) return "a triangle names a corner that does not exist";
            Vec3 n = cross(minus(model.positions[f[1]], model.positions[f[0]]), minus(model.positions[f[2]], model.positions[f[0]]));
            const float length = std::sqrt(dot(n, n));
            n = length > 0 ? Vec3{n.x / length, n.y / length, n.z / length} : Vec3{0, -1, 0};
            face_normals.put(n);
            face_list.put(static_cast<std::uint8_t>(slot)).put(std::uint8_t{0x33});
            for (const auto v : f) face_list.put(static_cast<std::uint16_t>(v));
        }
        const auto strip = make_strip(model.surfaces[slot].faces);
        if (strip.empty()) continue;
        if (strip.size() > 0xffff) return std::format("the surface {} has too many triangles", model.surfaces[slot].name);
        strips.put(std::uint8_t{0}).put(static_cast<std::uint8_t>(slot)).put(static_cast<std::uint16_t>(strip.size()));
        for (const auto v : strip) strips.put(v);
        strips.out.resize((strips.out.size() + 3) / 4 * 4);
        ++strip_count;
    }
    const auto bytes_of = [](const auto& list) { return Bytes(reinterpret_cast<const std::uint8_t*>(list.data()), list.size() * sizeof(list[0])); };
    Writer header;
    header.put(std::uint16_t{1}).put(std::uint8_t{4}).put(std::uint8_t{0}).put(static_cast<std::uint16_t>(vertices)).put(static_cast<std::uint16_t>(faces)).put(strip_count);
    header.put(std::uint16_t{0}).put(std::uint8_t{0}).put(std::uint8_t{0}).put(static_cast<std::uint8_t>(model.surfaces.size())).put(std::uint8_t{0}).put(checksum);
    Writer mesh;
    mesh.chunk(tag("TGPH"), header.out).chunk(tag("TGVC"), bytes_of(model.colors)).chunk(tag("TGVN"), bytes_of(model.normals)).chunk(tag("TGVU"), bytes_of(model.uvs));
    mesh.chunk(tag("TGFN"), face_normals.out).chunk(tag("TGVP"), bytes_of(model.positions)).chunk(tag("TGFP"), face_list.out).chunk(tag("TGFM"), strips.out);

    const Box box = bounds_of(model.positions);
    Blob body;
    if (collision == Collision::Box) {
        // A plate without thickness would let things through.
        const Vec3 half{std::max(0.02f, (box.max.x - box.min.x) / 2), std::max(0.02f, (box.max.y - box.min.y) / 2), std::max(0.02f, (box.max.z - box.min.z) / 2)};
        Writer shape;
        shape.put(half);
        body = fixed_body(id, {(box.min.x + box.max.x) / 2, (box.min.y + box.max.y) / 2, (box.min.z + box.max.z) / 2}, tag("HBOS"), shape.out);
    } else if (collision == Collision::Hull) {
        const auto shape = hull_shape(model);
        if (!shape) return "the model cannot be its own collision shape: " + shape.error();
        body = fixed_body(id, {}, tag("HCOS"), *shape);
    }

    auto added = add_materials(files.textures, model);
    if (!added) return added.error();
    if (added->materials.size() % 2) added->materials.push_back(0xffff);

    Writer bounds, type, levels, distance;
    bounds.put(box).put(id).text(model.name, 32);
    bounds.put(std::uint32_t{0}).out.resize(60);
    bounds.put(id).put(id);
    type.put(name_hash("terrain")).put(std::uint32_t{0x1b});
    levels.put(std::uint16_t{0}).put(std::uint16_t{1});
    distance.put(500.f).put(0.f).put(checksum);
    Writer tgeo;
    tgeo.chunk(tag("TGHD"), bounds.out).chunk(tag("TGTD"), type.out).chunk(tag("TGFR"), levels.out).chunk(tag("TGPT"), mesh.out);
    tgeo.chunk(tag("TGLO"), distance.out).chunk(tag("TMT2"), bytes_of(added->materials));
    if (!body.empty()) tgeo.chunk(tag("HRBM"), body);
    auto shapes = read_parts(files.geometry, tag("FORM"));
    if (!shapes) return shapes.error();
    shapes->push_back({tag("TGEO"), std::move(tgeo.out)});
    files.geometry = write_parts(*shapes, tag("FORM"));

    Geometry placed;
    placed.levels.emplace_back().positions = model.positions;
    Writer place;
    place.put(std::uint32_t{collision == Collision::None ? 0x61u : 0x63u}).put(std::uint32_t{0x00010000}).put(rotation).put(position); // bit 0: visible, bit 1: collides
    place.put(placed_bounds(placed, position, rotation)).put(std::uint32_t{0}).put(id).put(std::uint32_t{0}).put(id).put(std::uint32_t{0}).text(model.name, 32);
    Writer values;
    values.put(name_hash("terrain")).put(std::uint32_t{0x1b});
    Writer instance;
    instance.chunk(tag("TGIH"), place.out).chunk(tag("TGIT"), values.out);
    auto places = read_parts(files.instances, tag("FORM"));
    if (!places) return places.error();
    places->push_back({tag("TGIN"), std::move(instance.out)});
    files.instances = write_parts(*places, tag("FORM"));
    return {};
}
} // namespace xmn::editor
