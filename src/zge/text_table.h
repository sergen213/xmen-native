#pragma once
// The texts of the game in one language: a file of texts, found by the hash of their names.
#include "zge/callback.h"

namespace xmn::zge {
struct TextTable {
    struct Entry { uint32_t name, number; };            // sorted by name
    uint32_t count;
    Ptr<Entry> entries;
    Ptr<Ptr<const char>> texts;
};
struct TextFile {
    uint32_t unknown_00[2];
    uint32_t bytes;                                     // of the whole file
    uint32_t count;
    TextTable::Entry entries[1];                        // then the places of the texts in the file, then the texts
};
TextTable* load_texts(TextTable* where, const char* path); // where 0: allocated. 0 if it does not work
TextTable* build_texts(TextTable* where, const TextFile*);
void release_texts(TextTable*);
void use_texts(TextTable*);
const char* text(uint32_t name);                        // "" if there is none
const char* text_by_number(uint32_t number);
void insert_texts(char* to, const char* from);          // replaces $NAME; a text that begins with ~ is searched for names, too
} // namespace xmn::zge
