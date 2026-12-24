#pragma once
#include <filesystem>
#include <string>
#include <vector>
#include "app/options.h"
#include "app/picture.h"
#include "render/renderer.h"

namespace xmn::app {
enum class Status { Pass, Fail, Partial, Blocked, NotTested };
std::string_view to_string(Status);
struct TestResult { std::string name; Status status = Status::NotTested; std::string reason; double ms = 0; };
int exit_code(const std::vector<TestResult>&);        // 1 a failure, 2 something was blocked, else 0

// Runs every check that is possible without playing, prints them and optionally writes JSON. Returns the exit code.
// Loads the player's executable, so nothing else of the game may run in this process.
int self_test(const Settings&, const Paths&, const std::filesystem::path& json);
std::string report(const Settings&, const Paths&);     // no personal paths, no game content
int list_supported_versions(const Settings&, const Paths&);
int list_missions();

struct Benchmark {
    std::string level, renderer, device;
    Size window, picture;
    double seconds = 0, processor_seconds = 0;
    uint64_t steps = 0;
    render::FrameStats frames;
};
bool print_benchmark(const Benchmark&, const std::filesystem::path& json); // false: not enough pictures to say anything, or no JSON
// One process per mission, because the game can be started only once in each. `arguments`: of this run, without the task.
int benchmark_all(const std::vector<std::string>& arguments, int seconds, const Paths&, const std::filesystem::path& json);
double processor_seconds();                            // used by this process so far
} // namespace xmn::app
