#include "port/sound_calls.h"
#include "core/log.h"
#include "runtime/internal.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <format>
#include <set>
#include <span>
#include <utility>
#include <vector>

namespace xmn::port {
using namespace guest;
namespace {
enum Table : uint32_t { Buffer, Spatial, Listener, Notify, kTables };
enum Touches : uint32_t { Nothing = 0, Cursor = 1, Volume = 2, Pan = 4, Frequency = 8 }; // what a call changes, or what an answer depends on
struct Slot {
    Table table;
    uint32_t index, arguments;                             // without the object
    const char* name;
    uint32_t touches = Nothing;
    uint32_t first_answer = 0, answers = 0;                // the arguments that point to a word for an answer
    bool asks() const { return answers != 0; }
};
constexpr Slot kSlots[] = {
    {Buffer, 4, 2, "GetCurrentPosition", Cursor, 0, 2}, {Buffer, 6, 1, "GetVolume", Volume, 0, 1}, {Buffer, 7, 1, "GetPan", Pan, 0, 1}, {Buffer, 8, 1, "GetFrequency", Frequency, 0, 1},
    {Buffer, 9, 1, "GetStatus", Cursor, 0, 1}, {Buffer, 11, 7, "Lock", Cursor, 2, 4},
    {Buffer, 12, 3, "Play", Cursor}, {Buffer, 13, 1, "SetCurrentPosition", Cursor}, {Buffer, 15, 1, "SetVolume", Volume}, {Buffer, 16, 1, "SetPan", Pan}, {Buffer, 17, 1, "SetFrequency", Frequency},
    {Buffer, 18, 0, "Stop", Cursor}, {Buffer, 19, 4, "Unlock"},
    {Spatial, 12, 2, "SetAllParameters"}, {Spatial, 13, 3, "SetConeAngles"}, {Spatial, 14, 4, "SetConeOrientation"}, {Spatial, 15, 2, "SetConeOutsideVolume"}, {Spatial, 16, 2, "SetMaxDistance"},
    {Spatial, 17, 2, "SetMinDistance"}, {Spatial, 18, 2, "SetMode"}, {Spatial, 19, 4, "SetPosition"}, {Spatial, 20, 4, "SetVelocity"},
    {Listener, 10, 2, "SetAllListenerParameters"}, {Listener, 11, 2, "SetDistanceFactor"}, {Listener, 12, 2, "SetDopplerFactor"}, {Listener, 13, 7, "SetOrientation"}, {Listener, 14, 4, "SetListenerPosition"},
    {Listener, 15, 2, "SetRolloffFactor"}, {Listener, 16, 4, "SetListenerVelocity"}, {Listener, 17, 0, "CommitDeferredSettings"},
    {Notify, 3, 2, "SetNotificationPositions"},
};
constexpr uint32_t kMost = 8, kAnswers = 4, kUndefined = 0x7fedcba9; // the last one as in port.cpp
struct Record {
    const Slot* slot;
    std::array<uint32_t, kMost> arguments{};               // the object first
    std::vector<uint8_t> data;                             // behind a pointer
    std::array<uint32_t, kAnswers> answers{};
    uint32_t result = 0;
    // What has to be equal. Places for answers and data may differ: only whether there is one counts.
    std::vector<uint32_t> words() const {
        std::vector<uint32_t> w(arguments.begin(), arguments.begin() + slot->arguments + 1);
        for (uint32_t i = 0; i < slot->answers; ++i) w[1 + slot->first_answer + i] = w[1 + slot->first_answer + i] != 0;
        if (data.empty()) return w;
        w[pointer()] = 1;
        const size_t at = w.size();
        w.resize(at + (data.size() + 3) / 4);
        std::memcpy(&w[at], data.data(), data.size());
        return w;
    }
    uint32_t pointer() const { return slot->table == Notify ? 2 : 1; }
};
using List = std::vector<Record>;
SoundTables (*g_tables)() = nullptr;
std::array<addr, kTables> g_table{};
std::array<addr, std::size(kSlots)> g_real{};
std::array<std::string, std::size(kSlots)> g_names;        // their own memory: no other name is the same pointer
List g_original, g_native, g_again;
List* g_list = nullptr;
uint32_t g_thread = 0;
bool g_passing = false;                                    // a question is on its way to DirectSound
addr g_room = 0;
uint32_t g_room_bytes = 0;
std::set<std::pair<size_t, size_t>> g_excused;             // call and word

uint32_t bytes_of_data(const Slot& s, const uint32_t* a) {
    if (s.table == Notify) return a[0] * 8;
    return s.index == 12 && s.table == Spatial ? 64 : s.index == 10 && s.table == Listener ? 64 : 0;
}
uint32_t send(addr method, std::span<const uint32_t> stack, Regs* r) {
    CpuState f{};
    run_guest(method, f, stack);
    if (r) r->eax = f.r.eax;
    return f.r.eax;
}
bool is_open(const Record& r) { // the answer depends on a call that DirectSound has not got yet
    return std::ranges::any_of(*g_list, [&](const Record& o) { return !o.slot->asks() && o.arguments[0] == r.arguments[0] && o.slot->touches & r.slot->touches; });
}
void ask(Call& c, const Slot& s, addr real) {
    Record r{&s, {}, {}, {}, 0};
    std::copy_n(c.args, s.arguments + 1, r.arguments.begin());
    const auto place = [&](uint32_t i) { return r.arguments[1 + s.first_answer + i]; };
    const size_t at = g_list->size();
    if (g_list != &g_original && at < g_original.size() && g_original[at].slot == &s && g_original[at].words() == r.words()) {
        const Record& known = g_original[at];
        for (uint32_t i = 0; i < s.answers; ++i) if (place(i)) ref<uint32_t>(place(i)) = known.answers[i];
        c.r.eax = known.result;
        g_list->push_back(known);
        return;
    }
    if (g_list == &g_original && is_open(r)) {             // ends the comparison: the observer sees the name of the real call
        send(real, {c.args, s.arguments + 1}, &c.r);
        return;
    }
    g_passing = true;
    r.result = send(real, {c.args, s.arguments + 1}, &c.r);
    g_passing = false;
    for (uint32_t i = 0; i < s.answers; ++i) if (place(i)) r.answers[i] = ref<uint32_t>(place(i));
    g_list->push_back(std::move(r));
}
void on_call(Call& c) {
    const size_t n = size_t(std::ranges::find_if(g_names, [&](const std::string& s) { return s.data() == c.name; }) - g_names.begin());
    const Slot& s = kSlots[n];
    if (!g_list || current_thread_id() != g_thread) { send(g_real[n], {c.args, s.arguments + 1}, &c.r); return; }
    if (s.asks()) { ask(c, s, g_real[n]); return; }
    Record r{&s, {}, {}, {}, 0};
    std::copy_n(c.args, s.arguments + 1, r.arguments.begin());
    if (const addr from = r.arguments[r.pointer()]; from) {
        const uint32_t bytes = bytes_of_data(s, c.args + 1);
        r.data.assign(ptr<uint8_t>(from), ptr<uint8_t>(from) + bytes);
    }
    g_list->push_back(std::move(r));
    c.r.eax = 0;                                           // DS_OK
}
void replay(const Record& r) {
    std::array<uint32_t, kMost> stack = r.arguments;
    if (!r.data.empty()) {
        if (r.data.size() > g_room_bytes) { g_room_bytes = uint32_t(r.data.size()) * 2; g_room = alloc(g_room_bytes); }
        std::memcpy(ptr(g_room), r.data.data(), r.data.size());
        stack[r.pointer()] = g_room;
    }
    const uint32_t result = send(g_real[size_t(r.slot - kSlots)], {stack.data(), r.slot->arguments + 1}, nullptr);
    static std::set<const Slot*> refused;                  // the game does it, too: axes of length 0 before a level has a listener
    if (result && refused.insert(r.slot).second) log::warn(log::Cat::Compat, "DirectSound refuses {} with {:#x}, but in the comparison both functions were told 0", r.slot->name, result);
}
std::string text(const Record& r) {
    constexpr size_t kShown = 12;
    const std::vector<uint32_t> words = r.words();
    std::string s = std::string(r.slot->name) + "(";
    for (size_t i = 0; i < std::min(words.size(), kShown); ++i) s += std::format("{}{:x}", i ? " " : "", words[i]);
    return s + (words.size() > kShown ? " ...)" : ")");
}
} // namespace

void compare_sound_calls(SoundTables (*tables)()) { g_tables = tables; }

namespace sound_calls {
void begin() {
    g_original.clear();
    g_native.clear();
    g_excused.clear();
    const SoundTables t = g_tables ? g_tables() : SoundTables{};
    if (!t.buffer) return;
    static const auto thunks = [] {
        std::array<addr, std::size(kSlots)> made{};
        for (size_t i = 0; i < made.size(); ++i) made[i] = make_thunk((g_names[i] = std::string("DirectSound::") + kSlots[i].name).data(), &on_call, (kSlots[i].arguments + 1) * 4);
        return made;
    }();
    g_table = {t.buffer, t.spatial, t.listener, t.notify};
    g_thread = current_thread_id();
    for (size_t i = 0; i < thunks.size(); ++i) g_real[i] = ref<addr>(g_table[kSlots[i].table] + kSlots[i].index * 4);
    g_list = &g_original;
    for (size_t i = 0; i < thunks.size(); ++i) ref<addr>(g_table[kSlots[i].table] + kSlots[i].index * 4) = thunks[i];
}
void second() { if (g_list) g_list = &g_native; }
void again() {
    if (!g_list) return;
    g_again.clear();
    g_list = &g_again;
}
uint32_t excuse() {
    uint32_t bytes = 0;
    if (g_again.size() != g_original.size()) return 0;
    for (size_t i = 0; i < g_original.size(); ++i) {
        const auto a = g_original[i].words(), b = g_again[i].words();
        if (g_original[i].slot != g_again[i].slot || a.size() != b.size()) return bytes;
        for (size_t k = 0; k < a.size(); ++k) if (a[k] != b[k] && g_excused.emplace(i, k).second) bytes += 4;
    }
    return bytes;
}
std::optional<std::string> difference() {
    for (size_t i = 0; i < std::max(g_original.size(), g_native.size()); ++i) {
        if (i >= g_native.size()) return std::format("sound call {} is missing: {}", i + 1, text(g_original[i]));
        if (i >= g_original.size()) return std::format("sound call {} is one too many: {}", i + 1, text(g_native[i]));
        const auto a = g_original[i].words(), b = g_native[i].words();
        bool same = g_original[i].slot == g_native[i].slot && a.size() == b.size();
        for (size_t k = 0; same && k < a.size(); ++k) same = a[k] == b[k] || b[k] == kUndefined || g_excused.contains({i, k});
        if (!same) return std::format("sound call {}: {} instead of {}", i + 1, text(g_native[i]), text(g_original[i]));
    }
    return std::nullopt;
}
uint32_t count() { return uint32_t(g_original.size()); }
void finish() {
    if (!g_list) return;
    g_list = nullptr;
    for (size_t i = 0; i < std::size(kSlots); ++i) ref<addr>(g_table[kSlots[i].table] + kSlots[i].index * 4) = g_real[i];
    for (const Record& r : g_original) if (!r.slot->asks()) replay(r);
}
bool takes_part(const char* name) { return g_passing || std::ranges::any_of(g_names, [name](const std::string& s) { return s.data() == name; }); }
} // namespace sound_calls
} // namespace xmn::port
