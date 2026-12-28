// The library for saved games. Addresses of Xmen.exe.
#include "menus/bindings.h"
#include "menus/save_library.h"
#include "zge/bind.h"

namespace xmn::menus {
namespace {
using namespace save_library;
using port::At;
using port::function;
using port::registers;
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
};
} // namespace
std::vector<std::span<const port::Binding>> bindings_of_save_library() { return {kSaveLibrary}; }
} // namespace xmn::menus
