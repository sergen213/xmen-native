#pragma once
// The editor without its window: pictures of levels and models, checks, export, and small changes of projects. For scripts and tests.
#include "editor/library.h"
#include "gpu/gpu.h"

#include <optional>
#include <string>
#include <vector>

namespace xmn::editor {
struct Options {
    enum class Task { Window, Help, Version, RenderLevel, RenderModel, CheckLevels, CheckModels, ListLevels, ValidateMod, ExportMod, NewProject, SetValue, ReplaceTexture, MoveObject, AddModel, UiShot };
    Task task = Task::Window;
    std::vector<std::string> values;          // of the task
    fs::path game_dir, data_dir, config_dir, project, out, json;
    std::uint32_t width = 0, height = 0;
    float scale = 0;                          // of the windows; 0: that of the display
    gpu::Api api = gpu::Api::Vulkan;
    bool api_chosen = false;
    std::optional<std::vector<float>> camera; // x, y, z, then yaw, pitch and perhaps the vertical field of view in degrees
    std::vector<std::string> show, open;      // overlays; for the window: what to open first
    std::string animation, collision, script; // script: input for --ui-shot
    float time = 0, zoom = 1;
    std::optional<std::vector<float>> position, rotation;
    std::size_t geometry = 0;
    bool all = false, validation = false;
    std::string error;
};
Options parse_options(const std::vector<std::string>& args);
extern const char* const help_text;

// The folder of the game: as asked for, else the one of the settings, else the first import.
fs::path find_game(const Options&);
int run_task(const Options&);
} // namespace xmn::editor
