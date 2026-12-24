#include "editor/app.h"

#include "core/atomic_file.h"
#include "core/paths.h"
#include "installer/mods.h"

#include <csignal>
#include <spawn.h>
#include <sys/wait.h>

extern char** environ;

namespace xmn::editor {
// Everything the test writes lies below <project>/.test: the mod, a copy of the settings, saves and the log.
std::string GameTest::start(const Library& library, const Project& project, const std::string& level, const Options& options) {
    if (running()) return "The game is running already.";
    std::error_code error;
    const fs::path program = fs::read_symlink("/proc/self/exe", error).parent_path() / "xmen-native";
    if (!fs::exists(program, error)) return "xmen-native is not installed beside the editor (" + program.string() + ").";
    const fs::path root = project.folder() / ".test";
    Paths test = Paths::below(root), own = Paths::from_environment();
    if (!options.config_dir.empty()) own.config = options.config_dir;
    const std::string id = project.state().id;
    fs::remove_all(test.data / "mods", error);
    fs::create_directories(test.data / "mods", error);
    fs::create_directories(test.config, error);
    fs::create_directories(test.saves(), error);
    if (error) return std::format("{} cannot be written: {}", root.string(), error.message());
    if (const auto files = export_mod(library, project, test.data / "mods" / id); !files) return files.error();
    fs::copy_file(own.config_file(), test.config_file(), fs::copy_options::overwrite_existing, error);
    mods::State state;
    state.profile() = {{id, true}};
    if (!mods::save_state(test, state)) return "The list of mods for the test cannot be written.";

    std::vector<std::string> arguments{program.string(), "--skip-launcher", "--game-dir", library.root().string(), "--data-dir", test.data.string(), "--config-dir", test.config.string(),
                                       "--save-dir", test.saves().string(), "--windowed", "--no-movies", "--level", level};
    std::vector<char*> argv;
    for (auto& a : arguments) argv.push_back(a.data());
    argv.push_back(nullptr);
    pid_t pid = 0;
    if (const int code = posix_spawn(&pid, program.c_str(), nullptr, nullptr, argv.data(), environ); code != 0) return std::format("xmen-native does not start: {}", std::strerror(code));
    pid_ = pid;
    return {};
}

bool GameTest::running() {
    if (!pid_) return false;
    int status = 0;
    if (waitpid(pid_, &status, WNOHANG) == 0) return true;
    pid_ = 0;
    result_ = WIFEXITED(status) && WEXITSTATUS(status) == 0 ? "The game was closed." : WIFSIGNALED(status) ? std::format("The game was ended by signal {}.", WTERMSIG(status))
                                                                                                          : std::format("The game ended with the error {}.", WEXITSTATUS(status));
    return false;
}

void GameTest::stop() {
    if (!running()) return;
    kill(pid_, SIGTERM); // the game leaves in order; the next running() collects it
    for (int i = 0; i < 100 && running(); ++i) usleep(20000);
}
} // namespace xmn::editor
