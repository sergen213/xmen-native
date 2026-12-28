#pragma once
// The variables of the tokenizer and the two formats of the C library that it reads numbers with.
#include "port/port.h"

namespace xmn::zge::original {
using guest::addr;
inline constexpr addr kTokenSources = 0x4aaace0;        // TokenSource[4]
inline constexpr addr kTokenSource = 0x4aad510;         // the current one
inline constexpr addr kTokenDepth = 0x4aad514;          // of the includes
inline constexpr addr kTokenUnknown = 0x4aad518;        // set to 0 at the start, never read
inline constexpr addr kTokenCapitals = 0x4aad51c;       // words are raised to capitals
inline constexpr addr kTokenHashComments = 0x4aad520;   // "#" begins a comment; always off
inline constexpr addr kTokenPreprocess = 0x4aad524;     // "#..." and "$..." commands work
inline constexpr addr kTokenMacros = 0x4aad528;         // "$name@value" one after the other
inline constexpr addr kTokenMacroLength = 0x4aadd28;
inline constexpr addr kTokenFlags = 0x4aaacdc;          // bit 0: the last word stood in quotation marks
inline constexpr addr kTokenHexFormat = 0x7fe594;       // "%X"
} // namespace xmn::zge::original
