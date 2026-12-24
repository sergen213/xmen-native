#pragma once
// Direct3D 9 constants and structures with the guest's 32-bit layout.
#include "runtime/guest.h"
#include <cstdint>

namespace xmn::d3d9 {
using guest::addr;

constexpr uint32_t D3D_OK = 0, S_FALSE = 1, D3DERR_INVALIDCALL = 0x8876086c, D3DERR_NOTAVAILABLE = 0x8876086a, D3DERR_NOTFOUND = 0x88760866,
    D3DERR_MOREDATA = 0x887600ea, E_NOINTERFACE = 0x80004002, E_OUTOFMEMORY = 0x8007000e;

constexpr uint32_t fourcc(char a, char b, char c, char d) { return uint32_t(uint8_t(a)) | uint32_t(uint8_t(b)) << 8 | uint32_t(uint8_t(c)) << 16 | uint32_t(uint8_t(d)) << 24; }
enum D3dFormat : uint32_t {
    F_UNKNOWN = 0, F_R8G8B8 = 20, F_A8R8G8B8 = 21, F_X8R8G8B8 = 22, F_R5G6B5 = 23, F_X1R5G5B5 = 24, F_A1R5G5B5 = 25, F_A4R4G4B4 = 26, F_R3G3B2 = 27, F_A8 = 28,
    F_X4R4G4B4 = 30, F_A2B10G10R10 = 31, F_A8B8G8R8 = 32, F_X8B8G8R8 = 33, F_G16R16 = 34, F_A2R10G10B10 = 35, F_A16B16G16R16 = 36,
    F_L8 = 50, F_A8L8 = 51, F_A4L4 = 52, F_V8U8 = 60, F_L6V5U5 = 61, F_X8L8V8U8 = 62, F_Q8W8V8U8 = 63, F_V16U16 = 64,
    F_D16_LOCKABLE = 70, F_D32 = 71, F_D24S8 = 75, F_D24X8 = 77, F_D16 = 80, F_L16 = 81, F_D32F_LOCKABLE = 82,
    F_VERTEXDATA = 100, F_INDEX16 = 101, F_INDEX32 = 102, F_Q16W16V16U16 = 110,
    F_R16F = 111, F_G16R16F = 112, F_A16B16G16R16F = 113, F_R32F = 114, F_G32R32F = 115, F_A32B32G32R32F = 116,
    F_DXT1 = fourcc('D', 'X', 'T', '1'), F_DXT2 = fourcc('D', 'X', 'T', '2'), F_DXT3 = fourcc('D', 'X', 'T', '3'), F_DXT4 = fourcc('D', 'X', 'T', '4'), F_DXT5 = fourcc('D', 'X', 'T', '5'),
};
enum : uint32_t { USAGE_RENDERTARGET = 1, USAGE_DEPTHSTENCIL = 2, USAGE_WRITEONLY = 8, USAGE_DYNAMIC = 0x200, USAGE_AUTOGENMIPMAP = 0x400 };
enum : uint32_t { POOL_DEFAULT = 0, POOL_MANAGED = 1, POOL_SYSTEMMEM = 2, POOL_SCRATCH = 3 };
enum : uint32_t { LOCK_READONLY = 0x10, LOCK_NOOVERWRITE = 0x1000, LOCK_DISCARD = 0x2000, LOCK_NO_DIRTY_UPDATE = 0x8000 };
enum : uint32_t { RTYPE_SURFACE = 1, RTYPE_VOLUME = 2, RTYPE_TEXTURE = 3, RTYPE_VOLUMETEXTURE = 4, RTYPE_CUBETEXTURE = 5, RTYPE_VERTEXBUFFER = 6, RTYPE_INDEXBUFFER = 7 };

enum RenderState : uint32_t {
    RS_ZENABLE = 7, RS_FILLMODE = 8, RS_SHADEMODE = 9, RS_ZWRITEENABLE = 14, RS_ALPHATESTENABLE = 15, RS_SRCBLEND = 19, RS_DESTBLEND = 20, RS_CULLMODE = 22, RS_ZFUNC = 23,
    RS_ALPHAREF = 24, RS_ALPHAFUNC = 25, RS_ALPHABLENDENABLE = 27, RS_FOGENABLE = 28, RS_SPECULARENABLE = 29, RS_FOGCOLOR = 34, RS_FOGTABLEMODE = 35, RS_FOGSTART = 36, RS_FOGEND = 37,
    RS_FOGDENSITY = 38, RS_RANGEFOGENABLE = 48, RS_STENCILENABLE = 52, RS_STENCILFAIL = 53, RS_STENCILZFAIL = 54, RS_STENCILPASS = 55, RS_STENCILFUNC = 56, RS_STENCILREF = 57,
    RS_STENCILMASK = 58, RS_STENCILWRITEMASK = 59, RS_TEXTUREFACTOR = 60, RS_CLIPPING = 136, RS_LIGHTING = 137, RS_AMBIENT = 139, RS_FOGVERTEXMODE = 140, RS_COLORVERTEX = 141,
    RS_LOCALVIEWER = 142, RS_NORMALIZENORMALS = 143, RS_DIFFUSEMATERIALSOURCE = 145, RS_SPECULARMATERIALSOURCE = 146, RS_AMBIENTMATERIALSOURCE = 147, RS_EMISSIVEMATERIALSOURCE = 148,
    RS_VERTEXBLEND = 151, RS_CLIPPLANEENABLE = 152, RS_POINTSIZE = 154, RS_POINTSIZE_MIN = 155, RS_POINTSPRITEENABLE = 156, RS_POINTSCALEENABLE = 157, RS_POINTSCALE_A = 158,
    RS_POINTSCALE_B = 159, RS_POINTSCALE_C = 160, RS_MULTISAMPLEANTIALIAS = 161, RS_MULTISAMPLEMASK = 162, RS_PATCHEDGESTYLE = 163, RS_POINTSIZE_MAX = 166, RS_INDEXEDVERTEXBLENDENABLE = 167,
    RS_COLORWRITEENABLE = 168, RS_TWEENFACTOR = 170, RS_BLENDOP = 171, RS_SCISSORTESTENABLE = 174, RS_SLOPESCALEDEPTHBIAS = 175, RS_TWOSIDEDSTENCILMODE = 185, RS_CCW_STENCILFAIL = 186,
    RS_CCW_STENCILZFAIL = 187, RS_CCW_STENCILPASS = 188, RS_CCW_STENCILFUNC = 189, RS_COLORWRITEENABLE1 = 190, RS_COLORWRITEENABLE2 = 191, RS_COLORWRITEENABLE3 = 192, RS_BLENDFACTOR = 193,
    RS_SRGBWRITEENABLE = 194, RS_DEPTHBIAS = 195, RS_SEPARATEALPHABLENDENABLE = 206, RS_SRCBLENDALPHA = 207, RS_DESTBLENDALPHA = 208, RS_BLENDOPALPHA = 209, RS_COUNT = 256,
};
enum StageState : uint32_t {
    TSS_COLOROP = 1, TSS_COLORARG1, TSS_COLORARG2, TSS_ALPHAOP, TSS_ALPHAARG1, TSS_ALPHAARG2, TSS_BUMPENVMAT00, TSS_BUMPENVMAT01, TSS_BUMPENVMAT10, TSS_BUMPENVMAT11, TSS_TEXCOORDINDEX,
    TSS_BUMPENVLSCALE = 22, TSS_BUMPENVLOFFSET = 23, TSS_TEXTURETRANSFORMFLAGS = 24, TSS_COLORARG0 = 26, TSS_ALPHAARG0 = 27, TSS_RESULTARG = 28, TSS_CONSTANT = 32, TSS_COUNT = 33,
};
enum SamplerState : uint32_t {
    SS_ADDRESSU = 1, SS_ADDRESSV, SS_ADDRESSW, SS_BORDERCOLOR, SS_MAGFILTER, SS_MINFILTER, SS_MIPFILTER, SS_MIPMAPLODBIAS, SS_MAXMIPLEVEL, SS_MAXANISOTROPY, SS_SRGBTEXTURE, SS_ELEMENTINDEX,
    SS_DMAPOFFSET, SS_COUNT,
};
enum : uint32_t { TS_VIEW = 2, TS_PROJECTION = 3, TS_TEXTURE0 = 16, TS_WORLD = 256 };

struct Matrix { float m[4][4]; };
struct Rect { int32_t left, top, right, bottom; };
struct Point { int32_t x, y; };
struct Box { uint32_t left, top, right, bottom, front, back; };
struct LockedRect { int32_t pitch; addr bits; };
struct LockedBox { int32_t row_pitch, slice_pitch; addr bits; };
struct Viewport { uint32_t x, y, width, height; float min_z, max_z; };
struct Material { float diffuse[4], ambient[4], specular[4], emissive[4], power; };
struct Light { uint32_t type; float diffuse[4], specular[4], ambient[4], position[3], direction[3], range, falloff, attenuation0, attenuation1, attenuation2, theta, phi; };
static_assert(sizeof(Light) == 104 && sizeof(Material) == 68);
struct VertexElement { uint16_t stream, offset; uint8_t type, method, usage, index; };
struct DisplayMode { uint32_t width, height, refresh, format; };
struct PresentParameters {
    uint32_t width, height, format, count, multisample, multisample_quality, swap_effect, window, windowed, auto_depth, depth_format, flags, refresh, interval;
};
static_assert(sizeof(PresentParameters) == 56);
struct SurfaceDesc { uint32_t format, type, usage, pool, multisample, multisample_quality, width, height; };
struct VolumeDesc { uint32_t format, type, usage, pool, width, height, depth; };
struct BufferDesc9 { uint32_t format, type, usage, pool, size, fvf; };
struct Clip { uint32_t status_union, status_intersection; };
} // namespace xmn::d3d9
