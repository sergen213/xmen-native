#include "zge/tokens.h"
#include "zge/files.h"
#include "zge/original.h"
#include "zge/original_tokens.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>

namespace xmn::zge {
using guest::ref;
namespace {
constexpr uint32_t kDeepest = 3, kMacroRoom = 0x800, kWordRoom = 0x80;
using Word = std::array<char, kWordRoom>;
TokenSource* source() { return guest::ptr<TokenSource>(ref<addr>(original::kTokenSource)); }
void use_source(TokenSource* s) { ref<addr>(original::kTokenSource) = guest::to_guest(s); }
// The next line of the current source; false at its end.
bool next_line() {
    TokenSource* const s = source();
    ++s->line_number;
    s->line[0] = 0;
    s->at = 0;
    return read_line(s->file.get(), s->line, sizeof s->line - 1);
}
bool is_separator(char c) { return c == '\t' || c == '\r' || c == '\n' || c == ','; }
void raise(char* word) {
    for (; *word; ++word)
        if (*word >= 'a' && *word <= 'z') *word -= 'a' - 'A';
}
// As _stricmp of the C library in the locale of the game: only the letters of ASCII.
bool same_word(const char* a, const char* b) {
    const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? char(c + ('a' - 'A')) : c; };
    for (; lower(*a) == lower(*b); ++a, ++b)
        if (!*a) return true;
    return false;
}
bool is_hexadecimal(const char* word) { return std::strncmp(word, "0X", 2) == 0 || std::strncmp(word, "0x", 2) == 0; }
}

int begin_tokens(const char* path) {
    ref<uint32_t>(original::kTokenDepth) = 0;
    use_source(guest::ptr<TokenSource>(original::kTokenSources));
    ref<uint32_t>(original::kTokenUnknown) = 0;
    ref<uint32_t>(original::kTokenCapitals) = 1;
    ref<uint32_t>(original::kTokenHashComments) = 0;
    ref<uint32_t>(original::kTokenPreprocess) = 1;
    source()->include_path[0] = 0;
    ref<uint32_t>(original::kTokenMacroLength) = 0;
    return open_source(path) != 0;
}
int open_source(const char* path) {
    File* const file = open(path, 1);
    TokenSource* const s = source();
    s->file = ptr_to(file);
    if (!file) return 0;
    s->at = 0;
    s->line[0] = 0;
    s->line_number = 0;
    std::memcpy(s->name, path, std::strlen(path) + 1);
    return 1;
}
int include_source(const char* name) {
    uint32_t& depth = ref<uint32_t>(original::kTokenDepth);
    if (depth == kDeepest) return 0;
    ++depth;
    TokenSource* const s = source() + 1;
    use_source(s);
    std::memcpy(s, s - 1, sizeof(TokenSource));         // the path of the includes goes along
    const port::Temporary<std::array<char, 2 * sizeof s->include_path>> path;
    std::snprintf(path->data(), path->size(), "%s%s", s->include_path, name);
    if (open_source(path->data())) return 1;
    --depth;
    use_source(source() - 1);
    return 0;
}
void end_include() {
    uint32_t& depth = ref<uint32_t>(original::kTokenDepth);
    if (!depth) return;
    source()->line_number = -1;
    close(source()->file.get());
    --depth;
    use_source(source() - 1);
}
int end_tokens() {
    source()->line_number = -1;
    close(source()->file.get());
    return 1;
}

int find_macro(char* name) {
    const char* const macros = guest::ptr<char>(original::kTokenMacros);
    const uint32_t length = ref<uint32_t>(original::kTokenMacroLength);
    for (uint32_t i = 0; i < length; ++i) {
        if (macros[i] != '$') continue;
        uint32_t n = 0;
        while (i + n < length && macros[i + n] == name[n]) ++n;
        if (name[n] || macros[i + n] != '@') continue;
        uint32_t out = 0;
        for (uint32_t at = i + n + 1; at < length && macros[at] != '$'; ++at) name[out++] = macros[at];
        name[out] = 0;
        return int(i + 1);
    }
    return 0;
}
int define_macro(const char* name, const char* value) {
    char* const macros = guest::ptr<char>(original::kTokenMacros);
    uint32_t& length = ref<uint32_t>(original::kTokenMacroLength);
    char old_value[kMacroRoom];                         // find_macro() leaves the value in place of the name
    std::memcpy(old_value, name, std::strlen(name) + 1);
    if (const int found = find_macro(old_value)) {
        uint32_t at = uint32_t(found);
        while (macros[at] != '@') ++at;
        ++at;
        uint32_t before = 0;
        for (uint32_t i = at; i < length && macros[i] != '$'; ++i) before = i - at + 1;
        const uint32_t now = uint32_t(std::strlen(value));
        if (now > before) {
            for (uint32_t i = length; i > at; --i) macros[i + (now - before)] = macros[i];
            length += now - before;
        } else if (now < before) {
            for (uint32_t i = at; i < length; ++i) macros[i] = macros[i + (before - now)];
            length -= before - now;
        }
        std::copy_n(value, now, macros + at);
        return 1;
    }
    uint32_t at = length;
    // A name or value with "$" or "@" in it does not fit: what is written so far stays behind the length.
    const auto put = [&](const char* text) {
        for (; *text; ++text, ++at) {
            if (at >= kMacroRoom) return false;
            macros[at] = *text;
            if (*text == '$' || *text == '@') at = kMacroRoom + 1;
        }
        return at < kMacroRoom;
    };
    if (at >= kMacroRoom) return 0;
    macros[at++] = '$';
    if (!put(name + 1)) return 0;
    macros[at++] = '@';
    if (!put(value)) return 0;
    length = at;
    return 1;
}

int next_token(char* to, uint32_t room) {
    uint32_t comments = 0;                              // open "/*"
    bool include_next = false;
    const port::Temporary<Word> value;                  // of #DEFINE and "$$"
    for (;;) {
        TokenSource* s = source();
        while (s->line[s->at] == ' ' || is_separator(s->line[s->at])) ++s->at;
        char c = s->line[s->at];
        if (!c) {
            if (next_line()) continue;
            if (!ref<uint32_t>(original::kTokenDepth)) return 0;
            end_include();
            continue;
        }
        int32_t n = 0;
        const bool quoted = c == '"';
        if (quoted) {
            ref<uint32_t>(original::kTokenFlags) |= 1;
            ++s->at;
            while ((c = s->line[s->at]) != '"' && c) {
                to[n++] = c;
                ++s->at;
                if (n >= int32_t(room) - 1) return 0;
            }
            if (s->line[s->at] != '"') return 0;
            ++s->at;
        } else {
            ref<uint32_t>(original::kTokenFlags) &= ~1u;
            while (!is_separator(c)) {                  // the end of the line is no separator: the last line has no line feed
                to[n++] = c;
                ++s->at;
                if (n == int32_t(room) - 1) return 0;
                c = s->line[s->at];
                if (c == ' ') break;
            }
        }
        to[n] = 0;
        if (!quoted) {
            const bool comment = to[0] == ';' || std::strncmp(to, "////", 2) == 0;
            if (comment) {
                if (next_line()) continue;
                if (!ref<uint32_t>(original::kTokenDepth)) return 0;
                end_include();
                continue;
            }
            if (ref<uint32_t>(original::kTokenHashComments) && to[0] == '#') {
                if (!next_line()) return 0;
                continue;
            }
        }
        const uint32_t before = comments;
        if (!quoted) {
            if (std::strcmp(to, "/*") == 0) ++comments;
            else if (std::strcmp(to, "*/") == 0) --comments;
        }
        if (comments > 0 || before == 1) continue;       // inside a comment, or the end of it
        if (ref<uint32_t>(original::kTokenCapitals)) raise(to);
        const bool preprocess = ref<uint32_t>(original::kTokenPreprocess);
        if (same_word(to, "#INCLUDE") && preprocess) {
            include_next = true;
            continue;
        }
        if (include_next) {
            if (include_source(to)) {
                include_next = false;
                continue;
            }
            to[0] = 0;
            return 0;
        }
        if (same_word(to, "#INCLUDE_PATH")) {
            if (preprocess && !next_token(source()->include_path, sizeof(TokenSource::include_path))) source()->include_path[0] = 0;
            continue;
        }
        if (same_word(to, "#ifndef")) {                  // only its name is read; nothing is left out
            if (!next_token(to + 1, kWordRoom)) return 0;
            continue;
        }
        if (same_word(to, "#endif")) continue;
        if (same_word(to, "#DEFINE")) {
            if (!next_token(to + 1, kWordRoom)) return 0;
            to[0] = '$';
            if (!next_token(value->data(), kWordRoom)) return 0;
            if (preprocess) define_macro(to, value->data());
            continue;
        }
        if (to[0] != '$') return 1;
        switch (to[1]) {
        case '$':
            if (to[2] == '~') ref<uint32_t>(original::kTokenMacroLength) = 0; // "$$~": forgets all macros
            else if (to[2] == '$') {                     // "$$$file": includes it
                if (!include_source(to + 3)) {
                    to[0] = 0;
                    return 0;
                }
            } else {                                     // "$$name value": defines "$name"
                next_token(value->data(), kWordRoom);
                define_macro(to + 1, value->data());
            }
            continue;
        case '*': case '+': case '-': case '/': {       // "$+ 1 2": the next two words are the numbers
            const port::Temporary<int32_t> a, b;
            next_number(&*a);
            next_number(&*b);
            const int32_t result = to[1] == '*' ? int32_t(uint32_t(*b) * uint32_t(*a))
                                 : to[1] == '+' ? int32_t(uint32_t(*a) + uint32_t(*b))
                                 : to[1] == '-' ? int32_t(uint32_t(*a) - uint32_t(*b))
                                                : *a / *b;
            std::sprintf(to, "%d", result);
            return 1;
        }
        default:
            if (!find_macro(to)) next_token(to, room);   // an unknown macro is left out
            return 1;
        }
    }
}
int next_number(int32_t* to) {
    const port::Temporary<Word> word;
    if (!next_token(word->data(), kWordRoom)) return 0;
    const char* const w = word->data();
    const char* const hex = guest::ptr<const char>(original::kTokenHexFormat);
    if (is_hexadecimal(w)) return original::c_sscanf(w + 2, hex, to) == 1;
    if (w[0] == '$') return original::c_sscanf(w + 1, hex, to) == 1;
    return original::c_sscanf(w, guest::ptr<const char>(original::kIntegerFormat), to) == 1;
}
int expect_token(char* word) {
    raise(word);
    const port::Temporary<Word> next;
    if (!next_token(next->data(), kWordRoom)) return 0;
    return std::strcmp(next->data(), word) == 0;
}
} // namespace xmn::zge
