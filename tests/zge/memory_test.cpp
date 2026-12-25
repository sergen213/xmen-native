// Containers and heap without the game: the places they need are ordinary guest memory here.
#include "zge/memory.h"
#include "zge/original.h"
#include <gtest/gtest.h>
#include <map>
#include <random>
#include <sys/mman.h>
#include <vector>

using namespace xmn;
using namespace xmn::zge;
namespace {
class Memory : public testing::Test {
protected:
    static void SetUpTestSuite() {
        ASSERT_TRUE(guest::init_memory());
        ASSERT_EQ(mprotect(guest::ptr(original::kTreeEnd & ~0xfffu), 0x1000, PROT_READ | PROT_WRITE), 0); // where the program would be
        *tree_end() = {{original::kTreeEnd}, {original::kTreeEnd}, {original::kTreeEnd}, 0, 0};
    }
};
// Every way down has the same number of black nodes and no red node below a red one. Returns that number.
int black_height(Ptr<TreeNode> n) {
    if (n.get() == tree_end()) return 0;
    const int left = black_height(n->left), right = black_height(n->right);
    EXPECT_EQ(left, right);
    EXPECT_TRUE(!n->red || (!n->left->red && !n->right->red));
    return left + !n->red;
}
TEST_F(Memory, TreeStaysOrderedAndBalanced) {
    std::mt19937 random(1);
    Tree& tree = guest::ref<Tree>(guest::alloc(sizeof(Tree)));
    auto* const nodes = guest::ptr<TreeNode>(guest::alloc(400 * sizeof(TreeNode)));
    for (const bool repeats : {true, false}) {
        create(&tree, original::kKeyLess, repeats);
        std::multimap<uint32_t, TreeNode*> expected;
        std::vector<TreeNode*> outside;
        for (int i = 0; i < 400; ++i) outside.push_back(nodes + i);
        for (int step = 0; step < 6000; ++step) {
            if (!outside.empty() && random() % 100 < (step / 1000 % 2 ? 30u : 70u)) {
                TreeNode* const n = outside.back();
                n->key = random() % 300;
                const bool possible = repeats || !expected.contains(n->key);
                ASSERT_EQ(insert(&tree, n), possible);
                if (possible) { expected.emplace(n->key, n); outside.pop_back(); }
            } else if (!expected.empty()) {
                auto it = std::next(expected.begin(), random() % expected.size());
                ASSERT_EQ(erase(&tree, it->second), 1);
                outside.push_back(it->second);
                expected.erase(it);
            }
            ASSERT_EQ(tree.count, expected.size());
            if (step % 50) continue;
            black_height(tree.root);
            const uint32_t key = random() % 310;
            const TreeNode *const at = lower_bound(&tree, &key), *const same = find(&tree, &key);
            const auto want = expected.lower_bound(key);
            ASSERT_EQ(at ? at->key : ~0u, want == expected.end() ? ~0u : want->first);
            ASSERT_EQ(same != nullptr, expected.contains(key));
            const uint32_t zero = 0;
            auto it = expected.begin();
            for (TreeNode* n = lower_bound(&tree, &zero); n && n != tree_end(); n = following(n), ++it) ASSERT_EQ(n->key, it->first);
            ASSERT_EQ(it, expected.end());
        }
    }
}
TEST_F(Memory, HeapGivesSeparateAlignedBlocksAndJoinsThemAgain) {
    std::mt19937 random(2);
    const uint32_t bytes = 1 << 20;
    const addr memory = guest::alloc_pages(bytes);
    Heap& heap = guest::ref<Heap>(guest::alloc(sizeof(Heap)));
    heap.create(memory, memory + bytes, "a name that is too long");
    EXPECT_STREQ(heap.name, "a name that is ");
    struct Block { uint32_t size; uint8_t mark; };
    std::map<uint8_t*, Block> blocks;
    const auto intact = [&](auto& b) { for (uint32_t i = 0; i < b.second.size; ++i) if (b.first[i] != b.second.mark) return false; return true; };
    for (int step = 0; step < 20000; ++step) {
        const uint32_t size = 1 + random() % (random() % 8 ? 200 : 20000);
        if (random() % 2) {
            const uint32_t alignment = 16u << random() % 4;
            auto* const p = static_cast<uint8_t*>(random() % 3 ? heap.allocate(alignment, size) : heap.allocate_high(alignment, size));
            if (!p) continue;
            ASSERT_EQ(guest::to_guest(p) % alignment, 0u);
            const auto after = blocks.lower_bound(p);
            ASSERT_TRUE(after == blocks.end() || p + size <= after->first);
            ASSERT_TRUE(after == blocks.begin() || std::prev(after)->first + std::prev(after)->second.size <= p);
            blocks[p] = {size, uint8_t(step)};
            std::memset(p, uint8_t(step), size);
        } else if (!blocks.empty()) {
            const auto it = std::next(blocks.begin(), random() % blocks.size());
            ASSERT_TRUE(intact(*it));
            if (random() % 4) { heap.release(it->first); blocks.erase(it); }
            else if (auto* const p = static_cast<uint8_t*>(heap.resize(it->first, size))) {
                const Block b{std::min(size, it->second.size), it->second.mark};
                blocks.erase(it);
                const auto at = blocks.emplace(p, b).first;
                ASSERT_TRUE(intact(*at));
                at->second.size = size;
                std::memset(p, b.mark, size);
            }
        }
        ASSERT_EQ(heap.used + heap.free, heap.size);
        ASSERT_EQ(uint32_t(heap.blocks), blocks.size());
    }
    heap.release(nullptr);
    for (const auto& b : blocks) { ASSERT_TRUE(intact(b)); heap.release(b.first); }
    EXPECT_EQ(heap.space.count, 1);
    EXPECT_EQ(heap.space.by_size.root->key, bytes);
}
} // namespace
