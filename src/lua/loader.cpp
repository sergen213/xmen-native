// lzio.c and lundump.c.
#include "lua/loader.h"
#include "lua/debug.h"
#include "lua/errors.h"
#include "lua/lua.h"
#include "lua/original.h"
#include <cstring>

namespace xmn::lua {
namespace {
constexpr uint32_t kMinBuffer = 32;

// Asks the reader for the next piece. It is code of the program and writes the size where it can reach it.
const char* next_piece(Input* z, uint32_t* size) {
    const addr place = port::push_stack(16);
    const char* piece = guest::ptr<const char>(guarded_call(z->reader, {0, z->data, place}));
    *size = guest::ref<uint32_t>(place);
    port::pop_stack(16);
    return piece;
}

void fail(LoadState* s, addr message) { run_error_list(s->l.get(), guest::ptr<const char>(message), &s->name); }
template <class... Words> [[noreturn]] void fail_with(LoadState* s, addr message, Words... words) { // a message with more than the name
    const uint32_t arguments[] = {s->name, uint32_t(words)...};
    run_error_list(s->l.get(), guest::ptr<const char>(message), arguments);
}

uint8_t load_byte(LoadState* s) {                          // ezgetc
    Input* z = s->input.get();
    int32_t c;
    if (z->left-- != 0) c = uint8_t(*guest::ptr<char>(z->next++));
    else c = fill_input(z);
    if (c == kEndOfInput) fail(s, original::kUnexpectedEnd);
    return uint8_t(c);
}

int32_t load_int(LoadState* s) {
    int32_t x = 0;
    load_block(sizeof x, &x, s);
    if (x < 0) fail(s, original::kBadInteger);
    return x;
}
uint32_t load_size(LoadState* s) {
    uint32_t x = 0;
    load_block(sizeof x, &x, s);
    return x;
}
} // namespace

void init_input(Input* z, addr reader, addr data, addr name) {
    z->reader = reader;
    z->data = data;
    z->name = name;
    z->left = 0;
    z->next = 0;
}

int32_t fill_input(Input* z) {
    uint32_t size = 0;
    const char* piece = next_piece(z, &size);
    if (!piece || size == 0) return kEndOfInput;
    z->left = size - 1;
    z->next = guest::to_guest(piece) + 1;
    return uint8_t(*piece);
}

int32_t look_ahead(Input* z) {
    if (z->left == 0) {
        uint32_t size = 0;
        const char* piece = next_piece(z, &size);
        if (!piece || size == 0) return kEndOfInput;
        z->left = size;
        z->next = guest::to_guest(piece);
    }
    return uint8_t(*guest::ptr<char>(z->next));
}

int32_t read_input(Input* z, void* to, uint32_t size) {
    char* out = static_cast<char*>(to);
    while (size) {
        if (look_ahead(z) == kEndOfInput) return int32_t(size);
        const uint32_t part = size <= z->left ? size : z->left;
        std::memcpy(out, guest::ptr(z->next), part);
        z->left -= part;
        z->next += part;
        out += part;
        size -= part;
    }
    return 0;
}

char* open_space(State* l, Buffer* buffer, uint32_t size) {
    if (size > buffer->size) {
        if (size < kMinBuffer) size = kMinBuffer;
        buffer->text = guest::to_guest(reallocate(l, guest::ptr(buffer->text), buffer->size, size));
        buffer->size = size;
    }
    return guest::ptr<char>(buffer->text);
}

void load_block(uint32_t size, void* to, LoadState* s) {
    if (s->swap) {
        for (char* p = static_cast<char*>(to) + size; size--;) *--p = char(load_byte(s));
    } else if (read_input(s->input.get(), to, size) != 0) fail(s, original::kUnexpectedEnd);
}

void load_vector(uint32_t count, void* to, LoadState* s, uint32_t size) {
    if (s->swap) {
        char* each = static_cast<char*>(to);
        for (; count--; each += size) {
            uint32_t n = size;
            for (char* p = each + size; n--;) *--p = char(load_byte(s));
        }
    } else if (read_input(s->input.get(), to, count * size) != 0) fail(s, original::kUnexpectedEnd);
}

String* load_string(LoadState* s) {
    const uint32_t size = load_size(s);
    if (size == 0) return nullptr;
    char* text = open_space(s->l.get(), s->buffer.get(), size);
    if (read_input(s->input.get(), text, size) != 0) fail(s, original::kUnexpectedEnd);
    return new_string(s->l.get(), text, size - 1);         // without the zero at its end
}

void load_code(LoadState* s, Proto* f) {
    const int32_t size = load_int(s);
    f->code = ptr_to(new_array<uint32_t>(s->l.get(), uint32_t(size)));
    f->code_count = size;
    load_vector(uint32_t(size), f->code.get(), s, 4);
}

void load_locals(LoadState* s, Proto* f) {
    const int32_t n = load_int(s);
    f->locals = ptr_to(new_array<LocalName>(s->l.get(), uint32_t(n)));
    f->local_count = n;
    for (int32_t i = 0; i < n; ++i) {
        f->locals.get()[i].name = ptr_to(load_string(s));
        f->locals.get()[i].start = load_int(s);
        f->locals.get()[i].end = load_int(s);
    }
}

void load_lines(LoadState* s, Proto* f) {
    const int32_t size = load_int(s);
    f->lines = ptr_to(new_array<int32_t>(s->l.get(), uint32_t(size)));
    f->line_count = size;
    load_vector(uint32_t(size), f->lines.get(), s, 4);
}

void load_upvalue_names(LoadState* s, Proto* f) {
    const int32_t n = load_int(s);
    if (n != 0 && n != f->upvalue_count)
        fail_with(s, original::kBadUpvalueCount, n, f->upvalue_count);
    f->upvalue_names = ptr_to(new_array<Ptr<String>>(s->l.get(), uint32_t(n)));
    f->upvalue_name_count = n;
    for (int32_t i = 0; i < n; ++i) f->upvalue_names.get()[i] = ptr_to(load_string(s));
}

void load_constants(LoadState* s, Proto* f) {
    int32_t n = load_int(s);
    f->constants = ptr_to(new_array<Value>(s->l.get(), uint32_t(n)));
    f->constant_count = n;
    for (int32_t i = 0; i < n; ++i) {
        Value& k = f->constants.get()[i];
        const uint8_t type = load_byte(s);
        switch (type) {
        case kNumber: {
            Number x = 0;
            load_block(sizeof x, &x, s);
            k.set_number(x);
            break;
        }
        case kString: k.type = kString; k.object = guest::to_guest(load_string(s)); break;
        case kNil: k.set_nil(); break;
        default: {
            const uint32_t arguments[] = {type, s->name};  // the type comes first in this one
            run_error_list(s->l.get(), guest::ptr<const char>(original::kBadConstant), arguments);
        }
        }
    }
    n = load_int(s);
    f->protos = ptr_to(new_array<Ptr<Proto>>(s->l.get(), uint32_t(n)));
    f->proto_count = n;
    for (int32_t i = 0; i < n; ++i) f->protos.get()[i] = ptr_to(load_function(s, f->source.get()));
}

Proto* load_function(LoadState* s, String* source) {
    Proto* f = new_proto(s->l.get());
    f->source = ptr_to(load_string(s));
    if (!f->source) f->source = ptr_to(source);
    f->line_defined = load_int(s);
    f->upvalue_count = load_byte(s);
    f->parameter_count = load_byte(s);
    f->is_vararg = load_byte(s);
    f->max_stack = load_byte(s);
    load_lines(s, f);
    load_locals(s, f);
    load_upvalue_names(s, f);
    load_constants(s, f);
    load_code(s, f);
    if (!check_code(f)) fail(s, original::kBadCode);
    return f;
}

void load_signature(LoadState* s) {
    const char* wanted = "\x1bLua";
    while (*wanted != '\0' && load_byte(s) == uint8_t(*wanted)) ++wanted;
    if (*wanted != '\0') fail(s, original::kBadSignature);
}

void test_size(uint32_t size, LoadState* s, addr what) {
    const uint8_t found = load_byte(s);
    if (found != size) fail_with(s, original::kSizeMismatch, what, size, found);
}

void load_header(LoadState* s) {
    load_signature(s);
    const uint8_t version = load_byte(s);
    if (version > 0x50) fail_with(s, original::kTooNew, version / 16, version % 16, 5, 0);
    if (version < 0x50) fail_with(s, original::kTooOld, version / 16, version % 16, 5, 0);
    s->swap = load_byte(s) != 1;                           // the code was made on a machine of the other byte order
    test_size(4, s, original::kNameInt);
    test_size(4, s, original::kNameSize);
    test_size(4, s, original::kNameInstruction);
    test_size(6, s, original::kNameOp);
    test_size(8, s, original::kNameA);
    test_size(9, s, original::kNameB);
    test_size(9, s, original::kNameC);
    test_size(4, s, original::kNameNumber);
    Number x = 0;
    load_block(sizeof x, &x, s);
    if (int32_t(x) != 31415926) fail(s, original::kBadNumberFormat);
}

Proto* undump(State* l, Input* input, Buffer* buffer) {
    // On the program's stack: the loader's functions take its address as the program's code would.
    LoadState& s = *static_cast<LoadState*>(guest::ptr(port::push_stack(32)));
    const char* name = guest::ptr<const char>(input->name);
    if (*name == '@' || *name == '=') s.name = input->name + 1;
    else if (*name == '\x1b') s.name = original::kBinaryString;
    else s.name = input->name;
    s.l = ptr_to(l);
    s.input = ptr_to(input);
    s.buffer = ptr_to(buffer);
    load_header(&s);
    Proto* f = load_function(&s, nullptr);
    port::pop_stack(32);
    return f;
}
}
