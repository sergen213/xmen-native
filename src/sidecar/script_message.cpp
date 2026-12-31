// What scripts do with messages (events as blocks of memory: code, size, then data) and with the runtime.
#include "lua/api.h"
#include "sidecar/original_script.h"
#include "sidecar/script.h"
#include "sidecar/services.h"
#include "zge/math.h"
#include "zge/text.h"
#include <cstring>

namespace xmn::sidecar {
namespace api = lua::api;
namespace {
struct Message { uint32_t code, size; };                    // `size`: of the whole block, which continues behind these
bool takes(lua::State* l, int32_t arguments) { return api::get_top(l) == arguments; }
void need_number(lua::State* l, int32_t argument) {
    if (!api::is_number(l, argument)) type_error(l, argument, original::kNumberName);
}
void need_string(lua::State* l, int32_t argument) {
    if (!api::is_string(l, argument)) type_error(l, argument, original::kStringName);
}
int32_t integer(lua::State* l, int32_t argument) { return int32_t(zge::whole_towards_zero(zge::x87(api::to_number(l, argument)))); }
Message* message_argument(lua::State* l) {
    auto* const m = static_cast<Message*>(private_of(l, 1));
    if (!m) argument_error(l, 1, original::kInvalidMessage);
    return m;
}
// Where the four bytes are that the second argument names; the program only looks at their end.
uint8_t* field(lua::State* l, Message* m, const char* error) {
    const uint32_t at = uint32_t(integer(l, 2));
    if (at + 4 > m->size) script_error(l, error, {at, m->code, m->size});
    return reinterpret_cast<uint8_t*>(m) + at;
}
template <class T> T read(const uint8_t* at) {
    T value;
    std::memcpy(&value, at, sizeof value);
    return value;
}
template <class T> void write(uint8_t* at, T value) { std::memcpy(at, &value, sizeof value); }
// The message and the offset of a function that only reads: its table and a number.
uint8_t* source(lua::State* l, const char* error) {
    Message* const m = message_argument(l);
    need_number(l, 2);
    return field(l, m, error);
}
}

int32_t debug_print(lua::State* l) {
    if (!takes(l, 1)) return script_error(l, "wrong number of arguments to DebugPrint");
    need_string(l, 1);
    log_message(Log::Print, api::to_string(l, -1)); // sic: the text of the script is the format
    return 0;
}
int32_t create_message(lua::State* l) {                     // (code, size)
    if (!takes(l, 2)) return script_error(l, "wrong number of arguments to CreateMessage");
    if (api::is_number(l, 1) != 1) return type_error(l, 1, original::kNumberName);
    if (api::is_number(l, 2) != 1) return type_error(l, 2, original::kNumberName);
    const uint32_t code = uint32_t(integer(l, 1));
    const uint32_t size = uint32_t(integer(l, 2));
    api::new_table(l);
    api::new_userdata_block(l, size);
    api::push_string(l, "__protected__");                    // keeps the block alive as long as the table
    api::push_value(l, -2);
    auto* const block = static_cast<uint8_t*>(api::to_userdata(l, -1));
    api::raw_set(l, -4);
    api::set_top(l, -2);
    api::push_string(l, "__private__");
    api::push_light_userdata(l, guest::to_guest(block));
    api::raw_set(l, -3);
    std::memset(block, 0, size);
    *reinterpret_cast<Message*>(block) = {code, size};
    return 1;
}
int32_t as_integer(lua::State* l) {                         // (message, offset)
    if (!takes(l, 2)) return script_error(l, "wrong number of arguments to AsInteger");
    const uint8_t* const at = source(l, "offset %d out of range of message %d (size %d) in AsInteger");
    api::push_number(l, float(read<int32_t>(at)));
    return 1;
}
int32_t as_float(lua::State* l) {
    if (!takes(l, 2)) return script_error(l, "wrong number of arguments to AsFloat");
    const uint8_t* const at = source(l, "offset %d out of range of message %d (size %d) in AsFloat");
    api::push_number(l, read<float>(at));
    return 1;
}
int32_t as_string(lua::State* l) {
    if (!takes(l, 2)) return script_error(l, "wrong number of arguments to AsString");
    const uint8_t* const at = source(l, "offset %d out of range of message %d (size %d) in AsString");
    const addr text = read<addr>(at);
    if (!text) api::push_nil(l);
    else api::push_string(l, guest::ptr<const char>(text));
    return 1;
}
int32_t set_integer(lua::State* l) {                        // (message, offset, value)
    if (!takes(l, 3)) return script_error(l, "wrong number of arguments to SetInteger");
    Message* const m = message_argument(l);
    need_number(l, 2);
    need_number(l, 3);
    uint8_t* const at = field(l, m, "offset %d out of range of message %d (size %d) in SetInteger");
    write(at, integer(l, 3));
    return 0;
}
int32_t set_float(lua::State* l) {
    if (!takes(l, 3)) return script_error(l, "wrong number of arguments to SetFloat");
    Message* const m = message_argument(l);
    need_number(l, 2);
    need_number(l, 3);
    uint8_t* const at = field(l, m, "offset %d out of range of message %d (size %d) in SetFloat");
    write(at, api::to_number(l, 3));
    return 0;
}
int32_t set_string(lua::State* l) {                         // into the buffer that the message points to
    if (!takes(l, 3)) return script_error(l, "wrong number of arguments to SetString");
    Message* const m = message_argument(l);
    need_number(l, 2);
    need_string(l, 3);
    const uint32_t offset = uint32_t(integer(l, 2));
    if (offset + 4 > m->size) return script_error(l, "offset %d out of range of message %d (size %d) in SetString", {offset, m->code, m->size});
    const char* const from = api::to_string(l, 3);
    const addr to = read<addr>(reinterpret_cast<uint8_t*>(m) + offset);
    if (!to) return script_error(l, "attempt to set into a null string at offset %d in message %d in SetString", {offset, m->code});
    zge::copy_text(guest::ptr<char>(to), from);
    return 0;
}
int32_t set_wide_string(lua::State* l) {
    if (!takes(l, 3)) return script_error(l, "wrong number of arguments to SetString"); // sic
    Message* const m = message_argument(l);
    need_number(l, 2);
    need_string(l, 3);
    const uint32_t offset = uint32_t(integer(l, 2));
    if (offset + 4 > m->size) return script_error(l, "offset %d out of range of message %d (size %d) in SetString", {offset, m->code, m->size});
    const char* const from = api::to_string(l, 3);
    uint8_t* const at = reinterpret_cast<uint8_t*>(m) + offset;
    if (!read<addr>(at)) return script_error(l, "attempt to set into a null string at offset %d in message %d in SetWideString", {offset, m->code});
    const port::Temporary<ScriptText> narrow;
    narrow->construct(from);
    const port::Temporary<ScriptWideText> wide;
    wide->construct_wide(&*narrow);
    narrow->release();
    const auto* const bytes = reinterpret_cast<const uint8_t*>(wide->c_str());
    for (uint32_t i = 0; i < wide->length() * 2 + 2; ++i) guest::ptr<uint8_t>(read<addr>(at))[i] = bytes[i];
    wide->release();
    return 0;
}
int32_t set_string_buffer(lua::State* l) {                  // (message, offset, capacity): a text of the library for the message to point to
    if (!takes(l, 3)) return script_error(l, "wrong number of arguments to SetStringBuffer");
    Message* const m = message_argument(l);
    need_number(l, 2);
    need_number(l, 3);
    uint8_t* const at = field(l, m, "offset %d out of range of message %d (size %d) in SetStringBuffer");
    ScriptText* const made = script_manager()->new_text();
    made->reserve(uint32_t(integer(l, 3)));
    write(at, guest::to_guest(made->c_str()));
    return 0;
}
int32_t set_wide_string_buffer(lua::State* l) {
    if (!takes(l, 3)) return script_error(l, "wrong number of arguments to SetWideStringBuffer");
    Message* const m = message_argument(l);
    need_number(l, 2);
    need_number(l, 3);
    uint8_t* const at = field(l, m, "offset %d out of range of message %d (size %d) in SetWideStringBuffer");
    ScriptWideText* const made = script_manager()->new_wide_text();
    made->reserve(uint32_t(integer(l, 3)));
    write(at, guest::to_guest(made->c_str()));
    return 0;
}

// Elements and wide texts travel in messages as addresses.
int32_t set_element(lua::State* l) {                        // (message, offset, element)
    if (!takes(l, 3)) return script_error(l, "wrong number of arguments to SetElement");
    Message* const m = message_argument(l);
    need_number(l, 2);
    auto* const e = static_cast<Element*>(private_of(l, 3));
    if (!e) return argument_error(l, 3, original::kInvalidElement);
    write(field(l, m, "offset %d out of range of message %d (size %d) in SetElement"), guest::to_guest(e));
    return 0;
}
int32_t as_wide_string(lua::State* l) {                     // (message, offset)
    if (!takes(l, 2)) return script_error(l, "wrong number of arguments to AsWideString");
    const addr text = read<addr>(source(l, "offset %d out of range of message %d (size %d) in AsWideString"));
    if (text) push_wide_text(l, guest::ptr<const char16_t>(text));
    else api::push_nil(l);
    return 1;
}
int32_t as_element(lua::State* l) {                         // (message, offset)
    if (!takes(l, 2)) return script_error(l, "wrong number of arguments to AsElement");
    const addr e = read<addr>(source(l, "offset %d out of range of message %d (size %d) in AsElement"));
    if (e) push_element(l, guest::ptr<Element>(e));
    else api::push_nil(l);
    return 1;
}
} // namespace xmn::sidecar
