// What scripts do with elements. The first argument is the element's table.
#include "lua/api.h"
#include "sidecar/original_script.h"
#include "sidecar/script.h"
#include "zge/math.h"
#include <cstring>

namespace xmn::sidecar {
namespace api = lua::api;
namespace {
bool takes(lua::State* l, int32_t arguments) { return api::get_top(l) == arguments; }
Element* element_argument(lua::State* l) {
    auto* const e = static_cast<Element*>(private_of(l, 1));
    if (!e) argument_error(l, 1, original::kInvalidElement);
    return e;
}
void need_number(lua::State* l, int32_t argument) {
    if (!api::is_number(l, argument)) type_error(l, argument, original::kNumberName);
}
int32_t integer(lua::State* l, int32_t argument) { return int32_t(zge::whole_towards_zero(zge::x87(api::to_number(l, argument)))); }
int32_t count_result(lua::State* l, uint32_t n) {
    api::push_number(l, float(n));
    return 1;
}
int32_t element_result(lua::State* l, Element* e) {
    push_element(l, e);
    return 1;
}
// The timers of the element's interface.
void* timers_of(Element* e) { return guest::ptr(port::virtual_call<addr>(e->owner(), UserInterface::Timers)); }
enum TimerFunction : uint32_t { SetTimer = 1, RemoveTimer = 2 };
// The value of a behavior's block that GetProperty and SetProperty name by its number and place.
uint8_t* behavior_data(lua::State* l, Element* e, const char* error) {
    const int32_t behavior = integer(l, 2);
    uint8_t* const data = e->data_of(uint32_t(behavior));
    if (!data) {
        const uint32_t id = e->id_number();
        script_error(l, error, {uint32_t(integer(l, 2)), id});
    }
    return data;
}
}

int32_t equals(lua::State* l) {                             // (element, element)
    if (!takes(l, 2)) return script_error(l, "wrong number of arguments to Equals");
    Element* const e = element_argument(l);
    auto* const other = static_cast<Element*>(private_of(l, 2));
    if (!other) return argument_error(l, 2, original::kInvalidElement);
    api::push_boolean(l, e == other);
    return 1;
}
int32_t get_id(lua::State* l) {
    if (!takes(l, 1)) return script_error(l, "wrong number of arguments to GetID");
    return count_result(l, port::virtual_call<uint32_t>(element_argument(l), Element::Id));
}
int32_t get_index(lua::State* l) {
    if (!takes(l, 1)) return script_error(l, "wrong number of arguments to GetIndex");
    return count_result(l, element_argument(l)->index_in_parent());
}
int32_t send(lua::State* l) {
    if (!takes(l, 2)) return script_error(l, "wrong number of arguments to Send");
    Element* const e = element_argument(l);
    auto* const message = static_cast<ElementEvent*>(private_of(l, 2));
    if (!message) return argument_error(l, 2, original::kInvalidMessage);
    const bool ended = e->send(message);
    api::push_boolean(l, ended);
    return 1;
}
int32_t post(lua::State* l) {
    if (!takes(l, 2)) return script_error(l, "wrong number of arguments to Post");
    Element* const e = element_argument(l);
    auto* const message = static_cast<ElementEvent*>(private_of(l, 2));
    if (!message) return argument_error(l, 2, original::kInvalidMessage);
    e->post(message);
    return 0;
}
int32_t get_root_element(lua::State* l) {
    if (!takes(l, 1)) return script_error(l, "wrong number of arguments to GetRootElement");
    UserInterface* const ui = element_argument(l)->owner();
    return element_result(l, guest::ptr<Element>(port::virtual_call<addr>(ui, UserInterface::Root)));
}
int32_t get_parent(lua::State* l) {
    if (!takes(l, 1)) return script_error(l, "wrong number of arguments to GetParent");
    return element_result(l, element_argument(l)->parent_element());
}
int32_t get_num_children(lua::State* l) {
    if (!takes(l, 1)) return script_error(l, "wrong number of arguments to GetNumChildren");
    return count_result(l, element_argument(l)->child_count());
}
int32_t get_child_by_id(lua::State* l) {
    if (!takes(l, 2)) return script_error(l, "wrong number of arguments to GetChildByID");
    Element* const e = element_argument(l);
    need_number(l, 2);
    Element* const child = e->child_by_id(uint32_t(integer(l, 2)));
    if (!child) return script_error(l, "invalid child ID '%d' in GetChildByID call", {uint32_t(integer(l, 2))});
    return element_result(l, child);
}
int32_t get_child_by_position(lua::State* l) {
    if (!takes(l, 2)) return script_error(l, "wrong number of arguments to GetChildByPosition");
    Element* const e = element_argument(l);
    need_number(l, 2);
    Element* const child = e->child(uint32_t(integer(l, 2)));
    if (!child) return script_error(l, "invalid child position '%d' in GetChildByPosition call", {uint32_t(integer(l, 2))});
    return element_result(l, child);
}
int32_t set_timer(lua::State* l) {                          // (element, seconds, number)
    if (!takes(l, 3)) return script_error(l, "wrong number of arguments to SetTimer");
    Element* const e = element_argument(l);
    need_number(l, 2);
    need_number(l, 3);
    void* const timers = timers_of(e);
    const int32_t number = integer(l, 3);
    const float seconds = api::to_number(l, 2);
    if (port::virtual_call<int32_t>(timers, SetTimer, seconds, e, number) != 1) return script_error(l, "failed to set timer '%d' in SetTimer call", {uint32_t(integer(l, 3))});
    return 0;
}
int32_t remove_timer(lua::State* l) {                       // (element, number)
    if (!takes(l, 2)) return script_error(l, "wrong number of arguments to RemoveTimer");
    Element* const e = element_argument(l);
    need_number(l, 2);
    void* const timers = timers_of(e);
    const int32_t number = integer(l, -1);
    if (port::virtual_call<int32_t>(timers, RemoveTimer, e, number) != 1) return script_error(l, "failed to remove timer '%d' in RemoveTimer call", {uint32_t(integer(l, 2))});
    return 0;
}
int32_t add_child(lua::State* l) {
    if (!takes(l, 2)) return script_error(l, "wrong number of arguments to AddChild");
    Element* const e = element_argument(l);
    need_number(l, 2);
    Element* const child = e->create_child(uint32_t(integer(l, 2)));
    if (!child) return script_error(l, "failed to add child '%d' in AddChild call", {uint32_t(integer(l, 2))});
    return element_result(l, child);
}
int32_t release_element(lua::State* l) {
    if (!takes(l, 1)) return script_error(l, "wrong number of arguments to Release");
    element_argument(l)->destroy();
    return 0;
}
int32_t set_visible(lua::State* l) {
    if (!takes(l, 2)) return script_error(l, "wrong number of arguments to SetVisible");
    if (api::type_of(l, 2) != lua::kBoolean) return type_error(l, 2, original::kBooleanName);
    Element* const e = element_argument(l);
    e->set_visible(api::to_boolean(l, -1) != 0);
    return api::to_boolean(l, -1);                          // sic: a number of results, so showing returns the argument
}
int32_t set_property(lua::State* l) {                       // (element, behavior, place in its block, decimal)
    if (!takes(l, 4)) return script_error(l, "wrong number of arguments to SetProperty");
    Element* const e = element_argument(l);
    need_number(l, 2);
    need_number(l, 3);
    need_number(l, 4);
    const int32_t at = integer(l, 3);
    uint8_t* const data = behavior_data(l, e, "failed to find behavior ID '%d' on element '%d' in SetProperty call");
    const float value = api::to_number(l, 4);
    std::memcpy(data + at, &value, sizeof value);
    return 0;
}
int32_t get_property(lua::State* l) {
    if (!takes(l, 3)) return script_error(l, "wrong number of arguments to GetProperty");
    Element* const e = element_argument(l);
    need_number(l, 2);
    need_number(l, 3);
    const int32_t at = integer(l, 3);
    const uint8_t* const data = behavior_data(l, e, "failed to find behavior ID '%d' on element '%d' in GetProperty call");
    float value;
    std::memcpy(&value, data + at, sizeof value);
    api::push_number(l, value);
    return 1;
}
int32_t get_string(lua::State* l) {                         // (element, number of a text of its interface)
    if (!takes(l, 2)) return script_error(l, "wrong number of arguments to GetStringTable");
    Element* const e = element_argument(l);
    need_number(l, 2);
    UserInterface* const ui = e->owner();
    const auto* const found = guest::ptr<const uint8_t>(port::virtual_call<addr>(ui, UserInterface::TextOf, integer(l, 2)));
    if (!found) {
        const uint32_t id = e->id_number();
        return script_error(l, "string index '%d' out of range in UI of element '%d' in GetString call", {uint32_t(integer(l, 2)), id});
    }
    // The units lie behind the head, at the offset that its second word names.
    push_wide_text(l, reinterpret_cast<const char16_t*>(found + *reinterpret_cast<const uint32_t*>(found + 4) + 8));
    return 1;
}
int32_t get_registry(lua::State* l) {
    if (!takes(l, 1)) return script_error(l, "wrong number of arguments to GetRegistry");
    UserInterface* const ui = element_argument(l)->owner();
    push_registry(l, guest::ptr<PropertyTree>(port::virtual_call<addr>(ui, UserInterface::Values)));
    return 1;
}
} // namespace xmn::sidecar
