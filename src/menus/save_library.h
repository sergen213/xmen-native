#pragma once
// The console's library for saved games ("ZSaveApi"), as the PC version has it. A thread of its own does the work with the files and
// writes what happens into a queue; once in each frame these events go to the functions that the program registered. The program
// answers its questions through a second queue.
#include "zge/containers.h"
#include <cstddef>

namespace xmn::menus::save_library {
struct Functions { guest::addr at[22]; };                   // what the library asks of the program, cdecl; by Slot
enum Slot : uint32_t { Begins = 13, Done = 14, unknown_15 = 15, SayAsItIs = 16, Say = 17, Ask = 18, unknown_19 = 19, ChooseFile = 20, unknown_21 = 21 };
struct Message { uint32_t kind; int32_t value; uint32_t second, third; }; // many leave second and third as the stack had them
struct Queue { uint32_t room, next; Message all[20]; };     // kind 0: the place is free; next: where the reader goes on
struct FileType : zge::Link {
    uint32_t id;
    Functions functions;
};
static_assert(sizeof(FileType) == 0x64 && sizeof(Queue) == 0x148);
constexpr uint32_t kAnswer = 0xc;                           // the kind of an answer of the program

uint32_t register_file_type(const Functions*);              // gives its number
void unregister_file_types();
void start();                                               // the queues, and the reader of the events in every frame
uint32_t runs();
void destroy();                                             // if it runs
int process_events();                                       // the frame call; 1
// Each starts the thread for one task with the file type of this number. The second argument is not used.
void find_file(uint32_t type, uint32_t);
void write_file(uint32_t type, uint32_t);
void delete_file(uint32_t type, uint32_t, uint32_t is_last);
void read_file(uint32_t type, uint32_t, uint32_t slot);
void format_card(uint32_t, uint32_t);
void answer(int32_t choice);                                // of the question that the program showed
void answer_gone();                                         // as if the card was taken out (-1); never called in the missions
int post(Queue*, const Message*);                           // into the first free place; waits while there is none. 0: no places
} // namespace xmn::menus::save_library
