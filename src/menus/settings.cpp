#include "menus/program.h"
#include "menus/original_input.h"
#include "image/start.h"
#include "zge/text.h"
#include "zge/memory.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>

namespace xmn::menus::input {
using original::call_windows;

// ---- registry ---------------------------------------------------------------------------------------------------------------------------
namespace {
constexpr uint32_t kUser = 0x80000001, kMachine = 0x80000002; // HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE
constexpr uint32_t kIsNumber = 4;                           // REG_DWORD
struct Location {                                           // for the functions of Windows
    char folder[0x108], key[0x104], name[0x104];
};
bool locate(Location& l, const Registry& r, const char* path) {
    const port::Temporary<std::array<char, 0x104>> folder;
    if (!split_path(path, folder->data(), uint32_t(folder->size()), l.name, sizeof l.name)) return false;
    const int n = std::snprintf(l.key, sizeof l.key, "Software\\%s\\%s", r.company, r.game);
    if ((*folder)[0]) std::snprintf(l.key + n, sizeof l.key - size_t(n), "\\%s", folder->data());
    return true;
}
} // namespace
bool split_path(const char* path, char* folder, uint32_t folder_room, char* name, uint32_t name_room) {
    if (!path) return false;
    const char* const slash = std::strrchr(path, '\\');
    const char* const last = slash ? slash + 1 : path;
    const size_t length = std::strlen(last);
    if (!length || name_room <= length) return false;
    folder[0] = 0;
    if (const size_t n = slash ? size_t(slash - path) : 0; slash && folder_room > n) {
        std::strncpy(folder, path, n);
        folder[n] = 0;
    }
    std::strcpy(name, last);
    return true;
}
Registry* Registry::construct(const char* company_, const char* game_) {
    std::strncpy(company, company_, sizeof company - 1);
    std::strncpy(game, game_, sizeof game - 1);
    return this;
}
bool Registry::store(const char* path, uint32_t kind, const void* data, uint32_t bytes) {
    const port::Temporary<Location> l;
    const port::Temporary<uint32_t> key;                    // stays open, as in the original
    if (!locate(*l, *this, path) || call_windows<int32_t>(original::kCreateKey, kUser, l->key, &*key)) return false;
    return !call_windows<int32_t>(original::kSetValue, *key, l->name, 0u, kind, data, bytes);
}
bool Registry::read(const char* path, uint32_t* kind, void* data, uint32_t* bytes) {
    const port::Temporary<Location> l;
    if (!locate(*l, *this, path)) return false;
    for (const uint32_t root : {kUser, kMachine}) {
        const port::Temporary<uint32_t> key;
        if (call_windows<int32_t>(original::kFindKey, root, l->key, &*key)) continue;
        const bool is_there = !call_windows<int32_t>(original::kReadValue, *key, l->name, 0u, kind, data, bytes);
        call_windows<int32_t>(original::kCloseKey, *key);
        if (is_there) return true;
    }
    return false;
}
void Registry::store_number(const char* path, uint32_t v) {
    const port::Temporary<uint32_t> value;
    *value = v;
    store(path, kIsNumber, &*value, sizeof v);
}
void Registry::store_flag(const char* path, bool v) { store_number(path, v); }
uint32_t Registry::number(const char* path, uint32_t otherwise) {
    struct Answer { uint32_t kind, bytes, value; };
    const port::Temporary<Answer> a;
    a->bytes = sizeof a->value;
    return read(path, &a->kind, &a->value, &a->bytes) && a->kind == kIsNumber ? a->value : otherwise;
}
bool Registry::flag(const char* path, bool otherwise) { return number(path, otherwise) == 1; }

// The original makes a copy of a text and gives it back at once. The C library remembers that in its heap, so without this a comparison would
// find a difference that means nothing.
void use_heap_of_c(uint32_t bytes) {
    void* const memory = zge::c_malloc(bytes);
    port::block_released(guest::to_guest(memory), bytes);
    zge::c_free(memory);
}

// ---- texts of the main program ----------------------------------------------------------------------------------------------------------
void set_extension(char* path, const char* extension) {
    char* const at = path + std::strcspn(path, ".");
    *at = '.';
    std::strcpy(at + 1, extension);
}
TextFile* TextFile::read(const char* path, const char* key) {
    *this = {};
    const port::Temporary<std::array<char, 0x100>> name;
    std::strcpy(name->data(), path);
    if (key) set_extension(name->data(), "dat");
    if (uint32_t size = 0; program::find_file(name->data(), &size)) bytes = int32_t(size);
    constexpr uint32_t kForReading = 0x80000000, kShared = 3, kThatExists = 3, kNormal = 0x80;
    const addr file = original::call_windows<addr>(original::kCreateFileImport, static_cast<const char*>(name->data()), kForReading, kShared, 0u, kThatExists, kNormal, 0u);
    if (file == addr(-1)) return this;
    text = zge::ptr_to(static_cast<char*>(zge::c_malloc(uint32_t(bytes + 1))));
    if (bytes) {
        const port::Temporary<uint32_t> read;
        original::call_windows<uint32_t>(original::kReadFileImport, file, text.get(), uint32_t(bytes), &*read, 0u);
    }
    char* const t = text.get();
    t[bytes] = 0;
    original::call_windows<uint32_t>(original::kCloseHandleImport, file);
    program::decode(t, key, uint32_t(bytes));
    int32_t most = 1;
    for (char& c : std::span(t, size_t(bytes))) {
        most += c == '\n';
        if (c == '\n' || c == '\r') c = 0;
    }
    lines = zge::ptr_to(static_cast<Ptr<char>*>(zge::c_malloc(uint32_t(most) * 4)));
    bool is_between = false;                                // empty lines do not count
    for (int32_t i = 0, start = 0; i < bytes; ++i) {
        if (!t[i] || i == bytes - 1) {
            if (!is_between) lines.get()[count++] = zge::ptr_to(t + start);
            is_between = true;
            start = i + 1;
            continue;
        }
        is_between = false;
        if (t[i] != '\\') continue;
        if (t[i + 1] == 'n') t[i] = '\r', t[i + 1] = '\n';
        else if (t[i + 1] == '\\') {
            std::memmove(t + i + 1, t + i + 2, size_t(bytes - i - 2));
            --bytes;
        }
    }
    return this;
}
const char* TextFile::find(const char* name) const {
    const size_t length = std::strlen(name);
    use_heap_of_c(uint32_t(length + 2));
    if (!text || !lines || bytes <= 0) return nullptr;
    for (int32_t i = 0; i < count; ++i)
        if (const char* const line = lines.get()[i].get(); std::strncmp(line, name, length) == 0 && line[length] == '=') return line + length + 1;
    return nullptr;
}
TextFile* open_text_file(const char* path, const char* key) {
    auto* const f = static_cast<TextFile*>(zge::c_malloc(sizeof(TextFile)))->read(path, key);
    if (f->text && f->lines && f->bytes > 0 && f->count > 0) return f;
    close_text_file(f);
    return nullptr;
}
const char* platform_text(const char* name) {
    const TextFile* const f = original::platform_texts();
    return f ? f->find(name) : nullptr;
}
void close_text_file(TextFile* f) {
    if (!f) return;
    zge::c_free(f->text.get());
    zge::c_free(f->lines.get());
    zge::c_free(f);
}

// ---- modes of the graphics card ---------------------------------------------------------------------------------------------------------
int32_t compare(const DisplayMode* a, const DisplayMode* b) {
    const auto order = [](auto x, auto y) { return x < y ? -1 : x > y ? 1 : 0; };
    if (const int32_t o = order(a->width, b->width)) return o;
    if (const int32_t o = order(a->height, b->height)) return o;
    if (const int32_t o = order(a->format, b->format)) return o;
    return order(a->rate, b->rate);
}
DisplayModes* DisplayModes::construct() {
    enum Direct3dMethod : uint32_t { GetIdentifier = 5, GetModeCount = 6, EnumModes = 7, GetMode = 8, CheckKind = 9, GetCapabilities = 14 };
    constexpr uint32_t kVersion = 0x20, kCard = 1, kFormat = 0x16;
    using original::call_object, original::call_windows;
    std::memset(static_cast<void*>(this), 0, offsetof(DisplayModes, works));
    const port::Temporary<std::array<char, 0x200>> path;
    if (!call_windows<uint32_t>(original::kSystemFolder, path->data(), 0x104u)) return this;
    std::strcat(path->data(), "\\d3d9.dll");
    const addr library = call_windows<addr>(original::kLoadLibrary, path->data());
    if (!library) return this;
    const addr create = call_windows<addr>(original::kFunctionOfLibrary, library, static_cast<const char*>(original::kCreateDirect3d));
    if (const addr direct3d = port::Original<addr(uint32_t)>::call(create, port::Convention::Stdcall, kVersion)) {
        call_object(direct3d, GetMode, 0u, &desktop);
        call_object(direct3d, GetIdentifier, 0u, 0u, identifier);
        const auto found = uint32_t(call_object(direct3d, GetModeCount, 0u, kFormat));
        works = call_object(direct3d, CheckKind, 0u, kCard, kFormat, kFormat, 0u) >= 0;
        all = zge::ptr_to(static_cast<DisplayMode*>(zge::c_malloc(found * sizeof(DisplayMode))));
        const port::Temporary<DisplayMode> m;
        for (uint32_t i = 0; i < found; ++i) {
            call_object(direct3d, EnumModes, 0u, kFormat, i, &*m);
            if (!has(m->width, m->height, m->rate, uint32_t(m->format))) all.get()[count++] = *m;
        }
        std::ranges::sort(std::span(all.get(), size_t(count)), [](const DisplayMode& a, const DisplayMode& b) { return compare(&a, &b) < 0; });
        call_object(direct3d, GetCapabilities, 0u, kCard, capabilities);
        call_object(direct3d, original::Release);
    }
    call_windows<int32_t>(original::kFreeLibrary, library);
    return this;
}
void DisplayModes::destruct() const { zge::c_free(all.get()); }
bool DisplayModes::is_offered(uint32_t number) const {
    constexpr struct { uint32_t width, height; } kSizes[] = {{640, 480}, {800, 600}, {1024, 768}, {1280, 960}, {1280, 1024}, {1600, 1200}};
    const DisplayMode& m = all.get()[number];
    return std::ranges::any_of(kSizes, [&m](const auto& s) { return s.width == m.width && s.height == m.height; });
}
const char* DisplayModes::name_of(uint32_t number) {
    const DisplayMode& m = all.get()[number];
    std::snprintf(name, sizeof name, "%dx%d", int(m.width), int(m.height));
    return name;
}
bool DisplayModes::has(uint32_t width, uint32_t height, uint32_t, uint32_t) const {
    if (width < 640 || height < 480) return true;           // nobody wants it
    for (int32_t i = 0; i < count; ++i)
        if (all.get()[i].width == width && all.get()[i].height == height) return true;
    return false;
}

// ---- actions of the heroes --------------------------------------------------------------------------------------------------------------
namespace {
// The controls that a new profile starts with. The kinds of pad are those of kind_of_pad below; on the keyboard all are alike.
constexpr Action::Key none{-1, 0};
constexpr Action::Key mouse(int16_t button) { return {button, 2}; }
constexpr Action::Key pad(int16_t button) { return {button, 3}; }
struct DefaultAction {
    const char* name;
    int32_t row, needed_row, action;                        // see Action
    int16_t key;                                            // of the keyboard
    Action::Key second[5];                                  // by kind of pad
};
constexpr DefaultAction kDefaults[] = {                     // 4 shared, 13 of Nightcrawler, 12 of Wolverine, 9 of Iceman
    {"MOVEMENT_FORWARD", 1, 2, 16, 17, {none, pad(4), pad(4), pad(4), pad(4)}},
    {"MOVEMENT_BACKWARD", 2, 1, 17, 31, {none, pad(3), pad(3), pad(3), pad(3)}},
    {"MOVEMENT_LEFT", 3, 4, 18, 30, {none, pad(2), pad(2), pad(2), pad(2)}},
    {"MOVEMENT_RIGHT", 4, 3, 19, 32, {none, pad(1), pad(1), pad(1), pad(1)}},
    {"NC_JUMP", 1, 0, 4, 57, {none, pad(21), pad(21), pad(21), pad(22)}},
    {"NC_TELEPORT_TO_ENEMY", 2, 0, 5, 37, {none, pad(22), pad(22), pad(22), pad(23)}},
    {"NC_PUNCH", 3, 0, 6, 36, {none, pad(23), pad(24), pad(24), pad(21)}},
    {"NC_KICK", 4, 0, 7, 38, {none, pad(24), pad(25), pad(25), pad(24)}},
    {"NC_SHADOWMELD_HEAL", 5, 0, 8, 23, {none, pad(6), pad(26), pad(26), pad(28)}},
    {"W_TEAMMATE_ACTION", 6, 0, 14, 24, {none, pad(5), pad(23), pad(23), pad(27)}},
    {"NC_QUICK_TELEPORT", 7, 0, 11, 42, {mouse(9), pad(26), pad(28), pad(28), pad(26)}},
    {"NC_TARGET_LOCK", 8, 0, 10, 39, {none, pad(25), pad(27), pad(27), pad(25)}},
    {"NC_CENTER_CAMERA", 9, 0, 15, 35, {none, pad(30), pad(30), pad(30), pad(32)}},
    {"CAMERA_UP", 10, 11, 20, 200, {none, pad(9), none, pad(14), pad(12)}},
    {"CAMERA_DOWN", 11, 10, 21, 208, {none, pad(10), none, pad(13), pad(11)}},
    {"CAMERA_LEFT", 12, 13, 22, 203, {none, pad(7), none, pad(12), pad(6)}},
    {"CAMERA_RIGHT", 13, 12, 23, 205, {none, pad(8), none, pad(11), pad(5)}},
    {"W_JUMP", 1, 0, 4, 57, {none, pad(21), pad(21), pad(21), pad(22)}},
    {"W_AREA_OF_EFFECT_ATTACK", 2, 0, 5, 37, {none, pad(22), pad(22), pad(22), pad(23)}},
    {"W_QUICK_ATTACK", 3, 0, 6, 36, {none, pad(23), pad(24), pad(24), pad(21)}},
    {"W_HEAVY_ATTACK", 4, 0, 7, 38, {none, pad(24), pad(25), pad(25), pad(24)}},
    {"W_TOGGLE_CLAWS_HEAL", 5, 0, 8, 22, {none, pad(6), pad(26), pad(26), pad(28)}},
    {"W_TEAMMATE_ACTION", 6, 0, 14, 24, {none, pad(5), pad(23), pad(23), pad(27)}},
    {"W_FURY", 7, 0, 10, 39, {none, pad(25), pad(27), pad(27), pad(25)}},
    {"W_BLOCK", 8, 0, 11, 42, {none, pad(26), pad(28), pad(28), pad(26)}},
    {"CAMERA_UP", 9, 10, 20, 200, {none, pad(9), none, pad(14), pad(12)}},
    {"CAMERA_DOWN", 10, 9, 21, 208, {none, pad(10), none, pad(13), pad(11)}},
    {"CAMERA_LEFT", 11, 12, 22, 203, {none, pad(7), none, pad(12), pad(6)}},
    {"CAMERA_RIGHT", 12, 11, 23, 205, {none, pad(8), none, pad(11), pad(5)}},
    {"IM_BOOST", 1, 0, 4, 57, {none, pad(21), pad(21), pad(21), pad(22)}},
    {"IM_HAILSTORM", 2, 0, 5, 37, {none, pad(22), pad(22), pad(22), pad(23)}},
    {"IM_ICE_BEAM", 3, 0, 6, 36, {none, pad(23), pad(24), pad(24), pad(21)}},
    {"IM_ICE_SHIELD", 4, 0, 7, 38, {none, pad(24), pad(25), pad(25), pad(24)}},
    {"IM_LOOK_BACK", 5, 0, 15, 24, {none, pad(30), pad(30), pad(30), pad(32)}},
    {"IM_180_REVERSE", 6, 0, 9, 23, {none, pad(6), pad(26), pad(26), pad(28)}},
    {"IM_BRAKE", 7, 0, 11, 39, {none, pad(26), pad(28), pad(28), pad(26)}},
    {"IM_CAMERA_LOCK", 8, 0, 8, 22, {none, pad(5), pad(23), pad(23), pad(27)}},
    {"IM_TARGET", 9, 0, 10, 42, {none, pad(25), pad(27), pad(27), pad(25)}},
};
constexpr uint32_t kActionsOfKind = kShared + kNightcrawlers + kWolverines + kIcemans;
static_assert(std::size(kDefaults) == kActionsOfKind && sizeof(DefaultActions) == kActionsOfKind * sizeof(Action));
std::array<DefaultActions, 5> default_action_tables() {
    std::array<DefaultActions, 5> out{};
    for (uint32_t kind = 0; kind < out.size(); ++kind)
        for (uint32_t i = 0; i < kActionsOfKind; ++i) {
            const DefaultAction& d = kDefaults[i];
            Action& a = reinterpret_cast<Action*>(&out[kind])[i];
            std::strcpy(a.name, d.name);
            a.row = d.row, a.needed_row = d.needed_row, a.action = d.action;
            a.keys[0][0] = {d.key, 1}, a.keys[0][1] = d.second[kind];
            a.keys[1][0] = a.keys[1][1] = none;
        }
    return out;
}
} // namespace
// default_actions reads them here, and callers of it get a pointer into the game's memory.
const image::Start<std::array<DefaultActions, 5>> kDefaultActionTables{0x831450, default_action_tables()};
namespace {
const char* const kXbox360 = "028E045E-0000-0000-0000-504944564944";
enum : uint32_t { ActionPause = 0xc, ActionTurnUp = 0x14, ActionTurnDown = 0x15, ActionTurnLeft = 0x16, ActionTurnRight = 0x17 };
constexpr uint32_t kXboxStart = 0x1c, kOtherStart = 0x1d, kEscape = 1;
bool first_pad_is(const char* product) { return std::strcmp(original::devices()->product_of(0), product) == 0; }
uint32_t kind_of_pad() {
    constexpr struct { const char* product; uint8_t kind; } kKinds[] = {{"0007045E-0000-0000-0000-504944564944", 2}, {"C208046D-0000-0000-0000-504944564944", 2},
        {"C211046D-0000-0000-0000-504944564944", 3}, {"00000000-0000-0000-0000-000000000000", 0}};
    if (first_pad_is(kXbox360)) return 1;
    for (const auto& k : kKinds)
        if (first_pad_is(k.product)) return k.kind;
    return 4;
}
struct HeroActions { KeyPageOf page; const char* name; Action* actions; int32_t count; };
std::array<HeroActions, 3> heroes() {
    return {{{KeyPageOf::Nightcrawler, "NightCrawler", original::actions_of_nightcrawler(), kShared + kNightcrawlers}, {KeyPageOf::Wolverine, "Wolverine", original::actions_of_wolverine(), kShared + kWolverines},
        {KeyPageOf::Iceman, "Iceman", original::actions_of_iceman(), kShared + kIcemans}}};
}
template <class F> void for_each_key(const char* profile, const char* hero, auto* actions, int32_t count, F&& f) {
    for (int32_t i = 0; i < count; ++i)
        for (uint32_t k = 0; k < 2; ++k) {
            char path[0x110];
            std::snprintf(path, sizeof path, "%s\\Controls\\%s\\%s%d", profile, hero, actions[i].name, int(k + 1));
            if (!actions[i].is_fixed[0][k]) f(path, actions[i].keys[0][k]);
        }
}
// The profile that was chosen, or the one of the last time. Negative: none.
int32_t profile_to_read() {
    const int32_t chosen = original::saved_games().chosen;
    return chosen == sidecar::SavedGames::kNone ? int32_t(original::registry()->number(original::kLastProfile, 0)) : chosen;
}
struct ProfileName {
    char text[32];
    explicit ProfileName(int32_t n) { std::snprintf(text, sizeof text, "Profile%d", n); }
};
struct ValuePath {
    char text[64];
    ValuePath(const ProfileName& p, const char* name) { std::snprintf(text, sizeof text, "%s\\%s", p.text, name); }
    operator const char*() const { return text; }
};
constexpr const char *kSampling = "useAntiAliasing", *kShadows = "useShadow", *kHeight = "height", *kWidth = "width", *kSensitivity = "MouseSensitivity";
} // namespace
bool first_pad_is_xbox() { return first_pad_is(kXbox360); }
const Action* default_actions(uint32_t page) {
    const DefaultActions& all = (*kDefaultActionTables)[kind_of_pad()];
    switch (KeyPageOf(page)) {
    case KeyPageOf::Shared: return all.shared;
    case KeyPageOf::Iceman: return all.iceman;
    case KeyPageOf::Nightcrawler: return all.nightcrawler;
    case KeyPageOf::Wolverine: return all.wolverine;
    default: return nullptr;
    }
}
void copy_actions(Action* to, const Action* own, uint32_t count) {
    std::copy_n(default_actions(uint32_t(KeyPageOf::Shared)), kShared, to);
    std::copy_n(own, count, to + kShared);
    for (Action& a : std::span(to + kShared, count)) {
        a.row += int32_t(kShared);
        if (a.needed_row) a.needed_row += int32_t(kShared);
    }
}
void reset_actions() {
    for (const HeroActions& h : heroes()) copy_actions(h.actions, default_actions(uint32_t(h.page)), uint32_t(h.count) - kShared);
}
void use_actions() {
    const original::HeroControls& of = original::hero_controls();
    Controls* const controls[] = {of.nightcrawler.get(), of.wolverine.get(), of.iceman.get()};
    const auto all = heroes();
    for (uint32_t h = 0; h < all.size(); ++h) {
        ControlTable& t = controls[h]->table;
        for (const Action& a : std::span(all[h].actions, size_t(all[h].count)))
            for (uint32_t k = 0; k < 2; ++k) t.set(uint32_t(a.action), k, a.keys[0][k].device, uint32_t(int32_t(a.keys[0][k].code)));
        if (all[h].page != KeyPageOf::Iceman) {             // for Nightcrawler the mouse turns the other way
            const bool turns_back = all[h].page == KeyPageOf::Nightcrawler;
            t.set(ActionTurnRight, 3, Mouse, turns_back ? MouseLeft : MouseRight);
            t.set(ActionTurnLeft, 3, Mouse, turns_back ? MouseRight : MouseLeft);
            t.set(ActionTurnUp, 3, Mouse, MouseUp);
            t.set(ActionTurnDown, 3, Mouse, MouseDown);
        }
        t.set(ActionPause, 2, Keyboard, kEscape);
        t.set(ActionPause, 1, FirstPad, first_pad_is(kXbox360) ? kXboxStart : kOtherStart);
    }
}
void use_controls_of_hero() {
    const original::HeroControls& of = original::hero_controls();
    const auto use = [](const Ptr<Controls>& c) { original::devices()->use(0, c.get()); };
    switch (original::next_hero()) {
    case 0: use(of.wolverine); break;
    case 2: use(of.nightcrawler); break;
    case 7: use(of.iceman); break;
    default: break;
    }
    original::window_state().repeats_last_step = 0;
}
uint32_t key_page_of_hero() {
    switch (original::next_hero()) {
    case 0: return uint32_t(KeyPageOf::Wolverine);
    case 2: return uint32_t(KeyPageOf::Nightcrawler);
    case 7: return uint32_t(KeyPageOf::Iceman);
    default: return 0;
    }
}
bool is_key_without_name(uint32_t key) {
    constexpr uint8_t kKeys[] = {0xdb, 0xdc, 0xdd, 0xb7, 0xc5}; // both Windows keys, menu, print and pause
    return std::ranges::find(kKeys, key) != std::end(kKeys);
}

// ---- what is stored for a profile -------------------------------------------------------------------------------------------------------
void store_actions(const char* profile, const char* hero, const Action* actions, int32_t count) {
    for_each_key(profile, hero, actions, count, [](const char* path, const Action::Key& k) { original::registry()->store_number(path, uint32_t(k.device) << 16 | uint16_t(k.code)); });
}
void read_actions(const char* profile, const char* hero, Action* actions, int32_t count) {
    for_each_key(profile, hero, actions, count, [](const char* path, Action::Key& k) {
        const uint32_t v = original::registry()->number(path, uint32_t(k.device) << 16 | uint16_t(k.code));
        k = {int16_t(v), uint16_t(v >> 16)};
    });
}
void store_settings() {
    original::stores_keys() = 1;
    const int32_t chosen = original::saved_games().chosen;
    if (chosen < 0) return;
    const ProfileName profile(chosen);
    Registry* const r = original::registry();
    const sidecar::WindowState& w = original::window_state();
    r->store_number(ValuePath(profile, kSampling), original::samplings()[w.sampling].works ? uint32_t(w.sampling) : 0);
    r->store_number(ValuePath(profile, kShadows), w.shadows == 1);
    r->store_number(ValuePath(profile, kHeight), uint32_t(original::window_height()));
    r->store_number(ValuePath(profile, kWidth), uint32_t(original::window_width()));
    r->store_number(ValuePath(profile, kSensitivity), uint32_t(original::mouse_sensitivity()));
    for (const HeroActions& h : heroes()) store_actions(profile.text, h.name, h.actions, h.count);
    use_actions();
}
void read_keys() {
    const int32_t n = profile_to_read();
    if (n < 0) return;
    const ProfileName profile(n);
    for (const HeroActions& h : heroes()) read_actions(profile.text, h.name, h.actions, h.count);
    use_actions();
}
void read_settings() {
    const int32_t n = profile_to_read();
    if (n < 0) return;
    const ProfileName profile(n);
    Registry* const r = original::registry();
    sidecar::WindowState& w = original::window_state();
    w.sampling = int32_t(r->number(ValuePath(profile, kSampling), 0));
    if (!original::samplings()[w.sampling].works) w.sampling = 0;
    w.shadows = r->flag(ValuePath(profile, kShadows), true);
    int32_t &width = original::window_width(), &height = original::window_height();
    uint8_t &device_is_outdated = original::device_is_outdated(), &views_are_outdated = original::views_are_outdated();
    if (!device_is_outdated && !views_are_outdated) {
        w.old_height = height;
        height = int32_t(r->number(ValuePath(profile, kHeight), 600));
        w.old_width = width;
        width = int32_t(r->number(ValuePath(profile, kWidth), 800));
    }
    if (w.old_height != height) device_is_outdated = views_are_outdated = 1;
    original::mouse_sensitivity() = int32_t(r->number(ValuePath(profile, kSensitivity), 50));
    read_keys();
}
void set_mouse_speed() {
    original::mouse_factors() = {0.005f, 0.8f, 0.03f};
    const x87 part = x87(original::mouse_sensitivity()) * 0.005f;
    original::devices()->mouse_scale = float(part * part + 0.02f);
}

// ---- start and end ----------------------------------------------------------------------------------------------------------------------
namespace {
void add(sidecar::ScreenModes* to, const char* name) {
    sidecar::ScreenMode m{};
    const size_t length = name ? std::min(std::strlen(name), sizeof m.name - 1) : 0;
    std::copy_n(name, length, m.name);
    const int32_t at = to->push(m);
    if (at >= 0) port::garbage(to->all.get()[at].name + length + 1, uint32_t(sizeof m.name - length - 1)); // 0x61f420 copies the text to its stack and then all 32 bytes from there
}
} // namespace
void prepare_settings() {
    auto& modes = original::graphics_modes();
    if (!modes) modes = zge::ptr_to(static_cast<DisplayModes*>(zge::operator_new(sizeof(DisplayModes)))->construct());
    for (uint32_t i = 0; i < uint32_t(modes->count); ++i)
        if (modes->is_offered(i)) add(&original::screen_modes(), modes->name_of(i));
    original::modes_are_listed() = 1;
    original::devices()->name_pads(platform_text("BX_AXIS"), platform_text("BX_POV"), platform_text("BX_BUTTON"));
    original::devices()->name_mouse(platform_text("BX_MOUSE_LEFT"), platform_text("BX_MOUSE_RIGHT"), platform_text("BX_MOUSE_MIDDLE"), platform_text("BX_MOUSE_BUTTON"), platform_text("BX_MOUSE_AXIS"), platform_text("BX_MOUSE_WHEELUP"),
        platform_text("BX_MOUSE_WHEELDOWN"));
}
void end_settings() {
    original::key_menu().remove();
    auto& modes = original::graphics_modes();
    if (!modes) return;
    modes->destruct();
    zge::operator_delete(modes.get());
    modes = {};
}
} // namespace xmn::menus::input
