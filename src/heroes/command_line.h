#pragma once
// Options of the program: "-name=value" or "/name=value". Each one has a function; the one named "*" gets all others.
#include "heroes/objects.h"

namespace xmn::heroes {
struct CommandLine {
    struct Option { Ptr<const char> name; port::addr handler; }; // handler(name, value)
    Ptr<Option> options;
    int32_t count;
    void create(Option* options_, int32_t count_);
    int32_t find(const char* name) const;          // -1: there is none
    void run(int32_t arguments, const Ptr<char>* values) const;
};
void split_option(const char* text, char* name, char* value); // without white space
} // namespace xmn::heroes
