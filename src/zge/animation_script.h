#pragma once
// Commands for animations inside the files of a level ("zanimScript"). A script is a row of words: a command, then its arguments. The
// names of objects, animations and other scripts in it are replaced by addresses when everything is loaded.
#include "zge/chunk_file.h"
#include "zge/scene.h"

namespace xmn::zge {
struct AnimationScript {
    enum Part : uint32_t { Unknown0, Unknown1, AtStart, WithObject }; // other scripts that command 11, 12, 13, 15 name
    char text[32];
    uint32_t name;
    Ptr<uint32_t> commands;
    Ptr<uint32_t> parts[4];
    Ptr<uint32_t> extra;                                // behind the end, marked with kExtra
    uint32_t for_camera;                                // it has a command for whatever the camera looks at
};
static_assert(sizeof(AnimationScript) == 0x40);
struct AnimationScripts {                               // of one file
    uint32_t count;
    Ptr<AnimationScript> scripts;
    Ptr<uint8_t> memory;
    addr unused;                                        // in this memory
    Ptr<AnimationScripts> next;
};
static_assert(sizeof(AnimationScripts) == 0x14);

int start_animation_scripts();                          // always 1, like the next one
int end_animation_scripts();
void delete_animation_scripts();
addr read_script(ChunkReader*);                         // the chunk ZSCR: its commands
int start_script_file(ChunkReader*);                    // the chunk ZSCD: how much follows. Always 0
using FindObject = Callback<SceneObject*(uint32_t name, void*)>; // may be 0: only the usual search
void link_animation_scripts(FindObject, void* context);
void run_start_scripts();
void run_script(const uint32_t* commands, uint32_t to_the_end); // to_the_end: every animation shows its last pose at once
// What the camera of the game does at the end of a game, which only a developers' level asks for.
void set_script_camera(uint32_t object);                 // what scripts mean by "camera"
void run_named_script(uint32_t name, uint32_t to_the_end); // every script of this name; what it started before is stopped
void forget_started_by_script();                         // stops and destroys what run_named_script() started
} // namespace xmn::zge
