#include "effects/containers.h"
#include "effects/original_containers.h"
#include "zge/entity.h"
#include "zge/memory.h"
#include "zge/ragdoll.h"
#include "zge/scene.h"
#include "zge/runtime_types.h"

namespace xmn::effects {
namespace {
namespace old = original;
using guest::ref;
constexpr uint32_t kUsualHeapBytes = 0xbb800;
uint8_t& flags_of(Container* c) { return reinterpret_cast<uint8_t&>(c->unknown_04); }
zge::List& containers() { return ref<zge::List>(old::kContainers); }
zge::Heap& effect_heap() { return ref<zge::Heap>(old::kHeap); }
zge::Heap& main_heap() { return ref<zge::Heap>(old::kEngineHeap); }
void copy(zge::Matrix* to, addr from) { *to = ref<zge::Matrix>(from); }
template <class P> void give_back(const P& pool, void* object) {
    zge::AnyPtr& unused = ref<zge::ClassPool>(guest::to_guest(&*pool)).unused;
    static_cast<zge::AnyPtr*>(object)->value = unused.value;
    unused.value = guest::to_guest(object);
}
}

void destruct_link(HolderLink* l) {
    l->table = old::kBaseTables.part;
    if (PlaceGiver* const h = l->holder.get(); h && guest::to_guest(h->first_child.get()) == guest::to_guest(l)) {
        h->first_child.value = l->next.value;
        if (port::virtual_call<uint32_t>(h, 8))            // nothing keeps the giver without its links
            if (PlaceGiver* const again = l->holder.get()) port::virtual_call<void>(again, 0, 1u);
    }
    if (l->previous) l->previous->next = l->next;
    if (l->next) l->next->previous = l->previous;
    l->next = {};
    l->previous = {};
}
void destruct_place_giver(PlaceGiver* g) {
    g->table = old::kBaseTables.place;
    for (void* child = g->first_child.get(); child;) {
        auto* const link = static_cast<HolderLink*>(child);
        void* const next = link->next.get();
        if (void* const effect = zge::dynamic_cast_to(child, old::kLinkType, old::kEffectType)) {
            port::virtual_call<void>(&static_cast<Effect*>(effect)->link, 2, 0u);
        } else {
            if (void* const part = zge::dynamic_cast_to(child, old::kLinkType, old::kPartType)) port::virtual_call<void>(part, 0, 1u);
            link->holder = {};                             // of a part also after it was released
        }
        child = next;
    }
}

Container* Container::construct(Container* c, addr object, addr callback, addr context) {
    c->callback = callback;
    flags_of(c) = 0;
    c->first_child = {};
    c->always_1 = 1;
    c->table = old::kContainerTable;
    c->context = context;
    c->object = object;
    if (object) guest::ptr<zge::SceneObject>(object)->flags |= zge::SceneObject::HasShadow; // it has containers
    zge::push_front(&containers(), &c->link);
    return c;
}
void Container::let_go_of_object(Container* c) {
    if (flags_of(c) & kOwnMatrix) return;
    auto* const m = static_cast<zge::Matrix*>(old::container_matrices->take());
    port::virtual_call<void>(c, 2, m, 0u);
    flags_of(c) |= kOwnMatrix;
    c->object = guest::to_guest(m);
}
void Container::get_matrix(Container* c, zge::Matrix* to, uint32_t) {
    copy(to, flags_of(c) & kOwnMatrix ? c->object : guest::to_guest(zge::world_matrix(guest::ptr<zge::SceneObject>(c->object))));
}
void Container::get_matrix_of_bone(Container* c, zge::Matrix* to, uint32_t) {
    if (flags_of(c) & kOwnMatrix) return copy(to, c->object);
    const auto* const model = static_cast<const zge::ModelInstance*>(guest::ptr<zge::SceneObject>(c->object)->target.get());
    zge::bone_matrix(model, guest::ptr<zge::ModelPart>(c->bone_part), to, 0);
}
namespace {
void copy_place(zge::Vector* to, const zge::Matrix& m) { std::memcpy(to, &m.row[3], 12); }
}
void Container::get_place(Container* c, zge::Vector* to, uint32_t) {
    copy_place(to, flags_of(c) & kOwnMatrix ? *guest::ptr<const zge::Matrix>(c->object) : *zge::world_matrix(guest::ptr<zge::SceneObject>(c->object)));
}
void Container::get_place_of_bone(Container* c, zge::Vector* to, uint32_t) {
    if (flags_of(c) & kOwnMatrix) return copy_place(to, *guest::ptr<const zge::Matrix>(c->object));
    const auto* const model = static_cast<const zge::ModelInstance*>(guest::ptr<zge::SceneObject>(c->object)->target.get());
    const port::Temporary<zge::Matrix> of_bone;
    zge::bone_matrix(model, guest::ptr<zge::ModelPart>(c->bone_part), &*of_bone, 0);
    copy_place(to, *of_bone);
}
Container* Container::create_for_child(Container* c, uint32_t name, addr callback, addr context) {
    if (!c->object) return nullptr;
    auto* const object = guest::ptr<zge::SceneObject>(c->object);
    ref<addr>(old::kFoundChild) = 0;
    zge::visit_children(object, {old::kFindChild}, guest::ptr(name));
    if (const addr found = ref<addr>(old::kFoundChild)) {
        auto* const made = static_cast<Container*>(old::point_containers->take());
        construct(made, found, callback, context);
        made->holder = c->object;
        made->table = old::kPointContainerTable;
        return made;
    }
    zge::ModelPart* const part = zge::find_part(static_cast<const zge::ModelInstance*>(object->target.get()), name);
    if (!part) return nullptr;
    auto* const made = static_cast<Container*>(old::bone_containers->take());
    construct(made, c->object, callback, context);
    made->holder = c->object;
    made->bone_part = guest::to_guest(part);
    made->table = old::kBoneContainerTable;
    return made;
}
void Container::destruct(Container* c) {
    c->table = old::kContainerTable;
    if (flags_of(c) & kOwnMatrix && c->object) {
        give_back(old::container_matrices, guest::ptr(c->object));
        c->object = 0;
    }
    zge::remove(&containers(), &c->link);
    destruct_place_giver(c);
}
Container* Container::release_at_point(Container* c, uint32_t how) {
    c->table = old::kPointContainerTable;
    destruct(c);
    if (how & 1) give_back(old::point_containers, c);
    return c;
}
Container* Container::release_at_bone(Container* c, uint32_t how) {
    c->table = old::kBoneContainerTable;
    destruct(c);
    if (how & 1) give_back(old::bone_containers, c);
    return c;
}
uint32_t forget_containers_of(zge::SceneObject* object) {
    uint32_t found = 0;
    for (zge::Link* l = containers().first.get(); l;) {
        zge::Link* const next = l->next.get();
        auto* const c = guest::ptr<Container>(guest::to_guest(l) - offsetof(Container, link));
        if (port::virtual_call<addr>(c, 11) == guest::to_guest(object)) {
            if (c->callback) port::Original<void(Container*, addr)>::call(c->callback, port::Convention::Cdecl, c, c->context);
            port::virtual_call<void>(c, 12);
            found = 1;
        }
        l = next;
    }
    object->flags &= ~uint32_t(zge::SceneObject::HasShadow);
    return found;
}

// ---- the heap of effects
void* allocate_part_memory(uint32_t bytes, uint32_t, addr) { return effect_heap().allocate(16, bytes); }
void release_part_memory(void* p) { effect_heap().release(p); }
void* allocate_definition_memory(uint32_t bytes, uint32_t, addr) { return main_heap().allocate(16, bytes); }
void release_definition_memory(void* p) { main_heap().release(p); }
void set_heap_size(uint32_t bytes) { ref<uint32_t>(old::kHeapBytes) = bytes; }
void start_heap() {
    if (ref<addr>(old::kHeapMemory)) return;
    zge::start_engine_heap();
    const uint32_t bytes = ref<uint32_t>(old::kHeapBytes);
    const addr memory = bytes ? guest::to_guest(main_heap().allocate(16, bytes)) : 0;
    ref<addr>(old::kHeapMemory) = memory;
    effect_heap().create(memory, memory + bytes, guest::ptr<const char>(old::kHeapName));
}
void end_heap() {
    if (!ref<addr>(old::kHeapMemory)) return;
    zge::Heap& heap = effect_heap();
    heap.memory = 0;
    heap.memory_end = 0;
    heap.size = 0;
    zge::start_free(&heap.space, &heap, 0, 0);
    heap.self = zge::ptr_to(&heap);
    heap.first = zge::ptr_to(&heap.end);
    heap.blocks = 0;
    zge::start_engine_heap();
    main_heap().release(guest::ptr(ref<addr>(old::kHeapMemory)));
    ref<addr>(old::kHeapMemory) = 0;
    ref<uint32_t>(old::kHeapBytes) = kUsualHeapBytes;
}
} // namespace xmn::effects
