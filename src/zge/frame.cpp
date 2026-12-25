#include "zge/frame.h"
#include "zge/memory.h"
#include "zge/original.h"

namespace xmn::zge {
namespace {
Pool* calls() { return guest::ptr<Pool>(guest::ref<addr>(original::kFrameCallPool)); }
} // namespace
FrameList* frame_list(uint32_t i) { return guest::ptr<FrameList>(original::kFrameLists) + i; }
FrameCall* add_to(FrameList* list, uint8_t order, addr run, void* context, const char* file, uint32_t line) {
    auto* const c = static_cast<FrameCall*>(take(calls()));
    if (!c) return nullptr;
    c->run = {run};
    c->flags = (c->flags & FrameCall::unknown_40000000) | (line & FrameCall::Line) | FrameCall::Active;
    c->list = ptr_to(list);
    c->context = {guest::to_guest(context)};
    c->file = ptr_to(file);
    c->order = order;
    Link* after = list->first.get();
    while (after && static_cast<FrameCall*>(after)->order >= order) after = after->next.get();
    if (after) insert_after(list, c, after->previous.get());
    else push_back(list, c);
    return c;
}
FrameCall* add_frame_call(uint32_t list, addr run, void* context, uint8_t order, const char* file, uint32_t line) {
    FrameCall* const c = add_to(frame_list(list & 0xff), order, run, context, file, line);
    if (list & 0x100) c->flags |= FrameCall::unknown_40000000;
    return c;
}
int remove_frame_call(FrameCall* c) {
    remove(c->list.get(), c);
    give_back(calls(), c);
    return 1;
}
int run_frame_list(uint32_t i) {
    const FrameList* const list = frame_list(i);
    if (!list->used) return 1;
    int result = 0;                                     // so a list that begins with a call that is not active ends there
    for (auto* c = static_cast<FrameCall*>(list->first.get()); c;) {
        auto* const next = static_cast<FrameCall*>(c->next.get());
        if (c->run && c->flags & FrameCall::Active) result = c->run.at_depth(16, c->context.get());
        if (!result) return 0;
        c = next;
    }
    return 1;
}
} // namespace xmn::zge
