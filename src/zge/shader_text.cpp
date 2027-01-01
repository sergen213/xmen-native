// Which steps (shader_steps.h) a material puts its vertex shader together from.
#include "zge/xbox_material.h"

namespace xmn::zge {

void ShaderWriter::start(const Material* m, const ShaderKey* k) {
    material = {guest::to_guest(m)};
    key = {guest::to_guest(k)};
    traits = matrices = 0;
    lit = (k->vertices & ShaderKey::FirstLight) != 0;
    moves_first = m && m->matrices[0];
    moves_second = m && m->matrices[1];
    state = {guest::to_guest(shader_state())};
    start_shader(*k);
}
void ShaderWriter::add(Step s) { append(s); }
int ShaderWriter::store() { return store_shader(state.get(), matrices, traits); }
void ShaderWriter::need_place() {
    matrices |= 1u << ShaderState::WorldToScreen;
    if (lit) matrices |= 1u << ShaderState::World | 1u << ShaderState::Camera;
    if (moves_first) matrices |= 1u << ShaderState::Texture0;
    if (moves_second) matrices |= 1u << ShaderState::Texture1;
}
void ShaderWriter::add_place() {
    enum : uint32_t { StiffPass = 2, SkinnedPass = 3 };
    add(pass() == SkinnedPass ? Step::PlaceByMatrix : Step::Place);
    if (pass() == StiffPass) traits |= 2;
}
void ShaderWriter::add_normal() {
    if (!lit) return;
    add(Step::Normal);
    if (key->kind & 0x2000000) add(Step::NormalFlipped);
}
void ShaderWriter::add_lights(uint32_t count, uint8_t kinds) {
    const auto type = [&](uint32_t n) { const uint32_t t = key->vertices >> (22 + n * 2) & 3; return LightKind(kinds >> t & 1 ? t : 0); };
    const LightKind first = count ? type(0) : LightKind::None;
    if (first == LightKind::None) { add(Step::NoLight); return; }
    traits |= 4;
    add(light_step(0, first));
    if (const LightKind second = type(1); second != LightKind::None) {
        add(light_step(1, second));
        if (const LightKind third = type(2); third != LightKind::None && count >= 3) {
            add(light_step(2, third));
            if (const LightKind fourth = type(3); fourth != LightKind::None && count >= 4) add(light_step(3, fourth));
        }
    }
    add(Step::LightColour);
}
void ShaderWriter::add_colour() {
    traits |= 4;
    add(key->kind >> 24 & 1 ? Step::ColourFromAmbient : Step::ColourFromVertex); // only the light, or the colour of the vertex, too
}
void ShaderWriter::add_texture() {
    if (moves_first) add(Step::TextureMoved);
    else if (has_texture()) add(Step::Texture);
}
void ShaderWriter::add_two_textures() {
    add_texture();
    add(moves_second ? Step::SecondTextureMoved : Step::SecondTextureSame);
}
void ShaderWriter::add_reflection() {
    add_texture();
    add(Step::Reflection);
    add(Step::ReflectionSphere);
}
void ShaderWriter::add_ripple_place() { if (pass() == 1) add(Step::PlaceRipple); }
void ShaderWriter::add_ripple_normal() { if (pass() != 2) add(Step::NormalRipple); }
void ShaderWriter::end_with_distance() {
    add(Step::Finish);
    add(Step::FadeWithDistance);
}
void ShaderWriter::add_waves() {
    add(Step::WaveStart);
    add(Step::WaveDetail);
    add(Step::WaveNormalStart);
    const WaveSettings& waves = *wave_settings(material.get());
    for (uint32_t i = 0; i < waves.count; ++i) {
        add(Step(uint32_t(Step::WaveOne) + i));
        add(waves.round == 1 ? Step::WaveFromPlace : Step::WaveFromDirection);
        add(Step::WaveMove);
        add(Step::WaveNormal);
    }
    add(Step::WaveEnd);
    add(Step::WaveNormalEnd);
    add(Step::NormalNormalized);
    if (key->kind & 0x2000000) add(Step::NormalFlipped);
}
} // namespace xmn::zge
