#include "app/diagnostics.h"
#include "app/display.h"
#include "app/session.h"
#include "audio/mixer.h"
#include "core/atomic_file.h"
#include "core/log.h"
#include "formats/animation.h"
#include "formats/archive.h"
#include "formats/audio.h"
#include "formats/interface.h"
#include "formats/mesh.h"
#include "formats/movie.h"
#include "formats/save.h"
#include "formats/scene.h"
#include "formats/texture.h"
#include "formats/xbf.h"
#include "game/game.h"
#include "installer/installer.h"
#include "runtime/guest.h"
#include "runtime/sync.h"
#include "version.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <fcntl.h>
#include <fstream>
#include <iostream>
#include <map>
#include <nlohmann/json.hpp>
#include <numeric>
#include <spawn.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

namespace fs = std::filesystem;
namespace xmn::app {
namespace {
using Outcome = std::pair<Status, std::string>;
constexpr int kCampaign = 28;                         // missions; behind them come the levels of the Danger Room

std::string first_line(const char* file, std::string_view key) {
    std::ifstream in(file);
    for (std::string l; std::getline(in, l);)
        if (l.starts_with(key)) {
            const auto c = l.find_first_of(":=");
            const auto from = c == l.npos ? c : l.find_first_not_of(" \t\"", c + 1);
            return from == l.npos ? l : l.substr(from, l.find_last_not_of(" \t\"") - from + 1);
        }
    return "unknown";
}

// A file of the game, mapped for reading.
class Mapped {
public:
    explicit Mapped(const fs::path& p) {
        const int fd = ::open(p.c_str(), O_RDONLY | O_CLOEXEC);
        struct stat s{};
        if (fd >= 0 && ::fstat(fd, &s) == 0 && s.st_size > 0) {
            void* at = ::mmap(nullptr, size_t(s.st_size), PROT_READ, MAP_PRIVATE, fd, 0);
            if (at != MAP_FAILED) bytes_ = {static_cast<const uint8_t*>(at), size_t(s.st_size)};
        }
        if (fd >= 0) ::close(fd);
    }
    ~Mapped() { if (!bytes_.empty()) ::munmap(const_cast<uint8_t*>(bytes_.data()), bytes_.size()); }
    Mapped(const Mapped&) = delete;
    Mapped& operator=(const Mapped&) = delete;
    formats::Bytes bytes() const { return bytes_; }
private:
    formats::Bytes bytes_;
};

template <auto Read> std::string problem(formats::Bytes b) { const auto r = Read(b); return r ? std::string{} : r.error(); }
std::string archive_problem(formats::Bytes b) {
    const auto archive = formats::read_archive(b);
    if (!archive) return archive.error();
    for (const auto& e : archive->entries) if (const auto data = formats::read_entry(b, *archive, e); !data) return e.name + ": " + data.error();
    return {};
}
std::string movie_problem(formats::Bytes b) {
    const auto m = formats::read_movie(b);
    if (!m) return m.error();
    return m->width && m->height && m->duration > 0 ? "" : "no video";
}
using Check = std::string (*)(formats::Bytes);
const std::map<std::string, Check, std::less<>> kResources{
    {".zal", &archive_problem}, {".xbf", &problem<&formats::read_xbf>}, {".txr", &problem<&formats::read_texture_file>},
    {".geo", &problem<&formats::read_geometry_file>}, {".ins", &problem<&formats::read_instance_file>}, {".zst", &problem<&formats::read_string_table>},
    {".zss", &problem<&formats::read_sound_bank>}, {".zsd", &problem<&formats::read_sound_bank>}, {".zit", &problem<&formats::read_scene_file>}};
const std::map<std::string, Check, std::less<>> kAnimations{{".nad", &problem<&formats::read_animation_file>}, {".zan", &problem<&formats::read_animation_file>}, {".mad", &problem<&formats::read_blend_file>}};
const std::map<std::string, Check, std::less<>> kMovies{{".sfd", &movie_problem}};

// Reads every file of these kinds completely with our own parsers.
Outcome read_all(const fs::path& game, const std::map<std::string, Check, std::less<>>& checks, const std::string& what, bool intact) {
    std::vector<std::pair<fs::path, Check>> files;
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(game, fs::directory_options::skip_permission_denied, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        std::string suffix = it->path().extension().string();
        std::ranges::transform(suffix, suffix.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        if (const auto c = checks.find(suffix); c != checks.end()) files.emplace_back(it->path(), c->second);
    }
    if (files.empty()) return {Status::Fail, "no " + what + " found"};
    std::ranges::sort(files);
    std::vector<std::string> problems(files.size());
    std::atomic<size_t> next{0};
    {
        std::vector<std::jthread> threads;
        for (unsigned i = 0; i < std::clamp(std::thread::hardware_concurrency(), 1u, 8u); ++i)
            threads.emplace_back([&] {
                for (size_t n; (n = next.fetch_add(1)) < files.size();) {
                    const Mapped m(files[n].first);
                    // Some files of the game are empty shells of a few bytes; the game skips them as well.
                    if (m.bytes().size() > 8) problems[n] = files[n].second(m.bytes());
                    else if (m.bytes().empty() && fs::file_size(files[n].first) > 0) problems[n] = "cannot be read";
                }
            });
    }
    const auto bad = size_t(std::ranges::count_if(problems, [](const std::string& s) { return !s.empty(); }));
    if (!bad) return {Status::Pass, std::format("{} {} read", files.size(), what)};
    const size_t first = size_t(std::ranges::find_if(problems, [](const std::string& s) { return !s.empty(); }) - problems.begin());
    // A few files were damaged before they were ever sold; the game lives with them.
    return {intact ? Status::Partial : Status::Fail, std::format("{} of {} {} cannot be read{}, first {}: {}", bad, files.size(), what, intact ? " although they are as supplied" : "", fs::relative(files[first].first, game, ec).string(), problems[first])};
}

// Draws nothing but proves the way through driver, target, clear and read-back, without a window.
Outcome gpu_check(gpu::Api api, nlohmann::ordered_json& info) {
    std::string error;
    const auto device = gpu::create_device(api, {}, error);
    if (!device) return {Status::Blocked, error};
    const gpu::DeviceInfo& i = device->info();
    info = {{"name", i.name}, {"driver", i.driver}, {"api_version", i.api_version}, {"software", i.software}, {"video_memory_mib", i.video_memory >> 20},
            {"max_samples", i.max_samples}, {"max_anisotropy", i.max_anisotropy}, {"ray_query", i.ray_query}};
    device->begin_frame();
    gpu::TextureDesc d;
    d.width = d.height = 4;
    d.target = true;
    d.name = "self-test";
    const auto texture = device->create_texture(d);
    if (!texture) return {Status::Fail, device->last_error()};
    gpu::PassDesc pass;
    pass.color[0] = {.texture = texture.get(), .load = gpu::Load::Clear};
    pass.clear_color[0] = {1, 0, 0.2f, 1};
    device->begin_pass(pass);
    device->end_pass();
    const auto pixels = device->read_texture(texture.get(), {.width = 4, .height = 4});
    device->end_frame();
    if (device->lost()) return {Status::Fail, "the device was lost"};
    const bool right = pixels.size() == 64 && pixels[60] == std::byte{255} && pixels[61] == std::byte{0} && pixels[62] == std::byte{51} && pixels[63] == std::byte{255};
    return right ? Outcome{Status::Pass, std::format("{} on {}{}", i.api_version, i.name, i.software ? ", software" : "")} : Outcome{Status::Fail, "the picture read back is wrong"};
}

Outcome guest_check() {
    if (!guest::init_memory()) return {Status::Fail, "the low 4 GiB of the address space are not available"};
    // mov eax,[esp+4]; imul eax,eax,3; ret 4
    constexpr uint8_t body[] = {0x8b, 0x44, 0x24, 4, 0x6b, 0xc0, 3, 0xc2, 4, 0};
    const guest::addr code = guest::alloc_pages(16, true);
    std::ranges::copy(body, guest::ptr<uint8_t>(code));
    const uint32_t h = guest::create_thread(code, 14, 0, false, nullptr);
    const uint32_t hs[] = {h};
    if (!h || guest::wait_objects(hs, false, 3000) != 0) return {Status::Fail, "32-bit code does not run; modify_ldt may be blocked"};
    return guest::handles().as<guest::ThreadObject>(h)->exit_code() == 42 ? Outcome{Status::Pass, ""} : Outcome{Status::Fail, "wrong result"};
}

nlohmann::ordered_json to_json(const Benchmark& b) {
    auto v = b.frames.present_ms;
    std::ranges::sort(v);
    const double total = std::accumulate(v.begin(), v.end(), 0.0);
    const auto at = [&](double q) { return double(v[std::min(v.size() - 1, size_t(q * double(v.size())))]); };
    const auto low = [&](double share) { // mean of the slowest share, as pictures per second
        const auto n = std::max<ptrdiff_t>(1, ptrdiff_t(share * double(v.size())));
        return 1000.0 * double(n) / std::accumulate(v.end() - n, v.end(), 0.0);
    };
    const auto round = [](double x) { return std::round(x * 1000) / 1000; };
    nlohmann::ordered_json j{{"level", b.level}, {"renderer", b.renderer}, {"device", b.device}, {"window", {b.window.width, b.window.height}}, {"picture", {b.picture.width, b.picture.height}},
        {"seconds", round(b.seconds)}, {"presents", b.frames.presents}, {"game_pictures", b.frames.game_frames}, {"steps", b.steps}, {"steps_per_second", round(double(b.steps) / b.seconds)},
        {"fps_average", round(1000.0 * double(v.size()) / total)}, {"fps_low_1_percent", round(low(0.01))}, {"fps_low_0_1_percent", round(low(0.001))},
        {"frame_ms_median", round(at(0.5))}, {"frame_ms_95", round(at(0.95))}, {"frame_ms_99", round(at(0.99))},
        {"render_thread_ms", round(b.frames.cpu_ms)}, {"gpu_ms", round(b.frames.gpu_ms)}, {"draws", b.frames.draws}, {"passes", b.frames.passes},
        {"pipelines_created", b.frames.pipelines_created}, {"video_memory_mib", b.frames.video_memory >> 20}, {"processor_percent_of_one_core", round(100 * b.processor_seconds / b.seconds)}};
    for (const auto& t : b.frames.passes_gpu) j["gpu_passes_ms"][t.name] = round(t.milliseconds);
    rusage u{};
    getrusage(RUSAGE_SELF, &u);
    j["peak_memory_mib"] = u.ru_maxrss / 1024;
    return j;
}
} // namespace

std::string_view to_string(Status s) {
    constexpr std::string_view names[] = {"PASS", "FAIL", "PARTIAL", "BLOCKED", "NOT TESTED"};
    return names[size_t(s)];
}
int exit_code(const std::vector<TestResult>& tests) {
    const auto any = [&](Status s) { return std::ranges::contains(tests, s, &TestResult::status); };
    return any(Status::Fail) ? 1 : any(Status::Blocked) ? 2 : 0;
}

int self_test(const Settings& s, const Paths& paths, const fs::path& json) {
    std::vector<TestResult> tests;
    const auto check = [&](std::string name, const std::function<Outcome()>& f) {
        const auto t = std::chrono::steady_clock::now();
        auto [status, reason] = f();
        tests.push_back({std::move(name), status, std::move(reason), std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count()});
        const TestResult& r = tests.back();
        std::cout << std::format("{:10}  {:24} {:9.1f} ms  {}\n", to_string(r.status), r.name, r.ms, r.reason) << std::flush;
    };
    const Outcome no_game{Status::Blocked, "no game is imported"};
    std::error_code ec;
    const bool have_game = !s.game_dir.empty() && fs::is_directory(s.game_dir, ec);
    const auto with_game = [&](std::string name, const std::function<Outcome()>& f) { check(std::move(name), have_game ? f : [&] { return no_game; }); };

    installer::Validation v;
    with_game("installation", [&]() -> Outcome {
        v = installer::validate(s.game_dir, true);
        const auto bad = std::ranges::find_if(v.issues, &installer::ValidationIssue::required);
        if (bad != v.issues.end()) return {Status::Fail, bad->file + ": " + bad->detail};
        if (!v.version.supported) return {Status::Fail, "cannot be started: " + v.version.label};
        if (!v.issues.empty()) return {Status::Partial, std::format("playable, but {} files differ, first {}: {}", v.issues.size(), v.issues.front().file, v.issues.front().detail)};
        if (!v.complete) return {Status::Partial, "parts of the game were not imported"};
        return {v.ok ? Status::Pass : Status::Fail, std::format("{}, {} files", v.version.label, v.checked_files)};
    });
    check("guest_execution", guest_check);
    int unresolved = 0;
    with_game("executable_loading", [&]() -> Outcome {
        static SilentHost host;                       // the game's side keeps a pointer to it
        SessionOptions o{s, paths, paths.state / "self-test", {}, {1280, 720}, 60, true};
        win32::Options w = win32_options(o);
        w.registry_file.clear();                      // nothing of the player is touched
        win32::install(w, host);
        d3d9::register_d3d9();
        std::string error;
        for (const char* name : {"msvcr71.dll", "Xmen.exe"}) {
            const auto file = resolve_nocase(s.game_dir, name);
            if (!file) return {Status::Fail, std::string(name) + " is missing"};
            const auto m = guest::load_module(*file, name[0] == 'm', error);
            if (!m) return {Status::Fail, error};
            unresolved += int(m->unresolved);
        }
        return {Status::Pass, ""};
    });
    with_game("windows_functions", [&]() -> Outcome {
        if (!guest::find_module("Xmen.exe")) return {Status::Blocked, "the executable was not loaded"};
        if (unresolved) return {Status::Partial, std::format("{} imported functions are not implemented; the game ends if it calls one", unresolved)};
        return {Status::Pass, "every imported function is there"};
    });
    with_game("resources", [&] { return read_all(s.game_dir, kResources, "files", v.ok); });
    with_game("animations", [&] { return read_all(s.game_dir, kAnimations, "animation files", v.ok); });
    with_game("cutscenes", [&]() -> Outcome {
        auto r = read_all(s.game_dir, kMovies, "films", v.ok);
        if (r.first == Status::Pass) r = {Status::Partial, r.second + ": headers and time stamps only, no playback"};
        return r;
    });
    with_game("missions", [&]() -> Outcome {
        int found = 0;
        for (const auto& l : game::levels()) {
            const std::string name(l.name);
            const auto folder = resolve_nocase(s.game_dir, "assets/levels/" + name.substr(0, name.find('.')) + "/" + name.substr(name.find('.') + 1));
            if (!folder) return {Status::Fail, name + " is missing"};
            ++found;
        }
        return {Status::Partial, std::format("the files of {} levels are there; they are not played by this test", found)};
    });
    nlohmann::ordered_json vulkan, opengl;
    check("renderer_vulkan", [&] { return gpu_check(gpu::Api::Vulkan, vulkan); });
    check("renderer_opengl", [&] { return gpu_check(gpu::Api::OpenGL, opengl); });
    std::string sound_driver;
    check("audio_output", [&]() -> Outcome {
        audio::Mixer m;
        std::string e;
        if (!m.open(s.audio_device, e)) return {Status::Blocked, e};
        for (int i = 0; i < 100 && !m.mixed_frames(); ++i) SDL_Delay(10);
        const auto stats = m.statistics();
        sound_driver = stats.driver;
        return m.mixed_frames() ? Outcome{Status::Pass, std::format("{}, {} channels at {} Hz", stats.driver, stats.channels, stats.rate)} : Outcome{Status::Fail, "the device does not ask for samples"};
    });
    check("input", []() -> Outcome {
        if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) return {Status::Fail, SDL_GetError()};
        int n = 0;
        SDL_free(SDL_GetGamepads(&n));
        SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
        return {Status::Pass, std::format("{} controllers connected", n)};
    });
    check("saved_games", [&]() -> Outcome {
        const fs::path dir = s.save_dir.empty() ? paths.saves() : s.save_dir;
        std::error_code e;
        fs::create_directories(dir, e);
        const fs::path probe = dir / ".write-test";
        { std::ofstream(probe) << "ok"; }
        const bool writable = fs::file_size(probe, e) == 2;
        fs::remove(probe, e);
        if (!writable) return {Status::Fail, "the folder of the saved games cannot be written"};
        const auto file = resolve_nocase(dir, "Save/Data.Dat");
        if (!file) return {Status::Partial, "the folder can be written; there is no saved game to read yet"};
        const Mapped m(*file);
        const auto save = formats::read_save(m.bytes());
        if (!save) return {Status::Fail, "Data.Dat: " + save.error()};
        return {Status::Pass, std::format("{} profiles", std::ranges::count(save->profiles, true, &formats::SaveProfile::valid))};
    });
    check("physics", []() -> Outcome { return {Status::NotTested, "Havok runs inside the original program; compare recordings with --state-log"}; });
    check("gameplay", []() -> Outcome { return {Status::NotTested, "needs --level or --script"}; });
    check("performance", []() -> Outcome { return {Status::NotTested, "measured by --benchmark"}; });

    if (!json.empty()) {
        nlohmann::ordered_json j;
        j["project"] = "xmen-native"; j["version"] = XMN_VERSION; j["revision"] = XMN_REVISION; j["build"] = XMN_BUILD; j["platform"] = "linux-x86_64";
        j["installation"] = {{"detected", have_game}, {"source", v.version.source}, {"version", v.version.id}, {"executable_sha256", v.version.exe_sha256}, {"validated", v.ok}, {"complete", v.complete}};
        const auto passed = [&](std::string_view name) { const auto t = std::ranges::find(tests, name, &TestResult::name); return t != tests.end() && t->status == Status::Pass; };
        const bool vk = passed("renderer_vulkan"), gl = passed("renderer_opengl");
        j["renderer"] = {{"backend", vk ? "vulkan" : gl ? "opengl" : "none"}, {"initialized", vk || gl}};
        j["gpu"] = {{"vulkan", vulkan}, {"opengl", opengl}};
        j["audio"] = {{"driver", sound_driver}};
        auto failed = nlohmann::ordered_json::array(), skipped = failed;
        for (const auto& r : tests) {
            nlohmann::ordered_json e{{"name", r.name}, {"status", to_string(r.status)}, {"duration_ms", std::round(r.ms * 10) / 10}};
            if (!r.reason.empty()) e["reason"] = r.reason;
            j["tests"].push_back(e);
            if (r.status == Status::Fail) failed.push_back(r.name);
            if (r.status == Status::NotTested || r.status == Status::Blocked) skipped.push_back(r.name);
        }
        j["failed"] = failed;
        j["skipped"] = skipped;
        j["known_limitations"] = {"No mission, film or fight is played by this test.", "A software driver proves correct drawing, not speed."};
        if (!write_file_atomic(json, j.dump(2, ' ', false, nlohmann::json::error_handler_t::replace) + "\n")) { std::cerr << "cannot write " << json.string() << '\n'; return 1; }
    }
    return exit_code(tests);
}

int list_supported_versions(const Settings& s, const Paths& paths) {
    std::cout << "xmen-native can start\n"
                 "  Xmen.exe with SHA-256 444ddaa60ee7...  (4,980,736 bytes; an original changed by third parties, the only one examined)\n"
                 "  other copies with the same layout      (may work, marked as unverified)\n"
                 "It cannot start copies that are wrapped by copy protection.\n\nInstallations here\n";
    auto list = installer::list_installations(paths);
    if (!s.game_dir.empty() && !std::ranges::contains(list, s.game_dir, &installer::Installation::game_dir)) { auto& i = list.emplace_back(); i.game_dir = s.game_dir; i.version = installer::identify(s.game_dir); }
    for (const auto& i : list) std::cout << std::format("  {:13} {}: {}\n", i.version.supported ? "supported" : "not supported", i.version.label, i.game_dir.string());
    if (list.empty()) std::cout << "  none\n";
    return 0;
}
int list_missions() {
    for (const auto& l : game::levels()) std::cout << std::format("{:>6}  {:20} {}\n", l.mission < kCampaign ? std::to_string(l.mission + 1) : "danger", l.name, l.character);
    return 0;
}

std::string report(const Settings& s, const Paths& paths) {
    utsname u{};
    uname(&u);
    const auto environment = [](const char* name) { const char* v = std::getenv(name); return std::string(v ? v : "?"); };
    std::string r = std::format("xmen-native {} ({}; {})\n\nSystem\n  kernel   {} {}\n  distro   {}\n  cpu      {}\n  threads  {}\n  memory   {}\n  session  {} / {}\n", XMN_VERSION, XMN_REVISION, XMN_BUILD, u.release, u.machine,
        first_line("/etc/os-release", "PRETTY_NAME"), first_line("/proc/cpuinfo", "model name"), sysconf(_SC_NPROCESSORS_ONLN), first_line("/proc/meminfo", "MemTotal"), environment("XDG_SESSION_TYPE"), environment("XDG_CURRENT_DESKTOP"));
    if (SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        r += std::format("  video    {}\n", SDL_GetCurrentVideoDriver());
        int n = 0;
        SDL_DisplayID* ids = SDL_GetDisplays(&n);
        for (int i = 0; i < n; ++i)
            if (const SDL_DisplayMode* m = SDL_GetDesktopDisplayMode(ids[i]))
                r += std::format("  display  {}x{} at {:.2f} Hz, scale {:.2f}\n", int(float(m->w) * m->pixel_density), int(float(m->h) * m->pixel_density), m->refresh_rate, SDL_GetDisplayContentScale(ids[i]));
        SDL_free(ids);
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }
    r += "\nInstallation\n";
    if (s.game_dir.empty()) r += "  none\n";
    else {
        const auto v = installer::validate(s.game_dir, false);
        r += std::format("  version  {} ({})\n  can be started: {}, files: {}, problems: {}\n", v.version.label, v.version.id, v.version.supported ? "yes" : "no", v.checked_files, v.issues.size());
        for (const auto& i : v.issues) r += "    " + i.file + ": " + i.detail + "\n";
    }
    r += "\nSettings that differ from the defaults\n";
    // Saved to a scratch file each: the store itself knows the names of all options.
    const auto lines = [&](const Settings& settings) {
        std::vector<std::string> out;
        const fs::path file = fs::temp_directory_path() / std::format("xmn-report-{}.ini", ::getpid());
        std::error_code ec;
        if (settings.save(file)) { std::ifstream in(file); std::string section; for (std::string l; std::getline(in, l);) { if (l.starts_with('[')) section = l.substr(1, l.size() - 2) + "."; else out.push_back(section + l); } }
        fs::remove(file, ec);
        return out;
    };
    const auto defaults = lines({});
    for (const auto& l : lines(s)) if (!std::ranges::contains(defaults, l)) r += "  " + l + "\n";
    r += "\nLast log\n";
    std::ifstream log(paths.log_file());
    std::vector<std::string> last;
    for (std::string l; std::getline(log, l);) last.push_back(std::move(l));
    for (size_t i = last.size() > 200 ? last.size() - 200 : 0; i < last.size(); ++i) r += "  " + last[i] + "\n";
    // Names of people and mount points do not belong in a report.
    const auto hide = [&](const std::string& what, std::string_view with) { if (what.size() > 1) for (size_t p = 0; (p = r.find(what, p)) != r.npos; p += with.size()) r.replace(p, what.size(), with); };
    hide(s.game_dir.string(), "<game>");
    hide(s.save_dir.string(), "<saves>");
    hide(paths.data.string(), "<data>");
    if (const char* home = std::getenv("HOME")) hide(home, "~");
    if (const char* user = std::getenv("USER"); user && std::string_view(user).size() > 2) hide(user, "<user>");
    return r;
}

// ---- benchmark -----------------------------------------------------------------------------------------------------
double processor_seconds() {
    rusage u{};
    getrusage(RUSAGE_SELF, &u);
    return double(u.ru_utime.tv_sec + u.ru_stime.tv_sec) + double(u.ru_utime.tv_usec + u.ru_stime.tv_usec) / 1e6;
}
bool print_benchmark(const Benchmark& b, const fs::path& json) {
    if (b.frames.present_ms.size() < 10 || b.seconds <= 0) { std::cout << "FAIL: too few pictures were presented\n"; return false; }
    const auto j = to_json(b);
    for (const auto& [name, value] : j.items()) if (!value.is_object()) std::cout << std::format("{:32} {}\n", name, value.is_string() ? value.get<std::string>() : value.dump());
    std::cout << "The simulation runs at a fixed 30.3 steps a second; pictures in between repeat it unless frame interpolation is on.\n";
    if (json.empty() || write_file_atomic(json, j.dump(2) + "\n")) return true;
    std::cerr << "cannot write " << json.string() << '\n';
    return false;
}
int benchmark_all(const std::vector<std::string>& arguments, int seconds, const Paths& paths, const fs::path& json) {
    const fs::path part = paths.cache / "benchmark.json";
    auto all = nlohmann::ordered_json::array();
    bool good = true;
    std::error_code ec;
    fs::create_directories(paths.cache, ec);
    std::cout << std::format("{:20} {:10} {:>8} {:>8} {:>8} {:>9} {:>8}\n", "level", "result", "average", "1% low", "0.1% low", "gpu ms", "steps/s") << std::flush;
    for (const auto& level : game::levels()) {
        if (level.mission >= kCampaign) continue;
        fs::remove(part, ec);
        std::vector<std::string> args{"xmen-native"};
        args.insert(args.end(), arguments.begin(), arguments.end());
        args.insert(args.end(), {"--no-movies", "--level", std::string(level.name), "--benchmark", std::to_string(seconds), "--benchmark-json", part.string()});
        std::vector<char*> argv;
        for (auto& a : args) argv.push_back(a.data());
        argv.push_back(nullptr);
        posix_spawn_file_actions_t actions;
        posix_spawn_file_actions_init(&actions);
        posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
        pid_t child = 0;
        int status = -1;
        const bool started = posix_spawn(&child, "/proc/self/exe", &actions, nullptr, argv.data(), environ) == 0;
        posix_spawn_file_actions_destroy(&actions);
        while (started && waitpid(child, &status, 0) < 0 && errno == EINTR) {}
        if (started && WIFSIGNALED(status) && (WTERMSIG(status) == SIGINT || WTERMSIG(status) == SIGTERM)) return 130;
        std::ifstream in(part);
        auto j = nlohmann::ordered_json::parse(in, nullptr, false);
        const bool ok = started && WIFEXITED(status) && WEXITSTATUS(status) == 0 && j.is_object();
        if (!ok) { j = {{"level", level.name}}; good = false; }
        j["status"] = ok ? "PASS" : "FAIL";
        if (ok) std::cout << std::format("{:20} {:10} {:8.1f} {:8.1f} {:8.1f} {:9.3f} {:8.2f}\n", level.name, "PASS", j["fps_average"].get<double>(), j["fps_low_1_percent"].get<double>(), j["fps_low_0_1_percent"].get<double>(), j["gpu_ms"].get<double>(), j["steps_per_second"].get<double>());
        else std::cout << std::format("{:20} {:10} the game did not get there; see {}\n", level.name, "FAIL", paths.log_file().string());
        std::cout << std::flush;
        all.push_back(std::move(j));
    }
    fs::remove(part, ec);
    if (!json.empty() && !write_file_atomic(json, all.dump(2) + "\n")) { std::cerr << "cannot write " << json.string() << '\n'; return 1; }
    return good ? 0 : 1;
}
} // namespace xmn::app
