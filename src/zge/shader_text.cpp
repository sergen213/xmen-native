// The pieces that make up a vertex shader, in the words of the original (ShaderFragment_...).
#include "zge/xbox_material.h"

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace piece = original::piece;
namespace {
const original::PieceTables& tables() { return ref<original::PieceTables>(original::kPieceTables); }
void add_at(addr p) { append(ptr<ShaderPiece>(p)); }
} // namespace

void ShaderWriter::start(const Material* m, const ShaderKey* k) {
    material = {guest::to_guest(m)};
    key = {guest::to_guest(k)};
    unknown = matrices = 0;
    lit = (k->vertices & ShaderKey::FirstLight) != 0;
    moves_first = m && m->matrices[0];
    moves_second = m && m->matrices[1];
    state = {guest::to_guest(shader_state())};
    start_shader(*k);
}
void ShaderWriter::add(addr place) { add_at(ref<addr>(place)); }
int ShaderWriter::store() { return store_shader(state.get(), matrices, unknown); }
void ShaderWriter::need_place() {
    matrices |= 1u << ShaderState::WorldToScreen;
    if (lit) matrices |= 1u << ShaderState::World | 1u << ShaderState::Camera;
    if (moves_first) matrices |= 1u << ShaderState::Texture0;
    if (moves_second) matrices |= 1u << ShaderState::Texture1;
}
void ShaderWriter::add_place() {
    enum : uint32_t { StiffPass = 2, SkinnedPass = 3 };
    add(pass() == SkinnedPass ? piece::vertex_2 : piece::vertex_0);
    if (pass() == StiffPass) unknown |= 2;
}
void ShaderWriter::add_normal() {
    if (!lit) return;
    add(piece::normal_0);
    if (key->kind & 0x2000000) add(piece::normalflip);
}
void ShaderWriter::add_lights(uint32_t count, uint8_t kinds) {
    const auto type = [&](uint32_t n) { const uint32_t t = key->vertices >> (22 + n * 2) & 3; return kinds >> t & 1 ? t : 0; };
    const uint32_t first = count ? type(0) : 0;
    if (!first) { add(piece::postlight_copy); return; }
    unknown |= 4;
    add_at(tables().light1[first]);
    if (const uint32_t second = type(1)) {
        add_at(tables().light2[second]);
        if (const uint32_t third = type(2); third && count >= 3) {
            add_at(tables().light3[third]);
            if (const uint32_t fourth = type(3); fourth && count >= 4) add_at(tables().light4[fourth]);
        }
    }
    add(piece::postlight_diffuse);
}
void ShaderWriter::add_colour() {
    unknown |= 4;
    add_at(tables().prelight[key->kind >> 24 & 1]);       // only the light, or the colour of the vertex, too
}
void ShaderWriter::add_texture() {
    if (moves_first) add(piece::mtl_UVXForm);
    else if (has_texture()) add(piece::mtl_0);
}
void ShaderWriter::add_two_textures() {
    add_texture();
    add(moves_second ? piece::mtl_UVXForm2 : piece::mtl_UVCopy2);
}
void ShaderWriter::add_reflection() {
    add_texture();
    add(piece::mtl_ReflectVector);
    add(piece::mtl_ReflectVector_SphereT1);
}
void ShaderWriter::add_ripple_place() { if (pass() == 1) add(piece::vertex_rippleMeshD); }
void ShaderWriter::add_ripple_normal() { if (pass() != 2) add(piece::normal_meshd); }
void ShaderWriter::end_with_distance() {
    add(piece::post_0);
    add(piece::color_alphaatten);
}
void ShaderWriter::add_waves() {
    add(piece::vertex_waveInit);
    add(piece::calcLOD);
    add(piece::normal_waveInit);
    const WaveSettings& waves = *wave_settings(material.get());
    for (uint32_t i = 0; i < waves.count; ++i) {
        add_at(tables().wave[i]);
        add(waves.round == 1 ? piece::vertex_waveGetCenter : piece::vertex_waveGetDirec);
        add(piece::vertex_gerstnerWave);
        add(piece::normal_wave);
    }
    add(piece::vertex_waveEnd);
    add(piece::normal_waveEnd);
    add(piece::normalize_normal);
    if (key->kind & 0x2000000) add(piece::normalflip);
}
} // namespace xmn::zge
