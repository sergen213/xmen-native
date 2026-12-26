#pragma once
// Some functions of the original leave in objects what they find on their stack: padding, or numbers that they have forgotten to set. That
// only stays the same when a rewritten function calls them at the depth that they had in the original. It is needed where large parts of
// the game run below a function.
//
// Frame says it as the disassembly shows it: how many bytes the original takes, then for each call the words that it pushes. Read the bytes off
// its first lines: "sub esp" and every saved register, without ebp in front of "and esp". AlignedFrame, Deeper and call_at_depth in port.h
// are the parts for a function that has to count from its arguments; Frame works together with them.
#include "port/port.h"

namespace xmn::port {
class Frame {
    addr bottom_;                            // esp of the original between its calls
    explicit Frame(addr bottom) : bottom_(bottom) {}
    // Objects of the class Temporary must fit into the frame, or the call would overwrite them.
    uint32_t depth(uint32_t arguments) const { return push_stack(0) - (bottom_ - arguments * 4); }
public:
    static Frame plain(uint32_t bytes) { return Frame(push_stack(0) - 4 - bytes); }
    static Frame aligned(uint32_t bytes, uint32_t to = 16) { return Frame(((push_stack(0) - 8) & ~(to - 1)) - bytes); } // of a function that begins with and esp,-to
    // A local variable where the original has it. Only when every call goes through next_call(): the others may use this memory.
    template <class T> T* local(uint32_t offset) const { return guest::ptr<T>(bottom_ + offset); }
    // Arguments that need a call themselves have to be computed before.
    void next_call(uint32_t arguments) const { call_at_depth(depth(arguments)); }
    // Calls a rewritten function that has a frame of its own.
    template <class F> void inside(uint32_t arguments, F&& f) const {
        const uint32_t bytes = depth(arguments);
        push_stack(bytes);
        f();
        pop_stack(bytes);
    }
};
} // namespace xmn::port
