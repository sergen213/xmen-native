#include "render/interpolate.h"
#include "render/executor.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <optional>
#include <unordered_map>

namespace xmn::render {
using d3d9::CommandType;
using d3d9::Draw;
using d3d9::Frame;
using d3d9::kNone;
namespace {
constexpr float kCutShift = 0.5f;                  // median movement in half screens within one step
constexpr float kCutCosine = 0.866f;               // camera turned by more than 30 degrees
constexpr float kTeleport = 0.6f;                  // movement on its own, relative to the distance from the camera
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
    if (d.vs) {                                    // c10 to c13, see is_flat_draw()
        const float* c = f.at<float>(d.vs_float) + 40;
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

struct Key {
    const d3d9::PipelineState* pipeline;
    const void *vertices, *indices, *texture;
    uint32_t caller, first, count, base, targets;
    bool operator==(const Key&) const = default;
};
struct KeyHash {
    size_t operator()(const Key& k) const {
        size_t h = 0;
        for (const uint64_t v : {uint64_t(uintptr_t(k.pipeline)), uint64_t(uintptr_t(k.vertices)), uint64_t(uintptr_t(k.indices)), uint64_t(uintptr_t(k.texture)),
                                 uint64_t(k.caller) << 32 | k.first, uint64_t(k.count) << 32 | k.base, uint64_t(k.targets)})
            h = (h ^ v) * 0x9e3779b97f4a7c15ull, h ^= h >> 32;
        return h;
    }
};
// Addresses are compared, never followed. Vertices inside the frame have no identity of their own, so only their number counts.
Key key_of(const Frame& f, const Draw& d) {
    const auto& s = d.streams[0];
    const auto& t = f.targets[d.targets];
    return {d.pipeline, s.buffer, d.indices.buffer, d.texture_count ? d.textures[0].texture : nullptr, d.caller, s.buffer && (!d.indexed || d.indices.buffer) ? d.first : 0, d.count,
            s.buffer ? uint32_t(d.base_vertex) ^ s.offset : 0, t.width << 16 ^ t.height};
}
} // namespace

void Interpolator::prepare(const Frame& previous, const Frame& current) {
    previous_ = &previous;
    current_ = &current;
    blocks_.clear();
    vertices_.clear();
    report_ = {};

    struct Pair { const Draw *a, *b; Matrix ma, mb; bool good = true; };
    std::unordered_map<Key, std::vector<const Draw*>, KeyHash> earlier;
    size_t solid_before = 0;
    for (const Draw& d : previous.draws)
        if (!is_flat_draw(previous, d)) { earlier[key_of(previous, d)].push_back(&d); ++solid_before; }
    std::unordered_map<Key, std::vector<const Draw*>, KeyHash> later;
    for (const Draw& d : current.draws)
        if (!is_flat_draw(current, d)) { later[key_of(current, d)].push_back(&d); ++report_.solid; }

    std::vector<Pair> pairs;
    pairs.reserve(report_.solid);
    for (auto& [key, now] : later) {
        const auto it = earlier.find(key);
        if (it == earlier.end()) continue;
        std::vector<const Draw*>& before = it->second;
        if (before.size() == now.size()) {         // several copies of one object: the game draws them in the same order
            for (size_t n = 0; n < now.size(); ++n) pairs.push_back({before[n], now[n], clip_matrix(previous, *before[n]), clip_matrix(current, *now[n])});
            continue;
        }
        for (const Draw* d : now) {                // one came or went: the nearest one is the partner
            const Matrix mb = clip_matrix(current, *d);
            size_t best = before.size();
            double least = 0;
            for (size_t n = 0; n < before.size(); ++n) {
                if (!before[n]) continue;
                const Vec4 p = origin(clip_matrix(previous, *before[n])), q = origin(mb);
                const double distance = std::hypot(p[0] - q[0], p[1] - q[1], p[3] - q[3]);
                if (best == before.size() || distance < least) { best = n; least = distance; }
            }
            if (best == before.size()) break;
            pairs.push_back({before[best], d, clip_matrix(previous, *before[best]), mb});
            before[best] = nullptr;
        }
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
    if (turned || (shifts.size() >= 3 && middle > kCutShift) || pairs.size() * 2 < std::max<size_t>(report_.solid, solid_before)) { report_.cut = true; return; }

    // ---- the camera's own movement: what most draws have in common, since most of a level stands still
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
    Matrix camera;
    for (const Matrix& m : samples) {
        const size_t n = size_t(std::ranges::count_if(samples, [&](const Matrix& o) { return alike(m, o); }));
        if (n > votes) { votes = n; camera = m; }
    }
    const bool camera_known = votes >= 3 && votes * 4 >= samples.size();
    for (Pair& p : pairs) {
        const double x = cosine(p.ma.row[0], p.mb.row[0]), w = cosine(p.ma.row[3], p.mb.row[3]);
        if (std::min(x, w) < kTurnCosine) { p.good = false; continue; }
        if (!camera_known) continue;
        const Vec4 a = origin(camera * p.ma), b = origin(p.mb);
        if (std::hypot(a[0] - b[0], a[1] - b[1], a[3] - b[3]) > kTeleport * std::max(std::abs(b[3]), 1e-3)) { p.good = false; ++report_.teleported; }
    }

    // ---- what to blend. Draws may share a block; it changes only when all of them agree on the partner.
    constexpr uint32_t untouched = ~0u, refused = ~0u - 1;
    std::vector<uint32_t> partner(current.data.size() / 256 + 1, untouched);
    const auto want = [&](uint32_t at, uint32_t from) {
        if (at == kNone) return;
        uint32_t& p = partner[at / 256];
        p = p == untouched || p == from ? from : refused;
    };
    std::unordered_map<const Draw*, const Pair*> pair_of;
    for (const Pair& p : pairs) if (p.good) pair_of.emplace(p.b, &p);
    const auto usable = [](uint32_t a, uint32_t b) { return a != kNone && b != kNone; };
    for (const Draw& d : current.draws) {
        const auto it = pair_of.find(&d);
        const Draw* a = it == pair_of.end() ? nullptr : it->second->a;
        want(d.vs_float, a && usable(a->vs_float, d.vs_float) && a->vs_float_bytes == d.vs_float_bytes ? a->vs_float : refused);
        want(d.ps_float, a && usable(a->ps_float, d.ps_float) && a->ps_float_bytes == d.ps_float_bytes ? a->ps_float : refused);
        want(d.fixed_vertex, a && usable(a->fixed_vertex, d.fixed_vertex) ? a->fixed_vertex : refused);
    }
    const auto take = [&](uint32_t at, uint32_t bytes) {
        if (at == kNone || bytes == 0) return;
        uint32_t& p = partner[at / 256];
        if (p != untouched && p != refused && std::memcmp(previous.data.data() + p, current.data.data() + at, bytes) != 0) blocks_.push_back({at, p, bytes / 4});
        p = refused;                               // once per block
    };
    for (const Pair& p : pairs) {
        if (!p.good) continue;
        const Draw &a = *p.a, &b = *p.b;
        ++report_.blended;
        take(b.vs_float, b.vs_float_bytes);
        take(b.ps_float, b.ps_float_bytes);
        take(b.fixed_vertex, sizeof(shader::FixedVertex));
        // Vertices that the game computes anew for each step (particles, trails, cloth).
        const int s = b.pipeline->position_stream;
        if (s < 0 || s >= b.stream_count || s >= a.stream_count || b.streams[s].buffer || a.streams[s].buffer) continue;
        const uint32_t count = b.indexed ? b.vertex_count : b.count, before = a.indexed ? a.vertex_count : a.count;
        const uint32_t size = b.pipeline->position_format == gpu::VertexFormat::Float3 ? 3 : b.pipeline->position_format == gpu::VertexFormat::Float4 ? 4 : 0;
        const uint32_t step = b.pipeline->desc.strides[s];
        if (count == 0 || count != before || size == 0 || step == 0) continue;
        const auto start = [&](const Draw& d) { return int64_t(d.streams[s].offset) + (d.indexed ? int64_t(d.base_vertex) + d.min_vertex : int64_t(d.first)) * step + b.pipeline->position_offset; };
        const int64_t to = start(b), from = start(a), extent = int64_t(count - 1) * step + size * 4;
        if (to < 0 || from < 0 || to + extent > int64_t(current.data.size()) || from + extent > int64_t(previous.data.size())) continue;
        vertices_.push_back({uint32_t(to), uint32_t(from), step, count, size});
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
            const bool wraps = std::abs(change) > 0.75f && std::abs(u) <= 1.001f && std::abs(v) <= 1.001f;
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
