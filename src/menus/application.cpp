#include "menus/actions.h"
#include "menus/original_sidecar.h"
#include "menus/components.h"
#include "menus/options.h"
#include "menus/original.h"
#include "menus/script.h"
#include "zge/frame.h"
#include "zge/memory.h"
#include <cstring>

namespace xmn::menus {
namespace {
constexpr uint32_t kDirections = Up | Down | Left | Right;
using zge::ptr_to;
}

Application* Application::construct() {
    constexpr uint32_t kDrawLine = 0xbd, kUpdateLine = 0xbe;    // of the source file, for the list of the frame
    constexpr uint8_t kDrawOrder = 0x3f;
    Component::construct(name::Root, AsRoot);
    table = original::kApplicationTable;
    platform.construct(name::platformID, this, "XBOX");
    language.construct(name::languageID, this, "ENGLISH");
    uses_sticks.construct(name::enableAnalogKey, this, 1);
    focus_per_player.construct(name::multiFocus, this, 0);
    connected.construct(name::ctrlConnected, this, 0);
    screen_width.construct(name::screenWidth, this, original::screen_size());
    screen_height.construct(name::screenHeight, this, original::screen_size() + 1);
    for (PlayerInput& i : inputs) i.pad = {}, i.clear();
    default_material.construct(name::DefaultMaterial);
    screen_width.flags |= ReadOnly;
    screen_height.flags |= ReadOnly;
    to_remove = {};
    zge::add_chunk_handler(zge::chunk_id("GZSC"), original::kSkipChunk);
    register_class(&original::slot_classes(), "guiScreenSpace", original::kCreateScreenSpace, 0);
    register_components();
    hash_commands();
    name_events();
    auto* const libraries = static_cast<LibrarySystem*>(take(sizeof(LibrarySystem)));
    original::libraries() = {guest::to_guest(libraries ? libraries->construct() : nullptr)};
    auto* const actions = static_cast<ActionSystem*>(take(sizeof(ActionSystem)));
    original::action_system() = ptr_to(actions ? actions->construct() : nullptr);
    for (Ptr<Component>& f : focus) f = {};
    default_material.object = make_white_material();
    default_material.kind = AssetItem::Material;
    const uint32_t states = 0x111;
    default_material.set_states(&states);
    pack = {};
    zge::create(&native_functions, original::kKeyLess, 0);
    first_colour = last_colour = {};
    colours = 0;
    draw_call = ptr_to(zge::add_to(original::list_of_drawn(), kDrawOrder, original::kDrawMenus, this, original::kApplicationSource, kDrawLine));
    update_call = ptr_to(zge::add_to(original::list_of_updates(), kDrawOrder, original::kUpdateMenus, this, original::kApplicationSource, kUpdateLine));
    texts = {};
    focus_changed = 0;
    play_accept = play_back = play_move = play_change = play_refused = 0;
    only_cleared = 0;
    start_keys = StartKey;
    accept_keys = KeyCross;
    cancel_keys = KeySquare;
    option_keys = KeyCircle;
    option_2_keys = KeyTriangle;
    name_buttons();
    for (float& f : pixels_per_unit) f = 1;
    frames_without_keys = 0;
    canvas_width = options().canvas.width;
    canvas_height = options().canvas.height;
    return this;
}
void Application::destruct() {
    table = original::kApplicationTable;
    zge::remove_frame_call(draw_call.get());
    zge::remove_frame_call(update_call.get());
    if (Slot* const s = original::libraries().get()) s->remove();
    if (Slot* const s = original::action_system().get()) s->remove();
    default_material.destruct();
    screen_height.destruct();
    screen_width.destruct();
    connected.destruct();
    focus_per_player.destruct();
    uses_sticks.destruct();
    language.destruct();
    platform.destruct();
    Component::destruct();
}
Application* Application::destroy(uint32_t with_memory) {
    destruct();
    if (with_memory & 1) release(this);
    return this;
}
void Application::name_buttons() {                          // for the pictures of buttons in texts
    const auto number_of = [](uint32_t keys) { return keys & KeyTriangle ? 0 : keys & KeyCircle ? 1 : keys & KeySquare ? 2 : keys & KeyCross ? 3 : -1; };
    constexpr uint32_t kStartNumber = 4;
    if (start_keys & StartKey) name_button(original::kStartButton, kStartNumber);
    const struct { world::OriginalText name; uint32_t keys; } all[] = {{original::kSelectButton, accept_keys}, {original::kCancelButton, cancel_keys}, {original::kOptionsButton, option_keys}, {original::kOptions2Button, option_2_keys}};
    for (const auto& b : all) if (const int n = number_of(b.keys); n >= 0) name_button(b.name, n);
}

// ---- in every frame -----------------------------------------------------------------------------------------------------------------
int draw_menus(Application* a) {
    constexpr uint32_t kOldHeight = 448;                    // of a television, which shows 480 lines all the same
    a->pixels_per_unit[0] = float(int32_t(original::screen_width())) / a->canvas_width;
    a->pixels_per_unit[1] = original::screen_height() == kOldHeight && a->canvas_height == 480 ? 1 : float(int32_t(original::screen_height())) / a->canvas_height;
    const port::Temporary<zge::Vector> origin;
    a->draw_as_class(&*origin);
    return 1;
}
int update_menus(Application* a) {
    port::virtual_call<int>(a, 24);
    return 1;
}
void PlayerInput::clear() {
    const Ptr<Pad> kept = pad;
    *this = {};
    pad = kept;
}
void Application::set_pad(uint32_t player, Pad* p) {
    inputs[player].pad = ptr_to(p);
    inputs[player].clear();
}
void Application::set_focus(int32_t player, Component* wanted) {
    if (player == kEverybody) {
        focus_per_player.value = 0;
        for (uint32_t i = 1; i < kPlayers; ++i) if (focus[i]) focus[i]->lose_focus(), focus[i] = {};
        if (focus[0].get() == wanted) return;
        focus_changed = 1;
        if (focus[0]) focus[0]->lose_focus();
        focus[0] = ptr_to(wanted);
    } else {
        focus_per_player.value = 1;
        Ptr<Component>& f = focus[player];
        if (f.get() == wanted) return;
        focus_changed = 1;
        if (f) f->lose_focus(), f = {};
        f = ptr_to(wanted);
    }
    if (wanted) wanted->get_focus();
}
void Application::remove_marked() {
    while (auto* const n = static_cast<ToRemove*>(to_remove.first.get())) {
        if (Slot* const s = n->slot.get()) s->remove();
        zge::remove(&to_remove, n);
        release(n);
    }
}
void Application::add_function(const char* own_name, addr run) {
    const uint32_t key = zge::name_hash(0, own_name);
    if (zge::find(native_functions, key)) return;
    auto* const f = static_cast<NativeFunction*>(zge::engine_heap().allocate(16, sizeof(NativeFunction)));
    f->key = key;
    f->run = {run};
    zge::insert(&native_functions, f);
}
void Application::remove_function(const char* own_name) {
    zge::TreeNode* const f = zge::find(native_functions, zge::name_hash(0, own_name));
    if (!f) return;
    zge::erase(&native_functions, f);
    zge::operator_delete(f);
}
int Application::update() {
    constexpr float kMillisecond = 0.001f, kFirstRepeat = 0.5f, kNextRepeat = 0.064f, kFarStick = 0.75f;
    const uint32_t now = original::milliseconds();
    uint32_t& last = original::last_update();
    const float seconds = now < last ? 0 : float(x87(now - last) * kMillisecond);
    last = now;
    original::action_system()->update(seconds);
    ++frames_without_keys;
    connected.value = 0;
    uint32_t held_by_all = 0, changed_by_all = 0;
    for (uint32_t i = 0; i < kPlayers; ++i) {
        PlayerInput& in = inputs[i];
        if (!in.pad || !(in.pad->flags & Pad::Connected)) {
            in.clear();
            continue;
        }
        ++connected.value;
        const Pad& pad = *in.pad;
        in.held = pad.mask & pad.held;
        in.changed = pad.mask & pad.changed;
        in.stick_changed = 0;
        // Far from the centre the stick is a key; it is up again when it comes back.
        const auto stick = [&](float v, float& far, uint32_t more, uint32_t less) {
            if (v >= kFarStick) {
                in.stick_held |= more;
                if (kFarStick > far) far = v, in.stick_changed |= more;
            } else if (-kFarStick >= v) {
                in.stick_held |= less;
                if (far > -kFarStick) far = v, in.stick_changed |= less;
            } else if (const uint32_t key = far >= kFarStick ? more : -kFarStick >= far ? less : 0) {
                in.stick_held ^= key;
                far = 0;
                in.stick_changed |= key;
            }
        };
        stick(pad.axis(0), in.last_x, Right, Left);
        stick(pad.axis(1), in.last_y, Down, Up);
        uint32_t held = in.held, changed = in.changed;
        if (uses_sticks.value) held |= in.stick_held, changed |= in.stick_changed;
        for (uint32_t k = 0; k < std::size(in.repeats_in); ++k) {
            const uint32_t key = 1u << k;
            float& wait = in.repeats_in[k];
            if (changed & key) wait = kFirstRepeat;
            else if (held & key) {
                wait -= seconds;
                if (0 >= wait) {
                    wait = kNextRepeat;
                    if (key & kDirections) in.changed |= key, changed |= key;
                }
            } else continue;
            frames_without_keys = 0;
        }
        held_by_all |= held;
        changed_by_all |= changed;
        if (focus_per_player.value && focus[i] && !focus_changed) focus[i]->take_input(held, changed);
        focus_changed = 0;
    }
    if (!focus_per_player.value && focus[0] && held_by_all && changed_by_all) focus[0]->take_input(held_by_all, changed_by_all);
    remove_marked();
    if (Component* const waiting = original::waiting_sniffer().get(); waiting && !sidecar::original::sounds_end()) {
        original::sniffer_may_work() = 1;
        const port::Temporary<zge::Vector> origin;
        waiting->draw_as_class(&*origin);
        original::sniffer_may_work() = 0;
        original::waiting_sniffer() = {};
    }
    return 1;
}
int skip_chunk(zge::ChunkReader* r, void*) {
    const uint32_t bytes = r->level->child_bytes;
    void* const data = bytes ? zge::engine_heap().allocate_high(16, bytes) : nullptr;
    r->read_all(data);
    zge::engine_heap().release(data);
    return 1;
}
int32_t compare_texts(const char* a, const char* b) {
    const auto start = [](const char* t) {
        while (*t == '\t' || *t == '\n' || *t == ' ') ++t;
        return t;
    };
    const auto length = [](const char* t) { return uint32_t(std::strcspn(t, "\t\n ")); };
    a = start(a);
    b = start(b);
    if (a == b) return 0;
    const uint32_t la = length(a), lb = length(b);
    if (la != lb) return int32_t(lb - la);
    const int order = std::strncmp(b, a, la);
    return (order > 0) - (order < 0);
}
} // namespace xmn::menus
