// The pieces of shader text that the program carries with it: each is made and registered when the program starts.
#include "zge/shader_store.h"
#include "zge/text.h"
#include <cstring>

namespace xmn::zge {
namespace {
constexpr addr kPiecesMade = 0x8ba7c8;                   // 16 bits
constexpr uint32_t kNameAt = 0x20;                       // behind the piece, as long as it is
} // namespace
void make_piece(const char* text, const char* name, ShaderPiece* piece) {
    char* const own_name = reinterpret_cast<char*>(piece) + kNameAt;
    ShaderPiece* const p = piece;
    p->number = guest::ref<uint16_t>(kPiecesMade)++;
    p->text = ptr_to(text);
    p->instructions = uint32_t(std::strlen(text)) + 1;   // the length of the text; who reads it was not looked at
    std::memcpy(own_name, name, std::strlen(name) + 1);
    const uint32_t key = name_hash(0, own_name);
    static_cast<HashEntry&>(*p) = {};
    p->key = key;
    register_piece(p);
}
} // namespace xmn::zge
