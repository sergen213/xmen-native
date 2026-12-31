// Libraries: what "Scene.Txt" names, what is loaded from it, picture sets.
#include "zge/bind.h"
#include "zge/bindings.h"
#include "zge/director.h"
#include "zge/libraries.h"

namespace xmn::zge {
namespace {
using port::At;
using port::function;
using port::registers;

constexpr port::Binding kEntries[] = {
    function<&find_library_script>(0x4313d0, "zge::find_library_script"),
    port::method<&find_script_in>(0x4790d0, "zge::find_script_in"),
    function<&take_library_entry>(0x431530, "zge::take_library_entry"),
    function<&give_back_library_entry>(0x431560, "zge::give_back_library_entry"),
    function<&parse_library_entry>(0x431580, "zge::parse_library_entry"),
    function<&parse_library>(0x4317c0, "zge::parse_library"),
    function<&visit_entry>(0x431980, "zge::visit_entry"),
    function<&find_entry>(0x431a00, "zge::find_entry"),
    registers<&find_loaded, At::Eax, At::Esi, At::Edi>(0x431a70, "zge::find_loaded"),
    function<&find_loaded_model>(0x431ab0, "zge::find_loaded_model"),
    registers<&remember_loaded, At::Eax, At::Eax, At::Ebx, At::Edi, At::Stack, At::Stack, At::Stack>(0x431ae0, "zge::remember_loaded"),
    registers<&forget_loaded, At::None, At::Ecx, At::Ebx, At::Edi, At::Stack>(0x431b40, "zge::forget_loaded"),
    function<&release_loaded>(0x431bf0, "zge::release_loaded"),
    registers<&find_loader, At::Eax, At::Eax, At::Stack>(0x431cc0, "zge::find_loader"),
    function<&full_path>(0x431d30, "zge::full_path"),
    function<&load_model_file>(0x431d90, "zge::load_model_file"),
    registers<&load_model_memory, At::Eax, At::Ebx>(0x431dd0, "zge::load_model_memory"),
};
constexpr port::Binding kSets[] = {
    registers<&start_libraries, At::Eax, At::Eax>(0x4322f0, "zge::start_libraries"),
    function<&end_libraries>(0x432470, "zge::end_libraries"),
    function<&picture_set>(0x432540, "zge::picture_set"),
    function<&create_picture_set>(0x432550, "zge::create_picture_set"),
    function<&create_picture_set_with_level>(0x4324f0, "zge::create_picture_set_with_level"),
    function<&close_picture_set>(0x432580, "zge::close_picture_set"),
    function<&add_picture_file>(0x432700, "zge::add_picture_file"),
    function<&load_animations>(0x432820, "zge::load_animations"),
    function<&path_of_animation_bank>(0x4328c0, "zge::path_of_animation_bank"),
    function<&finish_picture_set>(0x432910, "zge::finish_picture_set"),
    function<&load_model>(0x432950, "zge::load_model"),
    function<&load_model_by_name>(0x432c00, "zge::load_model_by_name"),
    function<&figure_from_memory>(0x432c20, "zge::figure_from_memory"),
    registers<&destroy_loaded_model, At::Eax, At::Eax>(0x432c60, "zge::destroy_loaded_model"),
    function<&destroy_loaded_animations>(0x432cc0, "zge::destroy_loaded_animations"),
    function<&make_camera_object>(0x432e70, "zge::make_camera_object"),
    function<&destroy_loaded<LoadedObject::CameraObject>>(0x432ed0, "zge::destroy_camera_object"),
    registers<&destroy_loaded<LoadedObject::Unknown3>, At::Eax, At::Edi>(0x432f30, "zge::destroy_loaded_3"),
    registers<&destroy_loaded<LoadedObject::Unknown6>, At::Eax, At::Edi>(0x432f90, "zge::destroy_loaded_6"),
    registers<&destroy_loaded<LoadedObject::Unknown7>, At::Eax, At::Edi>(0x432ff0, "zge::destroy_loaded_7"),
};
} // namespace

std::vector<std::span<const port::Binding>> library_bindings() { return {kEntries, kSets}; }
} // namespace xmn::zge
