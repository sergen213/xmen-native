// Malformed bytecode must end in an error text or in GLSL, never in a bad access. Runs under the address and undefined
// behaviour sanitizers with fixed seeds.   xmn_shader_fuzz [rounds]
#include "asm.h"
#include "corpus.h"
#include "shader/shader.h"
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <random>

using namespace xmn::shader;

namespace {
unsigned translated = 0;

void feed(const std::vector<uint32_t>& tokens, uint32_t seed) {
    // Exactly as long as the data, so that reading one token too many is seen.
    const auto exact = std::make_unique<uint32_t[]>(tokens.size());
    std::copy(tokens.begin(), tokens.end(), exact.get());
    const std::span<const uint32_t> code(exact.get(), tokens.size());
    const uint32_t n = length(code.data(), static_cast<uint32_t>(code.size()));
    if (n > code.size()) std::abort();
    Info info;
    std::string error;
    const bool readable = inspect(code, info, error);
    if (readable != (n != 0) || (!readable && error.empty())) std::abort();
    disassemble(code);
    PixelKey p;
    p.dims = seed * 0x9e3779b97f4a7c15u, p.projected = static_cast<uint16_t>(seed >> 3), p.shadow = static_cast<uint16_t>(seed >> 7), p.flat = seed & 1, p.alpha_test = seed & 2;
    for (const Result& r : {translate_vertex(code, {.flat = p.flat, .clip_planes = p.alpha_test}), translate_pixel(code, p)}) {
        if (r.ok ? r.text.empty() : r.error.empty()) std::abort();
        translated += r.ok;
    }
}
} // namespace

int main(int count, char** arguments) {
    const unsigned rounds = count > 1 ? static_cast<unsigned>(std::atoi(arguments[1])) : 4000;
    std::vector<std::vector<uint32_t>> corpus;
    for (const char* text : test::kCorpus) {
        std::string error;
        corpus.push_back(test::assemble(text, error));
        if (corpus.back().empty()) return std::printf("%s\n%s\n", error.c_str(), text), 1;
        for (size_t n = 0; n <= corpus.back().size(); ++n) feed({corpus.back().begin(), corpus.back().begin() + static_cast<ptrdiff_t>(n)}, 0); // cut anywhere
    }
    std::mt19937 random(1);
    for (unsigned round = 0; round < rounds; ++round)
        for (const auto& original : corpus) {
            std::vector<uint32_t> t = original;
            for (unsigned edits = 1 + random() % 4; edits; --edits) {
                const size_t at = random() % t.size(), other = random() % t.size();
                const auto& donor = corpus[random() % corpus.size()];
                switch (random() % 8) {
                case 0: case 1: t[at] ^= 1u << random() % 32; break;
                case 2: t[at] = random(); break;
                case 3: std::swap(t[at], t[other]); break;
                case 4: t.erase(t.begin() + static_cast<ptrdiff_t>(at)); break;
                case 5: t.insert(t.begin() + static_cast<ptrdiff_t>(at), donor[random() % donor.size()]); break;
                case 6: t[at] = donor[random() % donor.size()]; break;
                case 7: t[at] = (t[at] & ~0x7ffu) | random() % 0x800; break;
                }
                if (t.empty()) t.push_back(0xffff);
            }
            feed(t, random());
        }
    // Raw noise behind a valid version
    for (unsigned round = 0; round < rounds; ++round) {
        std::vector<uint32_t> t{static_cast<uint32_t>((round & 1 ? 0xfffe0000u : 0xffff0000u) | (1 + random() % 3) << 8 | random() % 5)};
        for (unsigned n = random() % 40; n; --n) t.push_back(random() % 4 ? random() % 0x62 | (random() & 0x0f000000) : random() | 0x80000000u);
        t.push_back(0xffff);
        feed(t, random());
    }
    // Keys come from render states, which a game can set to anything.
    for (unsigned round = 0; round < rounds; ++round) {
        FixedVertexKey v;
        const uint32_t bits = random();
        v.pretransformed = bits & 1, v.has_normal = bits & 2, v.has_color0 = bits & 4, v.has_color1 = bits & 8, v.lighting = bits & 16, v.specular = bits & 32, v.indexed_blend = bits & 64;
        v.vertex_blend = static_cast<uint8_t>(random()), v.fog_mode = static_cast<uint8_t>(random()), v.texcoord_count = static_cast<uint8_t>(random()), v.light_count = static_cast<uint8_t>(random());
        v.texcoord_sizes = static_cast<uint16_t>(random());
        for (int n = 0; n < 8; ++n) v.texcoord_index[n] = static_cast<uint8_t>(random()), v.texcoord_transform[n] = static_cast<uint8_t>(random()), v.light_types[n] = static_cast<uint8_t>(random() % 5);
        fixed_vertex(v);
        FixedPixelKey p;
        for (FixedStage& s : p.stages) {
            s.color_op = static_cast<uint8_t>(random() % 28), s.alpha_op = static_cast<uint8_t>(random() % 28);
            for (uint8_t* a : {&s.color_arg0, &s.color_arg1, &s.color_arg2, &s.alpha_arg0, &s.alpha_arg1, &s.alpha_arg2}) *a = static_cast<uint8_t>(random());
            s.result_temp = random() & 1, s.texture_bound = random() & 1;
        }
        fixed_pixel(p);
    }
    std::printf("%u shaders translated\n", translated);
    return 0;
}
