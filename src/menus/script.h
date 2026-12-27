#pragma once
// Scripts of the menus (*.zsc): texts that say which objects a screen has, and what happens when. They are cut into tokens once; every
// different token is stored once, and `order` tells which one comes when.
#include "menus/slot.h"
#include "zge/text.h"

namespace xmn::menus {
constexpr uint32_t word(const char* text) { return zge::name_hash(0, text); }

struct Token {
    enum Kind : uint8_t { End, Name, Path, Label, Sign, Text, Number, Whole }; // Label: ":name", the target of GOTO
    Kind kind;
    uint8_t spare[3];                                       // the first is cleared
    uint32_t name;                                          // hash of the whole text
    union { int32_t whole; float number; Ptr<const char> text; Ptr<const uint32_t> names; }; // names: how many, then their hashes
    bool is_name() const { return kind == Name || kind == Path; }
    void give_number(float* to) const { if (kind == Number) *to = number; else if (kind == Whole) *to = float(whole); }
};
static_assert(sizeof(Token) == 12);

struct ScriptReader {
    uint32_t unknown_00;
    int32_t position;                                       // of the next token
    Ptr<int16_t> order;
    int32_t count;                                          // of `order`
    Ptr<Token> tokens;
    int32_t token_count;
    Ptr<char> texts;
    int32_t text_bytes;
    Ptr<uint32_t> names;
    int32_t name_count;
    int32_t block;                                          // while cutting: open blocks "{{"; then: where the innermost block begins
    int32_t tokens_in_blocks;

    ScriptReader* construct();
    void release();
    void cut(const char* script, uint32_t bytes);

    const Token& here() const { return tokens.get()[order.get()[position]]; }
    const Token& next() { return tokens.get()[order.get()[position++]]; }
    Slot* find_path(Slot* in);                              // that the next tokens name; 0 without moving on for something else
    void skip_statement();                                  // to behind the next ";" or a whole block
private:
    void scan(const char* from, uint32_t bytes);
    void add(const char* text, int32_t length, Token::Kind);
    friend struct ScriptCutter;
};
static_assert(sizeof(ScriptReader) == 0x30);
struct ScriptCutter {                                       // the inner functions, for the bindings
    static void scan(ScriptReader* r, const char* from, uint32_t bytes) { r->scan(from, bytes); }
    static void add(ScriptReader* r, const char* text, int32_t length, Token::Kind k) { r->add(text, length, k); }
};
Slot* read_object(Slot* in, ScriptReader*);                 // what stands between { and }; the last object that it made
int32_t count_names(const char* path);
int32_t hash_names(const char* path, uint32_t* to);
bool is_sign(char);                                         // one of !.:;<=>@{}
const char* read_digits(const char* from, char* to, uint8_t* has_point, int32_t* length);
const char* read_quoted(const char* from, char end, char* to, int32_t* length);

// Classes that a script can make: "OBJECT guiImage Name { ... }".
struct SlotClass {
    Ptr<SlotClass> next, previous;
    uint32_t is_action;
    char name[32];
    zge::Callback<Slot*(const char* name)> create;
};
static_assert(sizeof(SlotClass) == 0x30);
struct ClassList { Ptr<SlotClass> first, last; uint32_t count; };
int register_class(ClassList*, const char* name, addr create, uint32_t is_action); // always 1

// Statements that begin with a command. Each takes the object that the script belongs to.
struct Command {
    char name[12];
    uint32_t hash;
    zge::Callback<void(Slot*, ScriptReader*)> run;
};
static_assert(sizeof(Command) == 0x14);
void hash_commands();

// What the game can start in a script: "COMMAND PLAY_SHOW { ... }". Where it stands is noted when the script is read.
struct Event { uint32_t name; Ptr<ScriptReader> reader; int32_t position; };
void name_events();
namespace commands {
enum Operation : uint32_t { Set, Add, Subtract, Multiply, Divide, Round, Equal, NotAbove, Below, NotBelow, Above, NotEqual, Operations };
int32_t apply(uint32_t operation, Property* target, Property* with); // Set to Round change the target; the others give an answer
int32_t change(Slot*, ScriptReader*, uint32_t operation);
void set(Slot*, ScriptReader*);
void add(Slot*, ScriptReader*);
void subtract(Slot*, ScriptReader*);
void multiply(Slot*, ScriptReader*);
void divide(Slot*, ScriptReader*);
void run_if(Slot*, ScriptReader*);
void play(Slot*, ScriptReader*);
void play_from(Slot*, ScriptReader*);
void stop(Slot*, ScriptReader*);
void note_event(Slot*, ScriptReader*);
void go_to(Slot*, ScriptReader*);
void interpolate(Slot*, ScriptReader*);
void declare(Slot*, ScriptReader*);
void undeclare(Slot*, ScriptReader*);
void refresh(Slot*, ScriptReader*);
void call(Slot*, ScriptReader*);
void set_focus(Slot*, ScriptReader*);
void drop_focus(Slot*, ScriptReader*);
void load(Slot*, ScriptReader*);
void load_library(Slot*, ScriptReader*);
void unload_library(Slot*, ScriptReader*);
void load_image(Slot*, ScriptReader*);
void print(Slot*, ScriptReader*);
void format(Slot*, ScriptReader*);
void add_colour(Slot*, ScriptReader*);
} // namespace commands
} // namespace xmn::menus
