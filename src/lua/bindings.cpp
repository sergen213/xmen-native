// Addresses of Lua 5.0 in the program. Where an error would leave by longjmp through our code, the original answers the call.
#include "lua/bindings.h"
#include "lua/lua.h"
#include "lua/original.h"

namespace xmn::lua {
namespace {
using port::At;
using port::function;
using port::registers;
using port::Binding;

template <class T> T* argument(const guest::Call& c, uint32_t i) { return guest::ptr<T>(c.args[i]); }

// luaH_set: a new key that is nil or no number is an error.
void table_slot_call(guest::Call& c) {
    const Value* key = argument<const Value>(c, 2);
    if (key->is_nil() || (key->type == kNumber && key->number != key->number)) return port::run_original(c);
    c.r.eax = guest::to_guest(table_slot(argument<State>(c, 0), argument<Table>(c, 1), key));
}
// next() with a key that the table does not have is an error.
void next_entry_call(guest::Call& c) {
    Table* t = argument<Table>(c, 1);
    Value* key = argument<Value>(c, 2);
    if (!has_place(key, t)) return port::run_original(c);
    c.r.eax = uint32_t(next_entry(argument<State>(c, 0), t, key));
}
void entry_index_call(guest::Call& c) {                    // eax: the key, ebx: the table
    const Value* key = guest::ptr<const Value>(c.r.eax);
    Table* t = guest::ptr<Table>(c.r.ebx);
    if (!has_place(key, t)) return port::run_original(c);
    c.r.eax = uint32_t(entry_index(key, t, argument<State>(c, 0)));
}
void grow_array_call(guest::Call& c) {
    int32_t* size = argument<int32_t>(c, 2);
    const int32_t limit = int32_t(c.args[4]);
    if (*size >= 2 && *size >= limit / 2 && *size >= limit - 4) return port::run_original(c); // "too many ..."
    c.r.eax = guest::to_guest(grow_array(argument<State>(c, 0), argument<void>(c, 1), size, int32_t(c.args[3]), limit, argument<const char>(c, 5)));
}
void push_formatted_call(guest::Call& c) {                 // luaO_pushfstring(L, format, ...)
    c.r.eax = guest::to_guest(push_formatted_list(argument<State>(c, 0), argument<const char>(c, 1), c.args + 2));
}

constexpr Binding by_hand(addr at, const char* name, guest::Handler run, uint8_t slots) {
    return {"xmen", at, name, run, port::Convention::Cdecl, port::Result::Dword, slots, At::Eax, false};
}

constexpr Binding kData[] = {
    function<&reallocate>(0x728ad0, "lua::reallocate"),
    by_hand(0x728b60, "lua::grow_array", &grow_array_call, 6),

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
    by_hand(0x727180, "lua::table_slot", &table_slot_call, 3),
    by_hand(0x727220, "lua::entry_index", &entry_index_call, 1),
    by_hand(0x7272e0, "lua::next_entry", &next_entry_call, 3),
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
} // namespace

std::vector<std::span<const Binding>> bindings() { return {kData, kStates, kCollector}; }
}
