// Keyboard, mouse and pads that exist only in the memory of the game: objects with the function tables of DirectInput 8, whose answers are set
// here. So both versions of the functions that read and drive devices can run beside each other, which is impossible with the real ones.
#include "lab.h"
#include "menus/original_input.h"
#include <array>
#include <cstring>
#include <string>

using namespace xmn;
using namespace xmn::menus;
using namespace xmn::menus::input;
namespace own = xmn::menus::input::original;

// ---- the functions of the objects, 32-bit code -----------------------------------------------------------------------------------------
// An object: 0 table, 4 answers[32], 84 calls[32], 104 count of notes, 108 notes[64], 208 state, 318 number of children, 31c next one, 320 children.
asm(R"(
.pushsection .rodata
.code32
.globl lab_code, lab_code_end
lab_code:
.macro answer slot
    movl 4+4*\slot(%eax), %eax
.endm
.macro note from
    movl 0x104(%eax), %ecx
    andl $63, %ecx
    movl \from, 0x108(%eax,%ecx,4)
    incl 0x104(%eax)
.endm
.macro begin name, slot
.globl lab_\name
lab_\name:
    movl 4(%esp), %eax
    incl 0x84+4*\slot(%eax)
.endm
begin release, 2
    answer 2
    ret $4
begin acquire, 7                      # makes the device answer again
    cmpl $0, 4+4*7(%eax)
    jl 1f
    movl $0, 4+4*9(%eax)
    movl $1, 4+4*25(%eax)
1:  answer 7
    ret $4
begin unacquire, 8
    answer 8
    ret $4
begin poll, 25
    answer 25
    ret $4
begin state, 9
    cmpl $0, 4+4*9(%eax)
    jl 1f
    pushl %esi
    pushl %edi
    movl 16(%esp), %ecx
    movl 20(%esp), %edi
    leal 0x208(%eax), %esi
    rep movsb
    popl %edi
    popl %esi
1:  answer 9
    ret $12
begin format, 11
    movl 8(%esp), %edx
    note %edx
    answer 11
    ret $8
begin level, 13
    movl 12(%esp), %edx
    note %edx
    answer 13
    ret $12
begin property, 6
    movl 8(%esp), %edx
    note %edx
    movl 12(%esp), %edx
    pushl %ebx
    .irp at, 0, 4, 8, 12, 16, 20
    movl \at(%edx), %ebx
    note %ebx
    .endr
    popl %ebx
    answer 6
    ret $12
.macro note_effect
    pushl %ebx
    .irp at, 0, 4, 8, 12, 16, 20, 24, 28, 40, 44, 52
    movl \at(%edx), %ebx
    note %ebx
    .endr
    pushl %edx
    movl 36(%edx), %edx               # directions
    movl (%edx), %ebx
    note %ebx
    movl 4(%edx), %ebx
    note %ebx
    movl (%esp), %edx
    movl 48(%edx), %edx               # strength
    movl (%edx), %ebx
    note %ebx
    popl %edx
    popl %ebx
.endm
begin parameters, 6
    movl 8(%esp), %edx
    note_effect
    movl 12(%esp), %edx
    note %edx
    answer 6
    ret $12
begin effect, 18
    movl 12(%esp), %edx
    note_effect
    movl 32(%edx), %edx               # axes
    pushl %ebx
    movl (%edx), %ebx
    note %ebx
    movl 4(%edx), %ebx
    note %ebx
    popl %ebx
    movl 16(%esp), %edx
    movl 0x320(%eax), %ecx
    movl %ecx, (%edx)
    answer 18
    ret $20
begin stop, 8
    answer 8
    ret $4
begin device, 3                       # the next child; its GUID is noted
    movl 8(%esp), %edx
    movl (%edx), %edx
    note %edx
    cmpl $0, 4+4*3(%eax)
    jl 1f
    movl 0x31c(%eax), %ecx
    incl 0x31c(%eax)
    movl 0x320(%eax,%ecx,4), %ecx
    movl 12(%esp), %edx
    movl %ecx, (%edx)
1:  answer 3
    ret $16
.macro tell function, context         # for each entry of the list in the state: its address
    pushl %ebx
    pushl %esi
    movl 12(%esp), %esi
    xorl %ebx, %ebx
2:  cmpl 0x208(%esi), %ebx
    jge 3f
    pushl \context+8(%esp)
    pushl 0x20c(%esi,%ebx,4)
    call *\function+16(%esp)
    incl %ebx
    jmp 2b
3:  popl %esi
    popl %ebx
    movl 4(%esp), %eax
.endm
begin devices, 4                      # this, class, function, context, flags
    tell 12, 16
    answer 4
    ret $20
begin axes, 4                         # this, function, context, flags
    movl 0x318(%eax), %edx
    movl 8(%esp), %ecx
    pushl %ebx
    pushl %esi
    pushl %edi
    movl %eax, %esi
    movl %ecx, %edi
    xorl %ebx, %ebx
2:  cmpl 0x318(%esi), %ebx
    jge 3f
    pushl 24(%esp)
    pushl 0x324(%esi,%ebx,4)
    call *%edi
    incl %ebx
    jmp 2b
3:  popl %edi
    popl %esi
    popl %ebx
    movl 4(%esp), %eax
    answer 4
    ret $16
.globl lab_create
lab_create:                           # DirectInput8Create
    movl 16(%esp), %edx
    movl $0x11223344, (%edx)
.globl lab_create_end
lab_create_end:
    xorl %eax, %eax
    ret $20
lab_code_end:
.code64
.popsection
)");
#define LAB_CODE(name) extern "C" const uint8_t lab_##name[];
LAB_CODE(code) LAB_CODE(code_end) LAB_CODE(release) LAB_CODE(acquire) LAB_CODE(unacquire) LAB_CODE(poll) LAB_CODE(state) LAB_CODE(format) LAB_CODE(level) LAB_CODE(property) LAB_CODE(parameters)
LAB_CODE(effect) LAB_CODE(stop) LAB_CODE(device) LAB_CODE(devices) LAB_CODE(axes) LAB_CODE(create) LAB_CODE(create_end)
#undef LAB_CODE

namespace {
struct Fake {
    addr table;
    int32_t answers[32];
    uint32_t calls[32], note_count, notes[64];
    union { uint8_t state[0x110]; struct { uint32_t count; addr all[16]; } list; };
    uint32_t child_count, next_child;
    addr children[16];
};
static_assert(offsetof(Fake, state) == 0x208 && offsetof(Fake, children) == 0x320);
FILE* out;
addr code;
template <class T> T* room(uint32_t n = 1) { return static_cast<T*>(std::memset(zge::original::c_malloc(uint32_t(sizeof(T)) * n), 0, sizeof(T) * n)); }
char* text(const std::string& s) { return std::strcpy(room<char>(uint32_t(s.size()) + 1), s.c_str()); }
addr place(const uint8_t* label) { return code + addr(label - lab_code); }
Fake* fake(std::initializer_list<std::pair<uint32_t, const uint8_t*>> functions) {
    auto* const table = room<addr>(32);
    for (const auto& [slot, label] : functions) table[slot] = place(label);
    auto* const f = room<Fake>();
    f->table = guest::to_guest(table);
    return f;
}
Fake* fake_device() {
    return fake({{2, lab_release}, {4, lab_axes}, {6, lab_property}, {7, lab_acquire}, {8, lab_unacquire}, {9, lab_state}, {11, lab_format}, {13, lab_level}, {18, lab_effect}, {25, lab_poll}});
}
Fake* fake_effect() { return fake({{2, lab_release}, {6, lab_parameters}, {8, lab_stop}}); }
struct Kit { Fake *library, *keyboard, *mouse, *pads[4], *effects[4]; } kit;

void show(const char* what, const Fake* f) {
    std::fprintf(out, "  %s calls", what);
    for (uint32_t i = 0; i < 32; ++i) if (f->calls[i]) std::fprintf(out, " %u:%u", i, f->calls[i]);
    std::fprintf(out, " notes %u", f->note_count);
    for (uint32_t i = 0; i < std::min(f->note_count, 64u); ++i) std::fprintf(out, " %x", f->notes[i]);
    std::fputc('\n', out);
}
void show_kit(const char* when) {
    std::fprintf(out, "%s\n", when);
    show("library", kit.library), show("keyboard", kit.keyboard), show("mouse", kit.mouse);
    for (const Fake* f : kit.pads) show("pad", f);
    for (const Fake* f : kit.effects) show("effect", f);
}
int which(addr object) {                                    // addresses differ from run to run
    for (int i = 0; i < 4; ++i) if (object == guest::to_guest(kit.pads[i])) return i; else if (object == guest::to_guest(kit.effects[i])) return i + 10;
    return object ? 99 : -1;
}
uint32_t sum(const void* p, size_t bytes) { uint32_t h = 2166136261u; for (size_t i = 0; i < bytes; ++i) h = (h ^ static_cast<const uint8_t*>(p)[i]) * 16777619u; return h; }
void show(const Devices* d) {
    std::fprintf(out, "  keys %x %x %x mouse %x %x %x pads %x %x %x there %x waits %d ready %d", sum(d->keys_now, 256), sum(d->keys_before, 256), sum(d->keys_held, 256), sum(&d->mouse_now, 0x14), sum(&d->mouse_before, 0x14),
        sum(&d->mouse_held, 0x14), sum(d->pads_now, sizeof d->pads_now), sum(d->pads_before, sizeof d->pads_before), sum(d->pads_held, sizeof d->pads_held), d->pads_there, d->waits_for_release, d->is_ready);
    std::fprintf(out, " mouse %d %d %d\n ", d->mouse_now.x, d->mouse_now.y, d->mouse_now.wheel);
    for (int i = 0; i < 10; ++i)
        std::fprintf(out, " %d:%d/%d/%d/%u/%x/%x/'%s'/%x/%x", i, d->is_found[i], which(d->pads[i]), which(d->effects[i]), d->force_axes[i], d->force_steps[i][0], d->force_steps[i][1], d->names[i], d->instances[i].words[0],
            d->products[i].words[0]);
    std::fputc('\n', out);
}
void show(const ControlTable& t) {
    std::fprintf(out, "  table %u", t.count);
    for (uint32_t a = 0; a < t.count; ++a) for (const input::Place& p : t.places[a]) if (p.device) std::fprintf(out, " %u:%u/%x=%.9g", a, p.device, p.code, double(p.value));
    std::fputc('\n', out);
}

template <class R, class... A> R tell(const char* name, A... a) { return port::Original<R(A...)>::call(menu_lab::at(name), port::Convention::Thiscall, a...); }
template <class R, class... A> R call(const char* name, A... a) { return port::Original<R(A...)>::call(menu_lab::at(name), port::Convention::Cdecl, a...); }

DeviceInstance* instance(uint32_t number, uint32_t product, const char* name) {
    auto* const i = room<DeviceInstance>();
    i->bytes = sizeof *i;
    i->instance = {{0x1000 + number, 2, 3, 4}};
    i->product = {{product, 0, 0, 0x44495650}};
    std::strcpy(i->name, name);
    return i;
}
AxisInstance* axis(uint32_t id, bool has_force, uint32_t steps) {
    auto* const a = room<AxisInstance>();
    a->id = id, a->flags = has_force, a->force_steps = steps;
    return a;
}
void connect(std::initializer_list<const DeviceInstance*> all) {
    kit.library->list.count = 0;
    for (const DeviceInstance* i : all) kit.library->list.all[kit.library->list.count++] = guest::to_guest(i);
}

Devices* make_devices() {
    auto* const d = room<Devices>();
    tell<Devices*>("Devices::construct", d);
    show(d);
    return d;
}
void look_for_pads(Devices* d) {
    kit.keyboard = fake_device(), kit.mouse = fake_device();
    for (int i = 0; i < 4; ++i) kit.pads[i] = fake_device(), kit.effects[i] = fake_effect(), kit.pads[i]->children[0] = guest::to_guest(kit.effects[i]);
    kit.library = fake({{2, lab_release}, {3, lab_device}, {4, lab_devices}});
    const DeviceInstance* const pads[] = {instance(0, 0x028e045e, "Pad with two motors"), instance(1, 0xc216046d, "Pad without motors, whose name is so long that only the first hundred letters of it fit into the room that the game has for it"),
        instance(2, 0xc21a046d, "Wheel"), instance(3, 0xc211046d, "Late")};
    const auto axes = [](int pad, std::initializer_list<const AxisInstance*> all) { for (const AxisInstance* a : all) kit.pads[pad]->children[1 + kit.pads[pad]->child_count++] = guest::to_guest(a); };
    axes(0, {axis(0x102, true, 0xffff), axis(0x202, true, 0x7fff), axis(0x302, true, 1), axis(0x402, false, 5)});
    axes(1, {axis(0x102, false, 0), axis(0x202, false, 0)});
    axes(2, {axis(0x102, true, 10000)});
    axes(3, {axis(0x102, true, 0xff)});
    // The pads are found first, then keyboard and mouse are made.
    int next = 0;
    for (Fake* f : {kit.pads[0], kit.pads[1], kit.pads[2], kit.keyboard, kit.mouse, kit.pads[3]}) kit.library->children[next++] = guest::to_guest(f);
    connect({pads[0], pads[1], pads[2]});
    d->library = guest::to_guest(kit.library);
    d->window = 0x1234;
    tell<void>("Devices::find", d, uint32_t(true));
    show_kit("found"), show(d);
    connect({pads[0], pads[1], pads[2], pads[3]});          // a new one is only taken when it may be added
    tell<void>("Devices::find", d, uint32_t(false));
    show_kit("not added"), show(d);
    tell<void>("Devices::find", d, uint32_t(true));
    show_kit("added"), show(d);
    connect({pads[1], pads[3]});                            // two are gone: the others move up
    for (PadState& s : d->pads_now) s.axes[0] = 5;
    tell<void>("Devices::find", d, uint32_t(true));
    show_kit("gone"), show(d);
    connect({pads[0], pads[1], pads[3]});                   // one is back but cannot be opened
    kit.library->answers[3] = -1;
    tell<void>("Devices::find", d, uint32_t(true));
    show_kit("refused"), show(d);
    kit.library->answers[3] = 0;
    kit.library->children[next] = guest::to_guest(kit.pads[0]);
    tell<void>("Devices::find", d, uint32_t(true));
    show_kit("back"), show(d);
}
void questions(Devices* d) {
    std::fprintf(out, "pads %u", tell<uint32_t>("Devices::pad_count", d));
    for (int i = -1; i < 11; ++i) std::fprintf(out, " %d", which(tell<addr>("Devices::pad", d, i)));
    for (uint32_t i = 0; i < 4; ++i) std::fprintf(out, " %d %s", tell<bool>("Devices::has_force", d, i), tell<const char*>("Devices::product_of", d, i));
    std::fputc('\n', out);
    for (uint32_t pad = 0; pad < 4; ++pad)
        for (const auto& [right, left] : {std::pair{0xffffu, 0u}, {0u, 0xffffu}, {0x8000u, 0x4000u}, {1u, 1u}, {0u, 0u}, {12345u, 54321u}}) tell<void>("Devices::vibrate", d, pad, right, left);
    show_kit("vibrated");
}
void names(Devices* d) {
    tell<void>("Devices::name_mouse", d, text("left"), text("right"), text("middle"), text("button %s"), text("axis %s"), text("up"), text("down"));
    tell<void>("Devices::name_pads", d, text("<%s>"), text("cross %s"), text("no. %s"));
    for (uint32_t k = 0; k < 256; k += 5) tell<void>("Devices::name_key", d, k, text("key " + std::to_string(k)));
    for (uint32_t device = 0; device < 14; ++device)
        for (uint32_t c = 0; c < 0x105; ++c) {
            if (device != 1 && c > 0x35) break;
            const char* const name = tell<const char*>("Devices::name_of", d, device, c);
            std::fprintf(out, " %s", name ? name : "(0)");
        }
    for (uint32_t c : {0xffffu, ~0u}) std::fprintf(out, " %d", tell<const char*>("Devices::name_of", d, 1u, c) == nullptr);
    std::fputc('\n', out);
}
Controls* controls() {
    auto* const made = room<guest::Ptr<Controls>>();
    tell<uint32_t>("Devices::new_controls", static_cast<Devices*>(nullptr), made);
    Controls* const c = made->get();
    std::fprintf(out, "controls %d %d %d %.9g %.9g %.9g\n", c->only_cleared, c->centres_pointer, c->smooths_mouse, double(c->mouse_factor), double(c->mouse_limit), double(c->kept));
    c->centres_pointer = 0;
    return c;
}
void fill(ControlTable* t, uint32_t from) {
    const auto set = [t](uint32_t a, uint32_t p, uint32_t device, uint32_t code_) { tell<void>("ControlTable::set", t, a, p, device, code_); };
    for (uint32_t a = 4; a < 0x1c; ++a) set(a, 0, 1, from + a), set(a, 1, 3, 1 + (a * 7 + from) % 0x31), set(a, 3, 2, (a + from) % 12);
    for (uint32_t k = 0; k < 8; ++k) tell<void>("ControlTable::add", t, 5u, 4 + k % 3, 1 + k * 3);
    set(3, 5, 15, 7), set(30, 4, 12, 2);
    auto* const device = room<uint32_t>(2);
    for (uint32_t a = 0; a < 32; ++a) {
        tell<void>("ControlTable::first_of", t, a, device, device + 1);
        std::fprintf(out, " %u/%x", device[0], device[1]);
        tell<void>("ControlTable::look_up", t, a, a % 6, device, device + 1);
        std::fprintf(out, " %u/%x", device[0], device[1]);
    }
    tell<void>("ControlTable::first_of", t, 5u, static_cast<uint32_t*>(nullptr), static_cast<uint32_t*>(nullptr));
    tell<void>("ControlTable::look_up", t, 5u, 1u, static_cast<uint32_t*>(nullptr), static_cast<uint32_t*>(nullptr));
    std::fputc('\n', out);
}
uint32_t dice() { static uint32_t seed = 1; seed = seed * 214013 + 2531011; return seed >> 16 & 0x7fff; }
void change_states(int round) {
    for (uint8_t& k : reinterpret_cast<uint8_t(&)[256]>(kit.keyboard->state)) k = dice() % 5 ? 0 : 0x80;
    auto& m = reinterpret_cast<MouseState&>(kit.mouse->state);
    m.x = round % 4 ? int32_t(dice() % 401) - 200 : 0, m.y = round % 3 ? int32_t(dice() % 2001) - 1000 : 0, m.wheel = int32_t(dice() % 5) - 2;
    for (uint8_t& b : m.buttons) b = dice() % 3 ? 0 : 0x80;
    for (Fake* f : kit.pads) {
        auto& p = reinterpret_cast<PadState&>(f->state);
        for (int32_t& a : p.axes) a = int32_t(dice() % 2001) - 1000;
        for (int32_t& a : p.sliders) a = int32_t(dice() % 2001) - 1000;
        for (uint32_t& a : p.directions) a = dice() % 3 ? dice() % 36001 : ~0u;
        for (uint8_t& b : p.buttons) b = dice() % 3 ? 0 : 0x80;
    }
}
void values(Devices* d) {
    std::fprintf(out, "  mouse");
    for (uint32_t c = 0; c < 13; ++c) std::fprintf(out, " %.9g", double(tell<float>("Devices::mouse_value", d, c, c % 2)));
    std::fprintf(out, " pads");
    for (uint32_t pad = 0; pad < 4; ++pad)
        for (uint32_t c = 0; c < 0x33; ++c) std::fprintf(out, " %.9g %.9g", double(tell<float>("Devices::pad_value", d, pad, c)), double(tell<float>("Devices::pad_value_before", d, pad, c)));
    for (uint32_t c = 0; c < 22; ++c) std::fprintf(out, " %d", port::Original<int32_t(const PadState*, uint32_t)>::call(menu_lab::at("part_of"), port::Convention::Stdcall, &d->pads_now[0], c));
    for (uint32_t k = 0; k < 256; k += 17) std::fprintf(out, " %u%u", tell<uint32_t>("Devices::is_down", d, k), tell<uint32_t>("Devices::was_down", d, k));
    std::fputc('\n', out);
}
void read_all(Devices* d) {
    Controls *const a = controls(), *const b = controls();
    fill(&a->table, 0x10), fill(&b->table, 0x20);
    constexpr int32_t kLost = own::kLost, kNotAcquired = own::kNotAcquired;
    for (int round = 0; round < 60; ++round) {
        if (round % 7 != 6) change_states(round);           // sometimes everything stays as it is
        if (round == 5) d->smooths_mouse = 1;
        if (round == 8) tell<void>("Devices::set_dead_zone", d, 0.25f), std::fprintf(out, "dead zone %d\n", d->dead_zone);
        if (round == 12) a->smooths_mouse = b->smooths_mouse = 1, a->kept = 0.4f, a->mouse_limit = 0.9f, b->mouse_factor = 1.7f;
        if (round == 10 || round == 20 || round == 33) tell<void>("Devices::use", d, 0u, round == 20 ? b : a), tell<void>("Devices::use", d, 1u, b);
        const auto fail = [](Fake* f, int32_t error, bool for_ever) { f->answers[9] = f->answers[25] = error, f->answers[7] = for_ever ? error : 0; };
        Fake* const all[] = {kit.keyboard, kit.mouse, kit.pads[0], kit.pads[1], kit.pads[3]};
        if (round >= 25 && round < 55) {
            Fake* const f = all[round % 5];
            fail(f, round % 2 ? kLost : kNotAcquired, round % 4 > 1);
            if (round % 6 == 5) f->answers[25] = 0;         // looks well, but does not tell its state
        }
        if (round == 57) d->mouse = 0;
        tell<void>("Devices::read", d);
        std::fprintf(out, "read %d\n", round);
        show(d), show(a->table), show(b->table);
        std::fprintf(out, "  strongest");
        for (uint32_t i = 0; i < 0x20; ++i) std::fprintf(out, " %.9g", double(tell<float>("ControlTable::strongest", &a->table, i)));
        std::fputc('\n', out);
        if (round % 3 == 0 || round > 55) values(d);
    }
    d->mouse = guest::to_guest(kit.mouse);
    show_kit("read");
}
void players(Devices* d) {                                  // what the game asks, with these devices instead of the real ones
    guest::Ptr<Devices>& real = guest::ref<guest::Ptr<Devices>>(0x8e0470);
    Devices* const before = real.get();
    const uint32_t pads_before = own::pads_before();
    real = zge::ptr_to(d);
    auto* const packet = room<Packet>();
    for (int round = 0; round < 40; ++round) {
        change_states(round);
        d->least_strength = round % 2 ? 0 : 0.5f;
        call<int32_t>("read_pad", round % 2 + 1, packet);
        std::fprintf(out, "packet %x", packet->buttons);
        for (uint8_t t : packet->triggers) std::fprintf(out, " %x", t);
        for (int32_t s : packet->sticks) std::fprintf(out, " %d", s);
        std::fputc('\n', out);
    }
    d->least_strength = 0;
    auto* const abilities = room<PadAbilities>();
    auto* const vibration = room<Vibration>();
    auto* const two = room<uint32_t>(2);
    for (int32_t handle = 1; handle < 5; ++handle) {
        *abilities = {}, *vibration = {7, {}, 0x9000, 0x3000};
        call<void>("abilities_of", handle, abilities);
        call<int32_t>("send", handle, vibration);
        std::fprintf(out, "pad %d %x %x %u", handle, abilities->is_there, abilities->right, vibration->state);
        for (uint32_t kind = 0; kind < 2; ++kind) std::fprintf(out, " %d %x", call<int32_t>("open_pad", kind, uint32_t(handle) + 1, 0u, 0u), call<uint32_t>("pads_there", kind));
        d->pads_there = uint32_t(handle * 5);
        call<void>("look_for_changes", 0u, two, two + 1);
        std::fprintf(out, " %x %x\n", two[0], two[1]);
    }
    // The pads that the game has now go on with these devices for a while.
    sidecar::WindowState& w = own::window_state();
    const sidecar::WindowState window_before = w;
    const uint32_t mode_before = own::mode_of_main_program();
    const uint8_t focus_before = own::pad_has_focus(), runs_before = own::front_end_runs(), lost_before = own::any_device_is_lost();
    own::any_device_is_lost() = 0;
    PlayerPad* const p = call<PlayerPad*>("pad_of", 0u);
    std::fprintf(out, "pads of players %d %d number %d vibrates %d\n", p != nullptr, call<PlayerPad*>("pad_of", 9u) == nullptr, call<int32_t>("number_of", p), call<bool>("can_vibrate", p));
    auto* const of_pad = room<Controls>();
    tell<Controls*>("Controls::construct", of_pad);
    of_pad->centres_pointer = 0;
    for (uint32_t row = 4; row < 0x1c; ++row) of_pad->table.set(row, 0, FirstPad, 1 + (row * 5) % 0x31), of_pad->table.set(row, 1, Mouse, row % 12);
    const guest::Ptr<Controls> wolverine = own::hero_controls().wolverine, nightcrawler = own::hero_controls().nightcrawler;
    for (int round = 0; round < 90; ++round) {
        change_states(round);
        if (round == 0) d->controls[0] = zge::ptr_to(of_pad);
        own::hero_controls().wolverine = round >= 30 && round < 60 ? zge::ptr_to(of_pad) : wolverine;
        own::hero_controls().nightcrawler = round >= 60 ? zge::ptr_to(of_pad) : nightcrawler;
        if (round % 5 < 2) reinterpret_cast<MouseState&>(kit.mouse->state) = {};
        w.wheel_moves_choice = round % 7 == 1, w.accept_presses_fourth = round % 11 == 2, w.repeats_last_step = round % 13 > 7, w.accept_presses_start = round % 6 == 3;
        w.types_text = round % 10 > 6, w.key_was_typed = round % 4 != 0, w.has_popup = round % 8 == 7;
        own::mode_of_main_program() = round % 13 == 9 ? 9 : round % 13 == 10 ? 1 : 0;
        own::pad_has_focus() = round % 17 == 16, own::leaves_page() = 1;
        own::front_end_runs() = round > 40 && round < 50;
        d->pads_there = 0;
        if (round == 20) call<void>("vibrate", p, 0x8000u, 0xc000u, 300u, 0u);
        if (round == 45) call<void>("vibrate", p, 0x4000u, 0u, 0u, 0u);
        if (round == 50) call<void>("vibrate", p, 0u, 0u, 0u, 0u);
        if (round == 70) call<void>("vibrate", p, 0xffffu, 0xffffu, 1000u, 3u);
        if (round == 80) own::any_device_is_lost() = 1;         // until the space bar is pressed
        const uint32_t clock = guest::ref<uint32_t>(0x49cf1fc);
        guest::ref<uint32_t>(0x49cf1fc) = clock + uint32_t(round) * 16;
        call<int>("update_devices");
        guest::ref<uint32_t>(0x49cf1fc) = clock;
        std::fprintf(out, "player held %x changed %x released %x motors %x %x values %x device %x\n", p->held, p->changed, p->released, p->right, p->left, sum(&p->values, sizeof p->values),
            sum(&p->device->buttons, offsetof(PadDevice, abilities) - offsetof(PadDevice, buttons)));
        for (float v : {p->values.sticks[0], p->values.sticks[1], p->values.sticks[2], p->values.sticks[3], p->values.trigger0, p->values.trigger5}) std::fprintf(out, " %.9g", double(v));
        std::fputc('\n', out);
    }
    show_kit("played");
    w = window_before;
    own::mode_of_main_program() = mode_before, own::pad_has_focus() = focus_before, own::front_end_runs() = runs_before, own::any_device_is_lost() = lost_before;
    own::hero_controls().wolverine = wolverine, own::hero_controls().nightcrawler = nightcrawler;
    PlayerPad* const more = call<PlayerPad*>("new_pad", 5u);
    std::fprintf(out, "new pad %u %x number %d\n", more->player, more->flags, more->device->number);
    call<int>("delete_pad", more);

    // The table of keys depends on the first pad.
    auto* const actions = room<input::Action>(20);
    for (uint32_t product : {0u, 0x028e045eu, 0x0007045eu, 0xc208046du, 0xc211046du, 0xc216046du, 0xc218046du, 0xc21a046du, 0x12345678u}) {
        d->products[0] = {{product, 0, 0, product ? 0x44495650u : 0}};
        std::memcpy(reinterpret_cast<uint8_t*>(&d->products[0]) + 8, product ? "\0\0PIDVID" : "\0\0\0\0\0\0\0\0", 8);
        for (uint32_t page = 0; page < 5; ++page) std::fprintf(out, " %x", call<addr>("default_actions", page));
        call<void>("copy_actions", actions, call<const input::Action*>("default_actions", 1u + product % 3), 9u);
        std::fprintf(out, " %x\n", sum(actions, sizeof(input::Action) * 13));
    }
    real = zge::ptr_to(before);
    own::pads_before() = pads_before;
}
void settings() {
    auto* const folder = room<char>(64);
    auto* const name = room<char>(64);
    for (const char* path : {"a\\b\\c", "c", "a\\", "", "\\x", "folder\\a name that is longer than its room"}) {
        std::strcpy(folder, "?"), std::strcpy(name, "?");
        const bool r = port::Original<bool(void*, const char*, char*, uint32_t, char*, uint32_t)>::call(menu_lab::at("split_path"), port::Convention::Thiscall, static_cast<void*>(nullptr), text(path), folder, 3u, name, 20u);
        std::fprintf(out, "path %d '%s' '%s'\n", r, folder, r ? name : "");
    }
    for (const char* path : {"a.txt", "a", "a.b.c", ""}) std::strcpy(name, path), call<void>("set_extension", static_cast<const char*>(text("dat")), name), std::fprintf(out, "extension %s\n", name);
    auto* const f = room<TextFile>();
    auto* const lines = room<guest::Ptr<char>>(4);
    const char* const kLines[] = {"ONE=first", "ON=second", "TWO", "ONE=third"};
    for (int i = 0; i < 4; ++i) lines[i] = zge::ptr_to(text(kLines[i]));
    *f = {lines[0], zge::ptr_to(lines), 40, 4};
    for (const char* t : {"ONE", "ON", "TWO", "", "O", "THREE"}) { const char* const found = call<const char*>("find_text", f, static_cast<const char*>(text(t))); std::fprintf(out, "text '%s' %s\n", t, found ? found : "(0)"); }
    f->count = 0;
    std::fprintf(out, "text %d %d\n", call<const char*>("find_text", f, static_cast<const char*>(text("ONE"))) == nullptr, call<const char*>("find_text", static_cast<TextFile*>(nullptr), static_cast<const char*>(text("ONE"))) == nullptr);
    auto* const modes = room<DisplayMode>(4);
    modes[0] = {640, 480, 60, 5}, modes[1] = {640, 480, 60, -5}, modes[2] = {1024, 768, 75, 5}, modes[3] = {640, 512, 60, 5};
    for (int a = 0; a < 4; ++a) for (int b = 0; b < 4; ++b) std::fprintf(out, " %d", call<int32_t>("compare_modes", modes + a, modes + b));
    auto* const all = room<DisplayModes>();
    all->all = zge::ptr_to(static_cast<const DisplayMode*>(modes)), all->count = 4;
    for (const auto& [w, h] : {std::pair{640u, 480u}, {640u, 512u}, {320u, 240u}, {1024u, 512u}, {1024u, 768u}}) std::fprintf(out, " %d", tell<bool>("DisplayModes::has", all, w, h, 0u, 0u));
    for (uint32_t k = 0; k < 256; ++k) std::fprintf(out, "%d", call<bool>("is_key_without_name", k));
    uint32_t& hero = own::next_hero();
    const uint32_t before = hero;
    for (hero = 0; hero < 10; ++hero) std::fprintf(out, " page %u", call<uint32_t>("key_page_of_hero"));
    hero = before;
    const int32_t speed = own::mouse_sensitivity();
    for (int32_t s : {0, 1, 5, 50, 100, -7}) own::mouse_sensitivity() = s, call<void>("set_mouse_speed"), std::fprintf(out, " speed %.9g", double(own::devices()->mouse_scale));
    own::mouse_sensitivity() = speed, call<void>("set_mouse_speed");
    std::fputc('\n', out);
}
} // namespace

addr menu_lab::load_code(const uint8_t* from, const uint8_t* to) {
    enum : uint32_t { Commit = 0x1000, Executable = 0x40 };
    const addr module = own::call_windows<addr>(own::kModule, text("kernel32.dll"));
    const addr allocate = own::call_windows<addr>(own::kFunctionOfLibrary, module, text("VirtualAlloc"));
    const addr place = port::Original<addr(addr, uint32_t, uint32_t, uint32_t)>::call(allocate, port::Convention::Stdcall, 0u, uint32_t(to - from), uint32_t(Commit), uint32_t(Executable));
    std::memcpy(guest::ptr(place), from, size_t(to - from));
    return place;
}
void menu_lab::devices(FILE* to) {
    out = to;
    code = load_code(lab_code, lab_code_end);
    Devices* const d = make_devices();
    look_for_pads(d);
    names(d);
    questions(d);
    read_all(d);
    players(d);
    settings();
    tell<void>("Devices::release", d);
    show_kit("released"), show(d);
    // A second one starts by itself: Windows is asked for the names of the keys.
    const addr library = guest::to_guest(kit.library);
    std::memcpy(guest::ptr<uint8_t>(place(lab_create_end)) - 4, &library, 4);
    const addr real = own::create_input();
    own::create_input() = place(lab_create);
    Devices* const e = make_devices();
    kit.library->list.count = 0, kit.library->next_child = 3;
    std::fprintf(out, "start %d", tell<bool>("Devices::start", e, 0u));
    std::fprintf(out, " %d", tell<bool>("Devices::start", e, 0x77u));
    std::fprintf(out, " %d", tell<bool>("Devices::start", e, 0x77u));
    for (const auto& n : e->key_names) std::fprintf(out, " %s", n);
    std::fputc('\n', out);
    show_kit("started"), show(e);
    tell<void>("Devices::end", e);
    own::create_input() = real;
}
