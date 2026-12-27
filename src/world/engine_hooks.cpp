#include "world/engine_hooks.h"
#include "world/game_state.h"
#include "world/program.h"
#include "zge/files.h"
#include "zge/memory.h"
#include "zge/renderer.h"
#include "zge/text.h"
#include <algorithm>
#include <cstdio>

namespace xmn::world {
namespace {
namespace old = original;
constexpr uint32_t kDirect = 5;                            // kind of memory
}
// ---- memory
void* hook_allocate(uint32_t bytes) { return old::allocate_with_line(bytes, kDirect, text::kDirectAllocate); }
void* hook_allocate_aligned(uint32_t alignment, uint32_t bytes) { return old::allocate_aligned(alignment, bytes, kDirect, text::kDirectAligned); }
void* hook_allocate_zeroed(uint32_t count, uint32_t bytes) { return old::allocate_zeroed(count, bytes, kDirect, text::kDirectZeroed); }
void hook_release(void* memory) { old::release_memory(memory); }
void* hook_resize(void* memory, uint32_t bytes) { return old::resize(memory, bytes, kDirect, text::kDirectResize); }
int install_memory_hooks() {
    zge::start_engine_heap();
    old::memory_hooks() = old::kMemoryHooks;
    return 1;
}

// ---- the program
int begin_program(uint32_t count, addr words) {
    zge::set_picture(0.9f, 1, 0.95f);
    start_program(count, words);
    StepLog& log = old::step_log();
    log.count = log.runs = 0;
    log.file[0] = 0;
    old::game_time() = {0, 1, 1, 0, 0};
    return 1;
}
int finish_program() {
    end_program();
    return 1;
}
void choose_first_picture(addr* file, uint32_t* width, uint32_t* height, uint32_t* depth) {
    enum Language : uint32_t { English, French = 2, Spanish }; // INFERENCE: from the names of the pictures
    const uint32_t language = old::language();
    *height = 0x200;
    if (old::european_version() || old::french_version()) *file = language == French ? text::kFrenchPicture.at : language == Spanish ? text::kSpanishPicture.at : text::kItalianPicture.at;
    else if (old::language()) *file = text::kEuropeanPicture.at;
    else {
        *file = text::kAmericanPicture.at;
        *height = 0x1c0;
    }
    *width = 0x200;
    *depth = 0x18;
}

// ---- the log
void StepLog::start(const char* file, float seconds) {
    StepLog& log = old::step_log();
    finish();
    old::copy_some_text(log.file, file, sizeof log.file);
    log.count = 0;
    log.ends = seconds == 0 ? ~0u : zge::clock_time() - int32_t(float(seconds * x87(-1000)));
    log.runs = 1;
}
void StepLog::finish() {
    StepLog& log = old::step_log();
    if (!log.runs) return;
    log.ends = zge::clock_time();
    add(0);
}
void StepLog::add(float dt) {
    constexpr float kUnits = 300, kSeconds = 0.00333333341f; // a byte for each step
    StepLog& log = old::step_log();
    if (!log.runs) return;
    uint8_t* const steps = old::logged_steps();
    if (log.count < kRoom && zge::clock_time() < log.ends) {
        const auto units = uint32_t(int32_t(float(dt * x87(kUnits) + 0.5f)));
        steps[log.count++] = uint8_t(std::min(units, 0xffu));
        return;
    }
    if (zge::File* const file = zge::open(log.file, 2); file != guest::ptr<zge::File>(~0u)) {
        struct Line { char text[0x80]; };
        for (uint32_t i = 0; i < log.count; ++i) {
            port::Temporary<Line> line;
            const int length = std::snprintf(line->text, sizeof line->text, "%8.6f\n", double(steps[i] * x87(kSeconds)));
            old::write_file(file, &*line, uint32_t(length), 0);
        }
        zge::close(file);
    }
    log.runs = 0;
}
} // namespace xmn::world
