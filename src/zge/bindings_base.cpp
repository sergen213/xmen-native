// Memory, containers, texts, random numbers.
#include "port/device_calls.h"
#include "zge/bind.h"
#include "zge/bindings.h"
#include "zge/containers.h"
#include "zge/entity.h"
#include "zge/math.h"
#include "zge/memory.h"
#include "zge/priority_queue.h"
#include "zge/program_exit.h"
#include "zge/original.h"
#include "zge/random.h"
#include "zge/string.h"

namespace xmn::zge {
namespace {
const Vector* model_place(const ModelInstance* m) { return &m->place; }
using port::At;
using port::function;
using port::function_std;
using port::method;
using port::registers;
using port::registers_std;

// Destructors of classes that hold nothing: they write their table and free the memory if asked to (release & 1).
template <addr Table> addr* delete_with_table(addr* object, uint32_t release) {
    *object = Table;
    if (release & 1) operator_delete(object);
    return object;
}
String* delete_string(String* s, uint32_t release) {
    s->destroy();
    if (release & 1) operator_delete(s);
    return s;
}
constexpr addr kHavokBaseTable = 0x7aeaf8, kBodyLinkBaseTable = 0x7fa1a0;

// Virtual functions of many classes that the linker has joined, because their code is the same.
uint32_t zero_for_one(void*, uint32_t) { return 0; }
uint32_t zero_for_two(void*, uint32_t, uint32_t) { return 0; }
uint32_t sixth_word(const void* object) { return guest::ref<uint32_t>(guest::to_guest(object) + 0x14); }
constexpr port::Binding kAnswers[] = {
    method<&zero_for_two>(0x4421e0, "zge::always_0_for_two"),
    method<&zero_for_one>(0x4421f0, "zge::always_0_for_one"),
    method<&sixth_word>(0x4a8990, "zge::sixth_word"),
};
constexpr port::Binding kContainers[] = {
    function<pick<void(List*)>(&clear)>(0x403900, "zge::List.clear"),
    function<&push_front>(0x403910, "zge::List.push_front"),
    function<pick<void(List*, Link*)>(&push_back)>(0x403940, "zge::List.push_back"),
    registers<&insert_after, At::None, At::Edx, At::Eax, At::Ecx>(0x403970, "zge::List.insert_after"),
    function<pick<void(List*, Link*)>(&remove)>(0x4039d0, "zge::List.remove"),
    function<pick<void(Ring*, addr, addr)>(&create)>(0x404ef0, "zge::Ring.create"),
    function<pick<void(Ring*)>(&clear)>(0x404f20, "zge::Ring.clear"),
    function<pick<int(Ring*, void*)>(&append)>(0x404f60, "zge::Ring.append"),
    function<&create_array_in>(0x403a10, "zge::create_array_in"),
    function<&create_array>(0x403b40, "zge::create_array"),
    function<&create_array_of_blocks>(0x403c20, "zge::create_array_of_blocks"),
    registers<&create_pooled_array, At::Eax, At::Eax>(0x403d10, "zge::create_pooled_array"),
    function<pick<void(PointerArray*)>(&destroy)>(0x403db0, "zge::PointerArray.destroy"),
    function<pick<void(PointerArray*, Callback<int(void*, void*)>, void*)>(&clear)>(0x403e10, "zge::PointerArray.clear"),
    function<&last>(0x403e50, "zge::PointerArray.last"),
    function<&at>(0x403e80, "zge::PointerArray.at"),
    function<pick<void(const PointerArray*, Callback<int(void*, void*)>, void*)>(&for_each)>(0x403ea0, "zge::PointerArray.for_each"),
    function<pick<void(PointerArray*, void*)>(&append)>(0x403ee0, "zge::PointerArray.append"),
    function<&allocate_ring_link>(0x404ec0, "zge::allocate_ring_link"),
    port::bind_library<&at_exit>("xmen", 0x7759e6, "zge::at_exit"),        // in the place of msvcr71's
    port::bind_library<&exit_program>("xmen", 0x775ae6, "zge::exit_program"),
    function<&allocate_cleared>(0x405be0, "zge::allocate_cleared"),
    function<pick<void*(PointerArray*, void*)>(&remove)>(0x404010, "zge::PointerArray.remove"),
    function<&remove_at>(0x404050, "zge::PointerArray.remove_at"),
    function<&remove_current>(0x4040a0, "zge::PointerArray.remove_current"),
    registers<&find_sorted, At::Eax, At::Edi, At::Ecx>(0x404120, "zge::PointerArray.find_sorted"),
    registers<&remove_in_order, At::None, At::Eax, At::Edi>(0x4041b0, "zge::PointerArray.remove_in_order"),
    registers<&insert_sorted, At::None, At::Ebx>(0x404210, "zge::PointerArray.insert_sorted"),
    function<pick<void(Tree*, addr, uint32_t)>(&create)>(0x4043b0, "zge::Tree.create"),
    function<&key_less>(0x4043d0, "zge::key_less"),
    function<pick<TreeNode*(const Tree*, const uint32_t*)>(&find)>(0x4043f0, "zge::Tree.find"),
    registers<&lower_bound, At::Eax, At::Eax>(0x404490, "zge::Tree.lower_bound"),
    function<pick<int(Tree*, TreeNode*)>(&insert)>(0x4044f0, "zge::Tree.insert"),
    registers<&rotate_left, At::None, At::Ecx>(0x4046f0, "zge::Tree.rotate_left"),
    registers<&rotate_right, At::None, At::Ecx>(0x404740, "zge::Tree.rotate_right"),
    registers<&erase, At::Eax, At::Edi, At::Edx>(0x404790, "zge::Tree.erase"),
    function<&extract>(0x4049d0, "zge::Tree.extract"),
    registers<pick<TreeNode*(TreeNode*)>(&following), At::Eax, At::Ecx>(0x404a00, "zge::Tree.following"),
    function<pick<void(Tree*, Visit, void*)>(&clear)>(0x404a50, "zge::Tree.clear"),
    function<&visit_leaves_first>(0x404a90, "zge::Tree.visit_leaves_first"),
    function<pick<void(const Tree*, Visit, void*)>(&for_each)>(0x404af0, "zge::Tree.for_each"),
    function<&for_each_between>(0x404ba0, "zge::Tree.for_each_between"),
    function<pick<int(HashTable*, uint32_t)>(&create)>(0x404c70, "zge::HashTable.create"),
    function<pick<void(HashTable*)>(&destroy)>(0x404d00, "zge::HashTable.destroy"),
    function<pick<void(HashEntry*)>(&create)>(0x404d40, "zge::HashEntry.create"),
    function<pick<void(HashTable*, HashEntry*)>(&insert)>(0x404d60, "zge::HashTable.insert"),
    function<pick<void(HashTable*, HashEntry*)>(&remove)>(0x404da0, "zge::HashTable.remove"),
    function<pick<HashEntry*(const HashTable*, uint32_t)>(&find)>(0x404e00, "zge::HashTable.find"),
    function<&find_next>(0x404e30, "zge::HashTable.find_next"),
    function<&first>(0x404e50, "zge::HashTable.first"),
    function<pick<HashEntry*(const HashTable*, const HashEntry*)>(&following)>(0x404e80, "zge::HashTable.following"),
};

// The original passes line and file of the caller to every allocation and does not use them.
void heap_create(Heap* h, addr from, addr to, const char* name, uint32_t, uint32_t) { h->create(from, to, name); }
void* heap_allocate(Heap* h, uint32_t alignment, uint32_t bytes, uint32_t, uint32_t, uint32_t, uint32_t) { return h->allocate(alignment, bytes); }
void* heap_allocate_16(Heap* h, uint32_t bytes, uint32_t, uint32_t, uint32_t, uint32_t) { return h->allocate(16, bytes); }
void* heap_resize(Heap* h, void* p, uint32_t bytes, uint32_t, uint32_t, uint32_t, uint32_t) { return h->resize(p, bytes); }
void* heap_allocate_zeroed(Heap* h, uint32_t count, uint32_t bytes, uint32_t) { return allocate_zeroed(h, count, bytes); }
void* allocate(uint32_t bytes) { Heap& h = engine_heap(); return bytes ? h.allocate(16, bytes) : nullptr; }
void* allocate_aligned(uint32_t alignment, uint32_t bytes) { Heap& h = engine_heap(); return bytes ? h.allocate(alignment, bytes) : nullptr; }
void* allocate_high_aligned(uint32_t alignment, uint32_t bytes) { Heap& h = engine_heap(); return bytes ? h.allocate_high(alignment, bytes) : nullptr; }
void* allocate_high(uint32_t bytes) { return allocate_high_aligned(16, bytes); }
void* resize(void* p, uint32_t bytes) { return engine_heap().resize(p, bytes); }
void release(void* p) { engine_heap().release(p); }
// The hook that Havok takes its memory with; the engine's `release` is the other one.
void* allocate_for_physics(uint32_t bytes, uint32_t alignment) { Heap& h = engine_heap(); return bytes ? h.allocate(alignment, bytes) : nullptr; }
// What counts its users at +24 is destroyed by the last one.
void release_counted(void* object) { if (--guest::ref<int32_t>(guest::to_guest(object) + 0x24) == 0) port::virtual_call<void>(object, 0, 1u); }
void release_pool(ClassPool* p) { p->release(); }
void set_pool_kind(ClassPool* p, uint32_t kind) { p->kind = uint16_t(kind); }

constexpr port::Binding kMemory[] = {
    method<&heap_create>(0x40bd20, "zge::Heap.create"),
    method<plain<&Heap::reset>>(0x40bd90, "zge::Heap.reset"),
    method<&heap_allocate_16>(0x40bdd0, "zge::Heap.allocate_16"),
    registers_std<&heap_allocate_zeroed, At::Eax>(0x40be00, "zge::Heap.allocate_zeroed"),
    method<&heap_allocate>(0x40be60, "zge::Heap.allocate"),
    method<plain<&Heap::release>>(0x40bf30, "zge::Heap.release"),
    registers_std<&heap_resize, At::Eax, At::Ebx, At::Stack, At::Eax>(0x40bf90, "zge::Heap.resize"),
    registers_std<plain<&Heap::allocate_high>, At::Eax, At::Esi, At::Edx>(0x40c080, "zge::Heap.allocate_high"),
    registers<&start_free, At::None, At::Eax, At::Ecx, At::Edx, At::Esi>(0x40c170, "zge::FreeSpace.start"),
    registers_std<&cut_front, At::Eax, At::Stack, At::Esi, At::Eax>(0x40c1e0, "zge::FreeSpace.cut_front"),
    registers_std<&cut_back, At::Eax, At::Stack, At::Eax, At::Ecx>(0x40c2a0, "zge::FreeSpace.cut_back"),
    registers_std<&put_behind, At::None, At::Stack, At::Stack, At::Eax, At::Ecx>(0x40c350, "zge::FreeSpace.put_behind"),
    registers<&put_free, At::None, At::Edx, At::Eax, At::Ecx>(0x40c480, "zge::FreeSpace.put_free"),
    function<&start_engine_heap>(0x405b50, "zge::start_engine_heap"),
    function<&allocate>(0x405ba0, "zge::allocate"),
    function<&allocate>(0x4096e0, "zge::allocate_block"),
    function<&allocate>(0x407190, "zge::allocate_texts"),
    function<&allocate>(0x462410, "zge::allocate_chunk"),
    function<&allocate_aligned>(0x405c20, "zge::allocate_aligned"),
    function<&resize>(0x405c60, "zge::resize"),
    function<&release>(0x405ca0, "zge::release"),
    function<&allocate_high_aligned>(0x405cc0, "zge::allocate_high_aligned"),
    function<&allocate_high>(0x462450, "zge::allocate_chunk_high"),
    function<&allocate_for_physics>(0x41d230, "zge::allocate_for_physics"),
    method<&release_counted>(0x4795e0, "zge::release_counted"),
    function<&operator_new>(0x405120, "zge::operator_new"),
    function<&operator_new>(0x405180, "zge::operator_new_array"),
    function<&operator_delete>(0x4051e0, "zge::operator_delete"),
    method<pick<void(PointerVector*, const AnyPtr*)>(&push_back)>(0x4052d0, "zge::PointerVector.push_back"),
    method<&insert_words>(0x4055a0, "zge::PointerVector.insert"),
    registers_std<&copy_words_from, At::Eax, At::Edx, At::Ecx, At::Stack, At::Stack>(0x405a50, "zge::copy_words_from"),
    registers<&fill_words, At::Eax, At::Edx, At::Stack, At::Stack>(0x405a70, "zge::fill_words"),
    registers<&copy_words, At::Eax, At::Edx, At::Stack, At::Stack>(0x405ae0, "zge::copy_words"),
    function_std<&construct_array>(0x41ed40, "zge::construct_array"),
    function<+[] { return guest::ref<ClassPool>(original::kWatchPool).take(); }>(0x409ab0, "zge::take_watch"),
    function<&start_array_pool>(0x403880, "zge::start_array_pool"),
    function<&end_array_pool>(0x4038c0, "zge::end_array_pool"),
    function<&start_pools>(0x462380, "zge::start_pools"),
    function<&end_pools>(0x4623d0, "zge::end_pools"),
    registers<&grow, At::None, At::Esi>(0x4624c0, "zge::Pool.grow"),
    function<&create_pool>(0x462560, "zge::create_pool"),
    registers<&create_pool_high, At::Eax, At::Stack, At::Stack, At::Eax>(0x4626a0, "zge::create_pool_high"),
    function<pick<int(Pool*)>(&destroy)>(0x4627e0, "zge::Pool.destroy"),
    function<&take>(0x462910, "zge::Pool.take"),
    function<&give_back>(0x462990, "zge::Pool.give_back"),
    registers<&give_back_all, At::None, At::Ecx>(0x4629f0, "zge::Pool.give_back_all"),
    registers<&drop_empty_chunks, At::None, At::Edi>(0x462a50, "zge::Pool.drop_empty_chunks"),
    function<&drop_empty_pool_chunks>(0x462b40, "zge::drop_empty_pool_chunks"),
    method<&drop_empty_pool_set>(0x463be0, "zge::drop_empty_pool_set"),
    function<&model_place>(0x45b0d0, "zge::model_place"),
    function<&resize_block>(0x462480, "zge::resize_block"),
    method<&set_pool_kind>(0x409720, "zge::ClassPool.set_kind"),
    method<plain<&ClassPool::leave_list>>(0x409730, "zge::ClassPool.leave_list"),
    method<plain<&ClassPool::create>>(0x409760, "zge::ClassPool.create"),
    method<plain<&ClassPool::grow>>(0x409850, "zge::ClassPool.grow"),
    function_std<&release_pool>(0x4098d0, "zge::ClassPool.release"),
    function<&release_class_pools>(0x409960, "zge::release_class_pools"),
    function<&copy_bytes>(0x409990, "zge::copy_bytes"),
    function<&fill_bytes>(0x4099c0, "zge::fill_bytes"),
};

constexpr port::Binding kStrings[] = {
    method<plain<pick<String*(const char*)>(&String::create)>>(0x430160, "zge::String.create"),
    method<plain<pick<String*(const String&)>(&String::create)>>(0x4301d0, "zge::String.copy"),
    method<plain<&String::destroy>>(0x407750, "zge::String.destroy"),
    method<&delete_string>(0x407770, "zge::String.delete"),
    method<&delete_with_table<kHavokBaseTable>>(0x41d8d0, "zge::delete_havok_base"),
    method<&delete_with_table<kBodyLinkBaseTable>>(0x41e3f0, "zge::delete_body_link_base"),
    method<plain<&String::assign>>(0x430230, "zge::String.assign"),
    registers<plain<&String::append>, At::Eax, At::Ebx, At::Eax>(0x4302b0, "zge::String.append"),
    registers_std<plain<&String::find>, At::Eax, At::Stack, At::Eax>(0x430340, "zge::String.find"),
    registers_std<plain<&part>, At::Eax, At::Stack, At::Edi, At::Eax, At::Ecx>(0x4303a0, "zge::part"),
    registers<plain<&lower_case>, At::Eax, At::Edi, At::Eax>(0x430410, "zge::lower_case"),
    registers_std<plain<&trimmed>, At::Eax, At::Stack, At::Ecx>(0x430510, "zge::trimmed"),
    function<&set_random_state>(0x4340c0, "zge::set_random_state"),
    function<&random_state>(0x4340d0, "zge::random_state"),
};

// The originals of the allocators inside a comparison.
void watch_allocation(const guest::Call& c, bool after) { if (after && c.r.eax) tell_taken(guest::ptr<UsedBlock>(c.r.eax) - 1); }
void watch_release(const guest::Call& c, bool after) {
    const Heap& heap = guest::ref<Heap>(c.r.ecx);
    const guest::addr p = c.args[0];
    if (!after && p >= heap.memory && p < heap.memory_end) tell_released(guest::ptr<UsedBlock>(p) - 1);
}
void watch_take(const guest::Call& c, bool after) { if (after) port::block_taken(c.r.eax, guest::ref<Pool>(c.args[0]).bytes); }
void watch_give_back(const guest::Call& c, bool after) { if (after) port::block_released(c.args[1], guest::ref<Pool>(c.args[0]).bytes); }
constexpr port::Binding kNumbers[] = {
    registers<&whole_towards_zero, At::Eax, At::St0>(0x40f830, "zge::whole_towards_zero"),
    function_std<&float_absolute>(0x40f840, "zge::float_absolute"),
    function_std<&float_sine>(0x40f850, "zge::float_sine"),
    function_std<&float_cosine>(0x40f860, "zge::float_cosine"),
};
int queue_add(uint32_t key, addr item, PriorityQueue* q) { return q->add(key, item); }
int queue_remove(addr item, PriorityQueue* q) { return q->remove(item); }
constexpr port::Binding kQueues[] = {
    function<plain<&PriorityQueue::create>>(0x466500, "zge::PriorityQueue.create"),
    function<&queue_add>(0x466580, "zge::PriorityQueue.add"),
    function<plain<&PriorityQueue::take>>(0x466640, "zge::PriorityQueue.take"),
    function<plain<&PriorityQueue::first>>(0x466740, "zge::PriorityQueue.first"),
    function<plain<&PriorityQueue::is_empty>>(0x4667a0, "zge::PriorityQueue.is_empty"),
    function<plain<&PriorityQueue::destroy>>(0x4667b0, "zge::PriorityQueue.destroy"),
    function<&queue_remove>(0x4667e0, "zge::PriorityQueue.remove"),
};
} // namespace
std::vector<std::span<const port::Binding>> base_bindings() {
    port::compare_device_calls(original::kDevice);
    port::watch(0x40be60, &watch_allocation);
    port::watch(0x40c080, &watch_allocation);
    port::watch(0x40bf30, &watch_release);
    port::watch(0x462910, &watch_take);
    port::watch(0x462990, &watch_give_back);
    return {kContainers, kMemory, kStrings, kNumbers, kAnswers, kQueues};
}
} // namespace xmn::zge
