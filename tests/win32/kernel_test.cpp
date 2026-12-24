// kernel32, files and registry as the game uses them: called by 32-bit code on guest threads.
#include "runtime/internal.h"
#include "runtime/sync.h"
#include "win32/host.h"
#include "win32/internal.h"
#include <atomic>
#include <filesystem>
#include <fstream>
#include <functional>
#include <gtest/gtest.h>
#include <unistd.h>
using namespace xmn;
using namespace xmn::guest;
namespace fs = std::filesystem;

namespace {
struct TestHost final : win32::Host {
    void set_cursor(uint32_t) override {}
    void warp_mouse(int, int) override {}
    int message_box(std::string_view, std::string_view, uint32_t) override { return 1; }
};
struct Environment : testing::Environment {
    fs::path root = fs::temp_directory_path() / ("xmn-win32-" + std::to_string(getpid()));
    static inline TestHost host;
    void SetUp() override {
        fs::create_directories(root / "game/Assets/Levels");
        fs::create_directories(root / "mod/assets");
        std::ofstream(root / "game/Assets/One.xml") << "original one";
        std::ofstream(root / "game/Assets/two.xml") << "original two";
        std::ofstream(root / "mod/assets/ONE.xml") << "changed";
        win32::Options o;
        o.game_dir = root / "game"; o.mod_dirs = {root / "mod"}; o.overlay_dir = root / "overlay"; o.documents_dir = root / "documents"; o.registry_file = root / "registry.reg";
        win32::install(o, host);
    }
    void TearDown() override { std::error_code ec; fs::remove_all(root, ec); }
};
auto* const g_environment = static_cast<Environment*>(testing::AddGlobalTestEnvironment(new Environment));

std::function<void()> g_body;
void run_body() { g_body(); }
void on_guest(std::function<void()> body) {
    init_thunks(); install_signal_handlers();
    const addr f = alloc_code(16), t = stdcall_thunk<run_body>("run_body");
    const uint8_t c[] = {0xb8, uint8_t(t), uint8_t(t >> 8), uint8_t(t >> 16), uint8_t(t >> 24), 0xff, 0xd0, 0xc2, 4, 0}; // mov eax,t; call eax; ret 4
    std::memcpy(ptr(f), c, sizeof c);
    g_body = std::move(body);
    const uint32_t h = create_thread(f, 0, 0, false, nullptr);
    ASSERT_EQ(wait_objects({&h, 1}, false, 60000), 0u);
    handles().close(h);
}
uint32_t k32(const char* name, std::initializer_list<uint32_t> args = {}) { const addr f = find_export("kernel32", name); EXPECT_NE(f, 0u) << name; return call(f, args); }
uint32_t reg(const char* name, std::initializer_list<uint32_t> args) { return call(find_export("advapi32", name), args); }

std::string read_file(const char* path) {
    const addr name = guest::strdup(path), buffer = alloc(256), done = alloc(4);
    const uint32_t h = k32("CreateFileA", {name, 0x80000000, 1, 0, 3, 0, 0});
    if (h == 0xffffffff) return "<missing>";
    EXPECT_EQ(k32("ReadFile", {h, buffer, 255, done, 0}), 1u);
    k32("CloseHandle", {h});
    return ptr<char>(buffer);
}
} // namespace

TEST(Kernel32, CriticalSectionsExcludeEachOtherUnderContention) {
    // void __stdcall f(int n) { while (n--) { Enter(cs); Enter(cs); ++*counter; Leave(cs); Leave(cs); } }  without atomic instructions
    const addr section = alloc(24), counter = alloc(4);
    on_guest([&] { k32("InitializeCriticalSection", {section}); });
    std::vector<uint8_t> c{0x56, 0x8b, 0x74, 0x24, 0x08};                               // push esi; mov esi,[esp+8]
    const auto word = [&](uint32_t v) { for (int i = 0; i < 4; ++i) c.push_back(uint8_t(v >> (8 * i))); };
    const auto invoke = [&](const char* name) { c.push_back(0x68); word(section); c.push_back(0xb8); word(find_export("kernel32", name)); c.insert(c.end(), {0xff, 0xd0}); };
    const size_t loop = c.size();
    invoke("EnterCriticalSection"); invoke("EnterCriticalSection");
    c.push_back(0xa1); word(counter); c.push_back(0x40); c.push_back(0xa3); word(counter); // mov eax,[counter]; inc eax; mov [counter],eax
    invoke("LeaveCriticalSection"); invoke("LeaveCriticalSection");
    c.insert(c.end(), {0x4e, 0x0f, 0x85}); word(uint32_t(loop - (c.size() + 4)));        // dec esi; jnz loop
    c.insert(c.end(), {0x5e, 0xc2, 4, 0});                                               // pop esi; ret 4
    const addr f = alloc_code(c.size());
    std::memcpy(ptr(f), c.data(), c.size());
    constexpr uint32_t kThreads = 6, kRounds = 20000;
    std::vector<uint32_t> threads;
    for (uint32_t i = 0; i < kThreads; ++i) threads.push_back(create_thread(f, kRounds, 0, false, nullptr));
    ASSERT_EQ(wait_objects(threads, true, 120000), 0u);
    EXPECT_EQ(ref<uint32_t>(counter), kThreads * kRounds);
    EXPECT_EQ(ref<uint32_t>(section + 16), ref<uint32_t>(section + 20)); // every ticket was served
    EXPECT_EQ(ref<uint32_t>(section + 12), 0u);
}
TEST(Kernel32, ThreadLocalStorageAndLastError) {
    uint32_t slot = 0;
    on_guest([&] {
        slot = k32("TlsAlloc");
        EXPECT_EQ(k32("TlsSetValue", {slot, 0xabcd}), 1u);
        k32("SetLastError", {77});
        EXPECT_EQ(k32("GetLastError"), 77u);
        EXPECT_EQ(last_error(), 77u);
        EXPECT_EQ(k32("TlsGetValue", {slot}), 0xabcdu);
        EXPECT_EQ(k32("GetLastError"), 0u);      // TlsGetValue clears it on success
        EXPECT_EQ(k32("TlsSetValue", {64, 1}), 0u);
        EXPECT_EQ(k32("TlsGetValue", {1000}), 0u);
    });
    on_guest([&] { EXPECT_EQ(k32("TlsGetValue", {slot}), 0u); });
}
TEST(Kernel32, SemaphoresAndTermination) {
    on_guest([] {
        const uint32_t s = k32("CreateSemaphoreA", {0, 1, 2, 0});
        EXPECT_EQ(k32("WaitForSingleObject", {s, 0}), 0u);
        EXPECT_EQ(k32("WaitForSingleObject", {s, 10}), 0x102u);
        EXPECT_EQ(k32("ReleaseSemaphore", {s, 3, 0}), 0u);
        EXPECT_EQ(k32("ReleaseSemaphore", {s, 2, 0}), 1u);
        EXPECT_EQ(k32("WaitForSingleObject", {s, 0}), 0u);
        // A thread that waits for ever ends after TerminateThread.
        const uint32_t never = k32("CreateEventA", {0, 1, 0, 0});
        const addr f = alloc_code(32);
        uint8_t c[] = {0x68, 0xff, 0xff, 0xff, 0xff, 0x68, 0, 0, 0, 0, 0xb8, 0, 0, 0, 0, 0xff, 0xd0, 0xeb, 0xed}; // for (;;) WaitForSingleObject(never, INFINITE)
        const addr wait = find_export("kernel32", "WaitForSingleObject");
        std::memcpy(c + 6, &never, 4); std::memcpy(c + 11, &wait, 4);
        std::memcpy(ptr(f), c, sizeof c);
        const uint32_t t = k32("CreateThread", {0, 0, f, 0, 0, 0});
        EXPECT_EQ(k32("WaitForSingleObject", {t, 30}), 0x102u);
        EXPECT_EQ(k32("TerminateThread", {t, 0}), 1u);
        EXPECT_EQ(k32("WaitForSingleObject", {t, 10000}), 0u);
    });
}
std::atomic<int> g_rounds;
void count_rounds() { for (;;) { ++g_rounds; k32("Sleep", {10}); } }
TEST(Kernel32, ThreadsTakeTurnsWithAManualClock) {
    on_guest([] {
        const addr f = alloc_code(16), t = stdcall_thunk<count_rounds>("count_rounds");
        const uint8_t c[] = {0xb8, uint8_t(t), uint8_t(t >> 8), uint8_t(t >> 16), uint8_t(t >> 24), 0xff, 0xd0, 0xc2, 4, 0}; // mov eax,t; call eax; ret 4
        std::memcpy(ptr(f), c, sizeof c);
        g_rounds = 0;
        win32::set_manual_clock(true);
        const uint32_t h = k32("CreateThread", {0, 0, f, 0, 0, 0});
        EXPECT_EQ(g_rounds, 1);                 // it has run up to its first Sleep
        win32::advance_clock(33'000'000);
        EXPECT_EQ(g_rounds, 4);                 // at 10, 20 and 30 ms
        win32::advance_clock(33'000'000);
        EXPECT_EQ(g_rounds, 7);
        for (int i = 0; i < 3; ++i) k32("Sleep", {0});
        EXPECT_EQ(g_rounds, 7);
        k32("Sleep", {0});                      // the time stands still, but a loop that polls the other thread gets on
        EXPECT_EQ(g_rounds, 8);
        k32("TerminateThread", {h, 0});
        EXPECT_EQ(k32("WaitForSingleObject", {h, 1000}), 0u);
        EXPECT_EQ(g_rounds, 8);
        k32("CloseHandle", {h});
        win32::set_manual_clock(false);
    });
}

TEST(Files, ModsShadowTheInstallationAndWritesGoToTheOverlay) {
    on_guest([] {
        EXPECT_EQ(read_file("assets\\one.xml"), "changed");
        EXPECT_EQ(read_file("C:/X-Men/ASSETS/TWO.XML"), "original two");
        EXPECT_EQ(read_file("assets\\three.xml"), "<missing>");
        EXPECT_EQ(read_file("..\\outside.txt"), "<missing>");
        EXPECT_EQ(read_file("C:\\X-Men\\..\\..\\etc\\passwd"), "<missing>");
        const addr name = guest::strdup("assets\\two.xml"), text = guest::strdup("new"), done = alloc(4);
        const uint32_t h = k32("CreateFileA", {name, 0x40000000, 0, 0, 2, 0, 0});
        ASSERT_NE(h, 0xffffffffu);
        EXPECT_EQ(k32("WriteFile", {h, text, 3, done, 0}), 1u);
        k32("CloseHandle", {h});
        EXPECT_EQ(read_file("assets\\two.xml"), "new");
    });
    std::string original;
    std::getline(std::ifstream(g_environment->root / "game/Assets/two.xml"), original);
    EXPECT_EQ(original, "original two");
}
TEST(Files, OverlappedReadsAndCompletionInAnAlertableWait) {
    static uint32_t completed;
    completed = 0;
    on_guest([] {
        const uint32_t h = k32("CreateFileA", {guest::strdup("assets\\one.xml"), 0x80000000, 1, 0, 3, 0x40000000, 0});
        const addr o = alloc(20), buffer = alloc(16), event = k32("CreateEventA", {0, 1, 0, 0});
        ref<uint32_t>(o + 8) = 2;
        struct Done { static void run(uint32_t error, uint32_t bytes, uint32_t) { completed = error ? ~0u : bytes; } };
        const addr routine = stdcall_thunk<Done::run>("done");
        EXPECT_EQ(k32("ReadFileEx", {h, buffer, 3, o, routine}), 1u);
        EXPECT_STREQ(ptr<char>(buffer), "ang");
        k32("WaitForSingleObject", {event, 0});
        EXPECT_EQ(completed, 0u);                 // not alertable
        EXPECT_EQ(k32("WaitForSingleObjectEx", {event, 0, 1}), 0xc0u);
        EXPECT_EQ(completed, 3u);
        ref<uint32_t>(o + 8) = 100;               // behind the end
        EXPECT_EQ(k32("ReadFile", {h, buffer, 3, 0, o}), 0u);
        EXPECT_EQ(k32("GetLastError"), 38u);
    });
}
TEST(Files, SavesKeepTheirPreviousGeneration) {
    on_guest([] {
        const char* path = "C:\\Documents\\Activision\\X-Men The Official Game\\Data.Dat";
        for (const char* content : {"first", "second"}) {
            const uint32_t h = k32("CreateFileA", {guest::strdup(path), 0x40000000, 0, 0, 2, 0, 0});
            ASSERT_NE(h, 0xffffffffu);
            k32("WriteFile", {h, guest::strdup(content), uint32_t(std::strlen(content)), alloc(4), 0});
            if (content[0] == 's') { EXPECT_EQ(read_file(path), "first"); } // the old file is in place until the new one is complete
            k32("CloseHandle", {h});
        }
        EXPECT_EQ(read_file(path), "second");
    });
    std::string old;
    std::getline(std::ifstream(g_environment->root / "documents/Data.Dat.bak"), old);
    EXPECT_EQ(old, "first");
}
TEST(Files, DirectoryListingIsMergedAndSorted) {
    on_guest([] {
        const addr data = alloc(320);
        const uint32_t h = k32("FindFirstFileA", {guest::strdup("assets\\*.xml"), data});
        ASSERT_NE(h, 0xffffffffu);
        std::string names = ptr<char>(data + 44);
        while (k32("FindNextFileA", {h, data})) names += std::string(",") + ptr<char>(data + 44);
        EXPECT_EQ(names, "One.xml,two.xml");
        EXPECT_EQ(k32("FindClose", {h}), 1u);
    });
}
TEST(Registry, ValuesSurviveSavingAndLoading) {
    on_guest([] {
        const addr key = alloc(4), value = alloc(16), bytes = alloc(4), type = alloc(4);
        const addr path = guest::strdup("Software\\Activision\\Test \"x\"");
        EXPECT_EQ(reg("RegOpenKeyA", {0x80000001, path, key}), 2u);
        EXPECT_EQ(reg("RegCreateKeyA", {0x80000001, path, key}), 0u);
        ref<uint32_t>(value) = 0x12345678;
        EXPECT_EQ(reg("RegSetValueExA", {ref<uint32_t>(key), guest::strdup("width"), 0, 4, value, 4}), 0u);
        EXPECT_EQ(reg("RegSetValueExA", {ref<uint32_t>(key), guest::strdup("bin"), 0, 3, value, 3}), 0u);
        EXPECT_EQ(reg("RegSetValueExA", {ref<uint32_t>(key), guest::strdup("name"), 0, 1, guest::strdup("a\\b \xe9"), 6}), 0u);
        EXPECT_EQ(reg("RegCloseKey", {ref<uint32_t>(key)}), 0u);
        ASSERT_TRUE(win32::load_registry(g_environment->root / "registry.reg"));
        EXPECT_EQ(reg("RegOpenKeyExA", {0x80000001, guest::strdup("SOFTWARE\\activision\\test \"X\""), 0, 0x20019, key}), 0u);
        ref<uint32_t>(bytes) = 2;
        EXPECT_EQ(reg("RegQueryValueExA", {ref<uint32_t>(key), guest::strdup("WIDTH"), 0, type, value, bytes}), 234u);
        ref<uint32_t>(value) = 0;
        EXPECT_EQ(reg("RegQueryValueExA", {ref<uint32_t>(key), guest::strdup("WIDTH"), 0, type, value, bytes}), 0u);
        EXPECT_EQ(ref<uint32_t>(value), 0x12345678u);
        ref<uint32_t>(bytes) = 16; ref<uint32_t>(value) = 0;
        EXPECT_EQ(reg("RegQueryValueExA", {ref<uint32_t>(key), guest::strdup("bin"), 0, type, value, bytes}), 0u);
        EXPECT_EQ(ref<uint32_t>(bytes), 3u); EXPECT_EQ(ref<uint32_t>(value), 0x345678u); EXPECT_EQ(ref<uint32_t>(type), 3u);
        ref<uint32_t>(bytes) = 16;
        EXPECT_EQ(reg("RegQueryValueExA", {ref<uint32_t>(key), guest::strdup("name"), 0, type, value, bytes}), 0u);
        EXPECT_STREQ(ptr<char>(value), "a\\b \xe9");
    });
    EXPECT_EQ(win32::registry_text("HKCU\\Software\\Activision\\Test \"x\"", "width"), "305419896");
}
TEST(User32, WsprintfFollowsWindows) {
    on_guest([] {
        const addr out = alloc(128), f = find_export("user32", "wsprintfA");
        EXPECT_EQ(call(f, {out, guest::strdup("%08X-%04x %s|%-4d|%c%% %lu"), 0xabcd, 0x12, guest::strdup("text"), 7, 'z', 9}), 28u);
        EXPECT_STREQ(ptr<char>(out), "0000ABCD-0012 text|7   |z% 9");
    });
}
