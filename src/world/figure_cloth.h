#pragma once
// Cloth that belongs to a figure: made when the figure appears, moved with every step.
#include "world/original.h"
#include "zge/cloth.h"

namespace xmn::world {
struct Cloth {
    enum State : uint32_t { Empty, Made, Moves };
    Ptr<zge::Cloth> figure;
    uint32_t state;

    static Cloth* construct(Cloth*);
    static void destruct(Cloth*);
    static void open(Cloth*, const char* name, addr model, addr asset);
    static void update(Cloth*, float dt);
    static void reset(Cloth*);                             // every point back to where the figure holds it
};
static_assert(sizeof(Cloth) == 8);
uint32_t count_cloths(addr model, addr asset);             // called PMFigure_AutoCloth0 and so on
} // namespace xmn::world
