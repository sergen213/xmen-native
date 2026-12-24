#include "read_all.h"
#include "samples.h"

#include <gtest/gtest.h>
#include <random>

using namespace xmn;
using namespace xmn::test;

// Damaged files must give an error or a result, never a crash. The value of this test comes from the sanitizers.
class Mutation : public testing::TestWithParam<Sample> {};

TEST_P(Mutation, damaged_files_are_survived) {
    const auto& sample = GetParam();
    std::mt19937 random(static_cast<std::uint32_t>(sample.name.size() * 31 + static_cast<std::uint32_t>(sample.kind)));
    const auto below = [&](std::size_t limit) { return std::uniform_int_distribution<std::size_t>(0, limit - 1)(random); };
    constexpr std::uint32_t nasty[] = {0, 1, 2, 3, 4, 0x7f, 0xff, 0x7fff, 0xffff, 0x10000, 0x7fffffff, 0x80000000, 0xfffffff0, 0xfffffffc, 0xffffffff};
    for (int round = 0; round < 4000; ++round) {
        Data data = sample.data;
        for (std::size_t change = 0; change <= below(4); ++change) {
            if (data.empty()) break;
            switch (below(6)) {
            case 0: data[below(data.size())] = static_cast<std::uint8_t>(random()); break;
            case 1: data[below(data.size())] ^= static_cast<std::uint8_t>(1u << below(8)); break;
            case 2: data.resize(below(data.size() + 1)); break;
            case 3: // sizes, counts and offsets are aligned words
            case 4:
                if (data.size() >= 4) {
                    const std::size_t at = below(data.size() / 4) * 4;
                    std::uint32_t value;
                    std::memcpy(&value, &data[at], 4);
                    value = below(2) ? nasty[below(std::size(nasty))] : value + static_cast<std::uint32_t>(below(17)) - 8;
                    std::memcpy(&data[at], &value, 4);
                }
                break;
            default: { // a piece moves
                const auto from = static_cast<std::ptrdiff_t>(below(data.size()));
                const std::size_t count = std::min<std::size_t>(below(32), data.size() - static_cast<std::size_t>(from));
                const Data piece(data.begin() + from, data.begin() + from + static_cast<std::ptrdiff_t>(count));
                data.insert(data.begin() + static_cast<std::ptrdiff_t>(below(data.size())), piece.begin(), piece.end());
                break;
            }
            }
        }
        // An allocation of its exact size lets the address sanitizer see each byte that is read behind the end.
        const Data exact(data.begin(), data.end());
        read_all(sample.kind, exact);
    }
}

INSTANTIATE_TEST_SUITE_P(All, Mutation, testing::ValuesIn(samples()), [](const auto& info) { return std::format("sample_{}", info.index); });
