#pragma once
// What the library "Sidecar" needs from its program: memory, files, a renderer and the state of the pad.
#include "menus/sidecar_draw.h"
#include "zge/files.h"
#include "zge/frame.h"

namespace xmn::menus::sidecar {
struct Allocator {                                          // "scAllocator"
    addr table;
    int32_t blocks;
    void* take(uint32_t bytes, uint32_t alignment);
    void* resize(void*, uint32_t bytes, uint32_t alignment);
    void release(void*);
};
struct ScriptAllocator : Allocator {                        // "scLuaAllocator": small blocks out of four large ones
    static constexpr uint32_t kSmall = 64, kPoolBytes = 0x80000;
    struct Pool {
        addr begin, end;
        int32_t used;
        addr unused;                                        // each leads to the next one
        void give_back(void*);
    };
    Pool pools[4];

    ScriptAllocator* construct();
    void start();
    void end();
    void* take(uint32_t bytes, uint32_t alignment);
    void* resize(void*, uint32_t bytes, uint32_t alignment);
    void release(void*);
    void count_pictures();
private:
    Pool* pool_of(const void*);
};
static_assert(sizeof(ScriptAllocator) == 0x48);

struct Storage {                                            // "CZgeSidecarStorage": a file. Each call can tell somebody that it is done
    addr table;
    Ptr<zge::File> file;
    int32_t users;

    Storage* construct();
    bool open(const char* path);
    void remove_user();
};
struct PackageFactory { addr table; int create(const char* path, addr* package, void* when_done); }; // "CZgeSidecarPackageFactory"

struct Host {                                               // "CSidecar"
    addr table, picture, input;                             // picture: the tree that is on the screen
    Ptr<RenderContext> context;
    PackageFactory packages;
    addr log_table;
    Allocator general;
    ScriptAllocator scripts;
    addr system_allocator_table;
    Ptr<zge::FrameCall> draws, unknown_70;

    Host* construct();
    void destruct();
    bool start();
    void end();
    bool open(const char* package, const char* of_language);
    void update(float seconds);
    int draw();
    void release_picture();
};
static_assert(sizeof(Host) == 0x74 && offsetof(Host, scripts) == 0x20);
void use_first_pad();
void use_pad_that_starts();
} // namespace xmn::menus::sidecar
