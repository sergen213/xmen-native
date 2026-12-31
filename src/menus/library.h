#pragma once
// Pictures and fonts of the menus. They come in libraries: files, or parts of the pack "UILib" whose path begins with "UILIB:".
#include "menus/slot.h"
#include "zge/animation.h"

namespace xmn::menus {
struct AssetItem : Slot {                                   // "CZguiAssetItem"
    enum Kind : uint32_t { Empty, Material, Font, Animation = 4 };
    char file[128];                                         // it was made of
    uint32_t states;                                        // how the picture is drawn, see apply_states
    uint32_t kind;
    addr object;

    AssetItem* construct(const char* name);
    void destruct();
    AssetItem* destroy(uint32_t with_memory);
    addr object_of(uint32_t wanted) const { return kind == wanted ? object : 0; }
    void set_states(const uint32_t* states);                // for all materials that belong to it
};
static_assert(offsetof(AssetItem, states) == 0xc8 && sizeof(AssetItem) == 0xd4);

struct Library : Slot {                                     // "CZguiLibrary"; its children are the assets
    char file[128];
    uint32_t states;
    uint32_t is_loading;
    zge::AnyPtr data;
    uint32_t bytes;
    Ptr<zge::File> open_file;
    Ptr<Slot> caller;
    Ptr<Action> when_done;
    uint32_t is_unwanted;                                   // goes away as soon as it is loaded
    char extension[4];

    Library* construct(uint32_t name);
    Library* destroy(uint32_t with_memory);
    void end_loading();
};
static_assert(offsetof(Library, is_loading) == 0xcc && sizeof(Library) == 0xec);
struct LibrarySystem : Slot { LibrarySystem* construct(); }; // "CZguiLibrarySystem"

// Loads a library, or only plays the action if it is there. `read` gets the address of a pointer to it when the data is there.
void load_library_file(Slot* in, uint32_t name, const char* path, Action* when_done, addr read);
void read_library(const Ptr<Library>*);
void read_library_image(const Ptr<Library>*);               // the file is one picture
struct PackedSize { uint32_t bytes, room; };
PackedSize packed_size(const zge::Pack*);                  // of the file that is selected, and the room that it takes

addr font_of(Slot* library, const char* path);              // 0 if there is none
addr make_white_material();
void apply_states(const uint32_t* states, addr material);
int texture_loaded(addr texture, const uint32_t* material); // called by the engine; the word behind the material says whether the material is to be the only user of the texture
int read_library_header(zge::ChunkReader*, Library*);
int read_asset_header(zge::ChunkReader*, Slot* in);
int read_asset(zge::ChunkReader*, void* context);
int read_material(zge::ChunkReader*, void* context);
int read_font(zge::ChunkReader*, void* context);
int read_animation(zge::ChunkReader*, void* context);
int keep_animation(zge::Animation*);

// Colours that scripts give a name ("REGCOLOR").
struct PaletteEntry { Ptr<PaletteEntry> next, previous; uint32_t name; Colour colour; };
const Colour* colour_of_palette(uint32_t name);             // 0 if there is none
int set_colour_of_palette(uint32_t name, Colour);           // always 1
void clear_palette();
} // namespace xmn::menus
