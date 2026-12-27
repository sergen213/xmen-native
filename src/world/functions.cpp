#include "world/functions.h"
#include "zge/memory.h"
#include "zge/text.h"

namespace xmn::world {
namespace old = original;
void Function::create_memory() {
    if (!old::function_memory()) old::function_memory() = to_ptr(zge::create_pool(sizeof(Function), 0x10, 0, 0, 0));
}
void Function::destroy_memory() {
    Ptr<zge::Pool>& memory = old::function_memory();
    if (!memory) return;
    old::release_all(memory.get());
    zge::destroy(memory.get());
    memory = {};
}
Function* Function::create(const char* name) {
    auto* const f = static_cast<Function*>(zge::take(old::function_memory().get()));
    if (!f) return nullptr;
    old::construct_entity_base(f);
    f->table = old::kFunctionTable;
    f->text = f->code = 0;
    f->message = zge::name_hash(0, "NONE");
    f->set_name(name);
    return f;
}
Function* Function::destroy(Function* f, uint32_t with_memory) {
    f->table = old::kFunctionTable;
    if (f->text) old::release_memory(guest::ptr(f->text));
    f->table = old::kGameEntityTable;
    old::destruct_entity(f);
    if (with_memory & 1) zge::give_back(old::function_memory().get(), f);
    return f;
}
int Function::receive(Function* f, uint32_t name, void* data) {
    if (name != zge::name_hash(0, "execute") && (f->message == zge::name_hash(0, "NONE") || name != f->message)) return 0;
    old::plain<void(addr, void*)>(f->code)(f->text, data);
    return 1;
}
Globals* Globals::create(const char* name, const zge::EntitySource* source) {
    auto* const g = guest::ptr<Globals>(old::allocate(sizeof(Globals)));
    old::construct_entity(g, name, source);
    g->table = old::kGlobalsTable;
    old::created_globals() = to_ptr(g);
    return g;
}
void Globals::destroy(Globals* g) {
    if (g) port::virtual_call<void>(g, 7, 1);
    old::created_globals() = {};
}
void Globals::read() {
    // Nobody looks at the text that this reads.
    struct Text { char letters[0x40]; };
    if (const addr object = old::find_level_object(zge::name_hash(0, "Globals"), 0, 0)) {
        Local<Text> text;
        *text = {};
        old::text_property(guest::ref<addr>(object + 0x38), 6, 0x3c, text->letters);
    }
}
} // namespace xmn::world
