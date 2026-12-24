#pragma once
// Pictures between two simulation steps.
//
// The draws of the newest step are drawn with constants between those of the previous step and their own. Only copies of the
// frame's data change; the game's memory and the recorded frames stay as they are. The picture is therefore always one step
// (33 ms) behind the simulation, which is the price of never guessing where things will go.
#include "d3d9/frame.h"
#include "render/executor.h"
#include <cstdint>
#include <span>
#include <vector>

namespace xmn::render {
struct InterpolationReport {
    bool cut = false;                              // camera cut or another scene: nothing is blended
    uint32_t solid = 0, matched = 0, blended = 0;  // 3D draws, those found in the previous step, those that move smoothly
    uint32_t teleported = 0;
};

class Interpolator {
public:
    // Finds the partner of every 3D draw. Uses only what is inside the frames, never the resources they point to, except
    // for the pipelines, which live forever.
    void prepare(const d3d9::Frame& previous, const d3d9::Frame& current);
    // Data for ExecuteOptions::data; t = 0 previous step, 1 current step. Empty: use the frame's own data.
    std::span<const std::byte> blend(float t);
    // The camera that belongs to the same moment. The draws blend object-to-clip matrices, so this blends its parts as well.
    FrameCamera camera(float t) const;
    const InterpolationReport& report() const { return report_; }
private:
    struct Block { uint32_t current, previous, floats; bool wraps; };
    struct Vertices { uint32_t current, previous, stride, count, floats; };
    std::vector<Block> blocks_;
    std::vector<Vertices> vertices_;
    std::vector<std::byte> scratch_;
    const d3d9::Frame *previous_ = nullptr, *current_ = nullptr;
    InterpolationReport report_;
};

// Turns the uneven moments at which steps arrive into an even motion.
class StepClock {
public:
    static constexpr double kPeriod = 1e9 / 30.3;  // the game's fixed step, until measured
    void arrived(uint64_t step, int64_t time_ns);  // the first frame of a step
    void reset() { valid_ = false; }
    // How far the picture at this time is from the previous step (0) to the current one (1).
    float position(int64_t now) const;
    double period() const { return period_; }
private:
    bool valid_ = false;
    uint64_t step_ = 0, distance_ = 1;
    double start_ = 0, period_ = kPeriod;
};
} // namespace xmn::render
