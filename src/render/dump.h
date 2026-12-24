#pragma once
// Writes everything one frame consists of into a folder, for people and scripts:
//   frame.json              targets, commands, draws with their state, constants and textures
//   shaders/<name>.txt      GLSL of every program; .asm.txt is the original bytecode as text
//   pass_NN_color0.png ...  the targets after each pass; pass_NN_depth.png
//   textures/<id>.png       the top level of every texture that a draw reads
// The files contain the user's game content; they never go into the repository.
#include "render/executor.h"
#include <filesystem>
#include <map>
#include <string>

namespace xmn::render {
class FrameDump : public Observer {
public:
    FrameDump(Executor&, std::filesystem::path folder);
    void pass_done(const d3d9::Frame&, const d3d9::Targets&, std::span<const uint32_t> commands) override;
    bool finish(const d3d9::Frame&);               // after execute() with hold_destroys(true), before end_frame
private:
    void save_target(d3d9::TextureResource&, uint32_t level, uint32_t layer, const std::string& name);
    Executor& executor_;
    std::filesystem::path folder_;
    std::map<uint32_t, uint32_t> pass_of_;         // command -> pass
    uint32_t passes_ = 0;
};
} // namespace xmn::render
