// Texts of the game, tuning, calls in every frame, cameras.
#include "zge/bind.h"
#include "zge/bindings.h"
#include "zge/bloom.h"
#include "zge/camera.h"
#include "zge/shadow.h"
#include "zge/frame.h"
#include "zge/frame_timers.h"
#include "zge/mirrors.h"
#include "zge/zgd_chunks.h"
#include "zge/original.h"
#include "zge/scene.h"
#include "zge/text.h"
#include "zge/text_table.h"
#include "zge/tuning.h"
#include "core/c_library.h"
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <strings.h>

namespace xmn::zge {
void place_camera(const Matrix* local, SceneObject*, uint8_t keep);
void read_tuning_variable(TuningTable*, XmlDocument*, const String& group);
char* format_in_turn(const char* format, guest::addr values) {
    auto& next = guest::ref<uint32_t>(original::kNextFormatted);
    next = (next + 1) & 3;
    char* const to = guest::ptr<char>(original::kFormatted) + next * 256;
    c_library::format(to, format, guest::ptr<const uint32_t>(values));
    return to;
}
namespace {
using port::At;
using port::function;
using port::method;
using port::registers;
using port::registers_std;
using guest::ptr;
using guest::ref;

// ---- the C library behind names of the engine ----
char* find_char(char* t, int c) { return std::strchr(t, c); }
char* find_last_char(char* t, int c) { return std::strrchr(t, c); }
char* find_text(char* t, const char* what) { return std::strstr(t, what); }
char* copy_some(char* to, const char* from, uint32_t most) { return std::strncpy(to, from, most); }
char* lower(char* t) { for (char* p = t; *p; ++p) if (*p >= 'A' && *p <= 'Z') *p += 'a' - 'A'; return t; }
int sign(int v) { return (v > 0) - (v < 0); }
int compare(const char* a, const char* b) { return sign(strcasecmp(a, b)); }
int compare_exactly(const char* a, const char* b, uint32_t most) { return sign(std::strncmp(a, b, most)); }
int compare_some(const char* a, const char* b, uint32_t most) { return sign(strncasecmp(a, b, most)); }
uint32_t to_number(const char* t, int base) { return uint32_t(std::strtoul(t, nullptr, base)); }
double to_double(const char* t) { return std::strtod(t, nullptr); }
float whole_below(float v) { return std::floor(v); }
// The values follow the two known arguments in the frame of the caller.
int format(char* to, const char* text) { return c_library::format(to, text, guest::ptr<const uint32_t>(port::push_stack(0) + 8)); }
char* formatted(const char* text) { return format_in_turn(text, port::push_stack(0) + 4); }
char* joined(const char* a, const char* b) { return append_text(copy_text(ptr<char>(original::kJoined), a), b); }
void set_file_log(addr path) { ref<addr>(original::kFileLogPath) = path; }
uint32_t xml_error() { return ref<uint32_t>(original::kXmlError); }
// The option GenUsageFiles sets these two.
void set_xml_error(uint32_t error) { ref<uint32_t>(original::kXmlError) = error; }
void set_prefer_compiled(uint32_t prefer) { ref<uint32_t>(original::kPreferCompiled) = prefer; }

constexpr port::Binding kTexts[] = {
    function<&whole_below>(0x404fe0, "zge::whole_below"),
    function<&joined>(0x406e00, "zge::joined"),
    function<&to_upper_case>(0x4075d0, "zge::to_upper_case"),
    function<&set_file_log>(0x407050, "zge::set_file_log"),
    function<&set_prefer_compiled>(0x4078f0, "zge::set_prefer_compiled"),
    function<&set_xml_error>(0x4096c0, "zge::set_xml_error"),
    registers<&build_texts, At::Eax, At::Eax, At::Ebx>(0x407100, "zge::build_texts"),
    function<&load_texts>(0x4071d0, "zge::load_texts"),
    function<&release_texts>(0x407220, "zge::release_texts"),
    function<&use_texts>(0x407260, "zge::use_texts"),
    function<pick<const char*(uint32_t)>(&text)>(0x407270, "zge::text"),
    function<&insert_texts>(0x407350, "zge::insert_texts"),
    function<&copy_some>(0x407520, "zge::copy_some"),
    function<&find_char>(0x407590, "zge::find_char"),
    function<&to_number>(0x4075a0, "zge::to_number"),
    function<&to_double>(0x4075c0, "zge::to_double"),
    function<&lower>(0x4075e0, "zge::lower"),
    function<&format>(0x4075f0, "zge::format"),
    function<&formatted>(0x407610, "zge::formatted"),
    function<&compare>(0x407650, "zge::compare"),
    function<&compare_exactly>(0x407660, "zge::compare_exactly"),
    function<&compare_some>(0x407670, "zge::compare_some"),
    function<&find_last_char>(0x407680, "zge::find_last_char"),
    function<&find_text>(0x407740, "zge::find_text"),
    function<&xml_error>(0x4096d0, "zge::xml_error"),
};

// ---- tuning ----
template <TuningKind Kind> TuningVariable* create_as(TuningVariable* v, const char* name, uint32_t value, uint32_t low, uint32_t high, uint32_t step, TuningTable* t) {
    return create(v, Kind, name, {value, low, high, step}, t);
}
TuningVariable* create_bool(TuningVariable* v, const char* name, uint32_t value, TuningTable* t) { return create(v, TuningKind::Bool, name, {value}, t); }
constexpr port::Binding kTuning[] = {
    method<&create_as<TuningKind::Float>>(0x41cb90, "zge::FloatTuning.create"),
    method<&create_as<TuningKind::Unsigned>>(0x41cbe0, "zge::UnsignedTuning.create"),
    method<&create_as<TuningKind::Signed>>(0x41cc20, "zge::SignedTuning.create"),
    method<&create_bool>(0x41cc60, "zge::BoolTuning.create"),
    method<&set>(0x41cc90, "zge::FloatTuning.set"),
    method<&set_unsigned>(0x41ccd0, "zge::UnsignedTuning.set"),
    method<&set_signed>(0x41cd10, "zge::SignedTuning.set"),
    method<&set_bool>(0x41cd60, "zge::BoolTuning.set"),
    method<&delete_tuning>(0x41d200, "zge::Tuning.delete"),
    method<&delete_loaded_tuning>(0x426450, "zge::LoadedTuning.delete"),
    method<&describe_float>(0x41d130, "zge::FloatTuning.describe"),
    method<&describe_unsigned>(0x41cfd0, "zge::UnsignedTuning.describe"),
    method<&describe_signed>(0x41ce90, "zge::SignedTuning.describe"),
    method<&describe_bool>(0x41cda0, "zge::BoolTuning.describe"),
    method<&raise_float>(0x41d0e0, "zge::FloatTuning.raise"),
    method<&lower_float>(0x41d080, "zge::FloatTuning.lower"),
    method<&raise_unsigned>(0x41cf70, "zge::UnsignedTuning.raise"),
    method<&lower_unsigned>(0x41cf10, "zge::UnsignedTuning.lower"),
    method<&raise_signed>(0x41ce40, "zge::SignedTuning.raise"),
    method<&lower_signed>(0x41cdf0, "zge::SignedTuning.lower"),
    method<&set_true>(0x41d1f0, "zge::BoolTuning.raise"),
    method<&set_false>(0x41d1e0, "zge::BoolTuning.lower"),
    method<&float_text>(0x41ccb0, "zge::FloatTuning.text"),
    method<&whole_text>(0x41cd40, "zge::WholeTuning.text"),
    method<&bool_text>(0x41d1c0, "zge::BoolTuning.text"),
    method<&find_starting>(0x426cd0, "zge::TuningTable.find_starting"),
    method<&read_group>(0x4264a0, "zge::TuningTable.read_group"),
    only_new_callers(registers<plain<&read_tuning_variable>, At::None, At::Edx, At::Ecx, At::Eax>(0x426780, "zge::read_tuning_variable")),
    registers<pick<void(TuningTable*, TuningVariable*)>(&add), At::None, At::Eax, At::Ebx>(0x426ba0, "zge::TuningTable.add"),
    registers_std<pick<TuningVariable*(TuningTable*, const char*)>(&find), At::Eax, At::Esi, At::Stack>(0x426c80, "zge::TuningTable.find"),
    method<pick<int(TuningTable*, const char*, uint32_t*)>(&load)>(0x426d60, "zge::TuningTable.load"),
};

// ---- calls in every frame, cameras ----
constexpr port::Binding kFrame[] = {
    registers<&add_to, At::Eax, At::Edi, At::Ebx>(0x422d50, "zge::FrameList.add"),
    registers<&run_frame_list, At::Eax, At::Eax>(0x422df0, "zge::run_frame_list"),
    function<&add_frame_call>(0x422e50, "zge::add_frame_call"),
    function<&remove_frame_call>(0x422ea0, "zge::remove_frame_call"),
    function<&start_scene>(0x40ca10, "zge::start_scene"),
};
const Matrix* matrix_of_camera(Camera* c, uint32_t which) { return matrix(c, which); }
void set_background(Camera* c, const uint32_t* colour) { c->background = *colour; c->flags |= Camera::NewLens; }
void set_fog_color(Camera* c, const uint32_t* v) { c->fog_color = *v; c->flags |= Camera::NewFog; }
template <float Camera::*Field> float exchange(Camera* c, float v) { c->flags |= Camera::NewFog; return std::exchange(c->*Field, v); }
void set_unknown_6c(Camera* c, uint32_t v) { c->unknown_6c = v; }
uint32_t zone_of_camera(const Camera* c) { return c->zone.value; }
struct Solid { uint32_t unknown_00[28]; Vector corners[8]; };
Box* bounds_of(Box* to, const Solid* s) { bounds(to, s->corners); return to; } // the caller goes on with the register
constexpr port::Binding kCameras[] = {
    registers<&build_view_volume, At::None, At::Esi>(0x45bb00, "zge::build_view_volume"),
    registers<&perspective, At::None, At::Eax, At::Stack, At::Stack, At::Xmm0, At::Xmm2>(0x45cb90, "zge::perspective"),
    registers<&init_camera_views, At::Eax, At::Esi>(0x45ce30, "zge::init_camera_views"),
    function<&set_viewport_to>(0x47fc20, "zge::set_viewport_to"),
    registers<&release_camera_pictures, At::Eax, At::Esi>(0x45d130, "zge::release_camera_pictures"),
    function<&destroy_pooled_camera>(0x40ed70, "zge::destroy_pooled_camera"),
    registers<&create_shadow_pictures, At::None, At::Eax>(0x45d240, "zge::create_shadow_pictures"),
    registers<&create_screen_pictures, At::None, At::Eax>(0x4ad1c0, "zge::create_screen_pictures"),
    registers<&create_bloom_pictures, At::None, At::Edi>(0x4ab340, "zge::create_bloom_pictures"),
    function<&copy_picture_for_effects>(0x4ab400, "zge::copy_picture_for_effects"),
    function<&shrink_into_shadow_picture>(0x4aab50, "zge::shrink_into_shadow_picture"),
    registers<&create_shadow_sides, At::None, At::Edi>(0x4ab730, "zge::create_shadow_sides"),
    registers<&draw_shadow_volume, At::None, At::Eax, At::Ecx, At::Stack>(0x4ab770, "zge::draw_shadow_volume"),
    function<&create_shadow_shader>(0x4ac050, "zge::create_shadow_shader"),
    function<&draw_shadow_volume_from>(0x4ac180, "zge::draw_shadow_volume_from"),
    function<&draw_shadows>(0x4ad240, "zge::draw_shadows"),
    only_new_callers(registers<&draw_flat_shadow, At::None, At::Eax>(0x4ab7e0, "zge::draw_flat_shadow")), // its buffers are not those of D3DX
    function<&start_mirrors>(0x4b0150, "zge::start_mirrors"),
    function<&forget_mirrors>(0x4b01f0, "zge::forget_mirrors"),
    function<&visit_due_mirrors>(0x4b0220, "zge::visit_due_mirrors"),
    function<&count_down_mirrors>(0x4b02f0, "zge::count_down_mirrors"),
    function<&milliseconds_of>(0x4b03b0, "zge::milliseconds_of"),
    registers<&close_timer, At::Eax, At::Esi>(0x4afdf0, "zge::close_timer"),
    registers<&end_frame_timers, At::None, At::Eax>(0x4afec0, "zge::end_frame_timers"),
    function<&start_clumps>(0x4b6d40, "zge::start_clumps"),
    function<&end_clumps>(0x4b6e60, "zge::end_clumps"),
    function<&read_zgdf_chunk>(0x4b65b0, "zge::read_zgdf_chunk"),
    function<&read_zgdh_chunk>(0x4b65d0, "zge::read_zgdh_chunk"),
    function<&forget_clumps>(0x4b6ec0, "zge::forget_clumps"),
    function<&update_clumps>(0x4b77a0, "zge::update_clumps"),
    registers<&clip_to_volume, At::Eax, At::Eax, At::Ecx, At::Stack>(0x45b9a0, "zge::clip_to_volume"),
    function<&create_blur_vertex_shader>(0x4a8a60, "zge::create_blur_vertex_shader"),
    function<&forget_sections_of_world_cameras>(0x45cd90, "zge::forget_sections_of_world_cameras"),
    registers<&begin_camera_picture, At::Eax, At::Ebx>(0x45d2d0, "zge::begin_camera_picture"),
    function<&release_camera>(0x40e010, "zge::release_camera"),
    function<&camera_place>(0x40e410, "zge::camera_place"),
    only_new_callers(registers<&place_camera, At::None, At::Eax, At::Esi, At::Stack>(0x40e050, "zge::place_camera")),
    function<&camera_updated>(0x40e470, "zge::camera_updated"),
    function<&camera_moved>(0x40e5f0, "zge::camera_moved"),
    function<&camera_turned>(0x40e630, "zge::camera_turned"),
    function<&camera_bone_names>(0x40e7c0, "zge::camera_bone_names"),
    function<&create_camera_object>(0x40e7e0, "zge::create_camera_object"),
    function<&set_angle>(0x40e870, "zge::set_camera_angle"),
    function<&look_at>(0x40e890, "zge::look_at"),
    function<&camera_matrix>(0x40e8e0, "zge::camera_matrix"),
    function<&set_camera_kind>(0x40e8f0, "zge::set_camera_kind"),
    function<&start_cameras>(0x40e910, "zge::start_cameras"),
    registers<&create_camera, At::Eax, At::Ebx>(0x40e9d0, "zge::Camera.create"),
    function<&angle>(0x40eda0, "zge::Camera.angle"),
    function<&set_far>(0x40edb0, "zge::Camera.set_far"),
    registers<&set_world, At::None, At::Edx, At::Eax>(0x40ee10, "zge::Camera.set_world"),
    function<&matrix_of_camera>(0x40ef90, "zge::Camera.matrix"),
    registers<plain<&set_area>, At::None, At::Esi, At::Edx>(0x40f400, "zge::Camera.set_area"),
    registers<plain<&clip>, At::Eax, At::Ecx, At::Edx>(0x40f4a0, "zge::Camera.clip"),
    function<&set_background>(0x40f560, "zge::Camera.set_background"),
    function<&set_fog_color>(0x40f580, "zge::Camera.set_fog_color"),
    function<&exchange<&Camera::fog_near>>(0x40f5a0, "zge::Camera.set_fog_near"),
    function<&exchange<&Camera::fog_far>>(0x40f5c0, "zge::Camera.set_fog_far"),
    function<&set_unknown_6c>(0x40f5e0, "zge::Camera.set_unknown_6c"),
    function<&find_camera>(0x40f5f0, "zge::find_camera"),
    function<&draw_frame>(0x40f620, "zge::draw_frame"),
    function<&zone_of_camera>(0x40f7a0, "zge::Camera.zone"),
    registers<&bounds_of, At::Eax, At::Eax, At::Ecx>(0x40f7b0, "zge::bounds"),
    function<&keep_fog>(0x40f810, "zge::Camera.keep_fog"),
};
} // namespace
std::vector<std::span<const port::Binding>> frame_bindings() { return {kTexts, kTuning, kFrame, kCameras}; }
} // namespace xmn::zge
