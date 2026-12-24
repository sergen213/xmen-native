#include "editor/views.h"

#include <algorithm>
#include <numbers>

namespace xmn::editor {
using namespace formats;
namespace {
constexpr std::uint32_t rgba(int r, int g, int b, int a = 255) { return std::uint32_t(r) | std::uint32_t(g) << 8 | std::uint32_t(b) << 16 | std::uint32_t(a) << 24; }
constexpr std::uint32_t orange = rgba(255, 160, 40), green = rgba(110, 230, 120), blue = rgba(90, 170, 255), yellow = rgba(255, 220, 90), pink = rgba(255, 110, 200), grey = rgba(170, 170, 180);

void add_line(std::vector<LineVertex>& out, const Vec3& a, const Vec3& b, std::uint32_t color) { out.push_back({a, color}), out.push_back({b, color}); }
void add_cross(std::vector<LineVertex>& out, const Vec3& p, float size, std::uint32_t color) {
    add_line(out, p - Vec3{size, 0, 0}, p + Vec3{size, 0, 0}, color);
    add_line(out, p - Vec3{0, size, 0}, p + Vec3{0, size, 0}, color);
    add_line(out, p - Vec3{0, 0, size}, p + Vec3{0, 0, size}, color);
}
void add_diamond(std::vector<LineVertex>& out, const Vec3& p, float size, std::uint32_t color) {
    const std::array<Vec3, 6> c{p + Vec3{size, 0, 0}, p + Vec3{0, 0, size}, p - Vec3{size, 0, 0}, p - Vec3{0, 0, size}, p + Vec3{0, size, 0}, p - Vec3{0, size, 0}};
    for (std::size_t i = 0; i < 4; ++i) add_line(out, c[i], c[(i + 1) % 4], color), add_line(out, c[i], c[4], color), add_line(out, c[i], c[5], color);
}
void add_circle(std::vector<LineVertex>& out, const Matrix& m, const Vec3& at, const Vec3& u, const Vec3& v, std::uint32_t color) {
    constexpr int steps = 24;
    Vec3 last = m.point(at + u);
    for (int i = 1; i <= steps; ++i) {
        const float a = float(i) * 2 * std::numbers::pi_v<float> / steps;
        const Vec3 next = m.point(at + u * std::cos(a) + v * std::sin(a));
        add_line(out, last, next, color);
        last = next;
    }
}
Matrix place_of(const Instance& i) { return Matrix::place(i.position, normalized(i.rotation)); }

const Material* material_of(const Scene& scene, const Mesh& mesh, std::size_t slot) {
    if (slot < mesh.materials.size()) return &mesh.materials[slot];
    if (slot < mesh.material_slots.size() && mesh.material_slots[slot] < scene.textures.materials.size()) return &scene.textures.materials[mesh.material_slots[slot]];
    return nullptr;
}
std::uint64_t mark_of(const formats::Texture& t) {
    std::uint64_t h = 14695981039346656037u ^ t.levels.size();
    if (!t.levels.empty())
        for (const auto b : t.levels[0].pixels) h = (h ^ b) * 1099511628211u;
    return h;
}
} // namespace

std::string_view kind_name(Pick::Kind kind) {
    constexpr std::string_view names[] = {"Nothing", "Object", "Light", "Place", "Particle system", "Path", "Visibility volume", "Navigation point"};
    return names[std::size_t(kind)];
}

void add_box(std::vector<LineVertex>& out, const Box& b, const Matrix& m, std::uint32_t color) {
    std::array<Vec3, 8> c;
    for (std::size_t i = 0; i < 8; ++i) c[i] = m.point({i & 1 ? b.max.x : b.min.x, i & 2 ? b.max.y : b.min.y, i & 4 ? b.max.z : b.min.z});
    for (std::size_t i = 0; i < 8; ++i)
        for (const std::size_t bit : {1u, 2u, 4u})
            if (!(i & bit)) add_line(out, c[i], c[i | bit], color);
}

void add_body(std::vector<LineVertex>& out, const Body& body, const Geometry* geometry, const Matrix& place, std::uint32_t color) {
    const Matrix m = place * Matrix::place(body.position, body.rotation);
    const auto faces = [&](const std::vector<Vec3>& points, const auto& list) {
        for (const auto& f : list)
            for (std::size_t i = 0; i < 3; ++i)
                if (const auto a = f[i], b = f[(i + 1) % 3]; a < b && b < points.size()) add_line(out, m.point(points[a]), m.point(points[b]), color); // most edges have two faces
    };
    const float r = body.radius;
    if (body.half.x || body.half.y || body.half.z) add_box(out, {body.half * -1, body.half}, m, color);
    else if (!body.faces.empty()) faces(body.points, body.faces);
    else if (body.kind == tag("HSPS")) {
        add_circle(out, m, {}, {r, 0, 0}, {0, r, 0}, color), add_circle(out, m, {}, {r, 0, 0}, {0, 0, r}, color), add_circle(out, m, {}, {0, r, 0}, {0, 0, r}, color);
    } else if (body.kind == tag("HCAS") || body.kind == tag("HCYS")) {
        const Vec3 axis = unit(body.to - body.from), u = unit(cross(axis, std::abs(axis.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0})) * r, v = cross(axis, u);
        add_circle(out, m, body.from, u, v, color), add_circle(out, m, body.to, u, v, color);
        for (const Vec3& side : {u, u * -1, v, v * -1}) add_line(out, m.point(body.from + side), m.point(body.to + side), color);
    } else if (body.mesh && geometry) {
        for (const auto& mesh : geometry->levels) {
            if (mesh.checksum != body.mesh) continue;
            std::vector<std::array<std::uint32_t, 3>> list;
            for (const auto& f : mesh.faces) list.push_back({f.vertex[0], f.vertex[1], f.vertex[2]});
            faces(mesh.positions, list);
            break;
        }
    }
}

// ---- level: data -----------------------------------------------------------------------------------------------------
void LevelView::update(const Level& level) {
    std::uint32_t stamp = 1;
    for (const auto& s : level.scenes)
        for (const auto v : s.versions) stamp = stamp * 31 + v;
    if (stamp == stamp_ && scenes_.size() == level.scenes.size()) return;
    stamp_ = stamp;
    scenes_.resize(level.scenes.size());
    bool images_changed = false;
    for (std::size_t s = 0; s < level.scenes.size(); ++s) {
        const auto& scene = level.scenes[s];
        auto& gpu = scenes_[s];
        if (gpu.textures == scene.versions[Scene::Textures]) continue;
        gpu.textures = scene.versions[Scene::Textures];
        images_changed = true;
        const auto& list = scene.textures.textures;
        std::unordered_map<std::uint64_t, gpu::Ref<gpu::Texture>> known;
        for (std::size_t i = 0; i < gpu.marks.size(); ++i) known.emplace(gpu.marks[i], gpu.images[i]);
        gpu.images.assign(list.size(), {});
        gpu.marks.assign(list.size(), 0);
        for (std::size_t i = 0; i < list.size(); ++i) {
            gpu.marks[i] = mark_of(list[i]);
            const auto it = known.find(gpu.marks[i]);
            gpu.images[i] = it != known.end() ? it->second : renderer_.upload(list[i]);
        }
    }
    for (std::size_t s = 0; s < level.scenes.size(); ++s) {
        const auto& scene = level.scenes[s];
        auto& gpu = scenes_[s];
        if (gpu.geometry == scene.versions[Scene::Geometry] && !images_changed) continue;
        gpu.geometry = scene.versions[Scene::Geometry];
        std::vector<Renderer::Source> sources, shadows;
        static const Mesh none;
        for (const auto& g : scene.geometry.geometry) {
            const Mesh* mesh = g.levels.empty() ? &none : &g.levels[0];
            sources.push_back({mesh, [&, mesh](std::size_t slot, Batch& batch) {
                const Material* m = material_of(scene, *mesh, slot);
                if (!m) return;
                batch.look = look_of(*m);
                batch.color = m->color;
                if (const auto t = level.texture(s, m->texture); t.scene >= 0) batch.texture = scenes_[std::size_t(t.scene)].images[t.index];
            }});
            shadows.push_back({mesh->shadow.empty() ? &none : &mesh->shadow[0], {}});
        }
        gpu.drawables = renderer_.build(sources);
        gpu.shadows = renderer_.build(shadows);
    }
}

// ---- level: picture --------------------------------------------------------------------------------------------------
Vec3 position_of(const Level& level, const Pick& p) {
    if (p.scene >= level.scenes.size()) return {};
    const auto& s = level.scenes[p.scene];
    switch (p.kind) {
    case Pick::Kind::Instance: return p.index < s.instances.instances.size() ? s.instances.instances[p.index].position : Vec3{};
    case Pick::Kind::Light: return p.index < s.data.lights.size() ? s.data.lights[p.index].position : Vec3{};
    case Pick::Kind::Point: return p.index < s.data.points.size() ? s.data.points[p.index].position : Vec3{};
    case Pick::Kind::Particle: return p.index < s.data.particle_instances.size() ? s.data.particle_instances[p.index].position : Vec3{};
    case Pick::Kind::Spline: return p.index < s.data.splines.size() && !s.data.splines[p.index].points.empty() ? s.data.splines[p.index].points[0].position : Vec3{};
    case Pick::Kind::Volume: return p.index < s.data.volumes.size() ? center(s.data.volumes[p.index].bounds) : Vec3{};
    case Pick::Kind::Node: return !s.data.graphs.empty() && p.index < s.data.graphs[0].nodes.size() ? s.data.graphs[0].nodes[p.index].position : Vec3{};
    default: return {};
    }
}

Box bounds_of(const Level& level, const Pick& p) {
    const Vec3 at = position_of(level, p);
    if (p.scene < level.scenes.size()) {
        const auto& s = level.scenes[p.scene];
        if (p.kind == Pick::Kind::Instance && p.index < s.instances.instances.size()) {
            const auto& i = s.instances.instances[p.index];
            const auto found = level.geometry(p.scene, i.geometry);
            return found.scene < 0 ? i.bounds : placed_bounds(level.scenes[std::size_t(found.scene)].geometry.geometry[found.index], i.position, normalized(i.rotation));
        }
        if (p.kind == Pick::Kind::Volume && p.index < s.data.volumes.size()) return s.data.volumes[p.index].bounds;
    }
    return {at - Vec3{1, 1, 1}, at + Vec3{1, 1, 1}};
}

std::string name_of(const Library& library, const Level& level, const Pick& p) {
    if (!p || p.scene >= level.scenes.size()) return "";
    const auto& s = level.scenes[p.scene];
    const auto hash = [&](std::uint32_t id) { return library.name_of(id, s.path); };
    switch (p.kind) {
    case Pick::Kind::Instance: return p.index < s.instances.instances.size() ? tools::utf8(s.instances.instances[p.index].name) : "";
    case Pick::Kind::Light: return p.index < s.data.lights.size() ? hash(s.data.lights[p.index].id) : "";
    case Pick::Kind::Point: return p.index < s.data.points.size() ? hash(s.data.points[p.index].id) : "";
    case Pick::Kind::Particle: return p.index < s.data.particle_instances.size() ? tools::utf8(s.data.particle_instances[p.index].name) : "";
    case Pick::Kind::Spline: return p.index < s.data.splines.size() ? hash(s.data.splines[p.index].id) : "";
    case Pick::Kind::Volume: return p.index < s.data.volumes.size() ? hash(s.data.volumes[p.index].id) : "";
    default: return std::format("{}", p.index);
    }
}

void LevelView::build_overlays(const Level& level, const Overlays& o, const std::vector<Pick>& selected, const Moved* moved) {
    if (built_ == o && built_selection_ == selected && built_stamp_ == stamp_ && !moved && !built_moved_ && !lines_.empty()) return;
    built_ = o, built_selection_ = selected, built_stamp_ = stamp_, built_moved_ = moved != nullptr;
    lines_.clear(), front_.clear(), triangles_.clear();
    const auto chosen = [&](Pick::Kind kind, std::size_t s, std::size_t i) { return std::ranges::contains(selected, Pick{kind, s, i}); };
    const auto at = [&](Pick::Kind kind, std::size_t s, std::size_t i, const Vec3& p) { return moved && moved->what == Pick{kind, s, i} ? moved->position : p; };
    for (std::size_t s = 0; s < level.scenes.size(); ++s) {
        const auto& scene = level.scenes[s];
        if (scene.support) continue;
        const auto& instances = scene.instances.instances;
        for (std::size_t i = 0; i < instances.size(); ++i) {
            const bool mine = chosen(Pick::Kind::Instance, s, i);
            const bool shown = (is_visible(instances[i]) || o.hidden) && (!is_helper(instances[i].type) || o.helpers);
            const bool collides = o.collision && does_collide(instances[i]) && !is_helper(instances[i].type), normals = o.normals && (mine || (selected.empty() && shown));
            if (!collides && !normals && !mine) continue;
            const auto found = level.geometry(s, instances[i].geometry);
            Matrix place = place_of(instances[i]);
            if (moved && moved->what == Pick{Pick::Kind::Instance, s, i}) place = Matrix::place(moved->position, moved->rotation);
            if (found.scene < 0) {
                if (mine) add_box(front_, instances[i].bounds, {}, orange);
                continue;
            }
            const auto& owner = level.scenes[std::size_t(found.scene)];
            const auto& geometry = owner.geometry.geometry[found.index];
            if (collides || (mine && o.collision))
                for (const auto& body : owner.bodies[found.index]) add_body(lines_, body, &geometry, place, mine ? yellow : green);
            if (normals && lines_.size() < 400000)
                for (const auto& mesh : geometry.levels) {
                    for (std::size_t v = 0; v < mesh.normals.size(); ++v) {
                        const Vec3 p = place.point(mesh.positions[v]);
                        add_line(lines_, p, p + place.direction(mesh.normals[v]) * 0.15f, blue);
                    }
                    break;
                }
            if (mine) add_box(front_, geometry.bounds, place, orange);
        }
        const auto& d = scene.data;
        for (std::size_t i = 0; i < d.lights.size(); ++i) {
            const bool mine = chosen(Pick::Kind::Light, s, i);
            if (!o.lights && !mine) continue;
            const auto& l = d.lights[i];
            const Vec3 p = at(Pick::Kind::Light, s, i, l.position), n = unit(l.direction);
            const std::uint32_t color = mine ? orange : l.color | 0xff000000;
            add_diamond(mine ? front_ : lines_, p, 0.2f, color);
            if (length(n) > 0) {
                add_line(mine ? front_ : lines_, p, p + n * 1.5f, color);
                if (l.outer_angle > 1 && l.outer_angle < 170) {
                    const float r = std::tan(l.outer_angle / 2 * std::numbers::pi_v<float> / 180) * 1.5f;
                    const Vec3 u = unit(cross(n, std::abs(n.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0})) * std::min(r, 6.f);
                    add_circle(mine ? front_ : lines_, {}, p + n * 1.5f, u, cross(n, u), color);
                }
            }
        }
        static const std::uint32_t camera = name_hash("CameraPoint");
        for (std::size_t i = 0; i < d.points.size(); ++i) {
            const bool mine = chosen(Pick::Kind::Point, s, i);
            if (!o.points && !mine) continue;
            const Vec3 p = at(Pick::Kind::Point, s, i, d.points[i].position);
            const Quat q = moved && moved->what == Pick{Pick::Kind::Point, s, i} ? moved->rotation : normalized(d.points[i].rotation);
            auto& out = mine ? front_ : lines_;
            const std::uint32_t color = mine ? orange : d.points[i].type == camera ? blue : pink;
            add_cross(out, p, 0.2f, color);
            add_line(out, p, p + rotate(q, {0, 0, 1}), color); // where it looks
            if (d.points[i].type == camera)
                for (const Vec3& corner : {Vec3{0.4f, 0.3f, 1}, Vec3{-0.4f, 0.3f, 1}, Vec3{0.4f, -0.3f, 1}, Vec3{-0.4f, -0.3f, 1}}) add_line(out, p, p + rotate(q, corner), color);
        }
        for (std::size_t i = 0; i < d.particle_instances.size(); ++i) {
            const bool mine = chosen(Pick::Kind::Particle, s, i);
            if (!o.particles && !mine) continue;
            const Vec3 p = at(Pick::Kind::Particle, s, i, d.particle_instances[i].position);
            add_diamond(mine ? front_ : lines_, p, 0.12f, mine ? orange : yellow);
            add_cross(mine ? front_ : lines_, p, 0.25f, mine ? orange : yellow);
        }
        for (std::size_t i = 0; i < d.splines.size(); ++i) {
            const bool mine = chosen(Pick::Kind::Spline, s, i);
            if (!o.splines && !mine) continue;
            const auto& points = d.splines[i].points;
            for (std::size_t k = 0; k < points.size(); ++k) {
                add_diamond(mine ? front_ : lines_, points[k].position, 0.1f, mine ? orange : pink);
                if (k) add_line(mine ? front_ : lines_, points[k - 1].position, points[k].position, mine ? orange : pink);
            }
        }
        for (std::size_t i = 0; i < d.volumes.size(); ++i) {
            const bool mine = chosen(Pick::Kind::Volume, s, i);
            if (o.volumes || mine) add_box(mine ? front_ : lines_, d.volumes[i].bounds, {}, mine ? orange : grey);
        }
        for (std::size_t g = 0; g < d.graphs.size(); ++g) {
            const auto& nodes = d.graphs[g].nodes;
            for (std::size_t i = 0; i < nodes.size(); ++i) {
                const bool mine = g == 0 && chosen(Pick::Kind::Node, s, i);
                if (!o.graphs && !mine) continue;
                add_cross(mine ? front_ : lines_, nodes[i].position, 0.15f, mine ? orange : blue);
                for (const auto link : nodes[i].links)
                    if (o.graphs && (link > i || !std::ranges::contains(nodes[link].links, std::uint16_t(i)))) add_line(lines_, nodes[i].position, nodes[link].position, blue);
            }
        }
        if (o.grids)
            for (const auto& grid : scene.grids) {
                const float y = grid.max.y - 0.03f; // y points down: a little above the floor
                add_box(lines_, {grid.min, grid.max}, {}, green);
                for (std::uint32_t z = 0; z < grid.depth; ++z)
                    for (std::uint32_t x = 0; x < grid.width;) {
                        if (!grid.walkable(x, z)) {
                            ++x;
                            continue;
                        }
                        std::uint32_t end = x;
                        while (end < grid.width && grid.walkable(end, z)) ++end;
                        const float x0 = grid.min.x + float(x) * grid.cell, x1 = grid.min.x + float(end) * grid.cell, z0 = grid.min.z + float(z) * grid.cell, z1 = z0 + grid.cell;
                        const std::uint32_t c = z % 2 ? rgba(80, 220, 120, 90) : rgba(80, 220, 120, 70);
                        for (const Vec3& v : {Vec3{x0, y, z0}, Vec3{x1, y, z0}, Vec3{x1, y, z1}, Vec3{x0, y, z0}, Vec3{x1, y, z1}, Vec3{x0, y, z1}}) triangles_.push_back({v, c});
                        x = end;
                    }
            }
    }
}

void LevelView::fill(Picture3D& picture, const Level& level, const Overlays& o, const std::vector<Pick>& selected, const Moved* moved) {
    shown_ = faces_ = 0;
    for (std::size_t s = 0; s < level.scenes.size() && s < scenes_.size(); ++s) {
        const auto& scene = level.scenes[s];
        if (scene.support) continue;
        for (std::size_t i = 0; i < scene.instances.instances.size(); ++i) {
            const auto& instance = scene.instances.instances[i];
            const Pick self{Pick::Kind::Instance, s, i};
            const bool mine = std::ranges::contains(selected, self), helper = is_helper(instance.type);
            if (!mine && ((helper && !o.helpers) || (!is_visible(instance) && !o.hidden))) continue;
            const auto found = level.geometry(s, instance.geometry);
            if (found.scene < 0) continue;
            const auto& gpu = scenes_[std::size_t(found.scene)];
            DrawItem item{&gpu.drawables[found.index], place_of(instance), 0xffffffff, {}};
            if (moved && moved->what == self) item.place = Matrix::place(moved->position, moved->rotation);
            ++shown_;
            for (const auto& b : item.drawable->batches) faces_ += b.count / 3;
            if (helper || !is_visible(instance)) {
                item.tint = helper ? rgba(80, 160, 255, 60) : rgba(200, 120, 255, 60);
                picture.helpers.push_back(item);
            } else {
                picture.items.push_back(item);
            }
            if (o.shadows && !gpu.shadows[found.index].batches.empty()) {
                DrawItem shadow = item;
                shadow.drawable = &gpu.shadows[found.index];
                shadow.tint = rgba(255, 60, 60, 90);
                picture.helpers.push_back(shadow);
            }
            if (mine) {
                item.tint = orange;
                picture.outlined.push_back(item);
            }
        }
    }
    build_overlays(level, o, selected, moved);
    picture.lines = lines_, picture.front_lines = front_, picture.triangles = triangles_;
}

Pick LevelView::pick(const Level& level, const Overlays& o, const Ray& ray) const {
    Pick best;
    float nearest = 1e30f, marker = 1e30f;
    Pick best_marker;
    for (std::size_t s = 0; s < level.scenes.size(); ++s) {
        const auto& scene = level.scenes[s];
        if (scene.support) continue;
        for (std::size_t i = 0; i < scene.instances.instances.size(); ++i) {
            const auto& instance = scene.instances.instances[i];
            const bool helper = is_helper(instance.type);
            if ((helper && !o.helpers) || (!is_visible(instance) && !o.hidden)) continue;
            const auto found = level.geometry(s, instance.geometry);
            if (found.scene < 0) continue;
            const auto& geometry = level.scenes[std::size_t(found.scene)].geometry.geometry[found.index];
            if (geometry.levels.empty()) continue;
            const Quat q = normalized(instance.rotation);
            const Ray local{rotate(conjugate(q), ray.origin - instance.position), rotate(conjugate(q), ray.direction)};
            if (!hit_box(local, {geometry.bounds.min - Vec3{0.01f, 0.01f, 0.01f}, geometry.bounds.max + Vec3{0.01f, 0.01f, 0.01f}}, nearest)) continue;
            const auto& mesh = geometry.levels[0];
            for (const auto& f : mesh.faces) {
                const Vec3 &a = mesh.positions[f.vertex[0]], &b = mesh.positions[f.vertex[1]], &c = mesh.positions[f.vertex[2]];
                // Surfaces that are seen from behind are not drawn, so they are not hit either.
                const Material* m = material_of(level.scenes[std::size_t(found.scene)], mesh, f.slot);
                if (!helper && !(m && look_of(*m).two_sided) && dot(cross(b - a, c - a), local.direction) > 0) continue;
                const float t = hit_triangle(local, a, b, c) + (helper ? 0.01f : 0); // a trigger on a wall lets the wall win
                if (t > 0.02f && t < nearest) nearest = t, best = {Pick::Kind::Instance, s, i};
            }
        }
        const auto mark = [&](Pick::Kind kind, std::size_t i, const Vec3& p) {
            const float away = length(p - ray.origin), t = hit_sphere(ray, p, std::max(0.2f, away * 0.012f));
            if (t > 0 && t < marker) marker = t, best_marker = {kind, s, i};
        };
        if (o.lights)
            for (std::size_t i = 0; i < scene.data.lights.size(); ++i) mark(Pick::Kind::Light, i, scene.data.lights[i].position);
        if (o.points)
            for (std::size_t i = 0; i < scene.data.points.size(); ++i) mark(Pick::Kind::Point, i, scene.data.points[i].position);
        if (o.particles)
            for (std::size_t i = 0; i < scene.data.particle_instances.size(); ++i) mark(Pick::Kind::Particle, i, scene.data.particle_instances[i].position);
        if (o.graphs && !scene.data.graphs.empty())
            for (std::size_t i = 0; i < scene.data.graphs[0].nodes.size(); ++i) mark(Pick::Kind::Node, i, scene.data.graphs[0].nodes[i].position);
        if (o.splines)
            for (std::size_t i = 0; i < scene.data.splines.size(); ++i)
                for (const auto& p : scene.data.splines[i].points) mark(Pick::Kind::Spline, i, p.position);
    }
    return best_marker && marker < nearest + 0.5f ? best_marker : best;
}

// ---- models ----------------------------------------------------------------------------------------------------------
void ModelView::set(const Model& model) {
    images_.clear();
    for (const auto& t : model.textures) images_.push_back(renderer_.upload(t));
    drawables_.clear();
    for (const auto& g : model.geometry) {
        std::vector<Renderer::Source> sources;
        for (const auto& mesh : g.levels)
            sources.push_back({&mesh, [&](std::size_t slot, Batch& batch) {
                const Material* m = slot < mesh.materials.size() ? &mesh.materials[slot]
                                    : slot < mesh.material_slots.size() && mesh.material_slots[slot] < model.materials.size() ? &model.materials[mesh.material_slots[slot]] : nullptr;
                if (!m) return;
                batch.look = look_of(*m);
                batch.color = m->color;
                if (const auto* t = model.texture(m->texture)) batch.texture = images_[std::size_t(t - model.textures.data())];
            }});
        drawables_.push_back(renderer_.build(sources));
    }
}

namespace {
// Models side by side, in rows.
std::vector<Vec3> layout(const Model& model) {
    std::vector<Vec3> out;
    const auto per_row = std::size_t(std::ceil(std::sqrt(float(model.geometry.size()))));
    float x = 0, z = 0, deep = 0;
    for (std::size_t i = 0; i < model.geometry.size(); ++i) {
        const Box& b = model.geometry[i].bounds;
        if (i && i % per_row == 0) x = 0, z += deep * 1.1f, deep = 0;
        out.push_back({x - b.min.x, 0, z - b.min.z});
        x += (b.max.x - b.min.x) * 1.1f + 0.05f;
        deep = std::max(deep, b.max.z - b.min.z + 0.05f);
    }
    return out;
}
} // namespace

Box ModelView::bounds(const Model& model, const ModelOptions& o) {
    if (model.geometry.empty()) return {{-1, -1, -1}, {1, 1, 1}};
    Box all{{1e30f, 1e30f, 1e30f}, {-1e30f, -1e30f, -1e30f}};
    const auto add = [&](const Vec3& low, const Vec3& high) {
        all.min = {std::min(all.min.x, low.x), std::min(all.min.y, low.y), std::min(all.min.z, low.z)};
        all.max = {std::max(all.max.x, high.x), std::max(all.max.y, high.y), std::max(all.max.z, high.z)};
    };
    if (!o.all) {
        const std::size_t g = std::min(o.geometry, model.geometry.size() - 1);
        const Box& rest = model.geometry[g].bounds;
        const Skeleton* skeleton = o.pose ? model.skeleton(g, 0) : nullptr;
        if (!skeleton || skeleton->bones.empty()) return rest;
        const float skin = length(rest.max - rest.min) / 12; // around the bones
        for (const auto& bone : bone_places(*skeleton, *o.pose)) {
            const Vec3 p = bone.point({});
            add(p - Vec3{skin, skin, skin}, p + Vec3{skin, skin, skin});
        }
        return all;
    }
    const auto places = layout(model);
    for (std::size_t i = 0; i < model.geometry.size(); ++i)
        add(model.geometry[i].bounds.min + places[i], model.geometry[i].bounds.max + places[i]);
    return all;
}

void ModelView::fill(Picture3D& picture, const Model& model, const ModelOptions& o) {
    if (model.geometry.empty() || drawables_.size() != model.geometry.size()) return;
    if (o.all) {
        const auto places = layout(model);
        for (std::size_t i = 0; i < model.geometry.size(); ++i)
            if (!drawables_[i].empty()) picture.items.push_back({&drawables_[i][0], Matrix::place(places[i], {0, 0, 0, 1}), 0xffffffff, {}});
        return;
    }
    const std::size_t g = std::min(o.geometry, model.geometry.size() - 1);
    const auto& geometry = model.geometry[g];
    if (geometry.levels.empty()) return;
    const std::size_t l = std::min(o.level, geometry.levels.size() - 1);
    const Mesh& mesh = geometry.levels[l];
    DrawItem item{&drawables_[g][l], {}, 0xffffffff, {}};
    const Skeleton* skeleton = model.skeleton(g, l);
    std::vector<Matrix> bones;
    if (skeleton) bones = bone_places(*skeleton, o.pose && o.pose->size() == skeleton->bones.size() ? *o.pose : rest_pose(*skeleton));
    const bool weights = o.weights_of >= 0 && !mesh.weights.empty();
    if (skeleton && !mesh.weights.empty() && (o.pose || weights)) {
        moved_ = vertices_of(mesh);
        std::vector<Vec3> positions, normals;
        deform(mesh, *skeleton, bones, positions, normals);
        for (std::size_t v = 0; v < moved_.size(); ++v) {
            moved_[v].position = positions[v];
            if (v < normals.size()) moved_[v].normal = normals[v];
            if (!weights) continue;
            float w = 0;
            for (const auto& [bone, weight] : mesh.weights[v])
                if (bone == o.weights_of) w += float(weight) / 255;
            // Blue, green, red for none, half, all.
            const auto part = [](float x) { return int(std::clamp(1.5f - std::abs(x), 0.f, 1.f) * 255); };
            moved_[v].color = w == 0 ? rgba(40, 45, 70) : rgba(part(4 * w - 3), part(4 * w - 2), part(4 * w - 1));
        }
        item.moved = moved_;
    }
    if (weights) picture.options.textures = false;
    picture.items.push_back(item);
    if (o.normals)
        for (std::size_t v = 0; v < mesh.normals.size(); ++v) {
            const Vec3 p = item.moved.empty() ? mesh.positions[v] : moved_[v].position, n = item.moved.empty() ? mesh.normals[v] : moved_[v].normal;
            add_line(picture.lines, p, p + n * (length(geometry.bounds.max - geometry.bounds.min) * 0.02f), blue);
        }
    if (o.shadow)
        for (const auto& shadow : mesh.shadow)
            for (const auto& f : shadow.faces)
                for (std::size_t i = 0; i < 3; ++i) add_line(picture.lines, shadow.positions[f.vertex[i]], shadow.positions[f.vertex[(i + 1) % 3]], pink);
    if (o.collision && g < model.bodies.size())
        for (const auto& body : model.bodies[g]) add_body(picture.lines, body, &geometry, {}, green);
    if (o.skeleton && skeleton)
        for (std::size_t i = 0; i < bones.size(); ++i) {
            const Vec3 p{bones[i].m[12], bones[i].m[13], bones[i].m[14]};
            const bool mine = std::int32_t(i) == o.bone;
            add_diamond(picture.front_lines, p, length(geometry.bounds.max - geometry.bounds.min) * (mine ? 0.012f : 0.006f), mine ? orange : yellow);
            if (const auto parent = skeleton->bones[i].parent; parent >= 0) {
                const auto& m = bones[std::size_t(parent)].m;
                add_line(picture.front_lines, {m[12], m[13], m[14]}, p, mine ? orange : yellow);
            }
        }
}
} // namespace xmn::editor
