// What all parts of an effect have in common.
#include "effects/containers.h"
#include "effects/effect.h"
#include "port/frame.h"
#include "zge/memory.h"

namespace xmn::effects {
namespace old = original;
namespace {
enum ElementSlot : uint32_t { Delete = 0, Update = 2, Draw = 3, Stop = 6, HasFinished = 7, Restart = 9, HolderIsGone = 10, ForgetEffects = 11, DropPictures = 22, VectorChanged = 24 };
enum PartSlot : uint32_t { Joined = 2, Collect = 4, UpdatePart = 6 };
enum DefinitionSlot : uint32_t { MakeElement = 1, KindOf = 2 };
Part* part_of(PlaceGiver* g) { return guest::ptr<Part>(guest::to_guest(g) - offsetof(Part, place)); }
void visit(Part* p, addr visitor, const void* argument = nullptr) { visit_children(&p->place, visitor, argument); }
void delete_element(Part* p) {
    if (p->element) port::virtual_call<void>(p->element.get(), Delete, 1u);
    p->element = {};
}
void stop_itself(Part* p) {
    if (p->flags & HasEnded) return;
    p->flags |= HasEnded;
    if (p->element) port::virtual_call<void>(p->element.get(), Stop);
    else p->flags |= IsOver;
}
}
uint32_t visit_children(PlaceGiver* g, addr visitor, const void* argument) {
    for (Part* p = g->first_child.get(); p;) {
        Part* const next = p->next.get();
        if (!port::Original<int(Part*, PlaceGiver*, const void*)>::call(visitor, port::Convention::Cdecl, p, g, argument)) return 0;
        p = next;
    }
    return 1;
}
Part* construct_part(Part* p, Effect* e, Definition* d) {
    p->giver = {};
    p->next = p->previous = {};
    reinterpret_cast<uint8_t&>(p->place.unknown_04) = 0;
    p->place.first_child = {};
    p->unknown_1c = 0;
    p->effect.value = guest::to_guest(e);
    p->table = old::kPart.part;
    p->place.table = old::kPart.place;
    p->definition = heroes::keep(d);
    p->element = {};
    p->time = 0;
    p->flags = IsOn | NeverAgain | HasNoView | (d->flags & Definition::Endless ? uint32_t(StaysWithPart) : 0u);
    return p;
}
void destruct_part(Part* p) {
    p->table = old::kPart.part;
    p->place.table = old::kPart.place;
    if (p->element) port::virtual_call<void>(p->element.get(), Delete, 1u);
    xmn::effects::destruct_place_giver(&p->place);
    xmn::effects::destruct_link(reinterpret_cast<effects::HolderLink*>(p));
}
Part* release_part(Part* p, uint32_t how) {
    destruct_part(p);
    if (how & 1) old::give_back(p, *old::parts);
    return p;
}
Modifier* modifier_of_part(Part* p, uint32_t kind) { return reinterpret_cast<Effect*>(p->effect.get())->find(kind); }
void make_element(Part* p) {
    // Models that are created here keep words of the stack. They come from calls of their loader, so it has to run as deep as in the original.
    const port::Frame frame = port::Frame::aligned(0xc0, 32);
    Order* const order = frame.local<Order>(0x20);
    order->table = old::kOrderTable;
    order->copy(reinterpret_cast<const Order*>(p->effect.get()));
    order->part = heroes::keep(p);
    order->definition = p->definition;
    frame.next_call(1);
    p->element = {port::virtual_call<addr>(p->definition.get(), MakeElement, order)};
    order->table = old::kOrderTable;
    if (!order->holder) return;
    frame.next_call(1);
    port::virtual_call<void>(order->holder.get(), 0, 1u);
}
uint32_t update_part(Part* p, float seconds) {
    const Definition& d = *p->definition;
    p->time = seconds + p->time;
    if (port::virtual_call<uint32_t>(&p->place, 1) == 1) p->flags &= ~HasNoView;
    else p->flags |= HasNoView;
    const port::Temporary<float> step;
    *step = seconds;
    if (p->time > d.delay) {
        p->flags |= ChildrenAreOver;                       // until one of them says that it is not
        visit(p, old::kUpdateChild, &*step);
    }
    bool parent_lives;
    if (p->place.first_child) {
        if (p->flags & ChildrenAreOver) p->flags |= IsOver;
        parent_lives = !(p->flags & IsOver) || !(p->flags & ChildrenAreOver);
    } else {
        parent_lives = !(p->flags & IsOver);
        if (parent_lives) p->flags &= ~ChildrenAreOver;
    }
    if (parent_lives) {
        PlaceGiver* const own = p->effect ? &reinterpret_cast<Effect*>(p->effect.get())->giver : nullptr;
        if (p->giver.get() != own) part_of(static_cast<PlaceGiver*>(p->giver.get()))->flags &= ~ChildrenAreOver;
    }
    if (!(p->time > d.delay)) return 0;
    if (d.lifetime > 0 && p->time > d.delay + d.lifetime) {
        stop_itself(p);
        visit(p, old::kStopChild);
    }
    const Effect& e = *reinterpret_cast<const Effect*>(p->effect.get());
    enum Kind : uint32_t { Action = 3, Light = 10 };
    if (p->element) {
        port::virtual_call<void>(p->element.get(), Update, seconds);
        if (p->flags & HasEnded && port::virtual_call<uint32_t>(p->element.get(), HasFinished)) p->flags |= IsOver | 8;
        if ((p->flags & IsOver && p->flags & ChildrenAreOver && !(e.flags & Effect::Lasts)) || (p->flags & HasNoView && port::virtual_call<uint32_t>(p->definition.get(), KindOf) != Light)) {
            p->flags |= NeverAgain;
            delete_element(p);
        }
        if (p->flags & IsDone) {
            p->flags |= NeverAgain;
            delete_element(p);
        }
        return 0;
    }
    const uint32_t before = p->flags;
    if (before & HasEnded || port::virtual_call<uint32_t>(p->definition.get(), KindOf) == Action || !e.is_on) return 0;
    if ((!(d.flags & Definition::Endless) && before & IsOver) || p->flags & HasNoView) return 0;
    make_element(p);
    p->flags &= ~(HasEnded | NeverAgain);
    return 0;
}
void collect_from_children(Part* p, const void* argument) { visit(p, old::kCollectFromChild, argument); }
void join_part(Part* p, PlaceGiver* parent) {
    if (parent->first_child) parent->first_child->previous = heroes::keep(p);
    p->next = parent->first_child;
    parent->first_child = heroes::keep(p);
    port::virtual_call<void>(p, Joined, parent);
}
void draw_part_and_children(Part* p) {
    if (p->element) port::virtual_call<void>(p->element.get(), Draw);
    visit(p, old::kDrawChild);
}
void drop_part_pictures(Part* p) {
    if (p->element) port::virtual_call<void>(p->element.get(), DropPictures);
    visit(p, old::kDropPicturesOfChild);
}
void stop_part(Part* p, uint32_t children) {
    stop_itself(p);
    if (children) visit(p, old::kStopChild);
}
void restart_part(Part* p, float seconds) {
    const port::Temporary<float> again;
    *again = seconds;
    p->flags &= ~(HasEnded | 8 | IsOver | ChildrenAreOver);
    if (p->element) port::virtual_call<void>(p->element.get(), Restart, seconds);
    visit(p, old::kRestartChild, &*again);
}
void finish_part(Part* p, uint32_t children) {
    p->flags |= NeverAgain;
    delete_element(p);
    if (children) visit(p, old::kFinishChild);
}
void forget_part_effects(Part* p, uint32_t children) {
    if (p->element) port::virtual_call<void>(p->element.get(), ForgetEffects);
    if (children) visit(p, old::kForgetChildEffects);
}
void begin_part(Part* p, uint32_t children) {
    p->flags &= ~(HasEnded | NeverAgain);
    if (children) visit(p, old::kBeginChild);
}
void let_go_of_part(PlaceGiver* g) {
    if (EffectElement* const e = part_of(g)->element.get()) port::virtual_call<void>(e, HolderIsGone);
    visit_children(g, old::kLetGoOfChild, nullptr);
}
uint32_t is_part_on(Part* p) { return p->flags & IsOn ? port::virtual_call<uint32_t>(p->giver.get(), 7) : 0; }
uint32_t part_is_done(Part* p) {
    const port::Temporary<uint32_t> done;
    *done = p->flags & NeverAgain;
    if (*done) visit(p, old::kAskChild, &*done);
    return *done;
}

// ---- for all children: called by visit_children()
namespace visitors {
int update(Part* p, PlaceGiver*, const float* seconds) { port::virtual_call<void>(p, UpdatePart, *seconds); return 1; }
int draw(Part* p, PlaceGiver*, const void*) { draw_part_and_children(p); return 1; }
int drop_pictures(Part* p, PlaceGiver*, const void*) { drop_part_pictures(p); return 1; }
int stop(Part* p, PlaceGiver*, const void*) { stop_part(p, 1); return 1; }
int forget_effects(Part* p, PlaceGiver*, const void*) { forget_part_effects(p, 1); return 1; }
int restart(Part* p, PlaceGiver*, const float* seconds) { restart_part(p, *seconds); return 1; }
int let_go(Part* p, PlaceGiver*, const void*) { port::virtual_call<void>(&p->place, 12); return 1; }
int finish(Part* p, PlaceGiver*, const void*) { finish_part(p, 1); return 1; }
int begin(Part* p, PlaceGiver*, const void*) { begin_part(p, 1); return 1; }
int ask(Part* p, PlaceGiver*, uint32_t* done) { return int(*done = part_is_done(p)); } // the first that is not ends it
int collect(Part* p, PlaceGiver*, const void* argument) { port::virtual_call<void>(p, Collect, argument); return 1; }
}
} // namespace xmn::effects
