// The Lua state of the pictures, the behavior that runs a script for an event, and its factory.
#include "lua/api.h"
#include "lua/errors.h"
#include "lua/lua.h"
#include "sidecar/original_script.h"
#include "sidecar/package.h"
#include "sidecar/script.h"

namespace xmn::sidecar {
namespace api = lua::api;
namespace {
addr& manager_place() { return guest::ref<addr>(original::kScriptManager); }
constexpr uint32_t kManagerLine = 0x682, kBehaviorLine = 0x5d4, kReleaseBehaviorLine = 0x667, kFactoryLine = 0x68e;

// A table with the object as "__private__" and its functions, left on the stack.
void push_object(lua::State* l, const void* object, std::span<const original::ScriptMethod> methods) {
    api::new_table(l);
    api::push_string(l, "__private__");
    api::push_light_userdata(l, object ? guest::to_guest(object) : 0);
    api::raw_set(l, -3);
    for (const original::ScriptMethod& m : methods) {
        api::push_string(l, m.name);
        api::push_closure(l, m.function, 0);
        api::raw_set(l, -3);
    }
}
}
void push_element(lua::State* l, Element* e) { push_object(l, e, original::kElementMethods); }
void push_registry(lua::State* l, PropertyTree* tree) { push_object(l, tree, original::kRegistryMethods); }
void push_runtime(lua::State* l, void* runtime) { push_object(l, runtime, original::kRuntimeMethods); }
void push_properties(lua::State* l, const uint32_t* script) { push_object(l, script, original::kPropertyMethods); }

void* private_of(lua::State* l, int32_t argument) {
    api::push_string(l, "__private__");
    api::raw_get(l, argument);
    void* const object = api::to_userdata(l, -1);
    api::set_top(l, -2);
    return object;
}

int32_t script_error(lua::State* l, const char* format, std::initializer_list<uint32_t> values) {
    api::where(l, 1);
    api::push_formatted_list(l, format, values.begin());
    api::concat_top(l, 2);
    api::error(l);
    return 0;
}
int32_t argument_error(lua::State* l, int32_t argument, addr text) { return int32_t(lua::guarded_call(original::kArgumentError, {guest::to_guest(l), uint32_t(argument), text})); }
int32_t type_error(lua::State* l, int32_t argument, addr type_name) { return int32_t(lua::guarded_call(original::kTypeError, {guest::to_guest(l), uint32_t(argument), type_name})); }

void* profiler() { return original::kProfiler(); }

// ---- the state ----------------------------------------------------------------------------------------------------------------------
ScriptManager* ScriptManager::construct() {
    wide_texts = {};
    texts = {};
    lua::State* const l = lua::new_state();
    state = guest::to_guest(l);
    api::open_string(l);
    api::open_math(l);
    api::open_table(l);
    api::push_string(l, "Sidecar");
    push_runtime(lua_state(), original::kRuntime());
    api::set_table(lua_state(), api::kGlobals);
    return this;
}
void ScriptManager::destruct() {
    api::set_collect_threshold(lua_state(), 0);
    api::set_collect_threshold(lua_state(), 0);
    lua::close_state(lua_state());
    texts.clear();
    wide_texts.clear();
}
ScriptManager* create_script_manager() {
    auto* made = static_cast<ScriptManager*>(take(sizeof(ScriptManager), {original::kScriptFile, kManagerLine}));
    if (made) made->construct();
    register_singleton(made, original::kDestroyScriptManager);
    return made;
}
void destroy_script_manager(ScriptManager* m) {
    manager_place() = 0;
    m->destruct();
    release(m, {original::kScriptFile, kManagerLine});
}
ScriptManager* script_manager() {
    if (!manager_place()) manager_place() = guest::to_guest(create_script_manager());
    return guest::ptr<ScriptManager>(manager_place());
}

// ---- the behavior -------------------------------------------------------------------------------------------------------------------
ScriptBehavior* ScriptBehavior::construct(const uint32_t* package_data, uint32_t) {
    table = original::kScriptBehaviorTable;
    script = zge::ptr_to(reinterpret_cast<const uint32_t*>(reinterpret_cast<const uint8_t*>(package_data) + package_data[1] + 0xc));
    lua::State* const l = script_manager()->lua_state();
    api::new_table(l);
    environment = api::make_reference(l, api::kRegistry);
    return this;
}
void ScriptBehavior::destruct() {
    table = original::kScriptBehaviorTable;
    api::drop_reference(script_manager()->lua_state(), api::kRegistry, environment);
    table = original::kAbstractTable;
}
void ScriptBehavior::release() {
    destruct();
    original::kMemoryService();                              // made if there is none
    sidecar::release(this, {original::kScriptFile, kReleaseBehaviorLine});
}

bool ScriptBehavior::hear(Element* element, ElementEvent* event) {
    UserInterface* const ui = element->owner();
    // The resource of the script: a table of its parts, each for one event, with the text of a chunk of Lua.
    void* const resource = guest::ptr(port::virtual_call<addr>(ui, UserInterface::ResourceOf, script.get()[0]));
    enum ResourceFunction : uint32_t { ReleaseResource = 1, DataOfResource = 6 };
    const auto* const data = guest::ptr<const uint8_t>(port::virtual_call<addr>(resource, DataOfResource));
    const auto word = [](const uint8_t* at) { return *reinterpret_cast<const uint32_t*>(at); };
    const auto parts = [&] { return data + word(data) + 4; };
    const uint32_t count = word(parts());
    uint32_t i = 0;
    const auto part = [&](uint32_t n) { return parts() + word(parts() + 4 + 4 * n) + 4; };
    for (; i < count; ++i) if (word(part(i) + word(part(i)) + 0xc) == event->code) break;
    if (i == count) {
        port::virtual_call<void>(resource, ReleaseResource);
        return false;
    }
    original::Timer timer;
    timer.start(original::kOnMessageName);
    lua::State* const l = script_manager()->lua_state();
    const int32_t top = api::get_top(l);
    const auto log_error = [&] {                             // what Lua said
        const char* const said = api::to_string(l, -1);
        const uint32_t code = event->code, id = element->id_number();
        original::log_message(original::LogFunction(0), guest::ptr<const char>(original::kEventLogFormat), id, code, said);
    };
    const uint8_t* const mine = part(i);
    bool ends_the_event = false;
    if (api::load_buffer(l, reinterpret_cast<const char*>(mine + word(mine + 8) + 0xc), word(mine + word(mine + 4) + 0xc), guest::ptr<const char>(original::kScriptChunkName))) {
        log_error();                                         // sic: the message stays on the stack
    } else {
        // The chunk runs with the behavior's own table as its environment, which is told what it works with.
        api::get_environment(l, -1);
        api::push_string(l, "_this");
        api::raw_get_at(l, api::kRegistry, environment);
        api::raw_set(l, -3);
        api::push_string(l, "_properties");
        push_properties(l, script.get());
        api::raw_set(l, -3);
        api::push_string(l, "_element");
        push_element(l, element);
        api::raw_set(l, -3);
        api::push_string(l, "_message");
        api::new_table(l);
        api::push_string(l, "__private__");
        api::push_light_userdata(l, guest::to_guest(event));
        api::raw_set(l, -3);
        api::raw_set(l, -3);
        api::set_top(l, -2);
        if (api::protected_call(l, 0, 1, 0)) {
            log_error();
            api::set_top(l, -2);
        } else {
            ends_the_event = true;
            if (api::type_of(l, -1) == lua::kBoolean) {
                ends_the_event = api::to_boolean(l, -1) != 0;
                api::set_top(l, -2);
            }
            if (api::get_top(l) - top > 0) api::set_top(l, top - api::get_top(l) - 1);
        }
    }
    port::virtual_call<void>(resource, ReleaseResource);
    timer.stop();
    return ends_the_event;
}

// ---- the factory --------------------------------------------------------------------------------------------------------------------
void ScriptFactory::remove_user() {
    if (--users == 0) sidecar::release(this, {original::kScriptFile, kBehaviorLine});
}
ScriptBehavior* ScriptFactory::create(const uint32_t* package_data, uint32_t unused) {
    auto* const made = static_cast<ScriptBehavior*>(take(sizeof(ScriptBehavior), {original::kScriptFile, kBehaviorLine}));
    return made ? made->construct(package_data, unused) : nullptr;
}
int32_t start_scripts(void* allocator) {
    if (!allocator) allocator = port::virtual_call<void*>(original::kMemoryService(), 0);
    guest::ref<addr>(original::kScriptMemory) = guest::to_guest(allocator);
    const port::Temporary<Guid> guid;
    guid->read(guest::ptr<const char>(original::kScriptFactoryGuid));
    auto* const factory = static_cast<ScriptFactory*>(
        port::virtual_call<void*>(port::virtual_call<void*>(original::kMemoryService(), 0), MemoryManager::Take, uint32_t(sizeof(ScriptFactory)), 0u,
                                  guest::ptr<const char>(original::kScriptFile), kFactoryLine));
    *factory = {original::kScriptFactoryTable, 0};           // as the program, which cannot go on without
    enum FactoryFunction : uint32_t { AddUser = 0, RemoveUser = 1 };
    constexpr uint32_t kRegisterFactory = 5;
    port::virtual_call<void>(factory, AddUser);
    port::virtual_call<void>(original::kRuntime(), kRegisterFactory, &*guid, factory);
    port::virtual_call<void>(factory, RemoveUser);
    return 1;
}
} // namespace xmn::sidecar
