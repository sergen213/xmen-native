// The XML reader without the game: missions load well-formed text files only, so errors and the compiled form are tested here.
#include "runtime/internal.h"
#include "runtime/sync.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/text.h"
#include "zge/xml.h"
#include <cstring>
#include <functional>
#include <gtest/gtest.h>
#include <string>
#include <sys/mman.h>
#include <vector>

using namespace xmn;
using namespace xmn::zge;
namespace {
std::function<void()> g_body;
int32_t g_blocks;                                           // in the heap of the engine before the test
uint32_t body(uint32_t) { g_blocks = engine_heap().blocks; g_body(); return 0; }
class Xml : public testing::Test {
protected:
    static void SetUpTestSuite() {
        ASSERT_TRUE(guest::init_memory());
        guest::init_thunks();
        guest::install_signal_handlers();
        for (const addr page : {original::kTreeEnd, original::kEmptyBlocks, original::kEngineHeapReady, original::kCharacterSetsMade})
            ASSERT_EQ(mprotect(guest::ptr(page & ~0xfffu), 0x1000, PROT_READ | PROT_WRITE), 0);
        ASSERT_EQ(mprotect(guest::ptr(original::kEngineHeap & ~0xfffu), 0x4002000, PROT_READ | PROT_WRITE), 0);
        *tree_end() = {{original::kTreeEnd}, {original::kTreeEnd}, {original::kTreeEnd}, 0, 0};
        guest::ref<String>(original::kSpaces).create(" \t\n\r");
        guest::ref<String>(original::kSigns).create("<>=\\/?!");
        guest::ref<uint32_t>(original::kCharacterSetsMade) = 3;
    }
    static void on_guest(std::function<void()> f) { // strings lie on the stack of the game
        g_body = std::move(f);
        static const addr entry = guest::stdcall_thunk<body>("test body");
        const uint32_t threads[] = {guest::create_thread(entry, 0, 0, false, nullptr)};
        ASSERT_EQ(guest::wait_objects(threads, false, 20000), 0u);
    }
    static XmlDocument* document() { return guest::ptr<XmlDocument>(guest::alloc(sizeof(XmlDocument)))->create(); }
    static std::string attribute(XmlDocument* d, const char* name) { const TemporaryString s; return d->attribute(&*s, name)->text.get(); }
};
constexpr const char* kLevel = "<?xml version=\"1.0\"?>\n<!-- a <b> -->\n<level name=\"&lt;A&amp;B&gt;\" size=\"3\">\n <door/>\n <guard name=\"one\"><gun ammo='x' kind=\"2\"/></guard>\n <door name=\"last\"></door>\n</level>\n";

void walk(XmlDocument* d, std::string (*attribute)(XmlDocument*, const char*)) {
    EXPECT_TRUE(d->next("level"));
    EXPECT_EQ(attribute(d, "name"), "<A&B>");
    EXPECT_EQ(attribute(d, "size"), "3");
    EXPECT_EQ(attribute(d, "nothing"), "");
    ASSERT_TRUE(d->into());
    EXPECT_EQ(d->hashed_name(), name_hash(0, "door"));
    EXPECT_FALSE(d->into());                            // <door/> has no children
    ASSERT_TRUE(d->next("guard"));
    EXPECT_EQ(attribute(d, "name"), "one");
    ASSERT_TRUE(d->into());
    EXPECT_EQ(attribute(d, "kind"), "2");
    EXPECT_FALSE(d->next(nullptr));
    ASSERT_TRUE(d->out_of());
    ASSERT_TRUE(d->next("door"));
    EXPECT_EQ(attribute(d, "name"), "last");
    EXPECT_FALSE(d->next(nullptr));
    ASSERT_TRUE(d->out_of());
    EXPECT_FALSE(d->out_of());
}
TEST_F(Xml, WalksThroughText) {
    on_guest([] {
        XmlDocument* const d = document();
        EXPECT_FALSE(d->next(nullptr));                 // nothing in it yet
        ASSERT_TRUE(d->set(kLevel)) << d->error.text.get();
        walk(d, &attribute);
        d->rewind();
        walk(d, &attribute);
        d->destroy();
        EXPECT_EQ(engine_heap().blocks, g_blocks);     // nothing is left
    });
}
TEST_F(Xml, WalksThroughTheCompiledForm) {
    struct Node { const char* name; int parent; std::vector<std::pair<const char*, const char*>> attributes; std::vector<int> children; };
    const std::vector<Node> nodes = {{"level", -1, {{"name", "<A&B>"}, {"size", "3"}}, {1, 2, 4}}, {"door", 0, {}, {}}, {"guard", 0, {{"name", "one"}}, {3}}, {"gun", 2, {{"kind", "2"}}, {}}, {"door", 0, {{"name", "last"}}, {}}};
    std::vector<uint32_t> words = {0, 0x10001, 0, 1, 20};
    std::memcpy(words.data(), "ZXBF", 4);
    std::string texts;
    const auto element = [](int i) { return 20u + uint32_t(i) * 20; };
    std::vector<uint32_t> lists;                        // behind the elements
    const uint32_t first_list = element(5), first_text = first_list + 32 * 4;
    const auto list_here = [&] { return first_list + uint32_t(lists.size()) * 4; };
    for (const Node& n : nodes) {
        const uint32_t children = n.children.empty() ? 0 : list_here();
        for (const int c : n.children) lists.push_back(element(c));
        const uint32_t attributes = n.attributes.empty() ? 0 : list_here();
        for (const auto& [name, text] : n.attributes) {
            lists.push_back(name_hash(0, name));
            lists.push_back(first_text + uint32_t(texts.size()));
            texts.append(text).push_back('\0');
        }
        words.insert(words.end(), {name_hash(0, n.name), n.parent < 0 ? 0 : element(n.parent), uint32_t(n.children.size() | n.attributes.size() << 16), children, attributes});
    }
    lists.resize(32);
    words.insert(words.end(), lists.begin(), lists.end());
    std::string file(reinterpret_cast<const char*>(words.data()), words.size() * 4);
    file += texts;
    const auto size = uint32_t(file.size());
    std::memcpy(file.data() + 8, &size, 4);
    on_guest([&] {
        XmlDocument* const d = document();
        ASSERT_TRUE(d->set(file.data()));
        walk(d, &attribute);
        ASSERT_TRUE(d->set(kLevel));                    // text after a compiled file
        walk(d, &attribute);
        d->destroy();
        EXPECT_EQ(engine_heap().blocks, g_blocks);     // nothing is left
    });
}
TEST_F(Xml, TellsWhatIsWrong) {
    on_guest([] {
        XmlDocument* const d = document();
        const std::pair<const char*, const char*> cases[] = {
            {"no tag", "Element tag not found"}, {"<", "Abrupt end within tag"}, {"<\"a\">", "Tag starts with quote"}, {"<a", "Abrupt end within tag"},
            {"<a b", "End of tag not found"}, {"<a>", "Element tag not found"}, {"<a></b> ", "End tag does not correspond to a"}, {"<a><b></b>", "Element tag not found"}};
        for (const auto& [text, error] : cases) {
            EXPECT_FALSE(d->set(text)) << text;
            EXPECT_STREQ(d->error.text.get(), error) << text;
            EXPECT_FALSE(d->next(nullptr)) << text;
        }
        ASSERT_TRUE(d->set("<a/>"));
        EXPECT_TRUE(d->next("a"));
        d->destroy();
        EXPECT_EQ(engine_heap().blocks, g_blocks);     // nothing is left
    });
}
TEST_F(Xml, SplitsCalls) {
    ASSERT_EQ(mprotect(guest::ptr(original::kCallArguments & ~0xfffu), 0x1000, PROT_READ | PROT_WRITE), 0);
    Ptr<const char>& name = guest::ref<Ptr<const char>>(guest::alloc(4));
    auto& arguments = guest::ref<Ptr<Ptr<const char>>>(guest::alloc(4));
    ASSERT_EQ(split_call(" random( 1.5 ,-2)", &name, &arguments), 2);
    EXPECT_STREQ(name.get(), "random");
    EXPECT_STREQ(arguments.get()[0].get(), "1.5");
    EXPECT_STREQ(arguments.get()[1].get(), "-2");
    EXPECT_EQ(split_call("f(1,2,3,4)", &name, &arguments), 4);
    for (const char* const bad : {"", "random", "f(", "f()", "f(1", "f(1,)", "f(1,2,3,4,5)", "a_name_that_is_longer_than_31_characters(1)"}) EXPECT_EQ(split_call(bad, &name, &arguments), 0) << bad;
}
} // namespace
