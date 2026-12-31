#include "menus/sidecar_library.h"
#include "sidecar/package.h"
#include "sidecar/script.h"
#include "menus/input.h"
#include "menus/original_sidecar.h"
#include "world/game_state.h"
#include "zge/memory.h"

namespace xmn::menus::sidecar {
namespace {
constexpr uint32_t kZone = 0x802, kPoolZone = 0x803, kNodeBytes = 0x8000, kUsualAlignment = 16;
template <class R = void, class... A> R tell(const original::Service& s, uint32_t function, A... args) { return port::virtual_call<R>(original::service(s), function, args...); }
void tell_done(void* d, addr package, uint32_t worked) {
    if (d) port::virtual_call<void>(d, 0, package, worked);
}
uint32_t aligned(uint32_t alignment) { return alignment ? alignment : kUsualAlignment; }
}

// ---- memory ------------------------------------------------------------------------------------------------------------------------------
void* Allocator::take(uint32_t bytes, uint32_t alignment) {
    ++blocks;
    return original::allocate_aligned(aligned(alignment), bytes, kZone, original::kAllocatorTakes);
}
void Allocator::release(void* p) {
    --blocks;
    original::release(p);
}
void* Allocator::resize(void* p, uint32_t bytes, uint32_t alignment) {
    if (bytes) return p ? original::resize(p, bytes, kZone, original::kAllocatorResizes) : take(bytes, alignment);
    if (p) release(p);
    return nullptr;
}
ScriptAllocator* ScriptAllocator::construct() {
    table = original::kScriptAllocatorTable;
    blocks = 0;
    for (Pool& p : pools) p = {};
    return this;
}
void ScriptAllocator::start() {
    for (Pool& p : pools) {
        const addr first = guest::to_guest(original::allocate(kPoolBytes, kPoolZone, original::kPoolMemory));
        if (!first) continue;
        p.end = first + kPoolBytes;
        p.begin = p.unused = first;
        for (addr a = first; a + kSmall < p.end; a += kSmall) guest::ref<addr>(a) = a + kSmall;
        guest::ref<addr>(p.end - kSmall) = 0;
        p.used = 0;
    }
}
void ScriptAllocator::end() {
    for (Pool& p : pools) {
        const addr first = p.begin;
        p.begin = p.end = p.unused = 0;
        if (first) original::release(guest::ptr(first));
    }
}
void ScriptAllocator::Pool::give_back(void* p) {
    --used;
    *static_cast<addr*>(p) = unused;
    unused = guest::to_guest(p);
}
ScriptAllocator::Pool* ScriptAllocator::pool_of(const void* p) {
    for (Pool& i : pools) if (guest::to_guest(p) >= i.begin && guest::to_guest(p) < i.end) return &i;
    return nullptr;
}
void* ScriptAllocator::take(uint32_t bytes, uint32_t alignment) {
    if (alignment <= kUsualAlignment && bytes <= kSmall)
        for (Pool& p : pools) {
            if (!p.unused) continue;
            ++p.used;
            const addr taken = p.unused;
            p.unused = guest::ref<addr>(taken);
            zge::fill_unset(guest::ptr(taken + 4), kSmall - 4); // the first word is the list's
            return guest::ptr(taken);
        }
    return Allocator::take(bytes, alignment);
}
void ScriptAllocator::release(void* p) {
    Pool* const pool = pool_of(p);
    if (!pool) Allocator::release(p);
    else if (p) pool->give_back(p);
}
void* ScriptAllocator::resize(void* p, uint32_t bytes, uint32_t alignment) {
    if (!bytes) {
        if (p) release(p);
        return nullptr;
    }
    if (!p) return take(bytes, alignment);
    Pool* const pool = pool_of(p);
    if (!pool) return Allocator::resize(p, bytes, aligned(alignment));
    if (aligned(alignment) <= kUsualAlignment && bytes <= kSmall) return p;
    void* const larger = Allocator::take(bytes, alignment);
    zge::copy_bytes(larger, p, kSmall);
    pool->give_back(p);
    return larger;
}
void ScriptAllocator::count_pictures() {
    int32_t& count = original::pictures_of_allocator();
    count = count == 60 ? 0 : count + 1;
}

// ---- files -------------------------------------------------------------------------------------------------------------------------------
Storage* Storage::construct() {
    table = original::kStorageTable;
    file = {};
    users = 1;
    ++original::open_storages();
    return this;
}
bool Storage::open(const char* path) {
    file = zge::ptr_to(zge::open(path, 1));
    return bool(file);
}
void Storage::remove_user() {
    if (--users) return;
    zge::close(file.get());
    --original::open_storages();
    table = original::kNoStorageTable;
    sidecar::release(this, original::kStorageAtEnd);
}
int PackageFactory::create(const char* path, addr* package, void* done) {
    auto* const s = static_cast<Storage*>(sidecar::take(sizeof(Storage), original::kNewStorage));
    s->construct();
    if (!s->open(path)) {
        tell_done(done, 0, 0);
        return 0;
    }
    xmn::sidecar::Package* const made = xmn::sidecar::make_package();
    const int worked = port::virtual_call<int>(made, xmn::sidecar::Package::Open, s, 0u);
    port::virtual_call<void>(s, original::StorageRemoveUser);
    if (worked != 1) {
        tell_done(done, 0, 0);
        return 0;
    }
    *package = guest::to_guest(made);
    tell_done(done, *package, 1);
    return 1;
}

// ---- the library as a whole --------------------------------------------------------------------------------------------------------------
Host* Host::construct() {
    table = original::kHostTable;
    packages.table = original::kPackageFactoryTable;
    log_table = original::kLogTable;
    general = {original::kAllocatorTable, 0};
    scripts.construct();
    system_allocator_table = original::kSystemAllocatorTable;
    original::start_values().pad_is_lost = 0;
    picture = input = 0;
    context = {};
    draws = idle_call = {};
    return this;
}
void Host::destruct() {
    system_allocator_table = scripts.table = general.table = original::kNoAllocatorTable;
    log_table = original::kNoLogTable;
    packages.table = original::kNoPackageFactoryTable;
    table = original::kNoHostTable;
}
bool Host::start() {
    TextureNodes& nodes = original::texture_nodes();
    nodes.begin = {guest::to_guest(original::allocate(kNodeBytes, kZone, original::kNodeMemory))};
    nodes.end = {nodes.begin.value + kNodeBytes};
    nodes.fill();
    scripts.start();
    original::start_objects(&scripts);
    tell(original::kLogService, original::AddLog, &log_table);
    xmn::sidecar::start_scripts(&scripts);
    tell(original::kPackageService, original::SetHost, this);
    tell(original::kPackageService, original::AddScheme, static_cast<const char*>(original::kScheme), &packages);
    for (const uint32_t kind : {0u, uint32_t(Resource::kPicture)}) tell(original::kPackageService, original::SetAllocator, kind, &system_allocator_table);
    tell(original::kInputService, original::StartInput, 0u);
    input = tell<addr>(original::kInputService, original::InputOfPlayer, 0u);
    auto* const made = static_cast<RenderContext*>(take(sizeof(RenderContext), {original::kHostSource, 0xa2}));
    context = zge::ptr_to(made ? made->construct() : nullptr);
    context->attach();
    draws = zge::ptr_to(zge::add_frame_call(zge::FrameList::Drawn, original::kDrawHost, this, 0, original::kHostSource, 0xa9));
    idle_call = zge::ptr_to(zge::add_frame_call(zge::FrameList::Scene, original::kDoNothing, this, 0, original::kHostSource, 0xaa));
    return true;
}
void Host::release_picture() {
    if (picture) port::virtual_call<void>(guest::ptr(picture), Picture::Release);
    picture = 0;
}
void Host::end() {
    release_picture();
    tell(original::kPackageService, original::ForgetPackages, 0u);
    if (context) {
        context->detach();
        port::virtual_call<void>(context.get(), original::DestroyContext, 0u);
        release(context.get(), {original::kHostSource, 0xb7});
        context = {};
    }
    zge::remove_frame_call(draws.get());
    zge::remove_frame_call(idle_call.get());
    tell(original::kPackageService, original::EndPackages);
    tell(original::kLogService, original::RemoveLog, &log_table);
    original::end_objects();
    scripts.end();
    TextureNodes& nodes = original::texture_nodes();
    void* const memory = nodes.begin.get();
    nodes.begin = nodes.end = nodes.unused = {};
    original::release(memory);
}
bool Host::open(const char* package, const char* of_language) {
    enum Function : uint32_t { MainPicture = 2, Close = 9 };
    release_picture();
    tell(original::kPackageService, original::ForgetPackages, 0u);
    const port::Temporary<addr> main, second;
    const auto load = [](const char* name, addr* to) {
        void* const service = original::service(original::kPackageService);
        port::virtual_call<void>(service, original::LoadPackage, original::format_two_numbers(original::kPackagePath, guest::to_guest(name), 0), to, 0u);
        return service;
    };
    void* const service = load(package, &*main);
    if (of_language) load(of_language, &*second);
    port::virtual_call<void>(service, original::FinishPackages);
    auto* const shown = port::virtual_call<Resource*>(guest::ptr(*main), MainPicture, 0u);
    picture = tell<addr>(original::kViewService, original::Show, context.get(), shown, 0u);
    shown->call<void>(Resource::RemoveUser);
    port::virtual_call<void>(guest::ptr(*main), Close);
    if (*second) port::virtual_call<void>(guest::ptr(*second), Close);
    return true;
}
int Host::draw() {
    if (original::film_runs() || !picture) return 1;
    if (context) port::virtual_call<void>(context.get(), original::BeginPicture, picture);
    port::virtual_call<void>(guest::ptr(picture), Picture::End);
    return 1;
}

// ---- pad ---------------------------------------------------------------------------------------------------------------------------------
void Host::update(float seconds) {
    enum Input : uint32_t { Accept = 4, Fourth = 5, Back = 6, Third = 7, Start = 11, Up = 12, Right = 13, Down = 14, Left = 15 };
    enum Button : uint32_t { PadUp = 1, PadDown = 2, PadLeft = 4, PadRight = 8, PadFourth = 0x10, PadThird = 0x20, PadAccept = 0x40, PadBack = 0x80, PadStart = 0x4000 };
    const auto set = [this](Input i, bool is_down) { port::virtual_call<void>(guest::ptr(input), 0, uint32_t(i), is_down ? 1.0f : 0.0f); };
    if (original::film_runs()) {
    } else if (original::start_values().pad_is_lost)
        for (const Input i : {Up, Down, Left, Right, Accept, Back, Third, Fourth, Start}) set(i, false);
    else {
        const uint32_t held = world::menu_buttons_held();
        const auto across = float(world::button_strength(0)), down = float(world::button_strength(1));
        const auto is_low = [](float v) { return v >= -1.001f && v <= -0.999f; };
        const auto is_high = [](float v) { return v >= 0.999f && v <= 1.001f; };
        set(Up, is_low(down) || held & PadUp);
        set(Down, is_high(down) || held & PadDown);
        set(Left, is_low(across) || held & PadLeft);
        set(Right, is_high(across) || held & PadRight);
        set(Accept, held & PadAccept);
        set(Back, held & PadBack);
        set(Third, held & PadThird);
        set(Fourth, held & PadFourth);
        if (world::menu_buttons_changed() & PadStart) set(Start, held & PadStart);
    }
    scripts.count_pictures();
    tell(original::kViewService, original::UpdateViews, seconds, 1.0f);
}
void use_first_pad() {
    world::set_menu_pad(nullptr);
    original::use_pad(0, input::as_input(input::pad_of(0)));
}
void use_pad_that_starts() {
    constexpr uint32_t kStart = 0x4000;
    world::PadInput* chosen = nullptr;
    for (uint32_t i = 0; i < 4 && !chosen; ++i) {
        world::PadInput* const pad = input::as_input(input::pad_of(i));
        const auto* const state = reinterpret_cast<const uint32_t*>(pad);
        if (pad && state[5] & state[2] & kStart) chosen = pad;
    }
    if (!chosen) chosen = input::as_input(input::pad_of(0));
    world::set_menu_pad(chosen);
    original::use_pad(0, chosen);
}
} // namespace xmn::menus::sidecar
