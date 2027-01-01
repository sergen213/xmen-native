#pragma once
// Direct interpretation of vs_1_1 and ps_1_1 instructions, written from the reference pages and independent of the translator.
#include "shader/bytecode.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cfloat>
#include <cmath>

namespace xmn::shader::test {
using Vec = std::array<float, 4>;
struct Machine {
    const Shader* s;
    std::array<Vec, 16> input{};
    std::array<Vec, 256> constants{};
    std::array<Vec, 12> r{};
    std::array<Vec, 4> t{}, texture{};
    std::array<Vec, 2> color{Vec{1, 1, 1, 1}, Vec{}};
    std::array<Vec, 8> texcoord{};
    Vec position{}, fog{1, 1, 1, 1};
    int a0 = 0;
    bool sample_by_coordinates = false;  // tex, texreg2ar, texbem give a value made of the stage and the coordinates they ask for

    static float times(float a, float b) { return a == 0 || b == 0 ? 0 : a * b; }
    static Vec made_up_sample(int stage, float u, float v) {
        const auto wave = [](float x) { return std::abs(x - std::floor(x) - 0.5f) * 2; };
        return {wave(u + 0.13f * float(stage)), wave(v * 1.7f + 0.31f), wave(u * 0.7f + v), wave(u - v * 0.3f + 0.57f * float(stage + 1))};
    }
    Vec fetch(const Source& o, unsigned row = 0) const {
        const int index = static_cast<int>(o.index + row) + (o.relative.used ? a0 : 0);
        Vec raw{};
        if (o.type == Reg::Temp) raw = r[index];
        else if (o.type == Reg::Input) raw = input[index];
        else if (o.type == Reg::Addr) raw = t[index];
        else if (index >= 0 && index < 256) raw = constants[index];
        Vec v;
        for (unsigned n = 0; n < 4; ++n) {
            float x = raw[o.component(n)];
            if (!s->vertex && o.type == Reg::Const) x = std::clamp(x, -1.f, 1.f);
            switch (o.modifier) {
            case Mod::Neg: x = -x; break;
            case Mod::Comp: x = 1 - x; break;
            case Mod::Bias: x -= .5f; break;
            case Mod::Sign: x = 2 * x - 1; break;
            default: break;
            }
            v[n] = x;
        }
        return v;
    }
    static float dot(const Vec& a, const Vec& b, int n) {
        float sum = 0;
        for (int k = 0; k < n; ++k) sum += times(a[k], b[k]);
        return sum;
    }
    bool step(const Instruction& i) {
        if (i.op == Op::Dcl) return true;
        if (i.op == Op::Def) return constants[i.dest.index] = std::bit_cast<Vec>(i.immediate), true;
        Vec a{}, b{}, c{}, v{};
        if (i.source_count > 0) a = fetch(i.source[0]);
        if (i.source_count > 1) b = fetch(i.source[1]);
        if (i.source_count > 2) c = fetch(i.source[2]);
        auto each = [&](auto f) { for (int n = 0; n < 4; ++n) v[n] = f(n); };
        auto all = [&](float x) { v = {x, x, x, x}; };
        auto inverse = [](float x) { return x == 0 ? FLT_MAX : std::clamp(1 / x, -FLT_MAX, FLT_MAX); };
        const int stage = i.dest.index;
        const auto coordinates = [&](float u, float w) { return sample_by_coordinates ? made_up_sample(stage, u, w) : texture[stage]; };
        switch (i.op) {
        case Op::Tex: v = sample_by_coordinates ? made_up_sample(stage, texcoord[stage][0], texcoord[stage][1]) : texture[stage]; break;
        case Op::TexReg2AR: v = coordinates(a[3], a[0]); break;
        case Op::TexBem: v = coordinates(texcoord[stage][0] + 0.25f * a[0] - 0.5f * a[1], texcoord[stage][1] + 0.125f * a[0] + 0.75f * a[1]); break;
        case Op::Mov: v = a; break;
        case Op::Add: each([&](int n) { return a[n] + b[n]; }); break;
        case Op::Sub: each([&](int n) { return a[n] - b[n]; }); break;
        case Op::Mul: each([&](int n) { return times(a[n], b[n]); }); break;
        case Op::Mad: each([&](int n) { return times(a[n], b[n]) + c[n]; }); break;
        case Op::Lrp: each([&](int n) { return times(a[n], b[n] - c[n]) + c[n]; }); break;
        case Op::Min: each([&](int n) { return std::min(a[n], b[n]); }); break;
        case Op::Max: each([&](int n) { return std::max(a[n], b[n]); }); break;
        case Op::Slt: each([&](int n) { return a[n] < b[n] ? 1.f : 0.f; }); break;
        case Op::Sge: each([&](int n) { return a[n] >= b[n] ? 1.f : 0.f; }); break;
        case Op::Dp3: all(dot(a, b, 3)); break;
        case Op::Dp4: all(dot(a, b, 4)); break;
        case Op::Rcp: all(inverse(a[3])); break;
        case Op::Rsq: all(a[3] == 0 ? FLT_MAX : 1 / std::sqrt(std::abs(a[3]))); break;
        case Op::ExpP: v = {std::exp2(std::floor(a[3])), a[3] - std::floor(a[3]), std::exp2(a[3]), 1}; break;
        case Op::Lit: v = {1, std::max(a[0], 0.f), a[0] > 0 && a[1] > 0 ? std::pow(a[1], std::clamp(a[3], -127.9961f, 127.9961f)) : 0, 1}; break;
        case Op::Frc: each([&](int n) { return a[n] - std::floor(a[n]); }); break;
        case Op::Dst: v = {1, times(a[1], b[1]), a[2], b[3]}; break;
        case Op::Cnd: each([&](int n) { return a[n] > .5f ? b[n] : c[n]; }); break;
        case Op::M4x4: case Op::M4x3: case Op::M3x4: case Op::M3x3: case Op::M3x2:
            for (unsigned n = 0; n < matrix_rows(i.op); ++n) v[n] = dot(a, fetch(i.source[1], n), i.op == Op::M4x4 || i.op == Op::M4x3 ? 4 : 3);
            break;
        default: return false;
        }
        const Dest& d = i.dest;
        if (s->vertex && d.type == Reg::Addr) return a0 = static_cast<int>(std::floor(v[0])), true;
        const bool limited = d.type == Reg::AttrOut || (d.type == Reg::RastOut && d.index == 1) || d.saturate;
        Vec& to = d.type == Reg::Temp ? r[d.index] : d.type == Reg::Addr ? t[d.index] : d.type == Reg::AttrOut ? color[d.index] : d.type == Reg::Output ? texcoord[d.index] : d.index ? fog : position;
        for (unsigned n = 0; n < 4; ++n) {
            if (!(d.mask >> n & 1) || (matrix_rows(i.op) && n >= matrix_rows(i.op))) continue;
            float x = std::ldexp(v[n], d.shift);
            if (limited) x = std::clamp(x, 0.f, 1.f);
            if (!s->vertex) x = std::clamp(x, -8.f, 8.f);
            to[n] = x;
        }
        return true;
    }
    bool run(const Shader& shader) {
        s = &shader;
        for (const Instruction& i : shader.code)
            if (!step(i)) return false;
        return true;
    }
};
} // namespace xmn::shader::test
