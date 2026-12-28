// The library for saved games. Addresses of Xmen.exe.
#include "menus/bindings.h"
#include "menus/save_library.h"
#include "menus/save_workers.h"
#include "zge/bind.h"

namespace xmn::menus {
namespace {
using namespace save_library;
using port::At;
using port::function;
using port::function_std;
using port::registers;
// The original takes the values of the text behind it, as printf does.
void show_text_as_it_is_of_frame(const char* text) { show_text_as_it_is(text, port::push_stack(0) + 4); }
void show_text_of_frame(const char* text) { show_text(text, port::push_stack(0) + 4); }
constexpr port::Binding kSaveLibrary[] = {
    function<&register_file_type>(0x47e860, "menus::save_library::register_file_type"),
    function<&unregister_file_types>(0x47e900, "menus::save_library::unregister_file_types"),
    function<&answer>(0x47ea90, "menus::save_library::answer"),
    function<&answer_gone>(0x47eac0, "menus::save_library::answer_gone"),
    function<&start>(0x47eaf0, "menus::save_library::start"),
    function<&runs>(0x47ebf0, "menus::save_library::runs"),
    function<&destroy>(0x47ec00, "menus::save_library::destroy"),
    function<&process_events>(0x47ec80, "menus::save_library::process_events"),
    function<&find_file>(0x47ee30, "menus::save_library::find_file"),
    function<&write_file>(0x47ee80, "menus::save_library::write_file"),
    function<&delete_file>(0x47eed0, "menus::save_library::delete_file"),
    function<&read_file>(0x47ef40, "menus::save_library::read_file"),
    function<&format_card>(0x47efa0, "menus::save_library::format_card"),
    registers<&post, At::Eax, At::Ecx, At::Esi>(0x47efc0, "menus::save_library::post"),
    function<&show_text_as_it_is_of_frame>(0x47f010, "menus::save_library::show_text_as_it_is"),
    function<&show_text_of_frame>(0x47f060, "menus::save_library::show_text"),
    registers<&ask, At::Eax, At::Ecx, At::Eax, At::Stack>(0x47f0b0, "menus::save_library::ask"),
    function<&watch_card>(0x47f1e0, "menus::save_library::watch_card"),
    registers<&widen, At::None, At::Edi, At::Ebx>(0x47f200, "menus::save_library::widen"),
    function<&free_blocks>(0x47f250, "menus::save_library::free_blocks"),
    function<&make_room>(0x47f2b0, "menus::save_library::make_room"),
    function<&prepare_save>(0x47f350, "menus::save_library::prepare_save"),
    function<&find_saved_game>(0x47f450, "menus::save_library::find_saved_game"),
    registers<&write_saved_game, At::Eax, At::Edi>(0x47f530, "menus::save_library::write_saved_game"),
    function<&read_saved_game>(0x47f650, "menus::save_library::read_saved_game"),
    registers<&write_picture, At::Eax, At::Eax>(0x47f7d0, "menus::save_library::write_picture"),
    function<&write_data>(0x47f830, "menus::save_library::write_data"),
    function_std<&find_thread>(0x47f8e0, "menus::save_library::find_thread"),
    function_std<&format_thread>(0x47f940, "menus::save_library::format_thread"),
    function_std<&write_thread>(0x47f9b0, "menus::save_library::write_thread"),
    function_std<&read_thread>(0x47fa30, "menus::save_library::read_thread"),
    function_std<&delete_thread>(0x47fac0, "menus::save_library::delete_thread"),
    function<&set_card_is_busy>(0x47fc10, "menus::save_library::set_card_is_busy"),
    function<&set_save_folder>(0x62ef70, "menus::save_library::set_save_folder"),
};
} // namespace
std::vector<std::span<const port::Binding>> bindings_of_save_library() { return {kSaveLibrary}; }
} // namespace xmn::menus
