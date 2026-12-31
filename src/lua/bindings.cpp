// Addresses of Lua 5.0 in the program.
#include "lua/api.h"
#include "lua/bindings.h"
#include "lua/debug.h"
#include "lua/loader.h"
#include "lua/errors.h"
#include "lua/lua.h"
#include "lua/original.h"

namespace xmn::lua {
namespace {
using port::At;
using port::function;
using port::registers;
using port::Binding;

template <class T> T* argument(const guest::Call& c, uint32_t i) { return guest::ptr<T>(c.args[i]); }

void push_formatted_call(guest::Call& c) {                 // luaO_pushfstring(L, format, ...)
    c.r.eax = guest::to_guest(push_formatted_list(argument<State>(c, 0), argument<const char>(c, 1), c.args + 2));
}

// Bound in every mode: the whole of the error path has to be ours as soon as any of it is.
constexpr Binding always(Binding b) {
    b.library = true;
    return b;
}

constexpr Binding by_hand(addr at, const char* name, guest::Handler run, uint8_t slots) {
    return {"xmen", at, name, run, port::Convention::Cdecl, port::Result::Dword, slots, At::Eax, false};
}

constexpr Binding kData[] = {
    function<&reallocate>(0x728ad0, "lua::reallocate"),
    function<&grow_array>(0x728b60, "lua::grow_array"),

    function<&free_string_table>(0x7266b0, "lua::free_string_table"),
    function<&resize_string_table>(0x7266d0, "lua::resize_string_table"),
    registers<&make_string, At::Eax, At::Eax>(0x726770, "lua::make_string"),
    function<static_cast<String* (*)(State*, const char*, uint32_t)>(&new_string)>(0x726810, "lua::new_string"),
    function<&new_userdata>(0x7268a0, "lua::new_userdata"),

    registers<&number_position, At::Eax, At::Esi>(0x726bb0, "lua::number_position"),
    function<&main_position>(0x726bf0, "lua::main_position"),
    registers<&best_array_size, At::None, At::Edx>(0x726cc0, "lua::best_array_size"),
    function<&count_entries>(0x726d50, "lua::count_entries"),
    registers<&set_array_size, At::None, At::Esi, At::Edi>(0x726e70, "lua::set_array_size"),
    registers<&set_node_count, At::None, At::Esi, At::Ebx>(0x726ec0, "lua::set_node_count"),
    function<&new_table>(0x726f50, "lua::new_table"),
    function<&free_table>(0x726fb0, "lua::free_table"),
    registers<&find_any, At::Eax, At::Edi>(0x727010, "lua::find_any"),
    function<&find_number>(0x727060, "lua::find_number"),
    function<&find_string>(0x7270f0, "lua::find_string"),
    function<&find_in_table>(0x727130, "lua::find_in_table"),
    function<&table_slot>(0x727180, "lua::table_slot"),
    registers<&entry_index, At::Eax, At::Eax, At::Ebx>(0x727220, "lua::entry_index"),
    function<&next_entry>(0x7272e0, "lua::next_entry"),
    registers<&resize_table, At::None, At::Ecx, At::Eax>(0x7273a0, "lua::resize_table"),
    function<&new_key>(0x727550, "lua::new_key"),
    function<&number_slot>(0x7276a0, "lua::number_slot"),

    function<&log2_floor>(0x726100, "lua::log2_floor"),
    function<&raw_equal>(0x726160, "lua::raw_equal"),
    function<&text_to_number>(0x7261b0, "lua::text_to_number"),
    registers<&push_text, At::None, At::Edx, At::Esi>(0x726220, "lua::push_text"),
    function<&push_formatted_list>(0x726270, "lua::push_formatted_list"),
    by_hand(0x726540, "lua::push_formatted", &push_formatted_call, 8),
    function<&chunk_name>(0x726560, "lua::chunk_name"),
    function<&to_number>(0x7242d0, "lua::to_number"),
    function<&to_text>(0x724320, "lua::to_text"),
};

constexpr Binding kStates[] = {
    function<&new_c_closure>(0x7268e0, "lua::new_c_closure"),
    function<&new_lua_closure>(0x726920, "lua::new_lua_closure"),
    function<&find_upvalue>(0x726970, "lua::find_upvalue"),
    function<&close_upvalues>(0x7269c0, "lua::close_upvalues"),
    function<&new_proto>(0x726a10, "lua::new_proto"),
    function<&free_proto>(0x726a70, "lua::free_proto"),
    function<&free_closure>(0x726b10, "lua::free_closure"),
    function<&local_name>(0x726b60, "lua::local_name"),

    function<&create_tag_method_names>(0x7241f0, "lua::create_tag_method_names"),
    function<&tag_method>(0x724250, "lua::tag_method"),
    function<&tag_method_of>(0x724280, "lua::tag_method_of"),

    registers<&move_stack_pointers, At::None, At::Eax, At::Edx>(0x722e50, "lua::move_stack_pointers"),
    function<&resize_stack>(0x722ed0, "lua::resize_stack"),
    function<&resize_call_list>(0x722f10, "lua::resize_call_list"),
    function<&grow_stack>(0x722f80, "lua::grow_stack"),
    registers<&create_stack, At::None, At::Esi, At::Edi>(0x720110, "lua::create_stack"),
    function<&open_parts>(0x7201a0, "lua::open_parts"),
    registers<&free_parts, At::None, At::Esi>(0x7202b0, "lua::free_parts"),
    function<&free_thread>(0x720350, "lua::free_thread"),
    function<&new_state>(0x7203a0, "lua::new_state"),
    function<&call_finalizers_protected>(0x720420, "lua::call_finalizers_protected"),
    function<&close_state>(0x720430, "lua::close_state"),
};

constexpr Binding kCollector[] = {
    function<&link_object>(0x7241c0, "lua::link_object"),
    registers<&mark_object, At::None, At::Eax, At::Edx>(0x723780, "lua::mark_object"),
    function<&separate_userdata>(0x7237f0, "lua::separate_userdata"),
    registers<&traverse_table, At::None, At::Edi>(0x723870, "lua::traverse_table"),
    registers<&traverse_proto, At::None, At::Esi, At::Edx>(0x7239d0, "lua::traverse_proto"),
    registers<&traverse_closure, At::None, At::Edi, At::Edx>(0x723a60, "lua::traverse_closure"),
    registers<&traverse_stack, At::None, At::Edi>(0x723b00, "lua::traverse_stack"),
    registers<&propagate_marks, At::None, At::Ebx>(0x723bf0, "lua::propagate_marks"),
    registers<&clear_keys, At::None, At::Eax>(0x723c70, "lua::clear_keys"),
    registers<&clear_values, At::None, At::Eax>(0x723cd0, "lua::clear_values"),
    registers<&free_object, At::None, At::Eax, At::Ecx>(0x723d80, "lua::free_object"),
    registers<&sweep_list, At::Eax, At::Eax, At::Ebx>(0x723e20, "lua::sweep_list"),
    registers<&sweep_strings, At::None, At::Eax, At::Edi>(0x723e60, "lua::sweep_strings"),
    registers<&shrink_buffers, At::None, At::Eax>(0x723ea0, "lua::shrink_buffers"),
    function<&call_finalizers>(0x723f10, "lua::call_finalizers"),
    function<&sweep>(0x723ff0, "lua::sweep"),
    registers<&mark_roots, At::None, At::Esi>(0x724030, "lua::mark_roots"),
    registers<&mark_all, At::None, At::Eax>(0x7240a0, "lua::mark_all"),
    function<&collect_garbage>(0x724170, "lua::collect_garbage"),
};
constexpr Binding kCalls[] = {
    always(function<&throw_status>(0x722d80, "lua::throw_status")),
    always(function<&run_protected>(0x722dc0, "lua::run_protected")),
    function<&error_message>(0x7286f0, "lua::error_message"),

    registers<&set_error_object, At::None, At::Eax, At::Ecx, At::Edi>(0x722d00, "lua::set_error_object"),
    registers<&adjust_varargs, At::None, At::Esi, At::Edx>(0x7230e0, "lua::adjust_varargs"),
    function<&precall>(0x723290, "lua::precall"),
    function<&postcall>(0x723480, "lua::postcall"),
    function<&call>(0x7234f0, "lua::call"),
    function<&parse_chunk>(0x723570, "lua::parse_chunk"),
    function<&protected_parser>(0x723600, "lua::protected_parser"),
    registers<&restore_stack_limit, At::None, At::Ecx>(0x723680, "lua::restore_stack_limit"),
    function<&protected_call>(0x7236d0, "lua::protected_call"),

    function<&get_index>(0x7245c0, "lua::get_index"),
    function<&set_index>(0x724630, "lua::set_index"),
    function<&less_than>(0x7248e0, "lua::less_than"),
    registers<&less_equal, At::Eax, At::Edi, At::Esi>(0x724970, "lua::less_equal"),
    function<&equal_values>(0x724a10, "lua::equal_values"),
    function<&concat>(0x724af0, "lua::concat"),
    function<&index_table>(0x724eb0, "lua::index_table"),
    function<&execute>(0x724f20, "lua::execute"),
};

void script_error_call(guest::Call& c) {                  // luaL_error(L, format, ...)
    State* l = argument<State>(c, 0);
    api::error_of(l, argument<const char>(c, 1), c.args + 2);
}

void run_error_call(guest::Call& c) {                     // luaG_runerror(L, format, ...)
    run_error_list(argument<State>(c, 0), argument<const char>(c, 1), c.args + 2);
}

constexpr Binding kInterface[] = {
    registers<&api::pseudo, At::Eax, At::Eax, At::Edx>(0x71e980, "lua::api::pseudo"),
    function<&api::get_top>(0x71ea30, "lua::api::get_top"),
    function<&api::set_top>(0x71ea40, "lua::api::set_top"),
    function<&api::insert>(0x71eaa0, "lua::api::insert"),
    function<&api::push_value>(0x71eb30, "lua::api::push_value"),
    function<&api::type_of>(0x71eb60, "lua::api::type_of"),
    function<&api::is_number>(0x71ebb0, "lua::api::is_number"),
    function<&api::is_string>(0x71ec00, "lua::api::is_string"),
    function<&api::to_number>(0x71ecb0, "lua::api::to_number"),
    function<&api::to_boolean>(0x71ed00, "lua::api::to_boolean"),
    function<&api::to_string>(0x71ed40, "lua::api::to_string"),
    function<&api::string_length>(0x71edb0, "lua::api::string_length"),
    function<&api::to_userdata>(0x71ee10, "lua::api::to_userdata"),
    function<&api::push_nil>(0x71ee60, "lua::api::push_nil"),
    function<&api::push_number>(0x71ee80, "lua::api::push_number"),
    function<&api::push_lstring>(0x71eea0, "lua::api::push_lstring"),
    function<&api::push_string>(0x71eef0, "lua::api::push_string"),
    function<&api::push_formatted_list>(0x71ef60, "lua::api::push_formatted_list"),
    function<&api::push_closure>(0x71efc0, "lua::api::push_closure"),
    function<&api::push_boolean>(0x71f040, "lua::api::push_boolean"),
    function<&api::push_light_userdata>(0x71f070, "lua::api::push_light_userdata"),
    function<&api::get_table>(0x71f090, "lua::api::get_table"),
    function<&api::raw_get>(0x71f0e0, "lua::api::raw_get"),
    function<&api::raw_get_at>(0x71f130, "lua::api::raw_get_at"),
    function<&api::new_table>(0x71f180, "lua::api::new_table"),
    function<&api::get_environment>(0x71f1c0, "lua::api::get_environment"),
    function<&api::set_table>(0x71f210, "lua::api::set_table"),
    function<&api::raw_set>(0x71f250, "lua::api::raw_set"),
    function<&api::raw_set_at>(0x71f2a0, "lua::api::raw_set_at"),
    function<&api::set_metatable>(0x71f2f0, "lua::api::set_metatable"),
    function<&api::call_protected>(0x71f390, "lua::api::call_protected"),
    function<&api::protected_call>(0x71f3b0, "lua::api::protected_call"),
    function<&api::load>(0x71f420, "lua::api::load"),
    function<&api::set_collect_threshold>(0x71f4c0, "lua::api::set_collect_threshold"),
    function<&api::error>(0x71f500, "lua::api::error"),
    function<&api::concat_top>(0x71f560, "lua::api::concat_top"),
    function<&api::new_userdata_block>(0x71f5e0, "lua::api::new_userdata_block"),

    function<&api::where>(0x71f630, "lua::api::where"),
    by_hand(0x71f6c0, "lua::api::script_error", &script_error_call, 8),
    function<&api::open_library>(0x71f720, "lua::api::open_library"),
    registers<&api::get_size_table, At::None, At::Esi>(0x71f810, "lua::api::get_size_table"),
    function<&api::set_length>(0x71f890, "lua::api::set_length"),
    function<&api::get_length>(0x71f970, "lua::api::get_length"),
    function<&api::buffer_add>(0x71fb50, "lua::api::buffer_add"),
    function<&api::buffer_result>(0x71fbb0, "lua::api::buffer_result"),
    function<&api::buffer_start>(0x71fca0, "lua::api::buffer_start"),
    function<&api::make_reference>(0x71fcc0, "lua::api::make_reference"),
    function<&api::drop_reference>(0x71fd90, "lua::api::drop_reference"),
    function<&api::read_chunk>(0x71fdf0, "lua::api::read_chunk"),
    function<&api::load_buffer>(0x71fe10, "lua::api::load_buffer"),
    function<&api::check_type>(0x71ff40, "lua::api::check_type"),
    function<&api::check_lstring>(0x71ff90, "lua::api::check_lstring"),
    function<&api::check_number>(0x720060, "lua::api::check_number"),
    function<&api::optional_number>(0x7200e0, "lua::api::optional_number"),

    function<&api::table_count>(0x7205b0, "lua::api::table_count"),
    function<&api::table_insert>(0x720620, "lua::api::table_insert"),
    function<&api::open_table>(0x720cb0, "lua::api::open_table"),
    function<&api::math_floor>(0x720e90, "lua::api::math_floor"),
    function<&api::math_min>(0x721100, "lua::api::math_min"),
    function<&api::open_math>(0x721380, "lua::api::open_math"),
    function<&api::string_length_function>(0x7213f0, "lua::api::string_length_function"),
    function<&api::string_byte>(0x7216d0, "lua::api::string_byte"),
    registers<&api::scan_format, At::Eax, At::Ebx>(0x722920, "lua::api::scan_format"),
    function<&api::string_format>(0x722a10, "lua::api::string_format"),
    function<&api::open_string>(0x722ce0, "lua::api::open_string"),
};

constexpr Binding kLoader[] = {
    function<&fill_input>(0x7276f0, "lua::fill_input"),
    function<&look_ahead>(0x727730, "lua::look_ahead"),
    function<&init_input>(0x727780, "lua::init_input"),
    function<&read_input>(0x7277b0, "lua::read_input"),
    function<&open_space>(0x727850, "lua::open_space"),
    registers<&load_block, At::None, At::Eax, At::Ecx, At::Esi>(0x72cde0, "lua::load_block"),
    registers<&load_vector, At::None, At::Eax, At::Ecx, At::Esi>(0x72ce70, "lua::load_vector"),
    registers<&load_string, At::Eax, At::Eax>(0x72cf50, "lua::load_string"),
    registers<&load_code, At::None, At::Eax, At::Ebx>(0x72cfc0, "lua::load_code"),
    registers<&load_locals, At::None, At::Eax, At::Ebx>(0x72d020, "lua::load_locals"),
    registers<&load_lines, At::None, At::Eax, At::Ebx>(0x72d110, "lua::load_lines"),
    registers<&load_upvalue_names, At::None, At::Eax>(0x72d170, "lua::load_upvalue_names"),
    registers<&load_constants, At::None, At::Eax>(0x72d210, "lua::load_constants"),
    function<&load_function>(0x72d3b0, "lua::load_function"),
    registers<&load_signature, At::None, At::Esi>(0x72d570, "lua::load_signature"),
    registers<&test_size, At::None, At::Edi, At::Esi>(0x72d5f0, "lua::test_size"),
    registers<&load_header, At::None, At::Eax>(0x72d660, "lua::load_header"),
    function<&undump>(0x72d810, "lua::undump"),

    registers<&current_line, At::Eax, At::Eax>(0x727e20, "lua::current_line"),
    function<&get_stack>(0x727ea0, "lua::get_stack"),
    registers<&function_info, At::None, At::Eax, At::Ecx>(0x727f20, "lua::function_info"),
    registers<&global_name, At::Eax, At::Stack, At::Eax>(0x727f90, "lua::global_name"),
    registers<&check_open_result, At::Eax, At::Eax, At::Edx>(0x728040, "lua::check_open_result"),
    registers<&check_operand, At::Eax, At::Eax, At::Ecx>(0x728070, "lua::check_operand"),
    function<&run_symbolically>(0x7280a0, "lua::run_symbolically"),
    function<&check_code>(0x728460, "lua::check_code"),
    registers<&object_name, At::Eax, At::Stack, At::Ebx, At::Esi>(0x7284b0, "lua::object_name"),
    registers<&function_name, At::Eax, At::Eax, At::Esi>(0x7285e0, "lua::function_name"),
    registers<&function_details, At::Eax, At::Stack, At::Stack, At::Esi, At::Edi, At::Ebx>(0x7287a0, "lua::function_details"),
    function<&get_info>(0x7288d0, "lua::get_info"),
    function<&create_reserved_words>(0x728bd0, "lua::create_reserved_words"),
};

constexpr Binding kLibraries[] = {
    function<&api::table_foreachi>(0x720490, "lua::api::table_foreachi"),
    function<&api::table_foreach>(0x720520, "lua::api::table_foreach"),
    function<&api::table_set_count>(0x7205f0, "lua::api::table_set_count"),
    function<&api::table_remove>(0x7206c0, "lua::api::table_remove"),
    function<&api::table_concat>(0x720760, "lua::api::table_concat"),
    function<&api::table_sort>(0x720c50, "lua::api::table_sort"),
    function<&api::math_abs>(0x720cd0, "lua::api::math_abs"),
    function<&api::math_sin>(0x720d00, "lua::api::math_sin"),
    function<&api::math_cos>(0x720d30, "lua::api::math_cos"),
    function<&api::math_tan>(0x720d60, "lua::api::math_tan"),
    function<&api::math_asin>(0x720d90, "lua::api::math_asin"),
    function<&api::math_acos>(0x720dc0, "lua::api::math_acos"),
    function<&api::math_atan>(0x720df0, "lua::api::math_atan"),
    function<&api::math_atan2>(0x720e20, "lua::api::math_atan2"),
    function<&api::math_ceil>(0x720e60, "lua::api::math_ceil"),
    function<&api::math_mod>(0x720ec0, "lua::api::math_mod"),
    function<&api::math_sqrt>(0x720f00, "lua::api::math_sqrt"),
    function<&api::math_pow>(0x720f30, "lua::api::math_pow"),
    function<&api::math_log>(0x720f70, "lua::api::math_log"),
    function<&api::math_log10>(0x720fa0, "lua::api::math_log10"),
    function<&api::math_exp>(0x720fd0, "lua::api::math_exp"),
    function<&api::math_deg>(0x721000, "lua::api::math_deg"),
    function<&api::math_rad>(0x721030, "lua::api::math_rad"),
    function<&api::math_frexp>(0x721060, "lua::api::math_frexp"),
    function<&api::math_ldexp>(0x7210b0, "lua::api::math_ldexp"),
    function<&api::math_max>(0x721180, "lua::api::math_max"),
    function<&api::math_random>(0x721200, "lua::api::math_random"),
    function<&api::math_randomseed>(0x721360, "lua::api::math_randomseed"),
    function<&api::string_sub>(0x721430, "lua::api::string_sub"),
    function<&api::string_lower>(0x7214e0, "lua::api::string_lower"),
    function<&api::string_upper>(0x721590, "lua::api::string_upper"),
    function<&api::string_repeat>(0x721640, "lua::api::string_repeat"),
    function<&api::string_char>(0x721740, "lua::api::string_char"),
    function<&api::string_dump>(0x721820, "lua::api::string_dump"),
    function<&api::string_find>(0x7221c0, "lua::api::string_find"),
    function<&api::string_gfind_next>(0x722390, "lua::api::string_gfind_next"),
    function<&api::string_gfind>(0x722470, "lua::api::string_gfind"),
    function<&api::string_gsub>(0x7225e0, "lua::api::string_gsub"),
};

constexpr Binding kMessages[] = {
    function<static_cast<void (*)(State*, int32_t, addr)>(&api::argument_error)>(0x71fe40, "lua::api::argument_error"),
    function<&api::type_name_error>(0x71ff00, "lua::api::type_name_error"),
    by_hand(0x728770, "lua::run_error", &run_error_call, 8),
    function<&type_error>(0x728990, "lua::type_error"),
    function<&concat_error>(0x728a20, "lua::concat_error"),
    function<&arithmetic_error>(0x728a40, "lua::arithmetic_error"),
    function<&order_error>(0x728a80, "lua::order_error"),
};

} // namespace

std::vector<std::span<const Binding>> bindings() { return {kGuarded<kData>, kGuarded<kStates>, kGuarded<kCollector>, kGuarded<kCalls>, kGuarded<kInterface>, kGuarded<kLoader>, kGuarded<kLibraries>, kGuarded<kMessages>}; }
}
