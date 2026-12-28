#pragma once
// Textures that are found by the name of their file. A store is a table of chains by the hash of the name; the renderer has three of them.
#include "zge/textures.h"

namespace xmn::zge {
struct TextureStore;
struct TextureEntry {
    port::Ptr<TextureEntry> next, previous;
    uint32_t name;                                      // name_hash of the path
    port::Ptr<TextureStore> store;
    port::Ptr<Texture> texture;
};
struct TextureChain { port::Ptr<TextureEntry> first, last; int32_t count; };
struct TextureStore {
    port::Ptr<TextureChain> chains;
    uint32_t chain_count;
    guest::addr other_list;                             // released with the store; nothing here fills it
    uint32_t unknown_0c, unknown_10, unknown_14;
};
static_assert(sizeof(TextureEntry) == 0x14 && sizeof(TextureChain) == 12 && sizeof(TextureStore) == 0x18);

void destroy_texture_store(TextureStore*);              // gives up its textures and its chains
int add_to_store(uint32_t name, TextureStore*, Texture*); // 0 if the name has a texture there
Texture* texture_from_file(const char* path);           // BMP, TGA or ZMP by its extension; 0 if it cannot be read
Texture* find_or_load_texture(const char* path, TextureStore*);
void release_texture_stores();                          // the three stores, and the targets and pictures of the renderer
} // namespace xmn::zge
