#include "zge/libraries.h"
#include "zge/animation.h"
#include "zge/animation_player.h"
#include "zge/animation_script.h"
#include "zge/camera.h"
#include "zge/director.h"
#include "zge/emitter.h"
#include "zge/files.h"
#include "zge/level.h"
#include "zge/memory.h"
#include "zge/navigation_graph.h"
#include "zge/paths.h"
#include "zge/model.h"
#include "zge/original.h"
#include "zge/zgd_chunks.h"
#include "zge/properties.h"
#include "zge/renderer.h"
#include "zge/scene.h"
#include "zge/text.h"
#include "zge/tokens.h"
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
constexpr uint32_t kModelChunk = 0x4c444d46, kSceneChunk = 0x4e435346; // "FMDL", "FSCN"
constexpr uint32_t kOwned = 0x200;                      // flag of a scene object that a library made
constexpr uint32_t kToken = 0x80;
struct Word { char text[kToken]; };                     // for the reader of texts, in the memory of the game
struct Bracket { char text[2]; };
struct Extension { char text[0x14]; };
struct ModelContext { addr object, description; };

uint32_t& started() { return ref<uint32_t>(original::kLibrariesStarted); }
PictureSet& the_set() { return ref<PictureSet>(original::kPictureSet); }
uint32_t& open_sets() { return ref<uint32_t>(original::kOpenPictureSets); }
Ptr<LibraryEntry>& entries() { return ref<Ptr<LibraryEntry>>(original::kLibraryEntries); }
LibraryEntry& common_entry() { return ref<LibraryEntry>(original::kCommonEntry); }
Ptr<Pool>& loaded_pool() { return ref<Ptr<Pool>>(original::kLoadedObjectPool); }
Ptr<Pool>& entry_pool() { return ref<Ptr<Pool>>(original::kLibraryEntryPool); }
uint32_t& flags_of(addr object) { return ref<uint32_t>(object); }

template <class Is> LoadedObject* first_loaded(Is is) {
    const Pool* const pool = loaded_pool().get();
    for (Link* l = pool ? pool->used.first.get() : nullptr; l; l = l->next.get()) {
        auto* const r = reinterpret_cast<LoadedObject*>(static_cast<PoolLink*>(l) + 1);
        if (is(*r)) return r;
    }
    return nullptr;
}
int end_parsing(File* f) {
    end_tokens();
    close(f);
    return 0;
}
// Reads the value behind a keyword into `to`.
void read_word(char* to) {
    const port::Temporary<Word> word;
    if (next_token(word->text, kToken)) std::strcpy(to, word->text);
}
void read_number(uint32_t* to) {
    const port::Temporary<int32_t> number;
    if (next_number(&*number)) *to = static_cast<uint32_t>(*number);
}
void add_child(LibraryEntry* to, uint32_t kind) {
    LibraryEntry* const child = take_library_entry(kind);
    child->next = to->child;
    to->child = ptr_to(child);
    parse_library_entry(child);
}
// One file of the picture set: its entry becomes the current one, and the chunks of the file are read.
int read_entry(PictureSet* set, EntrySearch& search, uint32_t not_the_first) {
    if (!entries() || visit_entry(entries().get(), &search) || !search.found) return 0;
    set->current = search.found;
    ref<uint32_t>(original::kNotFirstFile) = not_the_first;
    char* const path = search.found->path;
    if (!read_chunk_file(full_path(path), path, kSceneChunk)) return 0;
    ++set->loaded;
    ref<uint32_t>(original::kNotFirstFile) = 0;
    return 1;
}
// What an entry names, loaded by the loader of its kind of file.
addr load_entry(LibraryEntry* entry, uint32_t name) {
    const port::Temporary<Extension> extension;
    extension_of(extension->text, entry->path);
    for (char* c = extension->text; *c; ++c) if (*c >= 'a' && *c <= 'z') *c -= 'a' - 'A';
    const LoadFile load{find_loader(LibraryEntry::Model, extension->text)};
    if (!load) return 0;
    const port::Temporary<LoadRequest> request;
    *request = {ptr_to<const char>(entry->path), name, 0, 0, {}};
    return load(&*request) ? request->made : 0;
}
addr load_from_memory(File* memory) {
    const port::Temporary<LoadRequest> request;
    *request = {{}, 0, 0, 0, ptr_to(memory)};
    return load_model_memory(&*request) ? request->made : 0;
}
} // namespace

// ---- the library file ---------------------------------------------------------------------------------------------------------------------
LibraryEntry* take_library_entry(uint32_t kind) {
    auto* const e = static_cast<LibraryEntry*>(take(entry_pool().get()));
    std::memset(static_cast<void*>(e), 0, sizeof *e);
    e->kind = kind;
    return e;
}
int give_back_library_entry(LibraryEntry* e) {
    give_back(entry_pool().get(), e);
    return 1;
}
int parse_library_entry(LibraryEntry* e) {
    const port::Temporary<Bracket> open, shut;
    std::strcpy(open->text, "{");
    std::strcpy(shut->text, "}");
    if (!expect_token(open->text)) return 0;
    for (;;) {
        const port::Temporary<Word> word;
        if (!next_token(word->text, kToken)) return 0;
        if (!std::strcmp(word->text, "NAME")) {
            const port::Temporary<Word> value;
            if (next_token(value->text, kToken)) {
                std::strcpy(e->name, value->text);
                e->hash = name_hash(0, e->name);
            }
        } else if (!std::strcmp(word->text, "FILE")) read_word(e->path);
        else if (!std::strcmp(word->text, "TYPE")) read_number(&e->type);
        else if (!std::strcmp(word->text, "SUBTYPE")) read_number(&e->subtype);
        else if (!std::strcmp(word->text, "ANIM")) add_child(e, LibraryEntry::Animation);
        else if (!std::strcmp(word->text, "MODEL")) add_child(e, LibraryEntry::Model);
        else return !std::strcmp(word->text, shut->text);
    }
}
int parse_library(const char* path) {
    const port::Temporary<uint32_t> bytes;
    void* const data = load_file_high(path, &*bytes);
    if (!data) return 0;
    File* const f = open_memory(data, *bytes);
    begin_tokens(ptr<const char>(guest::to_guest(f) + 8));
    const auto drop = [data] { engine_heap().release(data); return 0; };
    if (!expect_token(ptr<char>(original::kSceneCommonWord)) || !parse_library_entry(&common_entry())) return end_parsing(f), drop();
    for (;;) {
        const port::Temporary<Word> word;
        if (!next_token(word->text, kToken)) break;
        if (!std::strcmp(word->text, "SCENE")) {
            LibraryEntry* const e = take_library_entry(LibraryEntry::SceneFile);
            if (LibraryEntry* const first = entries().get()) { // behind the first one
                e->next = first->next;
                first->next = ptr_to(e);
            } else entries() = ptr_to(e);
            if (!parse_library_entry(e)) break;
        } else if (std::strcmp(word->text, "END") != 0) {     // the original keeps the file and its data open
            end_tokens();
            return 0;
        } else {
            end_parsing(f);
            drop();
            return 1;
        }
    }
    end_parsing(f);
    return drop();
}

int start_libraries(const char* file) {
    fill_bytes(ptr(original::kLibrariesStarted), 0, 0x23c); // with the picture set
    loaded_pool() = ptr_to(create_pool(sizeof(LoadedObject), 0x100, 0, 0, 0));
    entry_pool() = ptr_to(create_pool(sizeof(LibraryEntry), 0x100, 0, 0, original::kDestroyLibraryEntry));
    if (!parse_library(file ? file : "Scene.Txt")) return 0;
    started() = 1;
    if (!start_scene_points()) return 0;
    if (!start_navigation()) return 0;
    fill_bytes(ptr(original::kLoadedNames), 0, 20 * 8);
    add_chunk_handler(chunk_id("SDST"), original::kReadSceneTexts);
    ref<uint32_t>(original::kLastSceneNames) = ~0u;
    if (!start_paths()) return 0;
    return start_clumps() != 0;
}
int end_libraries() {
    if (!started()) return 1;
    if (open_sets() && !close_picture_set(&the_set())) return 0;
    release_loaded(1);
    if (!end_clumps() || !end_scene_points() || !end_navigation() || !forget_paths()) return 0;
    destroy(loaded_pool().get());
    destroy(entry_pool().get());
    started() = 0;
    return 1;
}

// ---- entries and what was loaded from them ------------------------------------------------------------------------------------------------
LibraryEntry* visit_entry(LibraryEntry* e, EntrySearch* s) {
    if (e->kind == s->kind) {
        if (s->hash ? e->hash == s->hash : s->index-- == 0) {
            s->found = ptr_to(e);
            return nullptr;
        }
    }
    if (e->child && !visit_entry(e->child.get(), s)) return nullptr;
    if (e->next && !visit_entry(e->next.get(), s)) return nullptr;
    return e;
}
LibraryEntry* find_entry(LibraryEntry* from, uint32_t kind, uint32_t hash, uint32_t index, uint32_t common_too) {
    const port::Temporary<EntrySearch> s;
    *s = {kind, hash, index, {}};
    if (!from) from = entries().get();
    if (from) {
        visit_entry(from, &*s);
        if (s->found) return s->found.get();
    }
    if (common_too) visit_entry(&common_entry(), &*s);
    return s->found.get();
}
LoadedObject* find_loaded(uint32_t kind, uint32_t name) {
    return first_loaded([=](const LoadedObject& r) { return uint32_t(int32_t(int8_t(r.kind))) == kind && r.name == name; });
}
addr find_loaded_model(uint32_t kind, uint32_t name) {
    const LoadedObject* const r = find_loaded(kind, name);
    return r && !r->is_copy ? r->object : 0;
}
LoadedObject* remember_loaded(uint32_t with_picture_set, uint32_t is_copy, addr object, LibraryEntry* entry, uint32_t name, uint32_t kind) {
    if (!the_set().current) return nullptr;
    auto* const r = static_cast<LoadedObject*>(take(loaded_pool().get()));
    r->entry = {guest::to_guest(entry)};
    r->kind = uint8_t(kind);
    r->name = name;
    r->is_copy = uint8_t(is_copy);
    r->flags = uint16_t((r->flags & ~LoadedObject::WithPictureSet) | (with_picture_set & LoadedObject::WithPictureSet));
    r->object = object;
    if (!is_copy) flags_of(object) |= kOwned;
    return r;
}
void forget_loaded(LoadedObject* r, uint32_t kind, addr object, uint32_t is_copy) {
    if (!r) {
        bool found = false;
        const Pool* const pool = loaded_pool().get();
        for (Link* l = pool ? pool->used.first.get() : nullptr; l && !found; l = l->next.get()) {
            auto* const at = reinterpret_cast<LoadedObject*>(static_cast<PoolLink*>(l) + 1);
            if (uint32_t(int32_t(int8_t(at->kind))) != kind) continue;
            if (kind - 1 > 6) return;
            r = at;
            if (kind != LoadedObject::ModelObject) found = at->object == object;
            else if (uint32_t(int32_t(int8_t(at->is_copy))) == is_copy && at->object == object) {
                if (!at->is_copy) flags_of(object) &= ~kOwned;
                found = true;
            }
        }
        if (!found) return;
    }
    give_back(loaded_pool().get(), r);
}
void release_loaded(uint32_t all) {
    const Pool* const pool = loaded_pool().get();
    for (Link* l = pool ? pool->used.first.get() : nullptr, *next; l; l = next) {
        next = l->next.get();
        auto* const r = reinterpret_cast<LoadedObject*>(static_cast<PoolLink*>(l) + 1);
        if (!(r->flags & LoadedObject::WithPictureSet) && !all) continue;
        auto* const object = ptr<SceneObject>(r->object);
        switch (int8_t(r->kind)) {
        case LoadedObject::ModelObject:
            if (!r->is_copy) destroy_loaded_model(object);
            else {
                release(ptr<ModelInstance>(r->object));
                forget_loaded(r, uint32_t(int32_t(int8_t(r->kind))), r->object, 1);
            }
            break;
        case LoadedObject::Animations: destroy_loaded_animations(r); break;
        case LoadedObject::Unknown3: destroy_loaded<LoadedObject::Unknown3>(object); break;
        case LoadedObject::CameraObject: destroy_loaded<LoadedObject::CameraObject>(object); break;
        case LoadedObject::Unknown6: destroy_loaded<LoadedObject::Unknown6>(object); break;
        case LoadedObject::Unknown7: destroy_loaded<LoadedObject::Unknown7>(object); break;
        default: break;
        }
    }
}
int destroy_loaded_animations(LoadedObject* r) {
    if (!r) return 0;
    for (AnimationLink* l = guest::ptr<AnimationLink>(r->object); l;) {
        AnimationLink* const next = l->next.get();
        destroy(l->animation.get());
        engine_heap().release(l);
        l = next;
    }
    const addr first = r->object;                        // the record of this chain goes, which need not be r
    if (LoadedObject* const found = first_loaded([first](const LoadedObject& of) { return of.kind == LoadedObject::Animations && of.object == first; }))
        give_back(loaded_pool().get(), found);
    return 1;
}
int destroy_loaded_model(SceneObject* o) {
    if (ref<addr>(guest::to_guest(o) + 0x38)) forget_loaded(nullptr, LoadedObject::ModelObject, guest::to_guest(o), 0);
    stop_animations(o);
    destroy(o);
    return 1;
}
template <uint8_t Kind> int destroy_loaded(SceneObject* o) {
    const addr object = guest::to_guest(o);
    if (LoadedObject* const r = first_loaded([object](const LoadedObject& r) { return r.kind == Kind && r.object == object; })) give_back(loaded_pool().get(), r);
    destroy(o);
    return 1;
}
template int destroy_loaded<LoadedObject::Unknown3>(SceneObject*);
template int destroy_loaded<LoadedObject::CameraObject>(SceneObject*);
template int destroy_loaded<LoadedObject::Unknown6>(SceneObject*);
template int destroy_loaded<LoadedObject::Unknown7>(SceneObject*);

addr find_loader(uint32_t kind, const char* extension) {
    struct Loader { Ptr<const char> extension; LoadFile load; };
    for (const Loader* l = ref<Ptr<Loader>>(original::kLoaders + kind * 8).get(); l && l->extension; ++l)
        if (!std::strcmp(l->extension.get(), extension)) return l->load.at;
    return 0;
}
char* full_path(const char* name) {
    char* const to = ptr<char>(original::kFullPath);
    std::strcpy(to, ptr<const char>(original::kDataFolder));
    std::strcat(to, name);
    return to;
}
int load_model_file(LoadRequest* request) {
    const port::Temporary<addr> made;
    read_chunk_file(request->path.get(), &*made, kModelChunk);
    request->made = *made;
    return *made != 0;
}
int load_model_memory(LoadRequest* request) {
    const port::Temporary<addr> made;
    if (ChunkReader* const r = open_chunks(request->memory.get(), kModelChunk, 0)) {
        read_chunks(r, &*made);
        close(r);
    }
    request->made = *made;
    return *made != 0;
}

// ---- picture sets ---------------------------------------------------------------------------------------------------------------------------
PictureSet* picture_set() { return open_sets() ? &the_set() : nullptr; }
PictureSet* create_picture_set() {
    ++open_sets();
    std::memset(static_cast<void*>(&the_set()), 0, sizeof(PictureSet));
    return &the_set();
}
PictureSet* create_picture_set_with_level(const Vector* sector_size, const Box* box) {
    PictureSet* const set = create_picture_set();
    if (set->current) return nullptr;                    // never: it is new
    set->current = {original::kMenuLibrary};
    create_level(box, sector_size);
    return set;
}
int close_picture_set(PictureSet* set) {
    if (!set) return 1;
    --open_sets();
    if (!the_set().current) return 1;
    end_navigation_of_level();
    close_library(ref<uint32_t>(original::kUnknownLibrary));
    delete_animation_scripts();
    forget_scene_points();
    forget_paths();
    release_loaded(0);
    forget_clumps();
    original::forget_level_grid(ref<uint32_t>(original::kLevelGrid));
    for (uint32_t i = 0; i < 40; ++i) {                  // the names of the files
        addr& names = ref<addr>(original::kLoadedNames + i * 4);
        if (!names) continue;
        engine_heap().release(ptr(names));
        names = 0;
    }
    the_set().current = {};
    release_spare_particles();
    forget_dormant_effect();
    drop_empty_pool_chunks();
    return 1;
}
uint32_t* add_picture_file(PictureSet* set, const char* name) {
    char lower[0x20];
    std::strncpy(lower, name, sizeof lower - 1);
    lower[sizeof lower - 1] = 0;
    for (char* c = lower; *c; ++c) if (*c >= 'A' && *c <= 'Z') *c += 'a' - 'A';
    const bool loading_screen = std::strstr(lower, "ls_");
    if (loading_screen) ref<uint32_t>(original::kReadingLoadingScreen) = 1;
    const uint32_t not_the_first = set->count != 0;
    uint32_t* const slot = &set->slot[set->count++];
    const port::Temporary<EntrySearch> search;
    *search = {LibraryEntry::SceneFile, name_hash(0, name), 0, {}};
    if (!read_entry(set, *search, not_the_first)) return nullptr;
    if (loading_screen) {
        ref<uint32_t>(original::kReadingLoadingScreen) = 0;
        original::visit_graphic_objects(original::kShowLoadingScreen, nullptr);
        original::show_loading_screen();
    }
    return slot;
}
uint32_t* load_animations(PictureSet* set, uint32_t name) {
    const uint32_t not_the_first = set->count != 0;
    uint32_t* const slot = &set->slot[set->count++];
    const port::Temporary<EntrySearch> search;
    *search = {LibraryEntry::SceneFile, name, 0, {}};
    return read_entry(set, *search, not_the_first) ? slot : nullptr;
}
const char* path_of_animation_bank(uint32_t name) {
    const port::Temporary<EntrySearch> s;
    *s = {LibraryEntry::SceneFile, name, 0, {}};
    if (entries()) visit_entry(entries().get(), &*s);
    return s->found ? s->found->path : nullptr;
}
int finish_picture_set(PictureSet*) {
    original::finish_level_grid();
    ref<uint32_t>(original::kPicturesReady) = 1;
    attach_emitters();
    visit_kind({original::kAttachIfThere}, 7, nullptr);
    return 1;
}

// ---- models ---------------------------------------------------------------------------------------------------------------------------------
SceneObject* load_model(uint32_t flags, uint32_t name, File* memory) {
    SceneObject* object = nullptr;
    addr model = 0;
    LibraryEntry* entry = nullptr;
    if (!(flags & 2)) {
        if (const LoadedObject* const r = find_loaded(LibraryEntry::Model, name)) {
            if (!r->is_copy) object = copy(ptr<SceneObject>(r->object), 1);
            else model = guest::to_guest(copy(ptr<ModelInstance>(r->object), 0x100000));
            entry = r->entry.get();
        } else if (!memory) {
            entry = find_entry(the_set().current.get(), LibraryEntry::Model, name, 0, 1);
            if (!entry || !(model = load_entry(entry, name))) return nullptr;
        } else if (!(model = load_from_memory(memory))) return nullptr;
        if (!model) {
            if (!object) return nullptr;
        } else if (!object && !(object = create_model_object(ptr<ModelInstance>(model)))) return nullptr;
        if (!(flags_of(guest::to_guest(object)) & kOwned)) remember_loaded(~flags & 1, 0, guest::to_guest(object), entry, name, LoadedObject::ModelObject);
    } else {
        // Nothing passes this flag: the original goes on with no object and reads through a null pointer.
        return nullptr;
    }
    const addr instance = ref<addr>(guest::to_guest(object) + 0x38);
    const addr part = ref<uint8_t>(instance + 8) & 4 ? ref<addr>(instance + 0x64) : ref<addr>(ref<addr>(instance + 0x48));
    const addr data = ref<addr>(part + 0xc);
    attach_emitters_of_model(object, ref<addr>(data + 0x54));
    const port::Temporary<ModelContext> context;
    *context = {guest::to_guest(object), ref<addr>(data + 0x54)};
    visit_kind({original::kAttachIfThere}, 7, &*context);
    return object;
}
SceneObject* load_model_by_name(uint32_t flags, const char* name) { return load_model(flags, name_hash(0, name), nullptr); }
SceneObject* figure_from_memory(uint32_t flags, uint32_t name, const void* memory, uint32_t bytes) {
    File* const f = open_memory(memory, bytes);
    if (!f) return nullptr;
    SceneObject* const made = load_model(flags, name, f);
    close(f);
    return made;
}
SceneObject* make_camera_object(uint32_t flags) {
    SceneObject* const camera = create_camera_object();
    if (camera && !(flags & 1) && the_set().current) {
        auto* const r = static_cast<LoadedObject*>(take(loaded_pool().get()));
        r->kind = LoadedObject::CameraObject;
        r->is_copy = 0;
        r->flags |= LoadedObject::WithPictureSet;
        r->entry = {};
        r->name = 0;
        r->object = guest::to_guest(camera);
        flags_of(guest::to_guest(camera)) |= kOwned;
    }
    return camera;
}
} // namespace xmn::zge
