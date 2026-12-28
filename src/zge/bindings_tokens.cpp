// The tokenizer of text files. Addresses of Xmen.exe.
#include "zge/bind.h"
#include "zge/bindings.h"
#include "zge/tokens.h"

namespace xmn::zge {
namespace {
using port::At;
using port::function;
using port::registers;
constexpr port::Binding kTokens[] = {
    registers<&open_source, At::Eax, At::Esi>(0x4b5780, "zge::open_source"),
    function<&include_source>(0x4b57f0, "zge::include_source"),
    function<&end_include>(0x4b58a0, "zge::end_include"),
    registers<&define_macro, At::Eax, At::Eax, At::Stack>(0x4b58f0, "zge::define_macro"),
    registers<&find_macro, At::Eax, At::Ebx>(0x4b5ad0, "zge::find_macro"),
    registers<&begin_tokens, At::Eax, At::Esi>(0x4b5b70, "zge::begin_tokens"),
    function<&end_tokens>(0x4b5bc0, "zge::end_tokens"),
    function<&next_token>(0x4b5bf0, "zge::next_token"),
    registers<&next_number, At::Eax, At::Esi>(0x4b61e0, "zge::next_number"),
    registers<&expect_token, At::Eax, At::Eax>(0x4b6290, "zge::expect_token"),
};
} // namespace
std::vector<std::span<const port::Binding>> token_bindings() { return {kTokens}; }
} // namespace xmn::zge
