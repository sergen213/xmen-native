#include "builder.h"
#include "formats/mpeg_video.h"
#include "formats/program_stream.h"

#include <gtest/gtest.h>
#include <random>

using namespace xmn;
using namespace xmn::test;
using namespace xmn::formats;

namespace {
class BitWriter {
public:
    BitWriter& bits(std::string_view text) {
        for (const char c : text) {
            if (c == ' ') continue;
            if (!used_) data_.push_back(0);
            data_.back() = static_cast<std::uint8_t>(data_.back() | (c == '1') << (7 - used_));
            used_ = (used_ + 1) % 8;
        }
        return *this;
    }
    BitWriter& number(std::uint32_t value, int count) {
        while (count--) bits(value >> count & 1 ? "1" : "0");
        return *this;
    }
    BitWriter& start(std::uint8_t code) {
        used_ = 0;
        data_.insert(data_.end(), {0, 0, 1, code});
        return *this;
    }
    const Data& data() const { return data_; }

private:
    Data data_;
    int used_ = 0;
};
constexpr std::string_view kSameBlocks = "100 10 100 10 100 10 00 10 00 10"; // of a macroblock behind its first block: the same brightness, no colour

// Two macroblocks side by side. The first picture has the levels 136 and 120, the second one moves the right half by 8 points, the
// third one is shown between them.
Data video() {
    BitWriter out;
    out.start(0xb3).number(32, 12).number(16, 12).number(1, 4).number(4, 4).number(0x3ffff, 18).number(1, 1).number(20, 10).number(0, 1).bits("0 0");
    out.start(0xb8).number(0, 27);
    out.start(0).number(0, 10).number(1, 3).number(0xffff, 16).bits("0");
    out.start(1).number(4, 5).bits("0").bits("1 1 110 1000 10").bits(kSameBlocks).bits("1 1 1110 01111 10").bits(kSameBlocks);
    out.start(0).number(2, 10).number(2, 3).number(0xffff, 16).bits("0 001 0");
    out.start(1).number(4, 5).bits("0").bits("1 001 1 1").bits("1 001 00000011001 1");
    out.start(0).number(1, 10).number(3, 3).number(0xffff, 16).bits("0 001 0 001 0");
    out.start(1).number(4, 5).bits("0").bits("1 10 1 1 1 1").bits("1 0010 1 1");
    out.start(0xb7);
    return out.data();
}
std::array<int, 3> levels(const VideoPicture& p) { // of the left block, the middle one and the last one
    const auto& points = p.planes[0].points;
    return {points[0], points[16 + 5 * 32], points[31 + 15 * 32]};
}
Data tag(std::string_view name, Bytes content) {
    constexpr std::string_view digits = "0123456789abcdef";
    Builder out;
    out.text(name, 8);
    for (int i = 6; i >= 0; --i) out.u8(static_cast<std::uint8_t>(digits[content.size() >> 4 * i & 15]));
    return out.u8(0).bytes(content);
}
Data tag(std::string_view name, std::string_view text) { return tag(name, Data(Builder().text(text, text.size() + 1))); }
Data joined(std::initializer_list<Data> parts) {
    Data all;
    for (const Data& p : parts) all.insert(all.end(), p.begin(), p.end());
    return all;
}
} // namespace

TEST(FilmVideo, shows_pictures_in_their_order_however_the_stream_is_cut) {
    const Data data = video();
    for (const std::size_t piece : {std::size_t{1}, std::size_t{7}, data.size()}) {
        MpegVideo v;
        std::vector<std::array<int, 3>> shown;
        const auto drain = [&] {
            for (;;) {
                const auto p = v.next();
                ASSERT_TRUE(p) << p.error();
                if (!*p) return;
                shown.push_back(levels(**p));
            }
        };
        for (std::size_t at = 0; at < data.size(); at += piece) {
            v.feed(Bytes(data).subspan(at, std::min(piece, data.size() - at)));
            drain();
        }
        v.finish();
        drain();
        EXPECT_EQ(shown, (std::vector<std::array<int, 3>>{{136, 120, 120}, {136, 120, 120}, {136, 136, 120}}));
        EXPECT_NEAR(v.rate(), 29.97, 0.001);
    }
}
TEST(FilmVideo, survives_damage) { // the value of this test comes from the sanitizers
    std::mt19937 random(5);
    for (int round = 0; round < 3000; ++round) {
        Data data = video();
        for (unsigned i = 0; i <= random() % 4; ++i) data[random() % data.size()] = static_cast<std::uint8_t>(random());
        if (round % 2) { // another size, often of a single block
            const auto width = 1 + random() % 40, height = 1 + random() % 40;
            data[4] = std::uint8_t(width >> 4), data[5] = std::uint8_t(width << 4), data[6] = std::uint8_t(height);
        }
        MpegVideo v;
        v.feed(data);
        v.finish();
        for (int i = 0; i < 10; ++i)
            if (const auto p = v.next(); !p || !*p) break;
    }
}
TEST(FilmVideo, paints_black_and_white) {
    VideoPicture p{2, 2, {}};
    p.planes[0] = {{16, 235, 0, 255}, 2, 2};
    p.planes[1] = p.planes[2] = {{128}, 1, 1};
    std::array<std::uint8_t, 16> to{};
    paint(p, to.data(), 8);
    EXPECT_EQ(to, (std::array<std::uint8_t, 16>{0, 0, 0, 255, 254, 254, 254, 255, 0, 0, 0, 255, 255, 255, 255, 255}));
}
TEST(FilmSound, decodes_adx) {
    Builder out;
    const auto big = [&](std::uint32_t value, int bytes) { while (bytes--) out.u8(static_cast<std::uint8_t>(value >> 8 * bytes)); };
    big(0x8000, 2), big(16, 2); // the blocks begin behind 20 bytes
    out.u8(3).u8(18).u8(4).u8(1);
    big(48000, 4), big(3, 4), big(500, 2);
    out.u8(4).u8(0);
    big(0x0fff, 2);
    out.u8(0x10).u8(0).zeros(14);
    const Data data = out;
    AdxDecoder all, pieces;
    ASSERT_TRUE(all.feed(data));
    for (const std::uint8_t byte : data) ASSERT_TRUE(pieces.feed({&byte, 1}));
    EXPECT_EQ(all.samples(), (std::vector<std::int16_t>{4096, 7400, 10027}));
    EXPECT_EQ(pieces.samples(), all.samples());
    EXPECT_TRUE(all.finished());
    Data other = data;
    other[4] = 4; // another way to predict
    EXPECT_FALSE(AdxDecoder().feed(other));
}
TEST(FilmTexts, are_read_for_one_channel) {
    const auto channel = [](std::string_view number, std::string_view text) {
        return tag("CHDAT", joined({tag("CHNO", number), tag("TUNIT", "1000"), tag("TIMEDAT", joined({tag("INTIME", "1500"), tag("DURTIME", "250"), tag("CONTENT", text)}))}));
    };
    const Data data = joined({Data{1, 2, 3}, tag("CRITAGS", tag("USRINFS", joined({tag("TYPE", "SUBTITLE"), channel("0", "One"), channel("2", "Uno")})))});
    const auto found = read_subtitles(data, 2);
    ASSERT_EQ(found.size(), 1u);
    EXPECT_EQ(found[0].text, "Uno");
    EXPECT_DOUBLE_EQ(found[0].from, 1.5);
    EXPECT_DOUBLE_EQ(found[0].until, 1.75);
    EXPECT_TRUE(read_subtitles(Bytes(data).first(data.size() - 30), 2).empty());
}
