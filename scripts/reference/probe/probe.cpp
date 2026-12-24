// Reference probe: a DLL that launch.exe loads into the original program under Wine. It plays a scenario (keys, mouse,
// waits, pictures) and writes down what the program asks of Windows, Direct3D 9, DirectInput and DirectSound.
// It changes import tables and method tables in memory only. Development tool, not part of xmen-native.
//
// Environment: XMN_PROBE_OUT (folder), XMN_PROBE_SCRIPT (scenario), XMN_PROBE_FOLLOW=1 (wait for more lines at the end),
// XMN_PROBE_PACE=MS (at least this long between two pictures, to see whether game speed depends on the picture rate),
// XMN_PROBE_CLOCK=MS (the program sees a clock that moves this far with each picture of its main thread, and the scenario
// runs in step with the pictures: two runs then do the same thing), or XMN_PROBE_CLOCK=steps (simulation steps and pictures
// alternate and the clock moves 33 ms with each step: the same schedule as xmen-native --lockstep),
// XMN_PROBE_INPUT=FILE (a recording of xmen-native --record-input; needs the clock "steps"),
// XMN_PROBE_LIKE_NATIVE=1 (animated materials get their own random numbers and the rate of xmen-native, src/game/loop.cpp),
// XMN_PROBE_FIX_PARTICLES=1 (shows the particles that Wine loses, see Device_DrawIndexedPrimitiveUP_new),
// XMN_PROBE_WATCH=ADDRESS,FIRST,LAST (who writes a 32-bit variable in these steps, into watch.log),
// XMN_STATE_TRACE, XMN_STATE_DUMP (src/app/state_trace.h),
// XMN_PROBE_ARGUMENTS (command line for the program's own parser, which the published version no longer feeds).
//
// Files: events.log (first uses of everything), frames.csv (one line per Present), <name>.json (stats), <name>.trace,
// totals.json, shaders/*.bin, *.bmp
#define WIN32_LEAN_AND_MEAN
#define DIRECTINPUT_VERSION 0x0800
#include <windows.h>
#include <mmsystem.h>
#include <d3d9.h>
#include <dinput.h>
#include <dsound.h>
#include <shlobj.h>
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include "interfaces.inc"
#include "../../../src/app/state_trace.h"

namespace {
using Words = uint32_t*;
std::string out;
FILE *events, *frames;
CRITICAL_SECTION lock;
double tick;                    // milliseconds per count
LARGE_INTEGER origin;
volatile LONG frame;
HWND window;
DWORD main_thread;
double clock_step;              // simulated clock: milliseconds per picture, 0 = the real clock
bool by_steps;                  // steps and pictures alternate; the clock moves 33 ms with each step
volatile DWORD steps_begun;     // passes of the main loop at 0x449840 that did a step
volatile LONG clock_frames;     // pictures of the main thread
constexpr uintptr_t TICKS = 0x04BDF17C;         // the program's count of simulation steps (0x424BF0)
DWORD busy_thread;              // the probe itself is calling Direct3D

struct Guard { Guard() { EnterCriticalSection(&lock); } ~Guard() { LeaveCriticalSection(&lock); } };

double now() {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return double(t.QuadPart - origin.QuadPart) * tick;
}

std::string format(const char* text, ...) {
    char buffer[2048];
    va_list list;
    va_start(list, text);
    vsnprintf(buffer, sizeof buffer, text, list);
    va_end(list);
    return buffer;
}

void event(const std::string& text) {
    Guard guard;
    fprintf(events, "%10.2f %6ld %04lx %s\n", now(), frame, GetCurrentThreadId(), text.c_str());
    fflush(events);
}

std::string where(const void* address) {        // module+offset, or the address itself inside the program
    HMODULE module = nullptr;
    char path[MAX_PATH] = "?";
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<const char*>(address), &module))
        return format("%p", address);
    if (module == GetModuleHandleA(nullptr)) return format("%06x", unsigned(uintptr_t(address)));
    GetModuleFileNameA(module, path, sizeof path);
    const char* name = strrchr(path, '\\');
    return format("%s+%x", name ? name + 1 : path, unsigned(uintptr_t(address) - uintptr_t(module)));
}

// Names -----------------------------------------------------------------------------------------------------------------
std::string fourcc(DWORD f) {
    static const std::map<DWORD, const char*> names = {{0, "UNKNOWN"}, {20, "R8G8B8"}, {21, "A8R8G8B8"}, {22, "X8R8G8B8"},
        {23, "R5G6B5"}, {24, "X1R5G5B5"}, {25, "A1R5G5B5"}, {26, "A4R4G4B4"}, {28, "A8"}, {30, "X4R4G4B4"}, {32, "A8B8G8R8"},
        {33, "X8B8G8R8"}, {34, "G16R16"}, {41, "P8"}, {50, "L8"}, {51, "A8L8"}, {52, "A4L4"}, {60, "V8U8"}, {61, "L6V5U5"},
        {62, "X8L8V8U8"}, {63, "Q8W8V8U8"}, {64, "V16U16"}, {70, "D16_LOCKABLE"}, {71, "D32"}, {73, "D15S1"}, {75, "D24S8"},
        {77, "D24X8"}, {79, "D24X4S4"}, {80, "D16"}, {81, "L16"}, {100, "VERTEXDATA"}, {101, "INDEX16"}, {102, "INDEX32"},
        {111, "R16F"}, {113, "A16B16G16R16F"}, {114, "R32F"}, {116, "A32B32G32R32F"}};
    if (auto it = names.find(f); it != names.end()) return it->second;
    if (f > 0xFFFF) return {char(f), char(f >> 8), char(f >> 16), char(f >> 24)};
    return format("%lu", f);
}
const char* pool(DWORD p) { static const char* n[] = {"DEFAULT", "MANAGED", "SYSTEMMEM", "SCRATCH"}; return p < 4 ? n[p] : "?"; }

std::string describe(IDirect3DSurface9* surface) {
    if (!surface) return "none";
    D3DSURFACE_DESC d{};
    surface->GetDesc(&d);
    return format("%s %ux%u usage=%lx %s ms=%d", fourcc(d.Format).c_str(), d.Width, d.Height, d.Usage, pool(d.Pool), d.MultiSampleType);
}
std::string describe(IDirect3DBaseTexture9* texture) {
    if (!texture) return "none";
    D3DSURFACE_DESC d{};
    const char* kind = "2D";
    switch (texture->GetType()) {
    case D3DRTYPE_TEXTURE: static_cast<IDirect3DTexture9*>(texture)->GetLevelDesc(0, &d); break;
    case D3DRTYPE_CUBETEXTURE: static_cast<IDirect3DCubeTexture9*>(texture)->GetLevelDesc(0, &d); kind = "cube"; break;
    default: return "volume";
    }
    return format("%s %s usage=%lx%s", kind, fourcc(d.Format).c_str(), d.Usage, texture->GetLevelCount() > 1 ? " mips" : "");
}

// What the device was told ------------------------------------------------------------------------------------------------
struct State {
    DWORD render[256], stage[8][33], sampler[21][14];
    IDirect3DBaseTexture9* texture[21];
    void *vs, *ps, *declaration;
    DWORD fvf;
    IDirect3DSurface9 *target[4], *depth;
    UINT stride;
} state;
struct Shader { std::string name; };
std::map<void*, Shader> shaders;
std::map<void*, std::string> declarations;

struct Stats {
    int frames = 0;
    std::map<int, unsigned> calls;
    std::map<std::string, std::map<std::string, unsigned>> groups;
    std::map<uint64_t, unsigned> render, stage, sampler;
    void add(const char* group, const std::string& key, unsigned n = 1) { groups[group][key] += n; }
};
Stats totals, current;
bool collecting;
int trace_left, collect_left;
FILE* trace;
std::string collect_name;
volatile unsigned main_draws;   // in the last picture of the main thread
unsigned frame_draws, frame_primitives, frame_qpc, frame_sleeps, frame_sleep_ms, frame_ticks;
std::vector<unsigned> draws_per_frame;
unsigned seen[METHODS];

void write_json(const std::string& path, const Stats& s) {
    FILE* file = fopen(path.c_str(), "w");
    if (!file) return;
    auto quoted = [](const std::string& t) { std::string r = "\""; for (char c : t) { if (c == '"' || c == '\\') r += '\\'; r += c; } return r + "\""; };
    fprintf(file, "{\n\"frames\": %d,\n\"draws_per_frame\": [", s.frames);
    for (size_t i = 0; i < draws_per_frame.size() && &s == &current; ++i) fprintf(file, "%s%u", i ? "," : "", draws_per_frame[i]);
    fprintf(file, "],\n\"calls\": {");
    const char* comma = "";
    for (auto& [id, n] : s.calls) { fprintf(file, "%s\n  %s: %u", comma, quoted(METHOD[id].name).c_str(), n); comma = ","; }
    auto packed = [&](const char* name, const std::map<uint64_t, unsigned>& map) {
        fprintf(file, "},\n\"%s\": {", name);
        const char* c = "";
        for (auto& [key, n] : map) { fprintf(file, "%s\n  \"%u.%u=0x%x\": %u", c, unsigned(key >> 48), unsigned(key >> 32) & 0xFFFF, unsigned(key), n); c = ","; }
    };
    packed("SetRenderState", s.render);
    packed("SetTextureStageState", s.stage);
    packed("SetSamplerState", s.sampler);
    for (auto& [group, map] : s.groups) {
        fprintf(file, "},\n%s: {", quoted(group).c_str());
        comma = "";
        for (auto& [key, n] : map) { fprintf(file, "%s\n  %s: %u", comma, quoted(key).c_str(), n); comma = ","; }
    }
    fprintf(file, "}\n}\n");
    fclose(file);
}

uint64_t pack(DWORD a, DWORD b, DWORD value) { return uint64_t(a) << 48 | uint64_t(b) << 32 | value; }

// One line per draw that says what the call lines before it add up to; the format is in docs/reference-baseline.md.
void trace_draw(const char* kind, DWORD primitive, unsigned primitives) {
    const DWORD* r = state.render;
    fprintf(trace, "= draw %u %s primitive=%lu count=%u vs=%s ps=%s target=[%s] depth=[%s] vertex=[%s]", frame_draws - 1, kind, primitive, primitives,
            state.vs ? shaders[state.vs].name.c_str() : "fixed", state.ps ? shaders[state.ps].name.c_str() : "fixed",
            describe(state.target[0]).c_str(), describe(state.depth).c_str(),
            state.declaration ? declarations[state.declaration].c_str() : format("fvf %lx", state.fvf).c_str());
    fprintf(trace, " blend=%lu:%lu,%lu,%lu test=%lu:%lu,%lu z=%lu,%lu,%lu cull=%lu mask=%lx scissor=%lu fog=%lu:%lu,%g,%g,%08lx bias=%g",
            r[D3DRS_ALPHABLENDENABLE], r[D3DRS_SRCBLEND], r[D3DRS_DESTBLEND], r[D3DRS_BLENDOP], r[D3DRS_ALPHATESTENABLE], r[D3DRS_ALPHAFUNC], r[D3DRS_ALPHAREF],
            r[D3DRS_ZENABLE], r[D3DRS_ZWRITEENABLE], r[D3DRS_ZFUNC], r[D3DRS_CULLMODE], r[D3DRS_COLORWRITEENABLE], r[D3DRS_SCISSORTESTENABLE],
            r[D3DRS_FOGENABLE], r[D3DRS_FOGTABLEMODE], double(reinterpret_cast<const float&>(r[D3DRS_FOGSTART])), double(reinterpret_cast<const float&>(r[D3DRS_FOGEND])),
            r[D3DRS_FOGCOLOR], double(reinterpret_cast<const float&>(r[D3DRS_DEPTHBIAS])));
    fprintf(trace, " stencil=%lu:%lu,%lu,%lu,%lu,ref=%lx,mask=%lx,write=%lx", r[D3DRS_STENCILENABLE], r[D3DRS_STENCILFUNC], r[D3DRS_STENCILPASS],
            r[D3DRS_STENCILFAIL], r[D3DRS_STENCILZFAIL], r[D3DRS_STENCILREF], r[D3DRS_STENCILMASK], r[D3DRS_STENCILWRITEMASK]);
    for (int i = 0; i < 4; ++i) {
        const DWORD *t = state.stage[i], *s = state.sampler[i];
        if (state.texture[i]) {
            D3DSURFACE_DESC d{};
            if (state.texture[i]->GetType() == D3DRTYPE_TEXTURE) static_cast<IDirect3DTexture9*>(state.texture[i])->GetLevelDesc(0, &d);
            fprintf(trace, " tex%d=[%p %s %ux%u levels=%lu address=%lu,%lu filter=%lu,%lu,%lu bias=%g]", i, static_cast<void*>(state.texture[i]), fourcc(d.Format).c_str(),
                    d.Width, d.Height, state.texture[i]->GetLevelCount(), s[1], s[2], s[5], s[6], s[7], double(reinterpret_cast<const float&>(s[8])));
        }
        if (!state.ps) fprintf(trace, " stage%d=[%lu:%lx,%lx %lu:%lx,%lx]", i, t[D3DTSS_COLOROP], t[D3DTSS_COLORARG1], t[D3DTSS_COLORARG2], t[D3DTSS_ALPHAOP], t[D3DTSS_ALPHAARG1], t[D3DTSS_ALPHAARG2]);
    }
    fputc('\n', trace);
}

void count_draw(const char* kind, DWORD primitive, unsigned primitives) {
    ++frame_draws;
    frame_primitives += primitives;
    if (trace) trace_draw(kind, primitive, primitives);
    if (!collecting) return;
    Stats& s = current;
    const DWORD* r = state.render;
    std::string vs = state.vs ? shaders[state.vs].name : "fixed", ps = state.ps ? shaders[state.ps].name : "fixed";
    std::string target = describe(state.target[0]);
    s.add("draw kind", format("%s primitive=%lu", kind, primitive));
    s.add("draw pipeline", (state.vs ? "vs+" : "fixed+") + std::string(state.ps ? "ps" : "fixed"));
    s.add("draw shaders", "vs=" + vs + " ps=" + ps);
    s.add("draw target", target + " depth=" + describe(state.depth));
    s.add("draw vertex", state.declaration ? "decl " + declarations[state.declaration] : format("fvf 0x%lx stride=%u", state.fvf, state.stride));
    s.add("draw blend", format("on=%lu src=%lu dst=%lu op=%lu test=%lu func=%lu", r[D3DRS_ALPHABLENDENABLE], r[D3DRS_SRCBLEND], r[D3DRS_DESTBLEND], r[D3DRS_BLENDOP], r[D3DRS_ALPHATESTENABLE], r[D3DRS_ALPHAFUNC]));
    s.add("draw depth", format("z=%lu write=%lu func=%lu cull=%lu mask=%lx stencil=%lu fog=%lu bias=%lx,%lx fill=%lu", r[D3DRS_ZENABLE], r[D3DRS_ZWRITEENABLE], r[D3DRS_ZFUNC], r[D3DRS_CULLMODE], r[D3DRS_COLORWRITEENABLE], r[D3DRS_STENCILENABLE], r[D3DRS_FOGENABLE], r[D3DRS_DEPTHBIAS], r[D3DRS_SLOPESCALEDEPTHBIAS], r[D3DRS_FILLMODE]));
    if (!state.vs) s.add("draw fixed lighting", format("lighting=%lu specular=%lu", r[D3DRS_LIGHTING], r[D3DRS_SPECULARENABLE]));
    std::string stages;
    for (int i = 0; i < 8; ++i) {
        if (state.texture[i]) s.add("draw textures", format("stage %d ", i) + describe(state.texture[i]));
        const DWORD* t = state.stage[i];
        if (!state.ps && t[D3DTSS_COLOROP] > D3DTOP_DISABLE)
            stages += format("[%d c%lu(%lx,%lx) a%lu(%lx,%lx) tc%lx tt%lx]", i, t[D3DTSS_COLOROP], t[D3DTSS_COLORARG1], t[D3DTSS_COLORARG2], t[D3DTSS_ALPHAOP], t[D3DTSS_ALPHAARG1], t[D3DTSS_ALPHAARG2], t[D3DTSS_TEXCOORDINDEX], t[D3DTSS_TEXTURETRANSFORMFLAGS]);
        else if (!state.ps) break;
    }
    if (!state.ps) s.add("draw fixed stages", stages);
}

// Every method call passes here first; the arguments start with the object.
#define IS(name) (id == name##_id)
constexpr int find(const char* name) {
    for (int i = 0; i < METHODS; ++i) {
        const char *a = METHOD[i].name, *b = name;
        while (*a && *a == *b) ++a, ++b;
        if (!*a && !*b) return i;
    }
    return -1;
}
#define ID(type, name) static const int type##_##name = find(#type "." #name)
ID(Device, SetRenderState); ID(Device, SetTextureStageState); ID(Device, SetSamplerState); ID(Device, SetTexture);
ID(Device, SetVertexShader); ID(Device, SetPixelShader); ID(Device, SetVertexDeclaration); ID(Device, SetFVF);
ID(Device, SetRenderTarget); ID(Device, SetDepthStencilSurface); ID(Device, SetStreamSource); ID(Device, DrawPrimitive);
ID(Device, DrawIndexedPrimitive); ID(Device, DrawPrimitiveUP); ID(Device, DrawIndexedPrimitiveUP); ID(Device, StretchRect);
ID(Device, GetRenderTargetData); ID(Device, UpdateTexture); ID(Device, UpdateSurface); ID(Device, SetTransform);
ID(Device, SetScissorRect); ID(Device, SetVertexShaderConstantF); ID(Device, SetPixelShaderConstantF); ID(Device, Clear); ID(Device, SetViewport);
ID(Device, ColorFill); ID(Surface, LockRect); ID(Texture, LockRect); ID(CubeTexture, LockRect); ID(VertexBuffer, Lock);
ID(IndexBuffer, Lock); ID(Query, GetData); ID(StateBlock, Apply); ID(InputDevice8A, SetProperty); ID(InputDevice8A, GetDeviceData);
ID(InputDevice8A, GetDeviceState); ID(SoundBuffer8, Play); ID(Device, CreateDepthStencilSurface); ID(Device, CreateTexture);
ID(Device, CreateRenderTarget); ID(Device, SetLight); ID(Device, SetMaterial); ID(Device, LightEnable);

// What a call points to: shader constants, matrices, viewports and vertices given with the draw.
struct Data { const void* start = nullptr; size_t size = 0; };
Data pointed(int id, Words a) {
    auto at = [](uint32_t p, size_t n) { return Data{reinterpret_cast<const void*>(uintptr_t(p)), n}; };
    auto vertices = [](DWORD primitive, unsigned n) { return primitive == D3DPT_TRIANGLELIST ? n * 3 : primitive == D3DPT_LINELIST ? n * 2 : primitive == D3DPT_LINESTRIP ? n + 1 : primitive == D3DPT_POINTLIST ? n : n + 2; };
    if (id == Device_SetVertexShaderConstantF || id == Device_SetPixelShaderConstantF) return at(a[2], a[3] * 16);
    if (id == Device_SetTransform) return at(a[2], 64);
    if (id == Device_SetViewport) return at(a[1], 24);
    if (id == Device_SetScissorRect) return at(a[1], 16);
    if (id == Device_DrawPrimitiveUP) return at(a[3], vertices(a[1], a[2]) * a[4]);
    if (id == Device_DrawIndexedPrimitiveUP) return at(a[7], a[3] * a[8]);
    return {};
}
uint32_t frame_hash = 2166136261u, last_hash;
void hash(const void* data, size_t size) { for (size_t i = 0; i < size; ++i) frame_hash = (frame_hash ^ static_cast<const uint8_t*>(data)[i]) * 16777619u; }

void record(int id, Words a) {
    if (id >= Input8A_FIRST) return;
    Stats* both[] = {&totals, collecting ? &current : nullptr};
    for (Stats* s : both) {
        if (!s) continue;
        ++s->calls[id];
        if (id == Device_SetRenderState) ++s->render[pack(0, a[1], a[2])];
        else if (id == Device_SetTextureStageState) ++s->stage[pack(a[1], a[2], a[3])];
        else if (id == Device_SetSamplerState) ++s->sampler[pack(a[1], a[2], a[3])];
        else if (id == Device_StretchRect) s->add("StretchRect", describe(reinterpret_cast<IDirect3DSurface9*>(a[1])) + (a[2] ? " part" : "") + " -> " + describe(reinterpret_cast<IDirect3DSurface9*>(a[3])) + (a[4] ? " part" : "") + format(" filter=%u", a[5]));
        else if (id == Device_GetRenderTargetData) s->add("GetRenderTargetData", describe(reinterpret_cast<IDirect3DSurface9*>(a[1])) + " -> " + describe(reinterpret_cast<IDirect3DSurface9*>(a[2])));
        else if (id == Device_UpdateSurface) s->add("UpdateSurface", describe(reinterpret_cast<IDirect3DSurface9*>(a[1])) + " -> " + describe(reinterpret_cast<IDirect3DSurface9*>(a[3])));
        else if (id == Device_UpdateTexture) s->add("UpdateTexture", describe(reinterpret_cast<IDirect3DBaseTexture9*>(a[1])) + " -> " + describe(reinterpret_cast<IDirect3DBaseTexture9*>(a[2])));
        else if (id == Device_ColorFill) s->add("ColorFill", describe(reinterpret_cast<IDirect3DSurface9*>(a[1])));
        else if (id == Device_SetRenderTarget) s->add("SetRenderTarget", format("%u: ", a[1]) + describe(reinterpret_cast<IDirect3DSurface9*>(a[2])));
        else if (id == Device_SetTransform) s->add("SetTransform", format("%u", a[1]));
        else if (id == Device_SetVertexShaderConstantF) s->add("SetVertexShaderConstantF", format("c%u +%u", a[1], a[3]));
        else if (id == Device_SetPixelShaderConstantF) s->add("SetPixelShaderConstantF", format("c%u +%u", a[1], a[3]));
        else if (id == Device_Clear) s->add("Clear", format("rects=%u flags=%u z=%g stencil=%u", a[1], a[3], *reinterpret_cast<float*>(&a[5]), a[6]));
        else if (id == Device_SetViewport) { auto* v = reinterpret_cast<D3DVIEWPORT9*>(a[1]); s->add("SetViewport", format("%lu,%lu %lux%lu z=%g..%g", v->X, v->Y, v->Width, v->Height, v->MinZ, v->MaxZ)); }
        else if (id == Surface_LockRect) s->add("Surface.LockRect", describe(reinterpret_cast<IDirect3DSurface9*>(a[0])) + (a[2] ? " part" : "") + format(" flags=%x", a[3]));
        else if (id == Texture_LockRect || id == CubeTexture_LockRect) s->add("Texture.LockRect", describe(reinterpret_cast<IDirect3DBaseTexture9*>(a[0])) + format(" flags=%x", id == Texture_LockRect ? a[4] : a[5]));
        else if (id == VertexBuffer_Lock) { D3DVERTEXBUFFER_DESC d; reinterpret_cast<IDirect3DVertexBuffer9*>(a[0])->GetDesc(&d); s->add("VertexBuffer.Lock", format("usage=%lx %s flags=%x %s", d.Usage, pool(d.Pool), a[4], a[2] ? "part" : "whole")); }
        else if (id == IndexBuffer_Lock) { D3DINDEXBUFFER_DESC d; reinterpret_cast<IDirect3DIndexBuffer9*>(a[0])->GetDesc(&d); s->add("IndexBuffer.Lock", format("usage=%lx %s flags=%x %s", d.Usage, pool(d.Pool), a[4], a[2] ? "part" : "whole")); }
    }
}

void mirror(int id, Words a) {
    if (id == Device_SetRenderState && a[1] < 256) state.render[a[1]] = a[2];
    else if (id == Device_SetTextureStageState && a[1] < 8 && a[2] < 33) state.stage[a[1]][a[2]] = a[3];
    else if (id == Device_SetSamplerState && a[1] < 21 && a[2] < 14) state.sampler[a[1]][a[2]] = a[3];
    else if (id == Device_SetTexture && a[1] < 21) state.texture[a[1]] = reinterpret_cast<IDirect3DBaseTexture9*>(a[2]);
    else if (id == Device_SetVertexShader) state.vs = reinterpret_cast<void*>(a[1]);
    else if (id == Device_SetPixelShader) state.ps = reinterpret_cast<void*>(a[1]);
    else if (id == Device_SetVertexDeclaration) state.declaration = reinterpret_cast<void*>(a[1]);
    else if (id == Device_SetFVF) { state.fvf = a[1]; if (a[1]) state.declaration = nullptr; }
    else if (id == Device_SetRenderTarget && a[1] < 4) state.target[a[1]] = reinterpret_cast<IDirect3DSurface9*>(a[2]);
    else if (id == Device_SetDepthStencilSurface) state.depth = reinterpret_cast<IDirect3DSurface9*>(a[1]);
    else if (id == Device_SetStreamSource && a[1] == 0) state.stride = a[4];
    else if (id == Device_DrawPrimitive) count_draw("DrawPrimitive", a[1], a[3]);
    else if (id == Device_DrawIndexedPrimitive) count_draw("DrawIndexedPrimitive", a[1], a[6]);
    else if (id == Device_DrawPrimitiveUP) { state.stride = a[4]; count_draw("DrawPrimitiveUP", a[1], a[2]); }
    else if (id == Device_DrawIndexedPrimitiveUP) { state.stride = a[8]; count_draw("DrawIndexedPrimitiveUP", a[1], a[4]); }
}

struct Range { uint32_t first, last; };
Range libraries[3];             // d3d9, dinput8, dsound: their calls among themselves do not count
void find_libraries() {
    const char* names[] = {"d3d9.dll", "dinput8.dll", "dsound.dll"};
    for (int i = 0; i < 3; ++i)
        if (auto* base = reinterpret_cast<uint8_t*>(GetModuleHandleA(names[i])))
            libraries[i] = {uint32_t(uintptr_t(base)), uint32_t(uintptr_t(base)) + reinterpret_cast<IMAGE_NT_HEADERS32*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew)->OptionalHeader.SizeOfImage};
}

// x87 control word and MXCSR with which each thread calls the libraries, and every change of them.
void check_fpu(int id) {
    struct Control { uint16_t x87; uint32_t sse; };
    static std::map<DWORD, Control> known;
    Control c;
    asm volatile("fnstcw %0" : "=m"(c.x87));
    asm volatile("stmxcsr %0" : "=m"(c.sse));
    c.sse &= 0xFFC0;            // without the sticky exception flags
    auto [it, added] = known.try_emplace(GetCurrentThreadId(), c);
    if (!added && it->second.x87 == c.x87 && it->second.sse == c.sse) return;
    it->second = c;
    event(format("fpu control word %04x mxcsr %04x at %s", c.x87, c.sse, METHOD[id].name));
}

extern "C" void __cdecl on_call(int id, Words a) {
    if (busy_thread == GetCurrentThreadId()) return;
    for (const Range& r : libraries) if (a[-1] - r.first < r.last - r.first) return;
    Guard guard;
    busy_thread = GetCurrentThreadId();
    check_fpu(id);
    bool often = id == Device_SetRenderState || id == Device_SetTextureStageState || id == Device_SetSamplerState;
    if (seen[id] < (often ? 0u : 6u)) {
        std::string text = METHOD[id].name;
        for (int i = 0; i < METHOD[id].arguments; ++i) text += format(" %x", a[i]);
        if (id == InputDevice8A_SetProperty) {
            auto* p = reinterpret_cast<DIPROPDWORD*>(a[2]);
            text += format(" property=%u object=%lx how=%lu value=%ld", a[1], p->diph.dwObj, p->diph.dwHow, long(p->dwData));
        }
        event(text + " from " + where(reinterpret_cast<void*>(a[-1])));
    }
    ++seen[id];
    if (id < Input8A_FIRST) mirror(id, a);
    record(id, a);
    Data data = pointed(id, a);
    if (data.size) hash(data.start, data.size);
    if (trace && id < Input8A_FIRST) {
        fprintf(trace, "%ld %s", frame, METHOD[id].name);
        for (int i = 1; i < METHOD[id].arguments; ++i) fprintf(trace, " %x", a[i]);
        fprintf(trace, " @%s", where(reinterpret_cast<void*>(a[-1])).c_str());
        for (size_t i = 0; i < data.size / 4; ++i) fprintf(trace, "%s%08x", i ? " " : " : ", static_cast<const uint32_t*>(data.start)[i]);
        fputc('\n', trace);
    }
    busy_thread = 0;
}

// Method tables ---------------------------------------------------------------------------------------------------------
struct Table { void** methods; std::vector<void*> real, target; void* code = nullptr; };
std::vector<Table*> tables;
std::map<int, void*> replacements;

void watch(void* object, int first, int count) {
    if (!object) return;
    Guard guard;
    find_libraries();
    void** methods = *static_cast<void***>(object);
    std::erase_if(tables, [&](Table* t) { return t->methods == methods && *methods != t->code; });   // the DLL was loaded again
    for (Table* t : tables) if (t->methods == methods) return;
    auto* table = new Table{methods, std::vector<void*>(methods, methods + count), std::vector<void*>(methods, methods + count)};
    auto* code = static_cast<uint8_t*>(VirtualAlloc(nullptr, count * 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    table->code = code;
    tables.push_back(table);
    DWORD old;
    VirtualProtect(methods, count * 4, PAGE_READWRITE, &old);
    for (int i = 0; i < count; ++i) {
        if (auto it = replacements.find(first + i); it != replacements.end()) table->target[i] = it->second;
        uint8_t* c = code + i * 32;
        auto put32 = [&c](uint32_t v) { memcpy(c, &v, 4); c += 4; };
        for (uint8_t b : {0x60, 0x9C, 0x8D, 0x44, 0x24, 0x28, 0x50, 0x68}) *c++ = b;     // pushad, pushfd, push arguments
        put32(first + i);
        *c++ = 0xE8;
        put32(uint32_t(uintptr_t(&on_call)) - uint32_t(uintptr_t(c)) - 4);
        for (uint8_t b : {0x83, 0xC4, 0x08, 0x9D, 0x61, 0xFF, 0x25}) *c++ = b;           // popfd, popad, jmp [target]
        put32(uint32_t(uintptr_t(&table->target[i])));
        methods[i] = code + i * 32;
    }
    VirtualProtect(methods, count * 4, old, &old);
}
#define WATCH(object, type) watch(object, type##_FIRST, type##_COUNT)

template <class F> F real(void* object, int id, int first) {
    void** methods = *static_cast<void***>(object);
    for (Table* t : tables) if (t->methods == methods) return reinterpret_cast<F>(t->real[id - first]);
    event(format("no original for %s", METHOD[id].name));
    return nullptr;
}

// Replaced methods ------------------------------------------------------------------------------------------------------
#define REPLACED(type, name, arguments, values) \
    using type##_##name##_t = HRESULT(__stdcall*) arguments; \
    HRESULT __stdcall type##_##name##_new arguments { \
        static const int id = find(#type "." #name); \
        HRESULT hr = real<type##_##name##_t>(self, id, type##_FIRST) values;

void created(const char* what, const std::string& key) { Guard guard; totals.add(what, key); if (collecting) current.add(what, key); }

REPLACED(Device, CreateTexture, (IDirect3DDevice9* self, UINT w, UINT h, UINT levels, DWORD usage, D3DFORMAT f, D3DPOOL p, IDirect3DTexture9** t, HANDLE* s), (self, w, h, levels, usage, f, p, t, s))
    created("CreateTexture", format("%s usage=%lx %s levels=%s", fourcc(f).c_str(), usage, pool(p), levels == 1 ? "1" : levels ? "n" : "all"));
    if (usage) event(format("CreateTexture %ux%u levels=%u usage=%lx %s %s -> %lx", w, h, levels, usage, fourcc(f).c_str(), pool(p), hr));
    if (SUCCEEDED(hr)) {
        WATCH(*t, Texture);
        IDirect3DSurface9* level = nullptr;
        Guard guard;
        busy_thread = GetCurrentThreadId();
        if (SUCCEEDED((*t)->GetSurfaceLevel(0, &level))) { WATCH(level, Surface); level->Release(); }
        busy_thread = 0;
    }
    return hr;
}
REPLACED(Device, CreateCubeTexture, (IDirect3DDevice9* self, UINT e, UINT levels, DWORD usage, D3DFORMAT f, D3DPOOL p, IDirect3DCubeTexture9** t, HANDLE* s), (self, e, levels, usage, f, p, t, s))
    created("CreateCubeTexture", format("%s %u usage=%lx %s", fourcc(f).c_str(), e, usage, pool(p)));
    if (SUCCEEDED(hr)) WATCH(*t, CubeTexture);
    return hr;
}
REPLACED(Device, CreateVolumeTexture, (IDirect3DDevice9* self, UINT w, UINT h, UINT d, UINT levels, DWORD usage, D3DFORMAT f, D3DPOOL p, IDirect3DVolumeTexture9** t, HANDLE* s), (self, w, h, d, levels, usage, f, p, t, s))
    created("CreateVolumeTexture", format("%s %ux%ux%u usage=%lx %s", fourcc(f).c_str(), w, h, d, usage, pool(p)));
    if (SUCCEEDED(hr)) WATCH(*t, VolumeTexture);
    return hr;
}
REPLACED(Device, CreateVertexBuffer, (IDirect3DDevice9* self, UINT n, DWORD usage, DWORD fvf, D3DPOOL p, IDirect3DVertexBuffer9** b, HANDLE* s), (self, n, usage, fvf, p, b, s))
    created("CreateVertexBuffer", format("usage=%lx fvf=%lx %s", usage, fvf, pool(p)));
    if (SUCCEEDED(hr)) WATCH(*b, VertexBuffer);
    return hr;
}
REPLACED(Device, CreateIndexBuffer, (IDirect3DDevice9* self, UINT n, DWORD usage, D3DFORMAT f, D3DPOOL p, IDirect3DIndexBuffer9** b, HANDLE* s), (self, n, usage, f, p, b, s))
    created("CreateIndexBuffer", format("usage=%lx %s %s", usage, fourcc(f).c_str(), pool(p)));
    if (SUCCEEDED(hr)) WATCH(*b, IndexBuffer);
    return hr;
}
REPLACED(Device, CreateRenderTarget, (IDirect3DDevice9* self, UINT w, UINT h, D3DFORMAT f, D3DMULTISAMPLE_TYPE m, DWORD q, BOOL l, IDirect3DSurface9** t, HANDLE* s), (self, w, h, f, m, q, l, t, s))
    created("CreateRenderTarget", format("%s %ux%u ms=%d lockable=%d", fourcc(f).c_str(), w, h, m, l));
    event(format("CreateRenderTarget %s %ux%u ms=%d,%lu lockable=%d -> %lx", fourcc(f).c_str(), w, h, m, q, l, hr));
    if (SUCCEEDED(hr)) WATCH(*t, Surface);
    return hr;
}
REPLACED(Device, CreateDepthStencilSurface, (IDirect3DDevice9* self, UINT w, UINT h, D3DFORMAT f, D3DMULTISAMPLE_TYPE m, DWORD q, BOOL d, IDirect3DSurface9** t, HANDLE* s), (self, w, h, f, m, q, d, t, s))
    created("CreateDepthStencilSurface", format("%s %ux%u ms=%d discard=%d", fourcc(f).c_str(), w, h, m, d));
    event(format("CreateDepthStencilSurface %s %ux%u ms=%d,%lu discard=%d -> %lx", fourcc(f).c_str(), w, h, m, q, d, hr));
    if (SUCCEEDED(hr)) WATCH(*t, Surface);
    return hr;
}
REPLACED(Device, CreateOffscreenPlainSurface, (IDirect3DDevice9* self, UINT w, UINT h, D3DFORMAT f, D3DPOOL p, IDirect3DSurface9** t, HANDLE* s), (self, w, h, f, p, t, s))
    created("CreateOffscreenPlainSurface", format("%s %ux%u %s", fourcc(f).c_str(), w, h, pool(p)));
    event(format("CreateOffscreenPlainSurface %s %ux%u %s -> %lx", fourcc(f).c_str(), w, h, pool(p), hr));
    if (SUCCEEDED(hr)) WATCH(*t, Surface);
    return hr;
}
REPLACED(Device, CreateQuery, (IDirect3DDevice9* self, D3DQUERYTYPE t, IDirect3DQuery9** q), (self, t, q))
    created("CreateQuery", format("type=%d %s -> %lx", t, q ? "create" : "test", hr));
    if (SUCCEEDED(hr) && q) WATCH(*q, Query);
    return hr;
}
REPLACED(Device, CreateStateBlock, (IDirect3DDevice9* self, D3DSTATEBLOCKTYPE t, IDirect3DStateBlock9** b), (self, t, b))
    created("CreateStateBlock", format("type=%d", t));
    if (SUCCEEDED(hr)) WATCH(*b, StateBlock);
    return hr;
}
REPLACED(Device, GetSwapChain, (IDirect3DDevice9* self, UINT i, IDirect3DSwapChain9** c), (self, i, c))
    if (SUCCEEDED(hr)) WATCH(*c, SwapChain);
    return hr;
}
REPLACED(Device, GetRenderTarget, (IDirect3DDevice9* self, DWORD i, IDirect3DSurface9** t), (self, i, t))
    if (SUCCEEDED(hr)) { WATCH(*t, Surface); if (i < 4) state.target[i] = *t; }
    return hr;
}
REPLACED(Device, GetDepthStencilSurface, (IDirect3DDevice9* self, IDirect3DSurface9** t), (self, t))
    if (SUCCEEDED(hr)) { WATCH(*t, Surface); state.depth = *t; }
    return hr;
}
REPLACED(Device, GetBackBuffer, (IDirect3DDevice9* self, UINT i, UINT n, D3DBACKBUFFER_TYPE k, IDirect3DSurface9** t), (self, i, n, k, t))
    if (SUCCEEDED(hr)) WATCH(*t, Surface);
    return hr;
}

void name_shader(void* shader, const DWORD* code) {
    size_t n = 1;       // a comment holds its length in bits 16..30; other tokens never look like the end token in 1.x
    while (code[n] != 0x0000FFFF) n += (code[n] & 0xFFFF) == 0xFFFE ? 1 + (code[n] >> 16 & 0x7FFF) : 1;
    ++n;
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < n * 4; ++i) hash = (hash ^ reinterpret_cast<const uint8_t*>(code)[i]) * 16777619u;
    std::string name = format("%s_%lu_%lu_%08x", code[0] >> 16 == 0xFFFF ? "ps" : "vs", code[0] >> 8 & 255, code[0] & 255, hash);
    if (FILE* file = fopen((out + "\\shaders\\" + name + ".bin").c_str(), "wb")) { fwrite(code, 4, n, file); fclose(file); }
    Guard guard;
    shaders[shader] = {name};
    totals.add("CreateShader", name);
}
REPLACED(Device, CreateVertexShader, (IDirect3DDevice9* self, const DWORD* c, IDirect3DVertexShader9** s), (self, c, s))
    if (SUCCEEDED(hr)) name_shader(*s, c); else event(format("CreateVertexShader failed %lx", hr));
    return hr;
}
REPLACED(Device, CreatePixelShader, (IDirect3DDevice9* self, const DWORD* c, IDirect3DPixelShader9** s), (self, c, s))
    if (SUCCEEDED(hr)) name_shader(*s, c); else event(format("CreatePixelShader failed %lx", hr));
    return hr;
}
REPLACED(Device, CreateVertexDeclaration, (IDirect3DDevice9* self, const D3DVERTEXELEMENT9* e, IDirect3DVertexDeclaration9** d), (self, e, d))
    std::string text;
    for (; e->Stream != 0xFF; ++e) text += format("%d+%d:t%d.u%d.%d ", e->Stream, e->Offset, e->Type, e->Usage, e->UsageIndex);
    created("CreateVertexDeclaration", text);
    if (SUCCEEDED(hr)) { Guard guard; declarations[*d] = text; }
    return hr;
}

std::string parameters(const D3DPRESENT_PARAMETERS* p) {
    return format("back=%ux%u %s count=%u ms=%d,%lu swap=%d window=%p windowed=%d autodepth=%d %s flags=%lx refresh=%u interval=%x",
        p->BackBufferWidth, p->BackBufferHeight, fourcc(p->BackBufferFormat).c_str(), p->BackBufferCount, p->MultiSampleType, p->MultiSampleQuality,
        p->SwapEffect, p->hDeviceWindow, p->Windowed, p->EnableAutoDepthStencil, fourcc(p->AutoDepthStencilFormat).c_str(), p->Flags,
        p->FullScreen_RefreshRateInHz, p->PresentationInterval);
}

void after_reset(IDirect3DDevice9* device) {
    Guard guard;
    busy_thread = GetCurrentThreadId();
    memset(&state, 0, sizeof state);
    for (int i = 0; i < 256; ++i) device->GetRenderState(D3DRENDERSTATETYPE(i), &state.render[i]);
    for (int s = 0; s < 8; ++s) for (int t = 1; t < 33; ++t) device->GetTextureStageState(s, D3DTEXTURESTAGESTATETYPE(t), &state.stage[s][t]);
    for (int s = 0; s < 8; ++s) for (int t = 1; t < 14; ++t) device->GetSamplerState(s, D3DSAMPLERSTATETYPE(t), &state.sampler[s][t]);
    IDirect3DSurface9* surface = nullptr;
    if (SUCCEEDED(device->GetRenderTarget(0, &surface))) { state.target[0] = surface; WATCH(surface, Surface); surface->Release(); }
    if (SUCCEEDED(device->GetDepthStencilSurface(&surface)) && surface) { state.depth = surface; surface->Release(); }
    busy_thread = 0;
}

REPLACED(Device, Reset, (IDirect3DDevice9* self, D3DPRESENT_PARAMETERS* p), (self, p))
    event("Reset " + parameters(p) + format(" -> %lx", hr));
    if (SUCCEEDED(hr)) after_reset(self);
    return hr;
}

// Present: the only place where pictures and statistics are taken -------------------------------------------------------
struct Request { std::string shot, stats, trace; int count = 0; HANDLE done; } request;
volatile LONG requested;
int pace;

bool save_picture(IDirect3DDevice9* device, const std::string& path) {
    IDirect3DSurface9 *back = nullptr, *resolved = nullptr, *memory = nullptr;
    D3DSURFACE_DESC d{};
    bool ok = false;
    if (FAILED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back))) return false;
    back->GetDesc(&d);
    IDirect3DSurface9* source = back;
    if (d.MultiSampleType && SUCCEEDED(device->CreateRenderTarget(d.Width, d.Height, d.Format, D3DMULTISAMPLE_NONE, 0, FALSE, &resolved, nullptr))) {
        device->StretchRect(back, nullptr, resolved, nullptr, D3DTEXF_NONE);
        source = resolved;
    }
    D3DLOCKED_RECT r;
    if (SUCCEEDED(device->CreateOffscreenPlainSurface(d.Width, d.Height, d.Format, D3DPOOL_SYSTEMMEM, &memory, nullptr)) &&
        SUCCEEDED(device->GetRenderTargetData(source, memory)) && SUCCEEDED(memory->LockRect(&r, nullptr, D3DLOCK_READONLY))) {
        BITMAPFILEHEADER file{0x4D42, 54 + d.Width * d.Height * 4, 0, 0, 54};
        BITMAPINFOHEADER info{40, LONG(d.Width), -LONG(d.Height), 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        if (FILE* f = fopen(path.c_str(), "wb")) {
            fwrite(&file, sizeof file, 1, f);
            fwrite(&info, sizeof info, 1, f);
            for (UINT y = 0; y < d.Height; ++y) fwrite(static_cast<char*>(r.pBits) + y * r.Pitch, 4, d.Width, f);
            fclose(f);
            ok = true;
        }
        memory->UnlockRect();
    }
    if (memory) memory->Release();
    if (resolved) resolved->Release();
    back->Release();
    return ok;
}

void before_present(IDirect3DDevice9* device) {
    Guard guard;
    if (requested && !request.shot.empty()) {
        busy_thread = GetCurrentThreadId();
        bool ok = save_picture(device, out + "\\" + request.shot);
        busy_thread = 0;
        event("shot " + request.shot + (ok ? "" : " FAILED") + format(" draws=%u steps=%lu", frame_draws, *reinterpret_cast<DWORD*>(TICKS)));
        request.shot.clear();
        InterlockedExchange(&requested, 0);
        SetEvent(request.done);
    }
}

// With the simulated clock the scenario acts only while the program stands between two pictures.
volatile LONG scenario_until = 0x7FFFFFFF;      // the scenario sleeps up to this picture
HANDLE scenario_sleeps, picture_done;
void meet_scenario() {
    SetEvent(picture_done);
    while (clock_step && scenario_until <= clock_frames) WaitForSingleObject(scenario_sleeps, 1000);
}

void after_present() {
    Guard guard;
    ++totals.frames;
    if (collecting) {
        ++current.frames;
        draws_per_frame.push_back(frame_draws);
        if (--collect_left == 0) {
            write_json(out + "\\" + collect_name + ".json", current);
            collecting = false;
            SetEvent(request.done);
        }
    }
    if (trace && --trace_left == 0) { fclose(trace); trace = nullptr; SetEvent(request.done); }
    if (trace) fprintf(trace, "# picture %lu\n", steps_begun + 1);    // with the clock "steps" one step comes before the next picture
    if (requested && !request.stats.empty()) {
        current = {};
        draws_per_frame.clear();
        collect_name = request.stats;
        collect_left = request.count;
        collecting = true;
        request.stats.clear();
        InterlockedExchange(&requested, 0);
    }
    if (requested && !request.trace.empty()) {
        trace = fopen((out + "\\" + request.trace + ".trace").c_str(), "w");
        trace_left = request.count;
        if (trace) fprintf(trace, "# picture %lu\n", steps_begun + 1);
        request.trace.clear();
        InterlockedExchange(&requested, 0);
    }
    last_hash = frame_hash;
    frame_hash = 2166136261u;
    frame_draws = frame_primitives = frame_qpc = frame_sleeps = frame_sleep_ms = frame_ticks = 0;
    InterlockedIncrement(&frame);
}

using Present_t = HRESULT(__stdcall*)(IDirect3DDevice9*, const RECT*, const RECT*, HWND, const RGNDATA*);
HRESULT __stdcall Device_Present_new(IDirect3DDevice9* self, const RECT* a, const RECT* b, HWND w, const RGNDATA* r) {
    static const int id = find("Device.Present");
    static double last;
    before_present(self);
    double start = now();
    unsigned draws = frame_draws, primitives = frame_primitives, qpc = frame_qpc, sleeps = frame_sleeps, slept = frame_sleep_ms, ticks = frame_ticks;
    uint32_t input = frame_hash;
    HRESULT hr = real<Present_t>(self, id, Device_FIRST)(self, a, b, w, r);
    while (pace && now() - last < pace) Sleep(1);
    last = now();
    fprintf(frames, "%ld,%.3f,%.3f,%lx,%u,%u,%u,%u,%u,%u,%lu,%08x,%04lx\n", frame, start, last, hr, draws, primitives, qpc, ticks, sleeps, slept,
            *reinterpret_cast<DWORD*>(TICKS), input, GetCurrentThreadId());
    after_present();
    if (GetCurrentThreadId() == main_thread) {
        main_draws = draws;
        InterlockedIncrement(&clock_frames);
        if (clock_step) meet_scenario();
    }
    return hr;
}

REPLACED(D3D, CreateDevice, (IDirect3D9* self, UINT adapter, D3DDEVTYPE type, HWND focus, DWORD behaviour, D3DPRESENT_PARAMETERS* p, IDirect3DDevice9** d), (self, adapter, type, focus, behaviour, p, d))
    event(format("CreateDevice adapter=%u type=%d focus=%p behaviour=%lx ", adapter, type, focus, behaviour) + parameters(p) + format(" -> %lx", hr));
    if (SUCCEEDED(hr)) {
        window = p->hDeviceWindow ? p->hDeviceWindow : focus;
        main_thread = GetCurrentThreadId();
        WATCH(*d, Device);
        after_reset(*d);
    }
    return hr;
}
REPLACED(D3D, CheckDeviceFormat, (IDirect3D9* self, UINT adapter, D3DDEVTYPE type, D3DFORMAT a, DWORD usage, D3DRESOURCETYPE r, D3DFORMAT f), (self, adapter, type, a, usage, r, f))
    created("CheckDeviceFormat", format("adapter=%s usage=%lx type=%d %s -> %lx", fourcc(a).c_str(), usage, r, fourcc(f).c_str(), hr));
    return hr;
}
REPLACED(D3D, CheckDeviceMultiSampleType, (IDirect3D9* self, UINT adapter, D3DDEVTYPE type, D3DFORMAT f, BOOL w, D3DMULTISAMPLE_TYPE m, DWORD* q), (self, adapter, type, f, w, m, q))
    created("CheckDeviceMultiSampleType", format("%s windowed=%d ms=%d -> %lx", fourcc(f).c_str(), w, m, hr));
    return hr;
}

REPLACED(Input8A, CreateDevice, (IDirectInput8A* self, REFGUID g, IDirectInputDevice8A** d, IUnknown* o), (self, g, d, o))
    event(format("DirectInput CreateDevice %s -> %lx", g.Data1 == 0x6F1D2B60 ? "mouse" : g.Data1 == 0x6F1D2B61 ? "keyboard" : format("%08lx", g.Data1).c_str(), hr));
    if (SUCCEEDED(hr)) WATCH(*d, InputDevice8A);
    return hr;
}
// With the clock "steps" sounds play in simulated time as well, or the moment they end would depend on the speed of the
// computer. The arithmetic is that of xmen-native: 48 output samples per millisecond, 32 bits of fraction.
struct Playing { uint64_t bytes = 0, align = 1, at = 0, step = 0; double since = 0; DWORD rate = 0; bool playing = false, looping = false; };
std::map<void*, Playing> sounds;
double simulated();
uint64_t sound_step(DWORD hz) { return uint64_t(std::llround(double(hz) / 48000 * 4294967296.0)); }
Playing& advance(void* buffer) {
    Playing& s = sounds[buffer];
    const double now_ms = simulated();
    const uint64_t frames = s.bytes / s.align;
    if (s.playing && frames) {
        s.at += uint64_t((now_ms - s.since) * 48 + 0.5) * s.step;
        if (s.at >= frames << 32) { if (s.looping) s.at %= frames << 32; else s.at = 0, s.playing = false; }
    }
    s.since = now_ms;
    return s;
}
REPLACED(SoundBuffer8, Play, (IDirectSoundBuffer8* self, DWORD a, DWORD b, DWORD flags), (self, a, b, flags))
    if (by_steps) { Guard guard; Playing& s = advance(self); s.playing = true; s.looping = flags & 1; }
    return hr;
}
REPLACED(SoundBuffer8, Stop, (IDirectSoundBuffer8* self), (self))
    if (by_steps) { Guard guard; advance(self).playing = false; }
    return hr;
}
REPLACED(SoundBuffer8, SetCurrentPosition, (IDirectSoundBuffer8* self, DWORD at), (self, at))
    if (by_steps) { Guard guard; Playing& s = advance(self); s.at = at / s.align << 32; }
    return hr;
}
REPLACED(SoundBuffer8, SetFrequency, (IDirectSoundBuffer8* self, DWORD hz), (self, hz))
    if (by_steps) { Guard guard; Playing& s = advance(self); s.step = sound_step(hz ? hz : s.rate); }
    return hr;
}
REPLACED(SoundBuffer8, GetStatus, (IDirectSoundBuffer8* self, DWORD* status), (self, status))
    if (by_steps && status) { Guard guard; const Playing& s = advance(self); *status = s.playing ? s.looping ? 5 : 1 : 0; }
    return hr;
}
REPLACED(SoundBuffer8, GetCurrentPosition, (IDirectSoundBuffer8* self, DWORD* play, DWORD* write), (self, play, write))
    if (!by_steps) return hr;
    Guard guard;
    const Playing& s = advance(self);
    const uint64_t frames = std::max<uint64_t>(s.bytes / s.align, 1), at = s.at >> 32;
    if (play) *play = DWORD(at * s.align);
    if (write) *write = DWORD((s.playing ? (at + 17) % frames : at) * s.align);
    return hr;
}
void* watched_buffer(void* buffer) { if (buffer) WATCH(buffer, SoundBuffer8); return buffer; }
REPLACED(Sound8, CreateSoundBuffer, (IDirectSound8* self, const DSBUFFERDESC* b, IDirectSoundBuffer** d, IUnknown* o), (self, b, d, o))
    const WAVEFORMATEX* w = b->lpwfxFormat;
    std::string text = w ? format("flags=%lx tag=%d channels=%d rate=%lu bits=%d", b->dwFlags, w->wFormatTag, w->nChannels, w->nSamplesPerSec, w->wBitsPerSample) : format("flags=%lx no format", b->dwFlags);
    created("CreateSoundBuffer", text);
    static int count;
    if (count++ < 60) event(format("CreateSoundBuffer %s bytes=%lu -> %lx", text.c_str(), b->dwBufferBytes, hr));
    if (SUCCEEDED(hr) && w) {
        Guard guard;
        Playing s;
        s.bytes = b->dwBufferBytes; s.align = std::max<uint64_t>(w->nBlockAlign, 1); s.rate = w->nSamplesPerSec; s.step = sound_step(s.rate);
        sounds[*d] = s;
    }
    if (SUCCEEDED(hr)) watched_buffer(*d);
    return hr;
}
REPLACED(SoundBuffer8, QueryInterface, (IDirectSoundBuffer8* self, REFIID g, void** o), (self, g, o))
    created("SoundBuffer.QueryInterface", format("%08lx -> %lx", g.Data1, hr));
    if (SUCCEEDED(hr) && g == IID_IDirectSound3DBuffer) WATCH(*o, Sound3DBuffer);
    else if (SUCCEEDED(hr) && g == IID_IDirectSound3DListener) WATCH(*o, Sound3DListener);
    else if (SUCCEEDED(hr) && g == IID_IDirectSoundNotify) WATCH(*o, SoundNotify);
    else if (SUCCEEDED(hr) && g == IID_IDirectSoundBuffer8) WATCH(*o, SoundBuffer8);
    return hr;
}

// Particles that stand still have the normal 0, and their vertex shader computes rsq(0) * 0. Direct3D 9 hardware gives 0; Wine's
// OpenGL shaders give "not a number" and the particle is not drawn. A normal that is almost 0 shows it.
bool fix_particles;
using DrawIndexedUP = HRESULT(__stdcall*)(IDirect3DDevice9*, D3DPRIMITIVETYPE, UINT, UINT, UINT, const void*, D3DFORMAT, const void*, UINT);
HRESULT __stdcall Device_DrawIndexedPrimitiveUP_new(IDirect3DDevice9* self, D3DPRIMITIVETYPE type, UINT first, UINT count, UINT primitives,
                                                    const void* indices, D3DFORMAT format, const void* vertices, UINT stride) {
    static const int id = find("Device.DrawIndexedPrimitiveUP");
    const auto draw = real<DrawIndexedUP>(self, id, Device_FIRST);
    if (!fix_particles || __builtin_return_address(0) != reinterpret_cast<void*>(0x46E9BA) || (stride != 0x20 && stride != 0x24))
        return draw(self, type, first, count, primitives, indices, format, vertices, stride);
    std::vector<uint8_t> copy(static_cast<const uint8_t*>(vertices), static_cast<const uint8_t*>(vertices) + (first + count) * stride);
    for (size_t at = 0; at < copy.size(); at += stride) {
        auto* normal = reinterpret_cast<float*>(copy.data() + at + 12);
        if (normal[0] == 0 && normal[1] == 0 && normal[2] == 0) normal[0] = 1e-15f;
    }
    return draw(self, type, first, count, primitives, indices, format, copy.data(), stride);
}


#define USE(type, name) replacements[find(#type "." #name)] = reinterpret_cast<void*>(&type##_##name##_new)
HRESULT __stdcall InputDevice8A_GetDeviceState_new(IDirectInputDevice8A*, DWORD, void*);
void register_replacements() {
    USE(Device, CreateTexture); USE(Device, DrawIndexedPrimitiveUP); USE(Device, CreateCubeTexture); USE(Device, CreateVolumeTexture); USE(Device, CreateVertexBuffer);
    USE(Device, CreateIndexBuffer); USE(Device, CreateRenderTarget); USE(Device, CreateDepthStencilSurface);
    USE(Device, CreateOffscreenPlainSurface); USE(Device, CreateQuery); USE(Device, CreateStateBlock); USE(Device, GetSwapChain);
    USE(Device, GetRenderTarget); USE(Device, GetDepthStencilSurface); USE(Device, GetBackBuffer); USE(Device, CreateVertexShader);
    USE(Device, CreatePixelShader); USE(Device, CreateVertexDeclaration); USE(Device, Reset); USE(Device, Present);
    USE(D3D, CreateDevice); USE(D3D, CheckDeviceFormat); USE(D3D, CheckDeviceMultiSampleType);
    USE(InputDevice8A, GetDeviceState); USE(Input8A, CreateDevice); USE(Sound8, CreateSoundBuffer); USE(SoundBuffer8, QueryInterface);
    USE(SoundBuffer8, Play); USE(SoundBuffer8, Stop); USE(SoundBuffer8, SetCurrentPosition); USE(SoundBuffer8, SetFrequency);
    USE(SoundBuffer8, GetStatus); USE(SoundBuffer8, GetCurrentPosition);
}

// Imports ---------------------------------------------------------------------------------------------------------------
std::vector<std::string> files;     // every file the program opened, in order; wait_file searches it

void opened(const std::string& path, DWORD access, HANDLE handle, const void* caller) {
    event(format("open %s access=%lx %s from %s", path.c_str(), access, handle == INVALID_HANDLE_VALUE ? "FAILED" : "ok", where(caller).c_str()));
    if (handle == INVALID_HANDLE_VALUE) return;
    Guard guard;
    files.push_back(path);
}

#define CALLER __builtin_return_address(0)
#define HOOK(result, name, arguments) \
    using name##_t = result(WINAPI*) arguments; \
    name##_t name##_real; \
    result WINAPI name##_new arguments

HOOK(HANDLE, CreateFileA, (LPCSTR n, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES sa, DWORD c, DWORD f, HANDLE t)) {
    HANDLE h = CreateFileA_real(n, a, s, sa, c, f, t);
    DWORD error = GetLastError();
    opened(format("%s share=%lx create=%lu flags=%lx", n, s, c, f), a, h, CALLER);
    SetLastError(error);
    return h;
}
HOOK(HANDLE, CreateFileW, (LPCWSTR n, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES sa, DWORD c, DWORD f, HANDLE t)) {
    HANDLE h = CreateFileW_real(n, a, s, sa, c, f, t);
    DWORD error = GetLastError();
    opened(format("%ls", n), a, h, CALLER);
    SetLastError(error);
    return h;
}
HOOK(BOOL, DeleteFileA, (LPCSTR n)) { event(format("DeleteFile %s", n)); return DeleteFileA_real(n); }
HOOK(BOOL, CreateDirectoryA, (LPCSTR n, LPSECURITY_ATTRIBUTES s)) { event(format("CreateDirectory %s", n)); return CreateDirectoryA_real(n, s); }
HOOK(HANDLE, FindFirstFileA, (LPCSTR n, LPWIN32_FIND_DATAA d)) {
    HANDLE h = FindFirstFileA_real(n, d);
    DWORD error = GetLastError();
    event(format("FindFirstFile %s %s", n, h == INVALID_HANDLE_VALUE ? "none" : "ok"));
    SetLastError(error);
    return h;
}
HOOK(HANDLE, CreateThread, (LPSECURITY_ATTRIBUTES s, SIZE_T stack, LPTHREAD_START_ROUTINE start, LPVOID p, DWORD flags, LPDWORD id)) {
    DWORD own = 0;
    HANDLE h = CreateThread_real(s, stack, start, p, flags, &own);
    event(format("CreateThread id=%04lx start=%s stack=%lx flags=%lx argument=%p from %s", own, where(reinterpret_cast<void*>(start)).c_str(), stack, flags, p, where(CALLER).c_str()));
    if (id) *id = own;
    return h;
}
HOOK(BOOL, SetThreadPriority, (HANDLE h, int p)) {
    static int count;
    if (count++ < 40) event(format("SetThreadPriority id=%04lx %d", GetThreadId(h), p));
    return SetThreadPriority_real(h, p);
}
std::map<const void*, unsigned> clock_callers;
void clock_use(const void* caller) { Guard guard; if (clock_callers[caller]++ == 0) event("clock read first from " + where(caller)); if (collecting) current.add("clock callers", where(caller)); }
uint32_t state_trace_call(void* object, uint32_t* method) {
    return reinterpret_cast<uint32_t(__thiscall*)(void*)>(*method)(object);
}

// Input from a recording -------------------------------------------------------------------------------------------------
struct Recorded { DWORD step; std::string kind; int v[7]; std::string text; };
std::vector<Recorded> recording;
size_t next_event;
bool replaying;
BYTE keyboard[256], buttons[8];
double motion[3];
POINT pointer;

void load_recording(const char* path) {
    FILE* file = fopen(path, "r");
    char line[512];
    if (!file) return event(format("cannot read %s", path));
    for (int number = 0; fgets(line, sizeof line, file); ++number) {
        if (number < 2) continue;                       // header, size of the screen
        line[strcspn(line, "\r\n")] = 0;
        Recorded r{};
        char kind[32];
        int used = 0;
        if (sscanf(line, "%lu %31s%n", &r.step, kind, &used) != 2) continue;
        r.kind = kind;
        r.text = line[used] ? line + used + 1 : "";
        sscanf(line + used, "%d %d %d %d %d %d %d", r.v, r.v + 1, r.v + 2, r.v + 3, r.v + 4, r.v + 5, r.v + 6);
        recording.push_back(r);
    }
    fclose(file);
    replaying = true;
    event(format("recording with %u events", unsigned(recording.size())));
}
void deliver(DWORD step) {
    for (; next_event < recording.size() && recording[next_event].step <= step; ++next_event) {
        const Recorded& e = recording[next_event];
        const int* v = e.v;
        if (e.kind == "game_key") keyboard[v[0] & 255] = v[1] ? 0x80 : 0;
        else if (e.kind == "game_button") buttons[v[0] & 7] = v[1] ? 0x80 : 0;
        else if (e.kind == "game_motion") { motion[0] += v[0] / 1000.0; motion[1] += v[1] / 1000.0; }
        else if (e.kind == "game_wheel") motion[2] += v[0] * 120 / 1000.0;
        else if (e.kind == "key") PostMessageA(window, v[3] ? WM_KEYDOWN : WM_KEYUP, v[0], 1 | v[1] << 16 | v[2] << 24 | (v[3] ? 0 : 0xC0000000));
        else if (e.kind == "text") for (char c : e.text) PostMessageA(window, WM_CHAR, BYTE(c), 1);
        else if (e.kind == "pointer") { pointer = {v[0], v[1]}; PostMessageA(window, WM_MOUSEMOVE, 0, MAKELPARAM(v[0], v[1])); }
        else if (e.kind == "button") {
            static const UINT message[3][2] = {{WM_LBUTTONUP, WM_LBUTTONDOWN}, {WM_RBUTTONUP, WM_RBUTTONDOWN}, {WM_MBUTTONUP, WM_MBUTTONDOWN}};
            PostMessageA(window, message[v[0] % 3][v[1] != 0], v[1] && !v[0] ? MK_LBUTTON : 0, MAKELPARAM(v[2], v[3]));
        } else event("not replayed: " + e.kind);
    }
}
REPLACED(InputDevice8A, GetDeviceState, (IDirectInputDevice8A* self, DWORD size, void* data), (self, size, data))
    if (!replaying) return hr;
    if (size == 256) memcpy(data, keyboard, 256);
    else if (size == sizeof(DIMOUSESTATE2)) {
        auto* m = static_cast<DIMOUSESTATE2*>(data);
        LONG* axes[] = {&m->lX, &m->lY, &m->lZ};
        for (int i = 0; i < 3; ++i) { *axes[i] = LONG(motion[i]); motion[i] -= *axes[i]; }
        memcpy(m->rgbButtons, buttons, 8);
    } else return hr;
    return DI_OK;
}

// Writes to one variable, by a processor breakpoint --------------------------------------------------------------------
DWORD watched, watch_first, watch_last;
FILE* watch_log;
constexpr DWORD kArm = 0xE0584D4E;
bool in_program(DWORD a) { return a >= 0x401000 && a < 0x7AA000; }
LONG CALLBACK on_watch(EXCEPTION_POINTERS* e) {
    CONTEXT* c = e->ContextRecord;
    const DWORD code = e->ExceptionRecord->ExceptionCode;
    if (code == kArm) {
        c->ContextFlags |= CONTEXT_DEBUG_REGISTERS;
        c->Dr0 = watched; c->Dr6 = 0;
        c->Dr7 = steps_begun >= watch_first && steps_begun <= watch_last ? 0x000D0001 : 0;      // write, four bytes
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    if (code != EXCEPTION_SINGLE_STEP || !(c->Dr6 & 1)) return EXCEPTION_CONTINUE_SEARCH;
    fprintf(watch_log, "%lu %08lx after %06lx:", steps_begun, *reinterpret_cast<DWORD*>(watched), c->Eip);
    const DWORD* stack = reinterpret_cast<DWORD*>(c->Esp);
    for (int i = 0, found = 0; i < 400 && found < 10 && stack + i < static_cast<DWORD*>(reinterpret_cast<NT_TIB*>(NtCurrentTeb())->StackBase); ++i)
        if (in_program(stack[i]) && *reinterpret_cast<BYTE*>(stack[i] - 5) == 0xE8) { fprintf(watch_log, " %06lx", stack[i]); ++found; }
    fputc('\n', watch_log);
    c->Dr6 = 0;
    return EXCEPTION_CONTINUE_EXECUTION;
}
void watch_step() {
    if (watched && steps_begun >= watch_first && steps_begun <= watch_last + 1) RaiseException(kArm, 0, 0, nullptr);
}

// The game's main loop asks for the time at the start of each pass, 0x449850. This answers so that steps and pictures alternate.
uint32_t call_method(uint32_t object, uint32_t offset) {
    return state_trace_call(reinterpret_cast<void*>(object), reinterpret_cast<uint32_t*>(*reinterpret_cast<uint32_t*>(object) + offset));
}
float material_rate;            // stands in for 0x4BDF174
double loop_time() {
    static bool step_next;
    static double last_picture;
    const float start = *reinterpret_cast<float*>(0x4AB6B48);
    const double clock = 1000 + 33.0 * steps_begun;
    if (start <= 0) return clock;
    const DWORD booked = *reinterpret_cast<DWORD*>(0x49CF1FC);
    if (step_next = !step_next; step_next) {                                // a picture now, a step in the next pass
        const double passed = std::min(std::max(clock - last_picture, 0.0), 100.0);
        material_rate = *reinterpret_cast<float*>(0x4BDF174) * float(passed * 60 / 1000);
        if (*reinterpret_cast<DWORD*>(0x49CF1AC)) last_picture = clock;      // otherwise the pass draws nothing
        return double(start) + booked;
    }
    steps_begun = steps_begun + 1;
    deliver(steps_begun);
    { Guard guard; xmn::state_trace::write_step(steps_begun, call_method); }
    watch_step();
    return double(start) + booked + 34;
}

// 0x43E080 animates materials while pictures are drawn and takes random numbers for it from the generator of the simulation.
using Animate = uint32_t(__cdecl*)(uint32_t, uint32_t);
Animate animate_real;
uint32_t __cdecl animate_new(uint32_t a, uint32_t b) {
    static uint32_t own = 0xDEADBEEF;
    auto& random = *reinterpret_cast<uint32_t*>(0x4BDF178);
    std::swap(random, own);
    const uint32_t result = animate_real(a, b);
    std::swap(random, own);
    return result;
}
void separate_animation() {
    auto* entry = reinterpret_cast<uint8_t*>(0x43E080);
    auto* rate = reinterpret_cast<uint8_t*>(0x43E0E6);
    if (memcmp(entry, "\x55\x8b\xec\x83\xe4\xe0", 6) || memcmp(rate, "\xf3\x0f\x59\x05\x74\xf1\xbd\x04", 8)) return event("another program: animation not changed");
    auto* copy = static_cast<uint8_t*>(VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    auto jump = [](uint8_t* from, const void* to) { from[0] = 0xE9; const int32_t d = int32_t(uintptr_t(to) - uintptr_t(from) - 5); memcpy(from + 1, &d, 4); };
    memcpy(copy, entry, 6);
    jump(copy + 6, entry + 6);
    animate_real = reinterpret_cast<Animate>(copy);
    DWORD old;
    VirtualProtect(entry, 0x80, PAGE_EXECUTE_READWRITE, &old);
    jump(entry, reinterpret_cast<void*>(&animate_new));
    entry[5] = 0x90;
    const uint32_t cell = uint32_t(uintptr_t(&material_rate));
    memcpy(rate + 4, &cell, 4);
    VirtualProtect(entry, 0x80, old, &old);
}

// The simulated clock starts at 1000 s. While the main thread loops without a picture (loading, start), its reads move it.
double simulated() {
    if (by_steps) return 1000 + 33.0 * steps_begun;
    static LONG at, reads;
    static double extra;
    Guard guard;
    if (at != clock_frames) { at = clock_frames; reads = 0; }
    if (GetCurrentThreadId() == main_thread && ++reads > 50) extra += 1;
    return 1e6 + clock_frames * clock_step + extra;
}
HOOK(BOOL, QueryPerformanceCounter, (LARGE_INTEGER* t)) {
    ++frame_qpc;
    clock_use(CALLER);
    if (!clock_step) return QueryPerformanceCounter_real(t);
    const bool main_loop = by_steps && CALLER == reinterpret_cast<void*>(0x449852) && GetCurrentThreadId() == main_thread;
    t->QuadPart = LONGLONG(std::ceil((main_loop ? loop_time() : simulated()) / tick));
    return TRUE;
}
HOOK(DWORD, GetTickCount, ()) { ++frame_ticks; clock_use(CALLER); return clock_step ? DWORD(simulated()) : GetTickCount_real(); }
HOOK(DWORD, timeGetTime, ()) { ++frame_ticks; clock_use(CALLER); return clock_step ? DWORD(simulated()) : timeGetTime_real(); }
HOOK(void, Sleep, (DWORD ms)) {
    ++frame_sleeps;
    frame_sleep_ms += ms;
    if (collecting) { Guard guard; if (collecting) current.add("Sleep", format("%lu ms from ", ms) + where(CALLER)); }
    Sleep_real(ms);
}
HOOK(MMRESULT, timeBeginPeriod, (UINT p)) { event(format("timeBeginPeriod %u", p)); return timeBeginPeriod_real(p); }

HOOK(LONG, RegOpenKeyA, (HKEY k, LPCSTR n, PHKEY r)) { LONG e = RegOpenKeyA_real(k, n, r); event(format("RegOpenKey %p \\%s -> %ld key=%p", k, n, e, e ? nullptr : *r)); return e; }
HOOK(LONG, RegOpenKeyExA, (HKEY k, LPCSTR n, DWORD o, REGSAM s, PHKEY r)) { LONG e = RegOpenKeyExA_real(k, n, o, s, r); event(format("RegOpenKeyEx %p \\%s access=%lx -> %ld key=%p", k, n, s, e, e ? nullptr : *r)); return e; }
HOOK(LONG, RegCreateKeyA, (HKEY k, LPCSTR n, PHKEY r)) { LONG e = RegCreateKeyA_real(k, n, r); event(format("RegCreateKey %p \\%s -> %ld key=%p", k, n, e, e ? nullptr : *r)); return e; }
std::string value_text(DWORD type, const BYTE* data, DWORD size) {
    if (type == REG_DWORD && size == 4) return format("dword %lu", *reinterpret_cast<const DWORD*>(data));
    if (type == REG_SZ) return format("text \"%.*s\"", int(size), data);
    std::string text = format("type %lu, %lu bytes", type, size);
    for (DWORD i = 0; i < size && i < 32; ++i) text += format(" %02x", data[i]);
    return text;
}
HOOK(LONG, RegQueryValueExA, (HKEY k, LPCSTR n, LPDWORD r, LPDWORD t, LPBYTE d, LPDWORD s)) {
    DWORD type = 0;
    LONG e = RegQueryValueExA_real(k, n, r, &type, d, s);
    if (t) *t = type;
    event(format("RegQueryValue %p %s -> %ld ", k, n, e) + (e || !d || !s ? "" : value_text(type, d, *s)));
    return e;
}
HOOK(LONG, RegSetValueExA, (HKEY k, LPCSTR n, DWORD r, DWORD t, const BYTE* d, DWORD s)) { event(format("RegSetValue %p %s = ", k, n) + value_text(t, d, s)); return RegSetValueExA_real(k, n, r, t, d, s); }

HOOK(ATOM, RegisterClassExA, (const WNDCLASSEXA* c)) { event(format("RegisterClassExA \"%s\" style=%x proc=%p cursor=%p background=%p", c->lpszClassName, c->style, reinterpret_cast<void*>(c->lpfnWndProc), c->hCursor, c->hbrBackground)); return RegisterClassExA_real(c); }
HOOK(ATOM, RegisterClassExW, (const WNDCLASSEXW* c)) { event(format("RegisterClassExW \"%ls\" style=%x proc=%p", c->lpszClassName, c->style, reinterpret_cast<void*>(c->lpfnWndProc))); return RegisterClassExW_real(c); }
HOOK(HWND, CreateWindowExA, (DWORD ex, LPCSTR c, LPCSTR t, DWORD s, int x, int y, int w, int h, HWND p, HMENU m, HINSTANCE i, LPVOID d)) {
    HWND r = CreateWindowExA_real(ex, c, t, s, x, y, w, h, p, m, i, d);
    event(format("CreateWindowExA class=\"%s\" title=\"%s\" style=%lx ex=%lx at %d,%d size %dx%d parent=%p -> %p", HIWORD(c) ? c : "atom", t, s, ex, x, y, w, h, p, r));
    if (!window) window = r;
    return r;
}
HOOK(HWND, CreateWindowExW, (DWORD ex, LPCWSTR c, LPCWSTR t, DWORD s, int x, int y, int w, int h, HWND p, HMENU m, HINSTANCE i, LPVOID d)) {
    HWND r = CreateWindowExW_real(ex, c, t, s, x, y, w, h, p, m, i, d);
    event(format("CreateWindowExW class=\"%ls\" title=\"%ls\" style=%lx ex=%lx at %d,%d size %dx%d parent=%p -> %p", HIWORD(c) ? c : L"atom", t, s, ex, x, y, w, h, p, r));
    if (!window) window = r;
    return r;
}
HOOK(BOOL, SetWindowPos, (HWND w, HWND a, int x, int y, int cx, int cy, UINT f)) { event(format("SetWindowPos %p after=%p %d,%d %dx%d flags=%x", w, a, x, y, cx, cy, f)); return SetWindowPos_real(w, a, x, y, cx, cy, f); }
HOOK(BOOL, ShowWindow, (HWND w, int c)) { event(format("ShowWindow %p %d", w, c)); return ShowWindow_real(w, c); }
HOOK(LONG, ChangeDisplaySettingsA, (DEVMODEA* m, DWORD f)) { event(m ? format("ChangeDisplaySettings %lux%lu %lu bit %lu Hz fields=%lx flags=%lx", m->dmPelsWidth, m->dmPelsHeight, m->dmBitsPerPel, m->dmDisplayFrequency, m->dmFields, f) : format("ChangeDisplaySettings restore flags=%lx", f)); return ChangeDisplaySettingsA_real(m, f); }
HOOK(BOOL, SystemParametersInfoA, (UINT a, UINT b, PVOID c, UINT d)) { static int count; if (count++ < 12) event(format("SystemParametersInfo %x %u %p %u", a, b, c, d)); return SystemParametersInfoA_real(a, b, c, d); }
HOOK(int, MessageBoxA, (HWND, LPCSTR t, LPCSTR c, UINT k)) { event(format("MessageBox \"%s\" \"%s\" type=%x (answered with OK)", c, t, k)); return IDOK; }
HOOK(BOOL, SetCursorPos, (int x, int y)) { static int count; if (count++ < 6) event(format("SetCursorPos %d,%d from ", x, y) + where(CALLER)); return SetCursorPos_real(x, y); }
HOOK(BOOL, GetCursorPos, (LPPOINT p)) { static int count; BOOL r = GetCursorPos_real(p); if (replaying) { *p = pointer; ClientToScreen(window, p); } if (count++ < 6) event(format("GetCursorPos %ld,%ld from ", p->x, p->y) + where(CALLER)); return r; }
HOOK(BOOL, GetKeyboardState, (PBYTE p)) { static int count; if (count++ < 3) event("GetKeyboardState from " + where(CALLER)); return GetKeyboardState_real(p); }

HOOK(HRESULT, DirectInput8Create, (HINSTANCE i, DWORD v, REFIID g, void** o, IUnknown* u)) {
    HRESULT hr = DirectInput8Create_real(i, v, g, o, u);
    event(format("DirectInput8Create version=%lx interface=%08lx -> %lx", v, g.Data1, hr));
    if (SUCCEEDED(hr)) WATCH(*o, Input8A);
    return hr;
}
HOOK(HRESULT, DirectSoundCreate8, (LPCGUID g, IDirectSound8** o, IUnknown* u)) {
    HRESULT hr = DirectSoundCreate8_real(g, o, u);
    event(format("DirectSoundCreate8 device=%p -> %lx", g, hr));
    if (SUCCEEDED(hr)) WATCH(*o, Sound8);
    return hr;
}
HOOK(IDirect3D9*, Direct3DCreate9, (UINT v)) {
    IDirect3D9* d = Direct3DCreate9_real(v);
    event(format("Direct3DCreate9 version=%u -> %p", v, d));
    WATCH(d, D3D);
    return d;
}
HOOK(HRESULT, SHGetFolderPathA, (HWND w, int id, HANDLE t, DWORD f, LPSTR p)) {
    HRESULT hr = SHGetFolderPathA_real(w, id, t, f, p);
    event(format("SHGetFolderPath id=%x flags=%lx -> %lx \"%s\"", id, f, hr, SUCCEEDED(hr) ? p : ""));
    return hr;
}
HOOK(HMODULE, LoadLibraryA, (LPCSTR n)) { HMODULE m = LoadLibraryA_real(n); event(format("LoadLibrary %s -> %p", n, m)); return m; }

struct Import { const char* name; void* hook; void** real; int ordinal; };
#define ENTRY(name) {#name, reinterpret_cast<void*>(&name##_new), reinterpret_cast<void**>(&name##_real), 0}
FARPROC WINAPI GetProcAddress_new(HMODULE m, LPCSTR n);
using GetProcAddress_t = FARPROC(WINAPI*)(HMODULE, LPCSTR);
GetProcAddress_t GetProcAddress_real;
Import imports[] = {
    ENTRY(CreateFileA), ENTRY(CreateFileW), ENTRY(DeleteFileA), ENTRY(CreateDirectoryA), ENTRY(FindFirstFileA), ENTRY(CreateThread),
    ENTRY(SetThreadPriority), ENTRY(QueryPerformanceCounter), ENTRY(GetTickCount), ENTRY(timeGetTime), ENTRY(Sleep), ENTRY(timeBeginPeriod),
    ENTRY(RegOpenKeyA), ENTRY(RegOpenKeyExA), ENTRY(RegCreateKeyA), ENTRY(RegQueryValueExA), ENTRY(RegSetValueExA), ENTRY(RegisterClassExA),
    ENTRY(RegisterClassExW), ENTRY(CreateWindowExA), ENTRY(CreateWindowExW), ENTRY(SetWindowPos), ENTRY(ShowWindow), ENTRY(ChangeDisplaySettingsA),
    ENTRY(SystemParametersInfoA), ENTRY(MessageBoxA), ENTRY(SetCursorPos), ENTRY(GetCursorPos), ENTRY(GetKeyboardState),
    ENTRY(DirectInput8Create), {"DirectSoundCreate8", reinterpret_cast<void*>(&DirectSoundCreate8_new), reinterpret_cast<void**>(&DirectSoundCreate8_real), 11},
    ENTRY(Direct3DCreate9), ENTRY(SHGetFolderPathA), ENTRY(LoadLibraryA), ENTRY(GetProcAddress)};

FARPROC WINAPI GetProcAddress_new(HMODULE m, LPCSTR n) {
    FARPROC f = GetProcAddress_real(m, n);
    char path[MAX_PATH] = "";
    GetModuleFileNameA(m, path, sizeof path);
    event(HIWORD(n) ? format("GetProcAddress %s %s -> %p", path, n, reinterpret_cast<void*>(f)) : format("GetProcAddress %s #%u", path, LOWORD(n)));
    bool sound = strstr(_strlwr(path), "dsound.dll");
    if (f)
        for (Import& i : imports)
            if ((HIWORD(n) ? !strcmp(i.name, n) : sound && i.ordinal && i.ordinal == int(LOWORD(n))) && i.hook != reinterpret_cast<void*>(&GetProcAddress_new)) { *i.real = reinterpret_cast<void*>(f); return reinterpret_cast<FARPROC>(i.hook); }
    return f;
}

void hook_imports(HMODULE module) {
    auto* base = reinterpret_cast<uint8_t*>(module);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS32*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    auto& directory = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!directory.Size) return;
    for (auto* d = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + directory.VirtualAddress); d->Name; ++d) {
        const char* library = reinterpret_cast<char*>(base + d->Name);
        bool sound = !_stricmp(library, "dsound.dll");
        auto* names = reinterpret_cast<uint32_t*>(base + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        auto** slots = reinterpret_cast<void**>(base + d->FirstThunk);
        for (; *names; ++names, ++slots)
            for (Import& i : imports) {
                bool ordinal = *names >> 31;
                if (ordinal ? !(sound && i.ordinal && i.ordinal == int(*names & 0xFFFF)) : strcmp(reinterpret_cast<char*>(base + *names + 2), i.name) != 0) continue;
                DWORD old;
                VirtualProtect(slots, 4, PAGE_READWRITE, &old);
                *i.real = *slots;
                *slots = i.hook;
                VirtualProtect(slots, 4, old, &old);
            }
    }
}

// Command line ----------------------------------------------------------------------------------------------------------
// The program still has its developer command line (-noMovies, -Level=Alk.AlkWOB, ...) but WinMain hands an empty text to
// the function that splits it (0x448C30, called at 0x4496C7 with the buffer as its argument). This fills the buffer.
char arguments[250];
extern "C" __attribute__((used)) void __cdecl fill_arguments(char* buffer) { strcpy(buffer, arguments); }
extern "C" void split_with_arguments();
asm(".globl _split_with_arguments\n_split_with_arguments:\n pusha\n pushf\n pushl 0x28(%esp)\n call _fill_arguments\n addl $4, %esp\n popf\n popa\n pushl $0x448C30\n ret\n");

void set_arguments(const char* text) {
    auto* call = reinterpret_cast<uint8_t*>(0x4496C7);
    int32_t offset;
    memcpy(&offset, call + 1, 4);
    if (*call != 0xE8 || uintptr_t(call) + 5 + offset != 0x448C30) return event("another program: the command line is not passed on");
    snprintf(arguments, sizeof arguments, "%s", text);
    DWORD old;
    VirtualProtect(call, 5, PAGE_EXECUTE_READWRITE, &old);
    offset = int32_t(uintptr_t(&split_with_arguments) - uintptr_t(call) - 5);
    memcpy(call + 1, &offset, 4);
    VirtualProtect(call, 5, old, &old);
}

// Scenario --------------------------------------------------------------------------------------------------------------
int client_x(int x) { POINT p{x, 0}; ClientToScreen(window, &p); return p.x; }
int client_y(int y) { POINT p{0, y}; ClientToScreen(window, &p); return p.y; }

void mouse(DWORD flags, int x = 0, int y = 0, DWORD data = 0) {
    INPUT i{};
    i.type = INPUT_MOUSE;
    i.mi = {x, y, data, flags, 0, 0};
    SendInput(1, &i, sizeof i);
}
void move_to(int x, int y) {
    int w = GetSystemMetrics(SM_CXSCREEN), h = GetSystemMetrics(SM_CYSCREEN);
    mouse(MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE, (client_x(x) * 65536 + w / 2) / w + 1, (client_y(y) * 65536 + h / 2) / h + 1);
}
WORD key_code(const std::string& name) {
    static const std::map<std::string, WORD> names = {{"Return", VK_RETURN}, {"Escape", VK_ESCAPE}, {"space", VK_SPACE}, {"Up", VK_UP},
        {"Down", VK_DOWN}, {"Left", VK_LEFT}, {"Right", VK_RIGHT}, {"Tab", VK_TAB}, {"BackSpace", VK_BACK}, {"Shift", VK_LSHIFT},
        {"Ctrl", VK_LCONTROL}, {"Alt", VK_LMENU}, {"Prior", VK_PRIOR}, {"Next", VK_NEXT}, {"Home", VK_HOME}, {"End", VK_END}, {"Delete", VK_DELETE}};
    if (auto it = names.find(name); it != names.end()) return it->second;
    if (name.size() == 1) return LOBYTE(VkKeyScanA(name[0]));
    if (name[0] == 'F' && atoi(name.c_str() + 1)) return WORD(VK_F1 + atoi(name.c_str() + 1) - 1);
    return 0;
}
void let_step(int ms, int count = 5);
void check_focus() {            // without the keyboard focus the game drops its DirectInput devices
    HWND front = GetForegroundWindow();
    if (front == window) return;
    event(format("focus was at %p instead of %p, taken back: %d", front, window, SetForegroundWindow(window)));
    let_step(200);
}
void key(WORD code, bool down) {
    INPUT i{};
    i.type = INPUT_KEYBOARD;
    bool extended = code >= VK_PRIOR && code <= VK_DELETE;
    i.ki = {code, WORD(MapVirtualKeyA(code, MAPVK_VK_TO_VSC)), DWORD((down ? 0 : KEYEVENTF_KEYUP) | (extended ? KEYEVENTF_EXTENDEDKEY : 0)), 0, 0};
    SendInput(1, &i, sizeof i);
}
bool stepping() { return clock_step && clock_frames; }
void wait_pictures(LONG count) {            // simulated clock only
    scenario_until = clock_frames + count;
    SetEvent(scenario_sleeps);
    while (clock_frames < scenario_until) WaitForSingleObject(picture_done, 100);
}
void let_step(int ms, int count) {          // at least this long and at least this many pictures, 3 s at most
    if (stepping()) return wait_pictures(std::max(LONG(ms / clock_step), LONG(count)));
    LONG first = frame;
    double start = now();
    while (now() - start < ms || (frame - first < count && now() - start < 3000)) Sleep(1);
}
bool wait_until(double seconds, auto condition) {       // seconds of real time
    for (double end = now() + seconds * 1000; now() < end;) {
        if (condition()) return true;
        if (stepping()) wait_pictures(1); else Sleep(5);
    }
    return false;
}
bool await(double seconds) { return wait_until(seconds, [] { return WaitForSingleObject(request.done, 0) == WAIT_OBJECT_0; }); }
void ask(std::string Request::* kind, const std::string& name, int count) {
    ResetEvent(request.done);
    { Guard guard; request.*kind = name; request.count = count; }
    InterlockedExchange(&requested, 1);
}
void write_totals() {
    Guard guard;
    for (auto& [caller, n] : clock_callers) totals.groups["clock callers"][where(caller)] = n;
    for (int id = Input8A_FIRST; id < METHODS; ++id) if (seen[id]) totals.calls[id] = seen[id];
    write_json(out + "\\totals.json", totals);
    fflush(frames);
}

size_t files_seen;
bool run(const std::string& line) {
    char verb[32] = "", first[256] = "", second[64] = "", third[64] = "", fourth[64] = "";
    int words = sscanf(line.c_str(), "%31s %255s %63s %63s %63s", verb, first, second, third, fourth);
    if (words < 1 || verb[0] == '#') return true;
    std::string v = verb;
    double a = atof(first), b = atof(second), c = atof(third);
    std::string rest = line.size() > v.size() ? line.substr(v.size() + 1) : "";
    event("> " + line);
    if (v == "wait") let_step(int(a), 0);
    else if (v == "frames") { LONG end = clock_frames + LONG(a); return wait_until(b ? b : 120, [&] { return clock_frames >= end; }); }
    else if (v == "at_step") return wait_until(b ? b : 600, [&] { return steps_begun + 1 >= DWORD(a); });     // just before this step, with the clock "steps"
    else if (v == "steps") { DWORD end = *reinterpret_cast<DWORD*>(TICKS) + DWORD(a); return wait_until(b ? b : 120, [&] { return *reinterpret_cast<DWORD*>(TICKS) >= end; }); }
    else if (v == "move") { move_to(int(a), int(b)); let_step(50); }
    else if (v == "look") { mouse(MOUSEEVENTF_MOVE, int(a), int(b)); let_step(10, 1); }
    else if (v == "click" || v == "down" || v == "up") {
        bool right = !strcmp(third, "right"), middle = !strcmp(third, "middle");
        move_to(int(a), int(b));
        let_step(v == "click" ? 200 : 50);
        if (v != "up") mouse(right ? MOUSEEVENTF_RIGHTDOWN : middle ? MOUSEEVENTF_MIDDLEDOWN : MOUSEEVENTF_LEFTDOWN);
        if (v == "click") let_step(400);       // after a short click on CREATE the main menu ignored all input
        if (v != "down") mouse(right ? MOUSEEVENTF_RIGHTUP : middle ? MOUSEEVENTF_MIDDLEUP : MOUSEEVENTF_LEFTUP);
        let_step(v == "click" ? 200 : 20);
    } else if (v == "click_part") {                     // click at a fraction of the picture's width and height
        RECT r;
        GetClientRect(window, &r);
        return run(format("click %d %d", int(a * r.right), int(b * r.bottom)));
    } else if (v == "button") {                          // button left|right|middle MS, where the pointer is
        bool right = !strcmp(first, "right"), middle = !strcmp(first, "middle");
        mouse(right ? MOUSEEVENTF_RIGHTDOWN : middle ? MOUSEEVENTF_MIDDLEDOWN : MOUSEEVENTF_LEFTDOWN);
        let_step(b ? int(b) : 80);
        mouse(right ? MOUSEEVENTF_RIGHTUP : middle ? MOUSEEVENTF_MIDDLEUP : MOUSEEVENTF_LEFTUP);
        let_step(50);
    } else if (v == "key" || v == "hold" || v == "press" || v == "release") {
        WORD code = key_code(first);
        if (!code) { event("unknown key"); return false; }
        check_focus();
        if (v != "release") key(code, true);
        if (v == "key" || v == "hold") let_step(v == "hold" ? int(b) : 80);
        if (v != "press") key(code, false);
        let_step(80);
    } else if (v == "text") {
        for (char letter : rest) {
            SHORT code = VkKeyScanA(letter);
            if (HIBYTE(code) & 1) key(VK_LSHIFT, true);
            key(LOBYTE(code), true);
            let_step(40);
            key(LOBYTE(code), false);
            if (HIBYTE(code) & 1) key(VK_LSHIFT, false);
            let_step(40);
        }
    } else if (v == "shot") { ask(&Request::shot, std::string(first).substr(0, strcspn(first, ".")) + ".bmp", 0); return await(60); }
    else if (v == "stats") { ask(&Request::stats, first, int(b ? b : 60)); return await(300); }
    else if (v == "trace") { ask(&Request::trace, first, int(b ? b : 1)); return await(300); }
    else if (v == "pace") pace = int(a);
    else if (v == "wait_file")                          // the next file opened after the one of the last wait_file
        return wait_until(b ? b : 60, [&] {
            Guard guard;
            while (files_seen < files.size()) if (std::string n = files[files_seen++]; strstr(_strlwr(n.data()), _strlwr(first))) return true;
            return false;
        });
    else if (v == "skip_files") { Guard guard; files_seen = files.size(); }
    else if (v == "wait_quiet") {                       // no file opened for a time: loading is over
        size_t count = 0; double since = now();
        return wait_until(b ? b : 120, [&] { Guard guard; if (files.size() != count) { count = files.size(); since = now(); } return now() - since >= a; });
    } else if (v == "wait_draws") {                     // wait_draws LOW HIGH SECONDS: ten pictures of the main thread in a row have so many draws
        LONG last = clock_frames, good = 0;
        return wait_until(c ? c : 60, [&] { if (clock_frames != last) { good = main_draws >= a && main_draws <= b ? good + clock_frames - last : 0; last = clock_frames; } return good >= 10; });
    }
    else if (v == "peek") {                             // peek ADDRESS BYTES
        auto address = strtoul(first, nullptr, 16);
        std::vector<uint8_t> data(b ? size_t(b) : 4);
        SIZE_T got = 0;
        ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(address), data.data(), data.size(), &got);
        std::string text = format("peek %08lx", address);
        for (size_t i = 0; i < got; ++i) text += format(" %02x", data[i]);
        event(text);
    } else if (v == "wait_value") {                     // wait_value ADDRESS VALUE SECONDS: a 32-bit value in memory
        auto address = strtoul(first, nullptr, 16);
        DWORD wanted = strtoul(second, nullptr, 0);
        return wait_until(c ? c : 60, [&] { DWORD value; SIZE_T got; return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(address), &value, 4, &got) && value == wanted; });
    } else if (v == "mark" || v == "include") {}
    else if (v == "quit") { write_totals(); TerminateProcess(GetCurrentProcess(), 0); }
    else if (v == "wait_exit") { Sleep(DWORD(a * 1000)); return false; }     // the process ends first
    else { event("unknown command"); return false; }
    return true;
}

DWORD WINAPI scenario(void*) {
    std::string path = getenv("XMN_PROBE_SCRIPT") ? getenv("XMN_PROBE_SCRIPT") : "";
    bool follow = getenv("XMN_PROBE_FOLLOW");
    scenario_until = 0;
    if (path.empty()) return 0;
    std::string pending;
    for (long offset = 0;;) {
        size_t got = 0;
        char buffer[4096];
        if (FILE* file = fopen(path.c_str(), "rb")) {
            fseek(file, offset, SEEK_SET);
            got = fread(buffer, 1, sizeof buffer, file);
            fclose(file);
        }
        offset += long(got);
        pending.append(buffer, got);
        for (size_t end; (end = pending.find('\n')) != std::string::npos;) {
            std::string line = pending.substr(0, end);
            pending.erase(0, end + 1);
            if (line.empty()) continue;
            bool ok = run(line);
            if (ok || line[0] == '#') { if (follow) event("< ok"); continue; }
            event("< FAILED " + line);
            if (follow) continue;
            ask(&Request::shot, "failed.bmp", 0);
            await(10);
            write_totals();
            TerminateProcess(GetCurrentProcess(), 3);
        }
        if (!got && !follow) { write_totals(); TerminateProcess(GetCurrentProcess(), 0); }
        if (!got) Sleep(50);
    }
}

LONG CALLBACK fault(EXCEPTION_POINTERS* e) {
    static int count;
    DWORD code = e->ExceptionRecord->ExceptionCode;
    if ((code >> 30) == 3 && code != 0xE06D7363 && code != 0xE0584D4E && count++ < 20)
        event(format("exception %lx at %s (%lx) eax=%lx ecx=%lx esp=%lx", code, where(e->ExceptionRecord->ExceptionAddress).c_str(),
                     e->ExceptionRecord->NumberParameters > 1 ? e->ExceptionRecord->ExceptionInformation[1] : 0, e->ContextRecord->Eax, e->ContextRecord->Ecx, e->ContextRecord->Esp));
    return EXCEPTION_CONTINUE_SEARCH;
}
} // namespace

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, void*) {
    if (reason == DLL_PROCESS_DETACH && events) { event("the program ended"); write_totals(); }
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(self);
    InitializeCriticalSection(&lock);
    LARGE_INTEGER frequency;
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&origin);
    tick = 1000.0 / double(frequency.QuadPart);
    out = getenv("XMN_PROBE_OUT") ? getenv("XMN_PROBE_OUT") : ".";
    pace = getenv("XMN_PROBE_PACE") ? atoi(getenv("XMN_PROBE_PACE")) : 0;
    CreateDirectoryA((out + "\\shaders").c_str(), nullptr);
    events = fopen((out + "\\events.log").c_str(), "w");
    frames = fopen((out + "\\frames.csv").c_str(), "w");
    if (!events || !frames) return FALSE;
    fprintf(frames, "frame,present_begin_ms,present_end_ms,result,draws,primitives,qpc_calls,tick_calls,sleeps,sleep_ms,simulation_steps,input_hash,thread\n");
    request.done = CreateEventA(nullptr, FALSE, FALSE, nullptr);
    scenario_sleeps = CreateEventA(nullptr, FALSE, FALSE, nullptr);
    picture_done = CreateEventA(nullptr, FALSE, FALSE, nullptr);
    clock_step = getenv("XMN_PROBE_CLOCK") ? atof(getenv("XMN_PROBE_CLOCK")) : 0;
    by_steps = getenv("XMN_PROBE_CLOCK") && !strcmp(getenv("XMN_PROBE_CLOCK"), "steps");
    if (by_steps) clock_step = 33;
    register_replacements();
    AddVectoredExceptionHandler(1, fault);
    if (const char* watch = getenv("XMN_PROBE_WATCH"); watch && sscanf(watch, "%lx,%lu,%lu", &watched, &watch_first, &watch_last) == 3) {
        watch_log = fopen((out + "\\watch.log").c_str(), "w");
        AddVectoredExceptionHandler(1, on_watch);
    }
    hook_imports(GetModuleHandleA(nullptr));
    if (const char* path = getenv("XMN_PROBE_INPUT"); path && *path) load_recording(path);
    material_rate = 0;
    if (const char* like = getenv("XMN_PROBE_LIKE_NATIVE"); like && *like == '1') separate_animation();
    if (const char* fix = getenv("XMN_PROBE_FIX_PARTICLES")) fix_particles = *fix == '1';
    if (const char* text = getenv("XMN_PROBE_ARGUMENTS"); text && *text) set_arguments(text);
    if (HMODULE runtime = GetModuleHandleA("msvcr71.dll")) {
        char path[MAX_PATH];
        GetModuleFileNameA(runtime, path, sizeof path);
        const bool wines = !memcmp(reinterpret_cast<const char*>(runtime) + 0x40, "Wine builtin DLL", 16);
        event(format("C library %s%s", path, wines ? ", Wine's own instead of the game's" : ""));
        hook_imports(runtime);
    }
    CreateThread(nullptr, 0, scenario, nullptr, 0, nullptr);
    return TRUE;
}
