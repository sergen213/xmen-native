#pragma once
#include <filesystem>
#include <string>
#include <vector>
#include "core/config.h"
#include "core/paths.h"

namespace xmn::app {
struct CommandLine {
    enum class Task { Play, Help, Version, Launcher, Installer, SelfTest, Diagnostics, ListVersions, ListMissions, Benchmark, BenchmarkAll };
    Task task = Task::Play;
    bool skip_launcher = false, headless = false, safe_mode = false, trace_api = false, validation = false, lockstep = false, no_pictures = false;
    std::string level, character;                    // the engine's names: "Alk.AlkWOB", "Wolverine"
    bool no_movies = false;
    int benchmark_seconds = 20;
    int picture_every = 1;                           // in lockstep
    // Files and folders; empty = not asked for.
    std::filesystem::path json, report, script, output_dir, dump_frame, record_input, play_input, state_log, sound_log;
    std::vector<std::string> installer_args;         // passed on to installer::run_cli
    std::string error;
};
// Settings come from the configuration file first; command-line options override them for this run only.
CommandLine parse(const std::vector<std::string>& args, Paths&, Settings&);
std::string engine_arguments(const CommandLine&); // "-noMovies -Level=Alk.AlkWOB"
extern const char* const kHelp;
} // namespace xmn::app
