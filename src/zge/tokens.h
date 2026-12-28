#pragma once
// Reads a text file word by word, for "Scene.Txt" of the physics. A small preprocessor comes with it: comments, #include, #DEFINE of
// "$name" macros, "$$..." commands and sums, differences, products and quotients of two numbers. Words end at blanks and commas.
#include "zge/callback.h"

namespace xmn::zge {
struct File;
struct TokenSource {                                    // one file of the stack of includes
    Ptr<File> file;
    char name[256];
    char line[2048];
    uint16_t at;                                        // of the next character in the line
    uint16_t unknown_906;
    int32_t line_number;                                // -1 once the file is closed
    char include_path[256];                             // in front of the names of #include
};
static_assert(sizeof(TokenSource) == 0xa0c);

int begin_tokens(const char* path);                     // 0 if the file cannot be read
int open_source(const char* path);                      // into the current level of the stack
int include_source(const char* name);                   // 0 at the fourth level, or if it cannot be read
void end_include();
int end_tokens();                                       // always 1
int next_token(char* to, uint32_t room);                // 0 at the end of the text, or if a word does not fit
int next_number(int32_t* to);                           // "0x..." and "$..." in hexadecimal; 0 if it is no number
int expect_token(char* word);                           // is the next word this one? Raises `word` to capitals
int find_macro(char* name);                             // "$name"; replaces it by the value and returns where it stands, from 1
int define_macro(const char* name, const char* value);  // 0 if the macros have no room for it
} // namespace xmn::zge
