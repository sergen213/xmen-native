#pragma once
// The libraries of the game: "Scene.Txt" names every scene, model and animation file; what is loaded from them is remembered until the level
// or the picture set that asked for it goes away.
#include "zge/math.h"
#include "zge/chunk_file.h"
#include "zge/containers.h"

namespace xmn::zge {
struct SceneObject;

struct LibraryEntry {                                   // one "SCENE", "MODEL" or "ANIM" of the library file
    enum Kind : uint32_t { SceneFile = 0, Model = 1, Animation = 2 };
    char name[0x20];
    char path[0x70];                                    // "FILE"
    uint32_t kind, hash, type, subtype;                 // +90; hash of the name
    Ptr<LibraryEntry> next, child;
};
static_assert(sizeof(LibraryEntry) == 0xa8 && offsetof(LibraryEntry, kind) == 0x90);
struct EntrySearch { uint32_t kind, hash, index; Ptr<LibraryEntry> found; }; // hash 0: the entry number `index` of this kind

struct LoadedObject {                                   // an object made from a library
    enum Kind : uint8_t { ModelObject = 1, Animations = 2, Unknown3 = 3, CameraObject = 4, Unknown5 = 5, Unknown6 = 6, Unknown7 = 7 };
    enum Flag : uint16_t { WithPictureSet = 1 };        // goes when its picture set closes, else with the libraries
    Ptr<LibraryEntry> entry;
    uint32_t name;
    uint8_t kind, is_copy;
    uint16_t flags;
    addr object;                                        // the scene object; of a copy its model
};
static_assert(sizeof(LoadedObject) == 0x10);

struct Animation;
struct AnimationLink {                                  // of a LoadedObject of kind Animations
    uint32_t unknown_00;
    Ptr<Animation> animation;
    Ptr<AnimationLink> next;
};

struct PictureSet {                                     // the scene files that a level or menu has open; there is one
    uint32_t count, loaded;
    uint32_t slot[20];                                  // handed out to the caller, one for each file
    Ptr<LibraryEntry> current;                          // whose files are looked through first
};
static_assert(sizeof(PictureSet) == 0x5c);

struct LoadRequest {                                    // for the loader of one kind of file
    Ptr<const char> path;
    uint32_t name, unknown_08;
    addr made;                                          // the model that came out
    Ptr<File> memory;                                   // 0: from `path`
};
static_assert(sizeof(LoadRequest) == 0x14);
using LoadFile = Callback<int(LoadRequest*)>;

int start_libraries(const char* file);                  // 0: "Scene.Txt"
int end_libraries();
int parse_library(const char* path);                    // 0 when the file is not what it should be
int parse_library_entry(LibraryEntry*);                 // what stands between "{" and "}"
LibraryEntry* take_library_entry(uint32_t kind);
int give_back_library_entry(LibraryEntry*);             // destroy() of their pool; always 1

LibraryEntry* visit_entry(LibraryEntry*, EntrySearch*); // 0 once found, else the entry
LibraryEntry* find_entry(LibraryEntry* from, uint32_t kind, uint32_t hash, uint32_t index, uint32_t common_too); // from 0: the whole library
LoadedObject* find_loaded(uint32_t kind, uint32_t name);
addr find_loaded_model(uint32_t kind, uint32_t name);   // 0 for a copy
LoadedObject* remember_loaded(uint32_t with_picture_set, uint32_t is_copy, addr object, LibraryEntry* entry, uint32_t name, uint32_t kind);
void forget_loaded(LoadedObject*, uint32_t kind, addr object, uint32_t is_copy); // LoadedObject 0: the one of this object
void release_loaded(uint32_t all);                      // 0: those of the picture set only
addr find_loader(uint32_t kind, const char* extension);         // a LoadFile; 0 for an unknown kind of file
char* full_path(const char* name);                      // behind the folder of the game's data; in one shared place
int load_model_file(LoadRequest*);
int load_model_memory(LoadRequest*);

PictureSet* picture_set();                              // 0 when none is open
PictureSet* create_picture_set();
// The same with a level, for the menus' camera: its own list of files, and a level of this box and sector size if there is none yet.
PictureSet* create_picture_set_with_level(const Vector* sector_size, const Box* box);
int close_picture_set(PictureSet*);                     // always 1
uint32_t* add_picture_file(PictureSet*, const char* name);  // the slot of the file, 0 if it was not read
uint32_t* load_animations(PictureSet*, uint32_t name);
const char* path_of_animation_bank(uint32_t name);
int finish_picture_set(PictureSet*);                    // always 1
SceneObject* load_model(uint32_t flags, uint32_t name, File* memory); // from the library, or out of `memory`
SceneObject* load_model_by_name(uint32_t flags, const char* name);
SceneObject* figure_from_memory(uint32_t flags, uint32_t name, const void* memory, uint32_t bytes);

int destroy_loaded_animations(LoadedObject*);           // kind Animations: its object is a chain of AnimationLink; 0 without a record
int destroy_loaded_model(SceneObject*);                 // always 1, like the next three
SceneObject* make_camera_object(uint32_t flags);        // 1: it is not remembered
template <uint8_t Kind> int destroy_loaded(SceneObject*);
} // namespace xmn::zge
