#include "render/interpolate.h"
#include "render/profile.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <optional>
#include <unordered_map>

namespace xmn::render {
using d3d9::Draw;
using d3d9::Frame;
using d3d9::kNone;
namespace {
constexpr float kCutShift = 0.5f;                  // median movement in half screens within one step
constexpr float kCutCosine = 0.866f;               // camera turned by more than 30 degrees
constexpr float kTeleport = 0.6f;                  // movement on its own, relative to the distance from the camera
constexpr double kUnlike = 2;                      // clouds that share no constant are as unlikely a pair as with two metres between them
constexpr double kCloudStep = 4;                   // metres that a cloud can move within one step
constexpr double kMostUnlike = 0.1;                // measured: at most 0.05 for the same cloud one step later, 0.15 for others
constexpr float kTurnCosine = 0.707f;              // a faster turn would make the object shrink on the way

using Vec4 = std::array<double, 4>;
struct Matrix { std::array<Vec4, 4> row{}; };      // clip = M * object
Matrix operator*(const Matrix& a, const Matrix& b) {
    Matrix m;
    for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) for (int k = 0; k < 4; ++k) m.row[i][j] += a.row[i][k] * b.row[k][j];
    return m;
}
std::optional<Matrix> inverse(Matrix a) {          // Gauss-Jordan with row exchange
    Matrix r;
    for (int i = 0; i < 4; ++i) r.row[i][i] = 1;
    for (int c = 0; c < 4; ++c) {
        int p = c;
        for (int i = c + 1; i < 4; ++i) if (std::abs(a.row[i][c]) > std::abs(a.row[p][c])) p = i;
        if (std::abs(a.row[p][c]) < 1e-12) return {};
        std::swap(a.row[p], a.row[c]); std::swap(r.row[p], r.row[c]);
        const double f = 1 / a.row[c][c];
        for (int j = 0; j < 4; ++j) { a.row[c][j] *= f; r.row[c][j] *= f; }
        for (int i = 0; i < 4; ++i) {
            if (i == c) continue;
            const double g = a.row[i][c];
            for (int j = 0; j < 4; ++j) { a.row[i][j] -= g * a.row[c][j]; r.row[i][j] -= g * r.row[c][j]; }
        }
    }
    return r;
}

// Object space to clip space of a 3D draw.
Matrix clip_matrix(const Frame& f, const Draw& d) {
    Matrix m;
    if (d.vs) {                                    // is_flat_draw() was asked before: it has the rows
        const float* c = f.at<float>(d.vs_float) + d.vs->info.clip_rows * 4;
        for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) m.row[i][j] = c[i * 4 + j];
        return m;
    }
    const auto& v = *f.at<shader::FixedVertex>(d.fixed_vertex);
    for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) for (int k = 0; k < 4; ++k) m.row[i][j] += double(v.world_view[0][j * 4 + k]) * v.projection[k * 4 + i];
    return m;
}
Vec4 origin(const Matrix& m) { return {m.row[0][3], m.row[1][3], m.row[2][3], m.row[3][3]}; }

double cosine(const Vec4& a, const Vec4& b) {      // of the first three components
    const double ab = a[0] * b[0] + a[1] * b[1] + a[2] * b[2], aa = a[0] * a[0] + a[1] * a[1] + a[2] * a[2], bb = b[0] * b[0] + b[1] * b[1] + b[2] * b[2];
    return aa > 0 && bb > 0 ? ab / std::sqrt(aa * bb) : 1;
}

// Registers (four floats) up to `end`; `wraps`: may hold values that run around, such as a texture's movement.
struct Range { uint32_t end; bool wraps; };
// From the names in the game's own shader texts: 10-13 object to clip space, 18-21 to world, 53-56 projection. Shaders with
// relative addressing keep bones in the upper registers.
constexpr Range kVertexRanges[] = {{10, true}, {14, false}, {18, true}, {22, false}, {53, true}, {57, false}, {~0u, true}};
constexpr Range kPixelRanges[] = {{~0u, true}};
constexpr Range kFixedRanges[] = {{offsetof(shader::FixedVertex, texture) / 16, false}, {offsetof(shader::FixedVertex, ambient) / 16, true}, {~0u, false}};

struct Key {
    const void *pipeline, *vertices, *indices, *texture;
    uint64_t shape;
    uint32_t caller, first, count, base, targets;
    bool operator==(const Key&) const = default;
};
struct KeyHash {
    size_t operator()(const Key& k) const {
        size_t h = 0;
        for (const uint64_t v : {uint64_t(uintptr_t(k.pipeline)), uint64_t(uintptr_t(k.vertices)), uint64_t(uintptr_t(k.indices)), uint64_t(uintptr_t(k.texture)), k.shape,
                                 uint64_t(k.caller) << 32 | k.first, uint64_t(k.count) << 32 | k.base, uint64_t(k.targets)})
            h = (h ^ v) * 0x9e3779b97f4a7c15ull, h ^= h >> 32;
        return h;
    }
};

// Vertices of a draw that lie inside the frame's data; count = 0 when they do not.
struct Span { uint32_t at = 0, stride = 0, count = 0; };
Span vertices_of(const Frame& f, const Draw& d, uint32_t stream) {
    if (stream >= d.stream_count || d.streams[stream].buffer) return {};
    const uint32_t stride = d.pipeline->desc.strides[stream], count = d.indexed ? d.vertex_count : d.count;
    const int64_t at = int64_t(d.streams[stream].offset) + (d.indexed ? int64_t(d.base_vertex) + d.min_vertex : int64_t(d.first)) * stride;
    if (stride == 0 || count == 0 || at < 0 || at + int64_t(count) * stride > int64_t(f.data.size())) return {};
    return {uint32_t(at), stride, count};
}

// The game passes most meshes along with the draw, so they have no identity. What stays the same when a mesh moves or bends is
// how its vertices are connected and how the texture lies on it: a few samples of both tell meshes apart.
uint64_t shape_of(const Frame& f, const Draw& d) {
    uint64_t h = d.vertex_count;
    const auto mix = [&](uint64_t v) { h = (h ^ v) * 0x9e3779b97f4a7c15ull; h ^= h >> 32; };
    if (d.indexed && !d.indices.buffer) {
        const uint32_t size = d.index32 ? 4 : 2;
        for (uint32_t n = 0; n < 8; ++n) {
            const uint64_t at = d.indices.offset + (uint64_t(d.first) + uint64_t(d.count - 1) * n / 7) * size;
            uint32_t index = 0;
            if (at + size <= f.data.size()) std::memcpy(&index, f.data.data() + at, size);
            mix(index - d.min_vertex);
        }
    }
    int coordinates = -1;
    if (d.vs) { for (const shader::Input& i : d.vs->info.inputs) if (i.usage == shader::Usage::TexCoord && i.index == 0) coordinates = i.reg; }
    else coordinates = shader::InTexCoord0;
    const gpu::PipelineDesc& p = d.pipeline->desc;
    for (uint32_t n = 0; n < p.attribute_count; ++n) {
        const gpu::Attribute& a = p.attributes[n];
        if (a.location != coordinates) continue;
        const Span v = vertices_of(f, d, a.stream);
        for (uint32_t k = 0; v.count && k < 8; ++k) {
            uint64_t uv = 0;
            const uint64_t at = v.at + uint64_t(v.count - 1) * k / 7 * v.stride + a.offset;
            if (at + sizeof uv <= f.data.size()) std::memcpy(&uv, f.data.data() + at, sizeof uv);
            mix(uv);
        }
    }
    return h;
}

// What has to be equal for two draws to be the same object. Animated textures change the texture, distance and light the pipeline,
// lightning and trails the shape, so whatever finds no partner is compared again with less.
enum class Match { Everything, Mesh, Size };
// Smoke, fire, sparks: transparent, and the game makes the vertices anew for each step. Their number says nothing about which cloud it is.
bool is_cloud(const Draw& d) {
    const gpu::PipelineDesc& p = d.pipeline->desc;
    return p.blend[0].enable && !p.depth_write && !d.streams[0].buffer;
}
// Addresses are compared, never followed.
Key key_of(const Frame& f, const Draw& d, Match match) {
    const auto& s = d.streams[0];
    const auto& t = f.targets[d.targets];
    Key k{d.pipeline, s.buffer, d.indices.buffer, d.texture_count ? d.textures[0].texture : nullptr, s.buffer || match == Match::Size ? 0 : shape_of(f, d), d.caller,
          s.buffer && (!d.indexed || d.indices.buffer) ? d.first : 0, d.count, s.buffer ? uint32_t(d.base_vertex) ^ s.offset : 0, t.width << 16 ^ t.height};
    if (match != Match::Everything) { k.pipeline = d.vs; k.texture = nullptr; }
    if (is_cloud(d)) k.shape = k.first = k.count = 0;
    return k;
}
struct Item { const Draw* draw; Matrix clip; bool taken = false; };
struct Pair { const Draw *a, *b; Matrix ma, mb; };

// 0 to 1: the share of constants that tell two draws apart, without their matrices. Several clouds of smoke may stand at one place and
// differ only in their colours and times there.
double unlike(const Frame& f, const Draw& a, const Frame& g, const Draw& b) {
    uint32_t seen = 0, other = 0;
    const auto compare = [&](uint32_t at, uint32_t from, uint32_t first, uint32_t end) {
        const float *u = f.at<float>(at), *v = g.at<float>(from);
        for (uint32_t n = first * 4; n < end * 4; ++n) { ++seen; other += !(std::abs(u[n] - v[n]) <= 0.05f * (std::abs(u[n]) + std::abs(v[n])) + 1e-4f); }
    };
    if (a.vs_float != kNone && b.vs_float != kNone && a.vs_float_bytes == b.vs_float_bytes) {
        const uint32_t end = std::min(b.vs_float_bytes / 16, 64u);
        for (const auto& [first, last] : {std::pair{0u, 10u}, {14u, 18u}, {22u, 53u}, {57u, 64u}}) compare(a.vs_float, b.vs_float, first, std::max(first, std::min(last, end)));
    }
    if (a.ps_float != kNone && b.ps_float != kNone && a.ps_float_bytes == b.ps_float_bytes) compare(a.ps_float, b.ps_float, 0, b.ps_float_bytes / 16);
    return seen ? double(other) / seen : 0;
}

// The movement that most objects have in common comes from the camera, since most of a level stands still.
std::optional<Matrix> common_movement(const std::vector<Pair>& pairs) {
    std::vector<Matrix> samples;
    const size_t stride = std::max<size_t>(1, pairs.size() / 64);
    for (size_t n = 0; n < pairs.size(); n += stride)
        if (const auto inv = inverse(pairs[n].ma)) samples.push_back(pairs[n].mb * *inv);
    const auto alike = [](const Matrix& a, const Matrix& b) {
        for (int i = 0; i < 4; ++i) {
            if (i == 2) continue;                  // depth follows from the rest
            for (int j = 0; j < 4; ++j) if (std::abs(a.row[i][j] - b.row[i][j]) > 2e-3 * (1 + std::abs(a.row[i][j]))) return false;
        }
        return true;
    };
    size_t votes = 0;
    const Matrix* best = nullptr;
    for (const Matrix& m : samples) {
        const size_t n = size_t(std::ranges::count_if(samples, [&](const Matrix& o) { return alike(m, o); }));
        if (n > votes) { votes = n; best = &m; }
    }
    if (votes < 3 || votes * 4 < samples.size()) return {};
    return *best;
}

// False for an object that turned too far or jumped. An object may follow the world (it stands still) or the camera (the sky, the
// player); far from both is a jump.
bool moves_smoothly(const Matrix& a, const Matrix& b, const std::optional<Matrix>& camera) {
    if (std::min(cosine(a.row[0], b.row[0]), cosine(a.row[3], b.row[3])) < kTurnCosine) return false;
    if (!camera) return true;
    const Vec4 p = origin(a), q = origin(b), e = origin(*camera * a);
    const double moved = std::min(std::hypot(p[0] - q[0], p[1] - q[1], p[3] - q[3]), std::hypot(e[0] - q[0], e[1] - q[1], e[3] - q[3]));
    return moved <= kTeleport * std::max({std::abs(q[0]), std::abs(q[1]), std::abs(q[3])}) + 1e-3;
}

// Blend positions only when the mesh keeps its shape roughly: on average a vertex moves less than a quarter of the mesh's size.
bool keeps_shape(const float* before, const float* now, uint32_t stride, uint32_t count) {
    std::array<float, 3> low{1e30f, 1e30f, 1e30f}, high{-1e30f, -1e30f, -1e30f};
    double moved = 0;
    for (uint32_t n = 0; n < count; ++n) {
        float d = 0;
        for (size_t c = 0; c < 3; ++c) {
            low[c] = std::min(low[c], now[c]);
            high[c] = std::max(high[c], now[c]);
            d += std::abs(now[c] - before[c]);
        }
        moved += double(d);
        before += stride / 4;
        now += stride / 4;
    }
    return moved / count < 0.25 * double(high[0] - low[0] + high[1] - low[1] + high[2] - low[2]);
}
} // namespace

void Interpolator::prepare(const Frame& previous, const Frame& current) {
    XMN_ZONE("match draws");
    previous_ = &previous;
    current_ = &current;
    blocks_.clear();
    vertices_.clear();
    report_ = {};

    std::vector<Item> before, now;
    for (const Draw& d : previous.draws) if (!is_flat_draw(previous, d)) before.push_back({&d, clip_matrix(previous, d)});
    for (const Draw& d : current.draws) if (!is_flat_draw(current, d)) now.push_back({&d, clip_matrix(current, d)});
    report_.solid = uint32_t(now.size());

    std::vector<Pair> pairs;
    pairs.reserve(now.size());
    const auto join = [&](Item& a, Item& b) { a.taken = b.taken = true; pairs.push_back({a.draw, b.draw, a.clip, b.clip}); };
    std::optional<Matrix> camera;
    const auto drop_jumps = [&] {
        report_.teleported += uint32_t(std::erase_if(pairs, [&](const Pair& p) { return !moves_smoothly(p.ma, p.mb, camera); }));
    };
    struct Group { std::vector<Item*> before, now; };
    std::unordered_map<Key, Group, KeyHash> groups;
    struct Candidate { double distance; Item *a, *b; };
    std::vector<Candidate> candidates;
    for (const Match match : {Match::Everything, Match::Mesh, Match::Size}) {
        groups.clear();
        for (Item& i : now) if (!i.taken) groups[key_of(current, *i.draw, match)].now.push_back(&i);
        for (Item& i : before)
            if (!i.taken)
                if (const auto g = groups.find(key_of(previous, *i.draw, match)); g != groups.end()) g->second.before.push_back(&i);
        if (match == Match::Everything) {          // unique objects show how the camera moved
            for (auto& [key, g] : groups) if (g.now.size() == 1 && g.before.size() == 1 && !is_cloud(*g.now[0]->draw)) join(*g.before[0], *g.now[0]);
            camera = common_movement(pairs);
            drop_jumps();
        }
        // Several copies of one object. Their order says little, because the game sorts by distance and copies come and go: the
        // nearest ones belong together, as seen from where the camera's movement would have put them.
        for (auto& [key, g] : groups) {
            if (g.before.empty() || g.now.size() * g.before.size() > 65536) continue;
            candidates.clear();
            const bool clouds = is_cloud(*g.now[0]->draw);
            for (Item* a : g.before) {
                if (a->taken) continue;
                const Vec4 p = origin(a->clip), e = camera ? origin(*camera * a->clip) : p;
                for (Item* b : g.now) {
                    if (b->taken) continue;
                    const Vec4 q = origin(b->clip);
                    double distance = std::min(std::hypot(e[0] - q[0], e[1] - q[1], e[3] - q[3]), std::hypot(p[0] - q[0], p[1] - q[1], p[3] - q[3]));
                    if (clouds) {
                        if (distance > kCloudStep) continue;
                        const double other = unlike(previous, *a->draw, current, *b->draw);
                        if (other > kMostUnlike) continue;
                        distance += kUnlike * other;
                    }
                    candidates.push_back({distance, a, b});
                }
            }
            std::ranges::stable_sort(candidates, {}, &Candidate::distance);
            for (const Candidate& c : candidates)
                if (!c.a->taken && !c.b->taken && moves_smoothly(c.a->clip, c.b->clip, camera)) join(*c.a, *c.b);
        }
        if (match == Match::Everything && !camera && (camera = common_movement(pairs))) drop_jumps();
    }
    report_.matched = uint32_t(pairs.size());
    if (pairs.empty()) { report_.cut = true; return; }

    // ---- cuts
    std::vector<double> shifts;
    for (const Pair& p : pairs) {
        const Vec4 a = origin(p.ma), b = origin(p.mb);
        if (a[3] > 0 && b[3] > 0) shifts.push_back(std::hypot(a[0] / a[3] - b[0] / b[3], a[1] / a[3] - b[1] / b[3]));
    }
    double middle = 0;
    if (!shifts.empty()) {
        const auto m = shifts.begin() + long(shifts.size() / 2);
        std::nth_element(shifts.begin(), m, shifts.end());
        middle = *m;
    }
    bool turned = false;
    if (previous.has_camera && current.has_camera) {
        const auto forward = [](const Frame& f) { return Vec4{f.view[2], f.view[6], f.view[10], 0}; };
        turned = cosine(forward(previous), forward(current)) < kCutCosine;
    }
    if (turned || (shifts.size() >= 3 && middle > kCutShift) || pairs.size() * 2 < std::max(now.size(), before.size())) { report_.cut = true; return; }

    // ---- what to blend. Draws may share a block; it changes only when all of them agree on the partner.
    constexpr uint32_t untouched = ~0u, refused = ~0u - 1;
    std::vector<uint32_t> partner(current.data.size() / 256 + 1, untouched);
    const auto want = [&](uint32_t at, uint32_t from) {
        if (at == kNone) return;
        uint32_t& p = partner[at / 256];
        p = p == untouched || p == from ? from : refused;
    };
    std::unordered_map<const Draw*, const Pair*> pair_of;
    for (const Pair& p : pairs) pair_of.emplace(p.b, &p);
    const auto usable = [](uint32_t a, uint32_t b) { return a != kNone && b != kNone; };
    for (const Draw& d : current.draws) {
        const auto it = pair_of.find(&d);
        const Draw* a = it == pair_of.end() ? nullptr : it->second->a;
        want(d.vs_float, a && usable(a->vs_float, d.vs_float) && a->vs_float_bytes == d.vs_float_bytes ? a->vs_float : refused);
        want(d.ps_float, a && usable(a->ps_float, d.ps_float) && a->ps_float_bytes == d.ps_float_bytes ? a->ps_float : refused);
        want(d.fixed_vertex, a && usable(a->fixed_vertex, d.fixed_vertex) ? a->fixed_vertex : refused);
    }
    const auto take = [&](uint32_t at, uint32_t bytes, std::span<const Range> ranges) {
        if (at == kNone || bytes == 0) return;
        uint32_t& p = partner[at / 256];
        if (p != untouched && p != refused && std::memcmp(previous.data.data() + p, current.data.data() + at, bytes) != 0) {
            uint32_t begin = 0;
            for (const Range& r : ranges) {
                const uint32_t end = std::min(bytes / 16, r.end);
                if (end > begin) blocks_.push_back({at + begin * 16, p + begin * 16, (end - begin) * 4, r.wraps});
                begin = std::max(begin, end);
            }
        }
        p = refused;                               // once per block
    };
    for (const Pair& p : pairs) {
        const Draw &a = *p.a, &b = *p.b;
        ++report_.blended;
        const bool relative = b.vs && b.vs->info.float_constants >= 224;
        const Range skinned[] = {{b.vs ? std::min(uint32_t(b.vs->info.clip_rows), 10u) : 10u, true}, {~0u, false}}; // from the matrix on no value runs around
        take(b.vs_float, b.vs_float_bytes, relative ? std::span<const Range>(skinned) : kVertexRanges);
        take(b.ps_float, b.ps_float_bytes, kPixelRanges);
        take(b.fixed_vertex, sizeof(shader::FixedVertex), kFixedRanges);
        // Vertices that the game computes itself for each step.
        const int8_t stream = b.pipeline->position_stream;
        if (stream < 0) continue;
        const Span to = vertices_of(current, b, uint32_t(stream)), from = vertices_of(previous, a, uint32_t(stream));
        const uint32_t size = b.pipeline->position_format == gpu::VertexFormat::Float3 ? 3 : b.pipeline->position_format == gpu::VertexFormat::Float4 ? 4 : 0;
        if (to.count == 0 || to.count != from.count || size == 0) continue;
        if (std::memcmp(current.data.data() + to.at, previous.data.data() + from.at, size_t(to.count) * to.stride) == 0) continue;
        const uint32_t offset = b.pipeline->position_offset;
        if (!keeps_shape(previous.at<float>(from.at + offset), current.at<float>(to.at + offset), to.stride, to.count)) continue;
        vertices_.push_back({to.at + offset, from.at + offset, to.stride, to.count, size});
    }
    if (blocks_.empty() && vertices_.empty()) return;
    scratch_.resize(current.data.size());
    std::memcpy(scratch_.data(), current.data.data(), scratch_.size());
}

std::span<const std::byte> Interpolator::blend(float t) {
    if (report_.cut || (blocks_.empty() && vertices_.empty()) || t >= 1) return {};
    const auto at = [](const std::byte* base, size_t offset) { return reinterpret_cast<const float*>(base + offset); };
    const auto to = [&](size_t offset) { return reinterpret_cast<float*>(scratch_.data() + offset); };
    for (const Block& b : blocks_) {
        const float *p = at(previous_->data.data(), b.previous), *q = at(current_->data.data(), b.current);
        float* o = to(b.current);
        // A value that runs around (texture movement, 0.98 -> 0.02) jumps by nearly one inside -1..1: it is not blended.
        // Everything else is, matrices included: over one step the straight line between two positions is close to the arc.
        for (uint32_t n = 0; n < b.floats; ++n) {
            const float u = p[n], v = q[n], change = v - u;
            const bool wraps = b.wraps && std::abs(change) > 0.75f && std::abs(u) <= 1.001f && std::abs(v) <= 1.001f;
            const float mixed = u + change * t;
            o[n] = wraps || !(std::abs(mixed) <= 3.4e38f) ? v : mixed;
        }
    }
    for (const Vertices& v : vertices_)
        for (uint32_t n = 0; n < v.count; ++n) {
            const float *p = at(previous_->data.data(), v.previous + size_t(n) * v.stride), *q = at(current_->data.data(), v.current + size_t(n) * v.stride);
            float* o = to(v.current + size_t(n) * v.stride);
            for (uint32_t c = 0; c < v.floats; ++c) o[c] = p[c] + (q[c] - p[c]) * t;
        }
    return scratch_;
}

FrameCamera Interpolator::camera(float t) const {
    FrameCamera c{current_->view, current_->projection};
    if (report_.cut || t >= 1 || !previous_->has_camera) return c;
    for (size_t n = 0; n < 16; ++n) {
        c.view[n] = std::lerp(previous_->view[n], c.view[n], t);
        c.projection[n] = std::lerp(previous_->projection[n], c.projection[n], t);
    }
    return c;
}

// ---- time ----------------------------------------------------------------------------------------------------
void StepClock::arrived(uint64_t step, int64_t time_ns) {
    const double time = double(time_ns);
    if (!valid_ || step <= step_ || step - step_ > 8) {
        valid_ = true;
        step_ = step;
        distance_ = 1;
        start_ = time;
        return;
    }
    distance_ = step - step_;
    step_ = step;
    const double measured = (time - start_) / double(distance_);
    // The moment of arrival jitters by the length of a game frame. Follow it slowly, unless it is far away.
    const double expected = start_ + period_ * double(distance_), error = time - expected;
    if (std::abs(error) > period_) { start_ = time; return; }
    start_ = expected + error * 0.1;
    if (measured > kPeriod * 0.8 && measured < kPeriod * 1.2) period_ += (measured - period_) * 0.02;
}

float StepClock::position(int64_t now) const {
    if (!valid_) return 1;
    return float(std::clamp((double(now) - start_) / (period_ * double(distance_)), 0.0, 1.0));
}
} // namespace xmn::render
