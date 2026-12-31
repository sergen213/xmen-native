#include "zge/animation_script.h"
#include "zge/animation_player.h"
#include "zge/memory.h"
#include "zge/bodies.h"
#include "zge/model.h"
#include "zge/original.h"
#include "zge/text.h"
#include <algorithm>
#include <bit>
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
enum Command : uint32_t { Play, Remove, Stop, Continue, Hide = 5, Show, Loop, Place, Call = 10, Unknown0, Unknown1, AtStart, PlayLoaded, WithObject, SetTime, End = 10000 };
constexpr uint32_t kExtra = 0xcbbf97;
constexpr uint32_t kMostStarted = 40;
struct StoredAnimation { uint32_t name; Ptr<Animation> animation; uint32_t unknown_08; };

AnimationScripts& current() { return ref<AnimationScripts>(original::kAnimationScripts); }
uint32_t camera_name() { return ref<uint32_t>(original::kScriptCameraName); }
SceneObject* object_of(uint32_t word) { return ptr<SceneObject>(word == camera_name() ? ref<uint32_t>(original::kScriptObject) : word); }
void free_memory(AnimationScripts& s) {
    if (s.scripts) engine_heap().release(s.scripts.get());
    if (s.memory) engine_heap().release(s.memory.get());
    s.scripts = {};
    s.memory = {};
    s.unused = 0;
}
void* take_zeroed(uint32_t bytes) { return bytes ? engine_heap().allocate(16, bytes) : nullptr; }

SceneObject* find_script_object(uint32_t name, FindObject find, void* context) {
    if (find) if (SceneObject* const o = find(name, context)) return o;
    if (SceneObject* const o = find_scene_object(name, 0, nullptr)) return o;
    for (int again = 0; again < 2; ++again)
        if (GraphicObject* const g = original::find_graphic_object(name, 0, 0)) if (SceneObject* const o = model_object_of(g, 1)) return o;
    return nullptr;
}
void link_script(AnimationScripts& all, AnimationScript& s, FindObject find, void* context) {
    uint32_t* at = s.commands.get();
    const auto object = [&] { if (*at != camera_name()) *at = guest::to_guest(find_script_object(*at, find, context)); };
    for (; *at != End; ++at) switch (*at) {
    case Play: {
        uint32_t* const command = at++;
        if (*at == camera_name()) s.for_camera = 1;
        else {
            SceneObject* const o = find_script_object(*at, find, context);
            if (o) restart_poses(o);
            *at = guest::to_guest(o);
        }
        ++at;
        if (Animation* const a = find_animation(*at)) *at = guest::to_guest(a);
        else *command = PlayLoaded;
        at += 2;
        break;
    }
    case Remove: case Stop: case Continue: ++at; object(); break;
    case Hide: case Show: case Loop: case SetTime: ++at; object(); ++at; break;
    case Place: ++at; object(); at += 7; break;
    case Call: case Unknown0: case Unknown1: case AtStart: case WithObject: {
        const uint32_t command = *at++, name = *at;
        const AnimationScript* const first = all.scripts.get();
        uint32_t i = 0;
        while (i < all.count && first[i].name != name) ++i;
        if (i == all.count) { *at = 0; break; }
        const Ptr<uint32_t> commands = first[i].commands;
        *at = commands.value;
        if (command != Call) s.parts[command == WithObject ? 3 : command - Unknown0] = commands;
        break;
    }
    default: break;
    }
    ++at;
    s.extra = at[0] == kExtra && at[1] ? ptr_to(at + 2) : Ptr<uint32_t>{};
}
} // namespace

int start_animation_scripts() {
    ref<uint32_t>(original::kScriptsReady) = 1;
    ref<uint32_t>(original::kScriptCount) = 0;
    current().next = {};
    add_chunk_handler(chunk_id("ZSCR"), original::kReadScript);
    add_chunk_handler(chunk_id("ZSCD"), original::kStartScriptFile);
    ref<uint32_t>(original::kScriptCameraName) = name_hash(0, "camera");
    return 1;
}
int end_animation_scripts() {
    if (!ref<uint32_t>(original::kScriptsReady)) return 1;
    delete_animation_scripts();
    current() = {};
    ref<uint32_t>(original::kScriptCount) = 0;
    ref<uint32_t>(original::kScriptsReady) = 0;
    return 1;
}
void delete_animation_scripts() {
    if (auto& memory = ref<AnyPtr>(original::kScriptAnimations)) {
        ref<uint32_t>(original::kScriptAnimationBytes) = 0;
        engine_heap().release(memory.get());
        memory = {};
    }
    while (AnimationScripts* const s = current().next.get()) {
        current().next = s->next;
        s->count = 0;
        free_memory(*s);
        engine_heap().release(s);
    }
    if (!current().count) return;
    current().count = 0;
    free_memory(current());
}
void set_script_camera(uint32_t object) { ref<uint32_t>(original::kScriptObject) = object; }
// The original would read the animations of the scripts out of a pack at 0x4aaf434; nothing ever opens it.
void forget_started_by_script() {
    ref<uint32_t>(original::kScriptToTheEnd) = 1;
    auto& started = ref<uint32_t>(original::kStartedCount);
    for (uint32_t i = 0; i < started; ++i) {
        const Ptr<SceneObject>* const list = ptr<Ptr<SceneObject>>(original::kStarted);
        if (!find_animated(list[i].get())) continue;
        finish_animation(list[i].get());
        if (AnimatedObject* const a = find_animated(list[i].get())) remove(a);
    }
    auto& stored = ref<uint32_t>(original::kStoredCount);
    for (uint32_t i = 0; i < stored; ++i) {
        const addr a = ptr<StoredAnimation>(original::kStoredAnimations)[i].animation.value;
        const addr memory = ref<addr>(original::kScriptAnimations);
        if (a && (a < memory || a > memory + ref<uint32_t>(original::kScriptAnimationBytes))) destroy(guest::ptr<Animation>(a));
    }
    stored = 0;
    started = 0;
    ref<uint32_t>(original::kScriptPack) = 0;
    ref<uint32_t>(original::kScriptRuns) = 0;
    ref<uint32_t>(original::kScriptToTheEnd) = 0;
}
void run_named_script(uint32_t name, uint32_t to_the_end) {
    const uint32_t wide = ref<uint32_t>(original::kWideRotations);
    forget_started_by_script();
    ref<uint32_t>(original::kLevelMemory) = ref<uint32_t>(original::kScriptAnimations);
    ref<uint32_t>(original::kWideRotations) = 1;
    ref<uint32_t>(original::kLevelMemoryLeft) = ref<uint32_t>(original::kScriptAnimationBytes);
    ref<uint32_t>(original::kStoredCount) = 0;
    ref<uint32_t>(original::kStartedCount) = 0;
    ref<uint32_t>(original::kScriptRuns) = 1;
    ref<uint32_t>(original::kScriptToTheEnd) = to_the_end;
    for (const AnimationScripts* file = &current(); file; file = file->next.get()) {
        for (uint32_t i = 0; i < file->count; ++i) {
            const AnimationScript& s = file->scripts.get()[i];
            if (s.name != name) continue;
            const uint32_t* commands = s.commands.get();
            if (s.parts[AnimationScript::WithObject] && to_the_end) commands = s.parts[AnimationScript::WithObject].get();
            // What an earlier script of this name has stored is sorted and forgotten.
            auto* const stored = ptr<StoredAnimation>(original::kStoredAnimations);
            const uint32_t count = ref<uint32_t>(original::kStoredCount);
            if (count) std::stable_sort(stored, stored + count, [](const StoredAnimation& a, const StoredAnimation& b) { return a.unknown_08 < b.unknown_08; });
            for (uint32_t j = 0; j < count; ++j) stored[j].animation = {};
            run_script(commands, to_the_end);
        }
    }
    if (wide <= 1) ref<uint32_t>(original::kWideRotations) = wide;
    if (!to_the_end) return;
    update_all_animations(0);
    forget_started_by_script();
}
addr read_script(ChunkReader* r) {
    AnimationScripts& all = current();
    const uint32_t bytes = r->level->child_bytes - sizeof AnimationScript::text;
    const addr commands = all.unused;
    ref<addr>(original::kReadCommands) = commands;
    all.unused += bytes;
    AnimationScript& s = all.scripts.get()[all.count];
    r->read(s.text, sizeof s.text);
    s.name = name_hash(0, s.text);
    s.commands = {commands};
    if (bytes) r->read(ptr(commands), bytes);
    ++all.count;
    if (const Callback<void(addr, uint32_t)> hook{ref<addr>(original::kScriptHook)}) hook(ref<addr>(original::kReadCommands), ref<uint32_t>(original::kScriptHook + 4));
    return ref<addr>(original::kReadCommands);
}
int start_script_file(ChunkReader* r) {
    AnimationScripts& all = current();
    auto& count = ref<uint32_t>(original::kScriptCount);
    const port::Temporary<uint32_t> bytes;
    r->read(&count);
    r->read(&*bytes);
    if (all.count) {                                    // the scripts of the file before go into the list
        auto* const old = static_cast<AnimationScripts*>(engine_heap().allocate(16, sizeof(AnimationScripts)));
        *old = all;
        all.scripts = {};
        all.memory = {};
        all.next = ptr_to(old);
    }
    all.count = 0;
    all.scripts = {guest::to_guest(take_zeroed(count * sizeof(AnimationScript)))};
    all.memory = {guest::to_guest(take_zeroed(*bytes))};
    all.unused = all.memory.value;
    std::memset(static_cast<void*>(all.scripts.get()), 0, count * sizeof(AnimationScript));
    std::memset(all.memory.get(), 0, *bytes);
    return 0;
}
void link_animation_scripts(FindObject find, void* context) {
    for (AnimationScripts* all = &current(); all; all = all->next.get())
        for (uint32_t i = 0; i < all->count; ++i) link_script(*all, all->scripts.get()[i], find, context);
}

void run_start_scripts() {
    auto& starts = ref<uint32_t>(original::kLevelStarts);
    for (AnimationScripts* all = &current(); all; all = all->next.get())
        for (uint32_t i = 0; i < all->count; ++i) {
            const uint32_t* const commands = all->scripts.get()[i].parts[AnimationScript::AtStart].get();
            starts = 1;
            if (commands) run_script(commands, 0);
            starts = 0;
        }
}

// ---- the commands: each gets the word of its number and gives the next command -------------------------------------------------------------
const uint32_t* play_command(const uint32_t* at, uint32_t to_the_end) { // object, animation, blend, flags
    SceneObject* const o = object_of(at[1]);
    if (auto* const a = ptr<Animation>(at[2]); o && a) {
        play(o, Pose::kMain, a, std::bit_cast<float>(at[3]), at[4], 0, nullptr);
        if (to_the_end) finish_animation(o);
    }
    return at + 5;
}
const uint32_t* play_loaded_command(const uint32_t* at, uint32_t to_the_end) { // the same, but the name of an animation
    SceneObject* const o = object_of(at[1]);
    Animation* a = nullptr;
    const auto* const stored = ptr<StoredAnimation>(original::kStoredAnimations);
    for (uint32_t i = 0; i < ref<uint32_t>(original::kStoredCount); ++i) if (stored[i].name == at[2]) { a = stored[i].animation.get(); break; }
    if (!a) a = find_animation(at[2]);
    auto& started = ref<uint32_t>(original::kStartedCount);
    if (o && a && started < kMostStarted) {
        play(o, Pose::kMain, a, 1e-5f, at[4], 0, nullptr);
        ptr<Ptr<SceneObject>>(original::kStarted)[started++] = ptr_to(o);
        if (to_the_end) finish_animation(o);
    }
    return at + 5;
}
const uint32_t* loop_command(const uint32_t* at) {      // object, does the newest animation repeat
    if (SceneObject* const o = object_of(at[1])) {
        const bool loop = at[2] != 0;
        AnimatedObject* const a = find_animated(o);
        auto* const r = a ? static_cast<AnimationRequest*>(a->requests.last.get()) : nullptr;
        if (r && r->pose->name == Pose::kMain) {
            a->always = a->always != 0;
            r->loop = loop;
        }
        if (ref<uint32_t>(original::kLevelStarts)) start_somewhere(o);
    }
    return at + 3;
}
const uint32_t* remove_command(const uint32_t* at) {
    if (SceneObject* const o = object_of(at[1])) if (AnimatedObject* const a = find_animated(o)) remove(a);
    return at + 2;
}
const uint32_t* still_command(const uint32_t* at) {     // Stop, Continue
    if (SceneObject* const o = object_of(at[1])) if (AnimatedObject* const a = find_animated(o)) a->still = at[0] == Stop;
    return at + 2;
}
const uint32_t* hide_command(const uint32_t* at) {
    if (SceneObject* const o = object_of(at[1])) hide(o, at[2]);
    return at + 3;
}
const uint32_t* show_command(const uint32_t* at) {
    if (const SceneObject* const o = object_of(at[1])) if (GraphicObject* const g = static_cast<const ModelInstance*>(o->target.get())->root()) set_in_world(g, at[2], 1);
    return at + 3;
}
const uint32_t* place_command(const uint32_t* at) {     // object, x, y, z, quaternion
    if (SceneObject* const o = object_of(at[1])) {
        const TemporaryMatrix room;
        Vector* const v = (*room).row;
        std::memcpy(v, at + 2, 12);
        std::memcpy(v + 1, at + 5, 16);
        move(o, v);
        turn(o, reinterpret_cast<const Quaternion*>(v + 1));
    }
    return at + 9;
}
void run_script(const uint32_t* at, uint32_t to_the_end) {
    while (*at != End) switch (*at) {                   // 4 and 9 do not exist; the original hangs, too
    case Play: at = play_command(at, to_the_end); break;
    case Remove: at = remove_command(at); break;
    case Stop: case Continue: at = still_command(at); break;
    case Hide: at = hide_command(at); break;
    case Show: at = show_command(at); break;
    case Loop: at = loop_command(at); break;
    case Place: at = place_command(at); break;
    case Call:
        if (at[1]) run_script(ptr<uint32_t>(at[1]), to_the_end);
        at += 2;
        break;
    case Unknown0: case Unknown1: case AtStart: case WithObject: at += 2; break;
    case PlayLoaded: at = play_loaded_command(at, to_the_end); break;
    case SetTime:
        if (SceneObject* const o = object_of(at[1])) set_time(o, std::bit_cast<float>(at[2]));
        at += 3;
        break;
    default: break;
    }
}
} // namespace xmn::zge
