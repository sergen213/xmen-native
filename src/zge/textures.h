#pragma once
// The engine's textures: a pool of them, their Direct3D objects, and the chunks of the level files that fill them.
#include "zge/chunk_file.h"
#include "zge/images.h"
#include "zge/material.h"

namespace xmn::zge {
inline constexpr uint32_t kAllStages = 0xff;

int start_textures();                                   // the pool and the chunks "TXRC", "TXRH"; 1
int start_texture_files();                              // the chunks "TDDS", "TXPR"; 1
int end_textures();                                     // the stores of textures first; 1
Texture* new_texture();                                 // empty, with one user
Texture* texture_of_programs();                         // 256 by 256, made the first time it is asked for
// What a texture is, without its picture. kind: Texture::Kind.
void prepare_texture(Texture*, uint32_t width, uint32_t height, uint32_t bits, uint32_t name_hash, uint32_t kind, const char* name, uint32_t unknown_17);
void fill_texture(Texture*, Image*);                    // gives it the picture of the image
Texture* make_texture(const char* name, Image*);        // a new one, filled
Texture* create_texture(Image*);                        // one with a name of its own, "Procedural:" and a number
// A new one from 32-bit points in memory (red, green, blue, alpha); compressed: the card keeps it as DXT3.
Texture* make_plain_texture(const uint32_t* points, uint32_t width, uint32_t height, uint32_t compressed, uint32_t unused);
int drop_texture(Texture*);                             // one user less; 1 if that was the last and it is gone
void release_card_picture(Texture*);                         // takes its Direct3D object off the card and releases it
void forget_bound_texture(uint32_t stage);              // bind_texture() sets it again at its next call; kAllStages: all four

// ---- steps of the above ----
guest::addr make_card_picture(const Image*, uint32_t compressed, uint32_t kind); // the empty Direct3D object for an image
int upload_image(Texture*, Image*);                     // creates it if need be and copies the image into it; 0 if it cannot
void fill_surface(const Image*, guest::addr surface);

// The contents of the chunk are a picture file of the format (see read_image); the texture gets it. 1
int read_picture_chunk(ChunkReader*, Texture*, uint32_t format);
int read_bmp_chunk(ChunkReader*, port::Ptr<Texture>* texture); // "TBMP"
int read_zmp_chunk(ChunkReader*, port::Ptr<Texture>* texture); // "TZMP"
int read_tga_chunk(ChunkReader*, port::Ptr<Texture>* texture); // "TTGA"

// ---- readers of chunks; context: the address of the variable with the texture ----
int read_texture_chunk(ChunkReader*, void* context);    // "TXRC": a texture with all it holds; the context goes on to the game's hook
int read_texture_header(ChunkReader*, port::Ptr<Texture>* texture); // "TXRH": 0 and another texture if one of this name is there
int read_xbox_texture(ChunkReader*, port::Ptr<Texture>* texture);   // "TXPR": a texture as the Xbox keeps it, "XPR0"
} // namespace xmn::zge
