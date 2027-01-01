#pragma once
// Shaders are written as text, out of pieces, when a material needs one for the first time, and stay until the end.
#include "zge/shader_state.h"
#include "zge/shader_steps.h"
#include <string_view>

namespace xmn::zge {
struct ShaderPiece : HashEntry {                         // key: of the name
    Ptr<const char> text;
    uint16_t number;                                     // of a pixel shader
    uint16_t unknown_16;
    uint32_t instructions;
};
static_assert(sizeof(ShaderPiece) == 0x1c);
struct StoredShader {
    addr shader;                                         // IDirect3DVertexShader9*
    uint32_t matrices;                                   // it needs, bits by ShaderState::MatrixName
    uint32_t traits;                                     // of the pieces of its text; only kept
    uint32_t constants;                                  // of its own: always 0
    uint32_t round;
    uint32_t unknown_14;
    ShaderKey key;
    uint8_t first_constant;                              // 0xff: none yet
};
static_assert(offsetof(StoredShader, key) == 0x18 && sizeof(StoredShader) == 0x24);

// What the assembler gives. The original's functions take it for an ID3DXBuffer and ask it for the words and release it, through the table; it lies in a
// ring and nothing is freed.
struct ShaderCode {
    addr table;
    uint32_t bytes;
    addr code;                                           // the words
    uint32_t words[0x1000];
};
void prepare_assembler();                                // before the game starts
ShaderCode* assemble(std::string_view text);             // 0: the text has a mistake. Good until seven more are made

void start_shaders();
void end_shaders(ShaderState*);
int release_shaders(ShaderState*);                       // always 1
int create_simple_shaders(ShaderState*);                 // 0 if one fails
void create_vertex_formats();
void register_piece(ShaderPiece*);                       // by its name
void make_piece(const char* text, const char* name, ShaderPiece*); // with its name behind it, and registers it

// Whose shaders are made: ours (XMN_SHADERS=own, shader_steps.h) or the original's out of its texts, for comparing.
bool own_shaders();

// ---- writing a vertex shader: it begins empty, then come the steps ----
void start_shader(ShaderKey);
void append(Step);
void append_piece(const ShaderPiece*);                   // as the original's own code gives a step
int store_shader(ShaderState*, uint32_t matrices, uint32_t traits); // compiles it; always 1
addr compile_vertex_shader(uint32_t kind, uint32_t vertices, const char* text, uint32_t length); // 0 if it has mistakes
addr compile_pixel_shader(const char* text);
void create_blend_shader();                                // two times two textures, each with a colour, added up
} // namespace xmn::zge
