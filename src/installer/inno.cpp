// Inno Setup installers, which GOG uses, through the program innoextract. It runs offline and only sees the file the user
// chose and an empty folder of ours; what it writes is then read like any other folder.
#include "installer/internal.h"
#include <cerrno>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;

namespace xmn::installer::detail {
namespace {
// Gives every line the program prints to on_line. Throws when it cannot be started, fails or is cancelled.
void run_innoextract(std::vector<std::string> args, const std::function<void(const std::string&)>& on_line, const Context& context) {
    int out[2];
    if (::pipe2(out, O_CLOEXEC) != 0) throw Failure(Error::Io, "No pipe for innoextract.");
    posix_spawn_file_actions_t files;
    ::posix_spawn_file_actions_init(&files);
    ::posix_spawn_file_actions_addopen(&files, 0, "/dev/null", O_RDONLY, 0);
    ::posix_spawn_file_actions_adddup2(&files, out[1], 1);
    ::posix_spawn_file_actions_adddup2(&files, out[1], 2);
    args.insert(args.begin(), "innoextract");
    std::vector<char*> argv;
    for (auto& a : args) argv.push_back(a.data());
    argv.push_back(nullptr);
    pid_t child = 0;
    const int error = ::posix_spawnp(&child, "innoextract", &files, nullptr, argv.data(), environ);
    ::posix_spawn_file_actions_destroy(&files);
    ::close(out[1]);
    if (error != 0) {
        ::close(out[0]);
        throw Failure(Error::MissingTool, "This is an Inno Setup installer, as used by GOG. The program \"innoextract\" is needed to read it; install it, or run the installer elsewhere and choose the folder it makes.");
    }
    std::string buffer, last;
    int status = 0;
    try {
        for (char block[4096];;) {
            context.check();
            pollfd p{out[0], POLLIN, 0};
            if (::poll(&p, 1, 100) <= 0) continue;
            const ssize_t n = ::read(out[0], block, sizeof block);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) break;
            buffer.append(block, size_t(n));
            for (size_t end; (end = buffer.find('\n')) != std::string::npos; buffer.erase(0, end + 1)) {
                if (end == 0) continue;
                last = buffer.substr(0, end);
                on_line(last);
            }
        }
    } catch (...) {
        ::kill(child, SIGKILL);
        ::close(out[0]);
        ::waitpid(child, &status, 0);
        throw;
    }
    ::close(out[0]);
    while (::waitpid(child, &status, 0) < 0 && errno == EINTR) {}
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) throw Failure(Error::InvalidData, std::format("innoextract cannot read this setup program. ({})", last));
}
} // namespace

bool looks_like_inno_setup(const fs::path& path) {
    try {
        const Source f = open_file(path);
        std::vector<uint8_t> head(size_t(std::min<uint64_t>(f->size(), 4u << 20)));
        if (head.size() < 64) return false;
        f->read(0, head.data(), head.size());
        const std::string_view s(reinterpret_cast<const char*>(head.data()), head.size());
        // The first is the mark of the offset table from version 5.1 on, the second a text of every loader.
        return s.starts_with("MZ") && (s.contains("rDlPtS\xCD\xE6\xD7\x7B\x0B\x2A") || s.contains("Inno Setup"));
    } catch (const Failure&) {
        return false;
    }
}

std::vector<Member> list_inno_setup(const fs::path& path, const Context& context) {
    std::vector<Member> out;
    run_innoextract({"--list", "--gog", "--silent", "--color=0", "--progress=0", "--", path.string()}, [&](const std::string& line) {
        const size_t a = line.find('"'), b = line.rfind('"');
        const std::string name = a != b ? line.substr(a + 1, b - a - 1) : line;
        if (is_safe_relative(name) && out.size() < kMaxEntries) out.push_back({name, 0});
    }, context);
    return out;
}

void unpack_inno_setup(const fs::path& path, const fs::path& to, const Context& context) {
    std::error_code ec;
    fs::create_directories(to, ec);
    size_t lines = 0;
    context.report(Stage::Unpack, 0, path.filename().string());
    run_innoextract({"--extract", "--gog", "--timestamps=none", "--color=0", "--progress=0", "--output-dir", to.string(), "--", path.string()}, [&](const std::string& line) {
        // The number of files is not known here; the bar only shows that something happens.
        ++lines;
        const size_t a = line.find('"'), b = line.rfind('"');
        context.report(Stage::Unpack, double(lines) / double(lines + catalogue().files.size()), a != b ? line.substr(a + 1, b - a - 1) : std::string());
    }, context);
}
} // namespace xmn::installer::detail
