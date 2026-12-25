#include "render/scene.h"
#include "shader/bytecode.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>

namespace xmn::render {
using namespace d3d9;
using enhanced::Light;
using enhanced::Vec3;
using shader::Mod;
using shader::Op;
using shader::Reg;

VertexFacts read_vertex_shader(std::span<const uint32_t> code) {
    VertexFacts out;
    shader::Shader s;
    std::string error;
    if (!shader::parse(code, s, error) || !s.vertex) return out;
    const auto constant = [](const shader::Source& a) { return a.type == Reg::Const && !a.relative.used; };
    std::map<uint16_t, uint16_t> x_rows, products;   // temporary -> constant of its last `dp4 r.x, v, c`; matrix it is the product of
    VertexFacts::LightRegisters light;
    bool open = false, compares = false;
    int16_t behind_light = -1, limit = -1;
    for (const shader::Instruction& i : s.code) {
        for (unsigned n = 0; n < i.source_count; ++n) out.skinned |= i.source[n].type == Reg::Const && i.source[n].relative.used;
        const auto &a = i.source[0], &b = i.source[1];
        switch (i.op) {
        case Op::Dp4:
            if (!constant(b)) break;
            if (i.dest.mask == 1) x_rows[i.dest.index] = b.index;
            if (i.dest.mask == 8)
                if (const auto x = x_rows.find(i.dest.index); x != x_rows.end() && x->second + 3 == b.index) products[i.dest.index] = x->second;
            break;
        case Op::M4x4: if (constant(b)) products[i.dest.index] = b.index; break;
        case Op::Mov:
            if (i.dest.type == Reg::RastOut && i.dest.index == 0 && a.type == Reg::Temp)
                if (const auto m = products.find(a.index); m != products.end()) out.clip = int16_t(m->second);
            break;
        case Op::Slt:
            compares = true;
            if (constant(b)) limit = int16_t(b.index * 4 + (b.swizzle & 3));
            break;
        case Op::Add:
            if (constant(a) && a.modifier == Mod::None && b.type == Reg::Temp && b.modifier == Mod::Neg) {
                light = {Light::Kind::Point, -1, int16_t(a.index), -1, -1};
                open = true;
            } else if (behind_light < 0 && a.type == Reg::Temp && constant(b) && b.modifier == Mod::Neg) behind_light = int16_t(b.index);
            break;
        case Op::Dp3:
            if (!constant(b)) break;
            if (b.modifier == Mod::Neg) {
                if (open && light.position >= 0) light.kind = Light::Kind::Spot;
                else { light = {Light::Kind::Directional, -1, -1, -1, -1}; open = true; }
                light.direction = int16_t(b.index);
            } else if (open && light.position >= 0 && light.attenuation < 0) light.attenuation = int16_t(b.index);
            break;
        case Op::Mul: case Op::Mad:
            if (i.op == Op::Mad && i.dest.type == Reg::Output && i.dest.index == 1 && a.type == Reg::Temp && constant(b) && constant(i.source[2]) && b.index == i.source[2].index) out.mirrors = true;
            if (!open || i.dest.mask != 7 || !constant(b) || (light.position >= 0 && light.attenuation < 0)) break;
            light.color = int16_t(b.index);
            out.lights.push_back(light);
            open = false;
            break;
        default: break;
        }
    }
    if (out.skinned && compares && out.lights.empty()) out.volume_light = behind_light, out.volume_limit = limit;
    return out;
}

const VertexFacts& SceneReader::of(const ShaderResource& s) {
    const auto [i, fresh] = shaders_.try_emplace(s.hash);
    if (fresh) i->second = read_vertex_shader(s.code);
    return i->second;
}

bool SceneReader::object_to_world(const Draw& d, std::span<const std::byte> data, Rows& out) {
    if (!d.vs || d.vs_float == kNone) return false;
    const VertexFacts& f = of(*d.vs);
    if (f.clip < 0 || uint32_t(f.clip + 4) * 16 > d.vs_float_bytes) return false;
    const float* c = reinterpret_cast<const float*>(data.data() + d.vs_float) + f.clip * 4;
    // Clip x, y and w are view x, y and z times a number each. Clip z would lose too much precision.
    const float* rows[3]{c, c + 4, c + 12};
    if (rows[2][0] == 0 && rows[2][1] == 0 && rows[2][2] == 0) return false;
    for (int r = 0; r < 3; ++r)
        for (int n = 0; n < 4; ++n) {
            double sum = n == 3 ? world_from_view_[12 + r] : 0;
            for (int k = 0; k < 3; ++k) sum += world_from_view_[k * 4 + r] * rows[k][n] * scale_[k];
            out[r * 4 + n] = sum;
        }
    return true;
}

namespace {
Vec3 transform(const Rows& m, const float* p, double w) {
    Vec3 out;
    for (int r = 0; r < 3; ++r) out[r] = float(m[r * 4] * p[0] + m[r * 4 + 1] * p[1] + m[r * 4 + 2] * p[2] + m[r * 4 + 3] * w);
    return out;
}
bool near(const Vec3& a, const Vec3& b, float by) { return std::abs(a[0] - b[0]) < by && std::abs(a[1] - b[1]) < by && std::abs(a[2] - b[2]) < by; }
bool near(const Rows& a, const Rows& b) {
    for (int n = 0; n < 12; ++n) if (std::abs(a[n] - b[n]) > 0.05) return false;
    return true;
}
// The game does not say what is made of ice, but its textures have names. These are the numbers TextureResource::content_hash gives
// them: first the picture of the surroundings that frozen things mirror, then the surfaces (IceTrail, IceCrystals, Iced, ...).
bool is_ice(const Draw& d) {
    static constexpr uint64_t surroundings = 0xbdb3cb91f31104e6;
    static constexpr uint64_t surfaces[] = {0xb09eba1054d82e82, 0x2909949a1d65df9e, 0xf0633460156d07ae, 0xa163836e9c3456ff, 0xb6d855c3840a12ef, 0x227a3bd0bd85d906,
                                            0x14642d0c2f7a3204, 0xc5d61a5f71075894, 0xf032619e69835cbb, 0x126d10a7c1761cc5, 0x651831dea864b8bf};
    const auto hash = [&](size_t n) { return d.textures[n].texture ? d.textures[n].texture->content_hash.load(std::memory_order_relaxed) : 0; };
    return hash(1) == surroundings || std::ranges::contains(surfaces, hash(0));
}
// Distance at which a lamp has faded to `rest` of its colour.
float range_of(float a, float b, float c, float core, float rest) {
    const float k = a - 1 / rest;
    if (c > 1e-6f) return core + (-b + std::sqrt(std::max(b * b - 4 * c * k, 0.f))) / (2 * c);
    return b > 1e-6f ? core - k / b : 0;
}
} // namespace

// A sphere around the character, from some vertices of its shadow volume. Each belongs to one bone: input 13 holds the register of
// the bone's matrix, input 0 the place.
void SceneReader::measure(const Frame& frame, const Draw& d, std::span<const std::byte> data, SceneFacts::Shadow& s) const {
    for (int r = 0; r < 3; ++r) s.center[r] = float(s.world[r * 4 + 3]);
    const gpu::PipelineDesc& p = d.pipeline->desc;
    int place = -1, bone = -1;
    for (int n = 0; n < p.attribute_count; ++n) {
        const gpu::Attribute& a = p.attributes[n];
        if (a.stream != 0) continue;
        if (a.location == 0 && a.format == gpu::VertexFormat::Float3) place = a.offset;
        if (a.location == 13 && a.format == gpu::VertexFormat::Short4) bone = a.offset;
    }
    const uint32_t stride = p.strides[0], count = d.indexed ? d.vertex_count : d.count;
    const int64_t first = int64_t(d.streams[0].offset) + (d.indexed ? int64_t(d.base_vertex) + d.min_vertex : int64_t(d.first)) * stride;
    std::span<const std::byte> vertices = frame.data;
    if (const BufferResource* b = d.streams[0].buffer) vertices = contents_ ? contents_(*b) : std::span<const std::byte>();
    if (place < 0 || bone < 0 || !stride || !count || first < 0 || first + int64_t(count) * stride > int64_t(vertices.size())) return;
    const float* c = reinterpret_cast<const float*>(data.data() + d.vs_float);
    Vec3 low{1e9f, 1e9f, 1e9f}, high{-1e9f, -1e9f, -1e9f};
    for (uint32_t n = 0; n < count; n += std::max(count / 200, 1u)) {
        const std::byte* v = vertices.data() + first + int64_t(n) * stride;
        float at[3];
        std::memcpy(at, v + place, sizeof at);
        int16_t row;
        std::memcpy(&row, v + bone, sizeof row);
        if (row < 0 || uint32_t(row + 3) * 16 > d.vs_float_bytes) return;
        float object[3];
        for (int r = 0; r < 3; ++r) { const float* m = c + (row + r) * 4; object[r] = m[0] * at[0] + m[1] * at[1] + m[2] * at[2] + m[3]; }
        const Vec3 world = transform(s.world, object, 1);
        for (int r = 0; r < 3; ++r) { low[r] = std::min(low[r], world[r]); high[r] = std::max(high[r], world[r]); }
    }
    const float radius = 0.5f * std::hypot(high[0] - low[0], high[1] - low[1], high[2] - low[2]);
    if (!(radius > 0.05f) || radius > 50) return;
    for (int r = 0; r < 3; ++r) s.center[r] = (low[r] + high[r]) / 2;
    // In steps, so that the texels do not change their size with every movement; some room for what the samples missed.
    s.radius = std::ceil(radius * 1.1f * 8) / 8;
}

const SceneFacts& SceneReader::read(const Frame& frame, const Targets& targets, std::span<const std::byte> data, const enhanced::Camera& camera) {
    facts_ = {};
    std::array<double, 16> view;
    std::copy(camera.view.begin(), camera.view.end(), view.begin());
    if (!enhanced::invert_affine(view, world_from_view_) || camera.projection[0] == 0 || camera.projection[5] == 0 || camera.projection[11] == 0) return facts_;
    scale_[0] = 1.0 / camera.projection[0]; scale_[1] = 1.0 / camera.projection[5]; scale_[2] = 1.0 / camera.projection[11];

    std::map<uint32_t, uint32_t> fogs;             // DrawParams of a fog -> draws
    struct Solid { uint32_t draw; Rows world; };
    std::vector<Solid> characters;
    size_t volumes = 0;
    std::vector<std::pair<gpu::Viewport, uint32_t>> viewports;
    for (uint32_t n = 0; n < frame.draws.size(); ++n) {
        const Draw& d = frame.draws[n];
        if (!d.vs || d.vs_float == kNone || frame.targets[d.targets].depth != targets.depth) continue;
        const VertexFacts& f = of(*d.vs);
        const float* c = reinterpret_cast<const float*>(data.data() + d.vs_float);
        const uint32_t registers = d.vs_float_bytes / 16;
        const gpu::PipelineDesc& p = d.pipeline->desc;
        Rows world;
        if (f.clip < 0 || !object_to_world(d, data, world)) continue;
        if (d.caller == caller::kShadowVolume) {
            if (f.volume_light < 0 || uint32_t(f.volume_light) >= registers || f.volume_limit < 0 || uint32_t(f.volume_limit) >= registers * 4) { ++volumes; continue; }
            const Vec3 light = transform(world, c + f.volume_light * 4, 1);
            const auto same = std::ranges::find_if(facts_.shadows, [&](const SceneFacts::Shadow& s) { return near(s.world, world) && near(s.light, light, 0.01f); });
            if (same == facts_.shadows.end()) {
                SceneFacts::Shadow& s = facts_.shadows.emplace_back();
                s.world = world;
                s.light = light;
                s.volume = n;
                measure(frame, d, data, s);
                ++volumes;
            }
            continue;
        }
        const bool main = frame.targets[d.targets].color[0] == targets.color[0], solid = p.depth_write && !p.blend[0].enable;
        if (!main) continue;
        if (solid) {
            const auto same = std::ranges::find_if(viewports, [&](const auto& v) { return std::memcmp(&v.first, &d.viewport, sizeof d.viewport) == 0; });
            if (same != viewports.end()) ++same->second; else viewports.emplace_back(d.viewport, 1);
        }
        if (solid && !(d.ps ? d.pipeline->pixel_key : d.pipeline->fixed_pixel.common).alpha_test) facts_.solid.push_back(n);
        if (solid && caller::character(d.caller)) characters.push_back({n, world});
        if (solid && f.mirrors && d.texture_count > 1) {
            facts_.mirrors.push_back(n);
            if (is_ice(d)) facts_.ice.push_back(&d);
        }
        if (d.params != kNone) {
            const auto& q = *reinterpret_cast<const shader::DrawParams*>(data.data() + d.params);
            if (q.fog_enable == 3 && q.fog_mode == 3 && q.fog_end > q.fog_start) {
                const auto same = std::ranges::find_if(fogs, [&](const auto& k) {
                    const auto& o = *reinterpret_cast<const shader::DrawParams*>(data.data() + k.first);
                    return o.fog_start == q.fog_start && o.fog_end == q.fog_end && o.fog_color[0] == q.fog_color[0] && o.fog_color[1] == q.fog_color[1] && o.fog_color[2] == q.fog_color[2];
                });
                if (same != fogs.end()) ++same->second; else fogs[d.params] = 1;
            }
        }
        for (const VertexFacts::LightRegisters& r : f.lights) {
            const auto inside = [&](int16_t k) { return k < 0 || uint32_t(k) < registers; };
            if (!inside(r.color) || !inside(r.position) || !inside(r.direction) || !inside(r.attenuation)) continue;
            Light l;
            l.kind = r.kind;
            const float* color = c + r.color * 4;
            if (!(std::max({color[0], color[1], color[2]}) > 0.02f)) continue;
            l.color = {color[0], color[1], color[2]};
            if (r.position >= 0) {
                const float* a = c + r.attenuation * 4;
                l.position = transform(world, c + r.position * 4, 1);
                l.falloff = {a[0], a[1], a[2]};
                l.core = r.kind == Light::Kind::Point ? std::max(a[3], 0.f) : 0;
                l.range = range_of(a[0], a[1], a[2], l.core, 0.02f);
                if (!(l.range > 0) || l.range > 200) continue;
            }
            if (r.direction >= 0) {
                const float* v = c + r.direction * 4;
                l.direction = transform(world, v, 0);
                if (r.kind == Light::Kind::Spot) { l.inner = v[3]; l.outer = c[r.attenuation * 4 + 3]; } // hot spot, edge
                const float length = std::hypot(l.direction[0], l.direction[1], l.direction[2]);
                if (!(length > 0)) continue;
                for (float& x : l.direction) x /= length;
            }
            const auto same = std::ranges::find_if(facts_.lights, [&](const Light& o) {
                return o.kind == l.kind && (l.kind == Light::Kind::Directional || near(o.position, l.position, 0.1f)) && (l.kind == Light::Kind::Point || near(o.direction, l.direction, 0.02f));
            });
            if (same == facts_.lights.end()) facts_.lights.push_back(l);
            else for (int k = 0; k < 3; ++k) same->color[k] = std::max(same->color[k], l.color[k]);  // the game fades lamps for each object
        }
    }
    // The game draws some shadows without the character: when it fades, or when only its shadow could be in the picture.
    for (SceneFacts::Shadow& s : facts_.shadows)
        for (const Solid& c : characters) if (near(c.world, s.world)) s.casters.push_back(c.draw);
    facts_.shadows_complete = !facts_.shadows.empty() && volumes == facts_.shadows.size();
    if (const auto most = std::ranges::max_element(viewports, {}, [](const auto& v) { return v.second; }); most != viewports.end()) facts_.viewport = most->first;
    std::erase_if(facts_.solid, [&](uint32_t n) { return frame.draws[n].viewport.min_depth != facts_.viewport.min_depth; }); // the sky
    if (const auto most = std::ranges::max_element(fogs, {}, [](const auto& k) { return k.second; }); most != fogs.end()) {
        const auto& q = *reinterpret_cast<const shader::DrawParams*>(data.data() + most->first);
        facts_.fog = {true, q.fog_start, q.fog_end, {q.fog_color[0], q.fog_color[1], q.fog_color[2]}};
    }
    return facts_;
}

void LampMemory::follow(std::span<const Light> found, double seconds, bool cut) {
    const float up = cut ? 1.f : float(seconds / 0.25), down = cut ? 1.f : float(seconds / 1.0);
    for (Lamp& l : lamps_) l.seen = false;
    for (const Light& f : found) {
        const auto same = std::ranges::find_if(lamps_, [&](const Lamp& l) {
            float off = 0;
            for (int n = 0; n < 3; ++n) off += std::abs(l.light.position[n] - f.position[n]);
            return !l.seen && l.light.kind == f.kind && off < 0.6f;
        });
        const bool known = same != lamps_.end();
        Lamp& l = known ? *same : lamps_.emplace_back();
        const Vec3 before = l.light.color;
        l.light = f;
        const float bright = std::max({f.color[0], f.color[1], f.color[2]});
        l.most = std::max(l.most, bright);
        if (known && !cut)
            for (size_t n = 0; n < 3; ++n) l.light.color[n] = std::clamp(f.color[n], before[n] - down * l.most, before[n] + up * l.most);
        if (l.light.color == f.color) l.most = bright;
        l.seen = true;
    }
    for (Lamp& l : lamps_) l.level = std::clamp(l.seen ? l.level + up : l.level - down, 0.f, 1.f);
    std::erase_if(lamps_, [](const Lamp& l) { return l.level <= 0; });
    lights_.clear();
    for (const Lamp& l : lamps_) {
        lights_.push_back(l.light);
        for (float& v : lights_.back().color) v *= l.level;
    }
}
} // namespace xmn::render
