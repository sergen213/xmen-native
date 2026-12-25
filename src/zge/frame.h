#pragma once
// Functions that run in every frame. There are lists for the parts of a frame; within a list a higher order runs first.
#include "zge/containers.h"

namespace xmn::zge {
struct FrameCall;
struct FrameList : List {
    enum Number : uint32_t { Effects = 1, Drawn = 4, BeforeOverlay = 3, Overlay = 5, Files = 8, Scene = 9, Last = 10 };
    uint32_t used;                                      // 0: nothing runs
};
struct FrameCall : Link {
    enum Flag : uint32_t { Line = 0x3fffffff, unknown_40000000 = 0x40000000, Active = 0x80000000 }; // Line: of the source file
    Ptr<FrameList> list;
    Callback<int(void*)> run;                           // 0: the rest of the list does not run
    AnyPtr context;
    Ptr<const char> file;
    uint32_t flags;
    uint8_t order;
    uint8_t unknown_1d[3];
};
static_assert(sizeof(FrameList) == 0x10 && sizeof(FrameCall) == 0x20);

FrameCall* add_to(FrameList*, uint8_t order, addr run, void* context, const char* file, uint32_t line); // 0 without memory
FrameCall* add_frame_call(uint32_t list, addr run, void* context, uint8_t order, const char* file, uint32_t line); // list + 0x100: with the other flag
int remove_frame_call(FrameCall*);                      // always 1
int run_frame_list(uint32_t);                           // 1: ran to its end
FrameList* frame_list(uint32_t);
} // namespace xmn::zge
