#include "formats/mpeg_video.h"

#include <algorithm>
#include <bit>
#include <cstdlib>
#include <cstring>

namespace xmn::formats {
namespace {
// ---- codes of variable length -----------------------------------------------------------------------------------------------------------
// The codes stand here as in the tables of the standard and become arrays that the next bits of the stream select from.
struct Code {
    std::string_view bits;
    int value;
};
struct Found {
    std::int16_t value = 0;
    std::uint8_t length = 0;                               // 0: no code begins like this
};
template <unsigned Bits> struct CodeTable {
    static constexpr unsigned kBits = Bits;
    std::array<Found, 1u << Bits> found{};
    template <std::size_t N> constexpr explicit CodeTable(const Code (&codes)[N]) {
        for (const Code& c : codes) {
            unsigned first = 0;
            for (const char bit : c.bits) first = first << 1 | unsigned(bit - '0');
            const unsigned rest = Bits - unsigned(c.bits.size());
            for (unsigned i = 0; i < 1u << rest; ++i) found[(first << rest) + i] = {std::int16_t(c.value), std::uint8_t(c.bits.size())};
        }
    }
};
constexpr int kStuffing = 34, kFartherOn = 35;             // of the distance to the next macroblock; the second one: 33 and what follows
constexpr Code kDistances[] = {
    {"1", 1}, {"011", 2}, {"010", 3}, {"0011", 4}, {"0010", 5}, {"00011", 6}, {"00010", 7}, {"0000111", 8}, {"0000110", 9}, {"00001011", 10},
    {"00001010", 11}, {"00001001", 12}, {"00001000", 13}, {"00000111", 14}, {"00000110", 15}, {"0000010111", 16}, {"0000010110", 17},
    {"0000010101", 18}, {"0000010100", 19}, {"0000010011", 20}, {"0000010010", 21}, {"00000100011", 22}, {"00000100010", 23}, {"00000100001", 24},
    {"00000100000", 25}, {"00000011111", 26}, {"00000011110", 27}, {"00000011101", 28}, {"00000011100", 29}, {"00000011011", 30},
    {"00000011010", 31}, {"00000011001", 32}, {"00000011000", 33}, {"00000001111", kStuffing}, {"00000001000", kFartherOn}};

enum Kind : int { Intra = 1, HasPattern = 2, Backward = 4, Forward = 8, NewScale = 16 }; // of a macroblock
constexpr Code kKindsOfI[] = {{"1", Intra}, {"01", Intra | NewScale}};
constexpr Code kKindsOfP[] = {{"1", Forward | HasPattern}, {"01", HasPattern}, {"001", Forward}, {"00011", Intra}, {"00010", NewScale | Forward | HasPattern},
    {"00001", NewScale | HasPattern}, {"000001", NewScale | Intra}};
constexpr Code kKindsOfB[] = {{"10", Forward | Backward}, {"11", Forward | Backward | HasPattern}, {"010", Backward}, {"011", Backward | HasPattern},
    {"0010", Forward}, {"0011", Forward | HasPattern}, {"00011", Intra}, {"00010", NewScale | Forward | Backward | HasPattern},
    {"000011", NewScale | Forward | HasPattern}, {"000010", NewScale | Backward | HasPattern}, {"000001", NewScale | Intra}};
constexpr Code kPatterns[] = { // which of the six blocks have coefficients
    {"111", 60}, {"1101", 4}, {"1100", 8}, {"1011", 16}, {"1010", 32}, {"10011", 12}, {"10010", 48}, {"10001", 20}, {"10000", 40}, {"01111", 28},
    {"01110", 44}, {"01101", 52}, {"01100", 56}, {"01011", 1}, {"01010", 61}, {"01001", 2}, {"01000", 62}, {"001111", 24}, {"001110", 36}, {"001101", 3},
    {"001100", 63}, {"0010111", 5}, {"0010110", 9}, {"0010101", 17}, {"0010100", 33}, {"0010011", 6}, {"0010010", 10}, {"0010001", 18}, {"0010000", 34},
    {"00011111", 7}, {"00011110", 11}, {"00011101", 19}, {"00011100", 35}, {"00011011", 13}, {"00011010", 49}, {"00011001", 21}, {"00011000", 41},
    {"00010111", 14}, {"00010110", 50}, {"00010101", 22}, {"00010100", 42}, {"00010011", 15}, {"00010010", 51}, {"00010001", 23}, {"00010000", 43},
    {"00001111", 25}, {"00001110", 37}, {"00001101", 26}, {"00001100", 38}, {"00001011", 29}, {"00001010", 45}, {"00001001", 53}, {"00001000", 57},
    {"00000111", 30}, {"00000110", 46}, {"00000101", 54}, {"00000100", 58}, {"000000111", 31}, {"000000110", 47}, {"000000101", 55}, {"000000100", 59},
    {"000000011", 27}, {"000000010", 39}};
constexpr Code kMotions[] = { // without the sign, which follows
    {"1", 0}, {"01", 1}, {"001", 2}, {"0001", 3}, {"000011", 4}, {"0000101", 5}, {"0000100", 6}, {"0000011", 7}, {"000001011", 8}, {"000001010", 9},
    {"000001001", 10}, {"0000010001", 11}, {"0000010000", 12}, {"0000001111", 13}, {"0000001110", 14}, {"0000001101", 15}, {"0000001100", 16}};
constexpr Code kSizesOfBrightness[] = {{"100", 0}, {"00", 1}, {"01", 2}, {"101", 3}, {"110", 4}, {"1110", 5}, {"11110", 6}, {"111110", 7}, {"1111110", 8}};
constexpr Code kSizesOfColor[] = {{"00", 0}, {"01", 1}, {"10", 2}, {"110", 3}, {"1110", 4}, {"11110", 5}, {"111110", 6}, {"1111110", 7}, {"11111110", 8}};

// Coefficients: how many zeros come first, and the amount; the sign follows.
constexpr int pair(int zeros, int amount) { return zeros << 8 | amount; }
constexpr int kEndOfBlock = pair(64, 0), kEscape = pair(65, 0);
constexpr Code kCoefficients[] = {
    {"10", kEndOfBlock}, {"000001", kEscape}, {"11", pair(0, 1)}, {"011", pair(1, 1)}, {"0100", pair(0, 2)}, {"0101", pair(2, 1)}, {"00101", pair(0, 3)},
    {"00111", pair(3, 1)}, {"00110", pair(4, 1)}, {"000110", pair(1, 2)}, {"000111", pair(5, 1)}, {"000101", pair(6, 1)}, {"000100", pair(7, 1)},
    {"0000110", pair(0, 4)}, {"0000100", pair(2, 2)}, {"0000111", pair(8, 1)}, {"0000101", pair(9, 1)}, {"00100110", pair(0, 5)}, {"00100001", pair(0, 6)},
    {"00100101", pair(1, 3)}, {"00100100", pair(3, 2)}, {"00100111", pair(10, 1)}, {"00100011", pair(11, 1)}, {"00100010", pair(12, 1)},
    {"00100000", pair(13, 1)}, {"0000001010", pair(0, 7)}, {"0000001100", pair(1, 4)}, {"0000001011", pair(2, 3)}, {"0000001111", pair(4, 2)},
    {"0000001001", pair(5, 2)}, {"0000001110", pair(14, 1)}, {"0000001101", pair(15, 1)}, {"0000001000", pair(16, 1)}, {"000000011101", pair(0, 8)},
    {"000000011000", pair(0, 9)}, {"000000010011", pair(0, 10)}, {"000000010000", pair(0, 11)}, {"000000011011", pair(1, 5)}, {"000000010100", pair(2, 4)},
    {"000000011100", pair(3, 3)}, {"000000010010", pair(4, 3)}, {"000000011110", pair(6, 2)}, {"000000010101", pair(7, 2)}, {"000000010001", pair(8, 2)},
    {"000000011111", pair(17, 1)}, {"000000011010", pair(18, 1)}, {"000000011001", pair(19, 1)}, {"000000010111", pair(20, 1)}, {"000000010110", pair(21, 1)},
    {"0000000011010", pair(0, 12)}, {"0000000011001", pair(0, 13)}, {"0000000011000", pair(0, 14)}, {"0000000010111", pair(0, 15)},
    {"0000000010110", pair(1, 6)}, {"0000000010101", pair(1, 7)}, {"0000000010100", pair(2, 5)}, {"0000000010011", pair(3, 4)}, {"0000000010010", pair(5, 3)},
    {"0000000010001", pair(9, 2)}, {"0000000010000", pair(10, 2)}, {"0000000011111", pair(22, 1)}, {"0000000011110", pair(23, 1)},
    {"0000000011101", pair(24, 1)}, {"0000000011100", pair(25, 1)}, {"0000000011011", pair(26, 1)}, {"00000000011111", pair(0, 16)},
    {"00000000011110", pair(0, 17)}, {"00000000011101", pair(0, 18)}, {"00000000011100", pair(0, 19)}, {"00000000011011", pair(0, 20)},
    {"00000000011010", pair(0, 21)}, {"00000000011001", pair(0, 22)}, {"00000000011000", pair(0, 23)}, {"00000000010111", pair(0, 24)},
    {"00000000010110", pair(0, 25)}, {"00000000010101", pair(0, 26)}, {"00000000010100", pair(0, 27)}, {"00000000010011", pair(0, 28)},
    {"00000000010010", pair(0, 29)}, {"00000000010001", pair(0, 30)}, {"00000000010000", pair(0, 31)}, {"000000000011000", pair(0, 32)},
    {"000000000010111", pair(0, 33)}, {"000000000010110", pair(0, 34)}, {"000000000010101", pair(0, 35)}, {"000000000010100", pair(0, 36)},
    {"000000000010011", pair(0, 37)}, {"000000000010010", pair(0, 38)}, {"000000000010001", pair(0, 39)}, {"000000000010000", pair(0, 40)},
    {"000000000011111", pair(1, 8)}, {"000000000011110", pair(1, 9)}, {"000000000011101", pair(1, 10)}, {"000000000011100", pair(1, 11)},
    {"000000000011011", pair(1, 12)}, {"000000000011010", pair(1, 13)}, {"000000000011001", pair(1, 14)}, {"0000000000010011", pair(1, 15)},
    {"0000000000010010", pair(1, 16)}, {"0000000000010001", pair(1, 17)}, {"0000000000010000", pair(1, 18)}, {"0000000000010100", pair(6, 3)},
    {"0000000000011010", pair(11, 2)}, {"0000000000011001", pair(12, 2)}, {"0000000000011000", pair(13, 2)}, {"0000000000010111", pair(14, 2)},
    {"0000000000010110", pair(15, 2)}, {"0000000000010101", pair(16, 2)}, {"0000000000011111", pair(27, 1)}, {"0000000000011110", pair(28, 1)},
    {"0000000000011101", pair(29, 1)}, {"0000000000011100", pair(30, 1)}, {"0000000000011011", pair(31, 1)}};

const CodeTable<11> kDistance(kDistances);
const CodeTable<6> kKindOfI(kKindsOfI), kKindOfP(kKindsOfP), kKindOfB(kKindsOfB);
const CodeTable<9> kPattern(kPatterns);
const CodeTable<10> kMotion(kMotions);
const CodeTable<8> kSizeOfBrightness(kSizesOfBrightness), kSizeOfColor(kSizesOfColor);
const CodeTable<16> kCoefficient(kCoefficients);

constexpr std::uint8_t kZigzag[64] = {
    0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};
constexpr std::uint8_t kUsualIntraWeights[64] = {
    8, 16, 19, 22, 26, 27, 29, 34, 16, 16, 22, 24, 27, 29, 34, 37, 19, 22, 26, 27, 29, 34, 34, 38, 22, 22, 26, 27, 29, 34, 37, 40,
    22, 26, 27, 29, 32, 35, 40, 48, 26, 27, 29, 32, 35, 40, 48, 58, 26, 27, 29, 34, 38, 46, 56, 69, 27, 29, 35, 38, 46, 56, 69, 83};
constexpr std::uint8_t kUsualWeight = 16;                  // of the blocks that are differences
constexpr double kRates[16] = {0, 24000. / 1001, 24, 25, 30000. / 1001, 30, 50, 60000. / 1001, 60};

// Highest bit first. Past the end come zeros; the caller asks overrun() once for each macroblock.
class Bits {
public:
    explicit Bits(Bytes data) : data_(data) {}
    std::uint32_t peek(unsigned count) {
        if (held_ < count) fill();
        return std::uint32_t(kept_ >> (64 - count));
    }
    void skip(unsigned count) {
        kept_ <<= count;
        held_ -= count;
    }
    std::uint32_t take(unsigned count) {                   // 1 to 32
        const std::uint32_t value = peek(count);
        skip(count);
        return value;
    }
    bool flag() { return take(1) != 0; }
    template <unsigned N> int code(const CodeTable<N>& table) {
        const Found f = table.found[peek(N)];
        if (!f.length) wrong_ = true;
        skip(f.length);
        return f.value;
    }
    bool overrun() const { return wrong_ || past_ * 8 > held_; }

private:
    void fill() {
        while (held_ <= 56) {
            std::uint64_t byte = 0;
            if (at_ < data_.size()) byte = data_[at_++];
            else ++past_;
            kept_ |= byte << (56 - held_);
            held_ += 8;
        }
    }
    Bytes data_;
    std::size_t at_ = 0, past_ = 0;
    std::uint64_t kept_ = 0;
    unsigned held_ = 0;
    bool wrong_ = false;
};

// ---- from coefficients to points ------------------------------------------------------------------------------------------------------
std::uint8_t limited(int v) { return std::uint8_t(std::clamp(v, 0, 255)); }

// The inverse cosine transform by Loeffler, Ligtenberg and Moschytz: 11 multiplications for eight numbers, in fixed point.
constexpr int kFine = 13;
constexpr int fixed(double v) { return int(v * (1 << kFine) + (v < 0 ? -0.5 : 0.5)); }
template <int Shift> void transform(const std::int32_t* in, int step, std::int32_t* out, int out_step) {
    const std::int32_t round = 1 << (Shift - 1);
    const std::int32_t z = (in[2 * step] + in[6 * step]) * fixed(0.541196100);
    const std::int32_t even2 = z - in[6 * step] * fixed(1.847759065), even3 = z + in[2 * step] * fixed(0.765366865);
    const std::int32_t even0 = (in[0] + in[4 * step]) * (1 << kFine), even1 = (in[0] - in[4 * step]) * (1 << kFine);
    const std::int32_t a0 = even0 + even3 + round, a3 = even0 - even3 + round, a1 = even1 + even2 + round, a2 = even1 - even2 + round;
    std::int32_t o0 = in[7 * step], o1 = in[5 * step], o2 = in[3 * step], o3 = in[step];
    const std::int32_t z5 = (o0 + o2 + o1 + o3) * fixed(1.175875602);
    const std::int32_t z1 = (o0 + o3) * -fixed(0.899976223), z2 = (o1 + o2) * -fixed(2.562915447);
    const std::int32_t z3 = z5 - (o0 + o2) * fixed(1.961570560), z4 = z5 - (o1 + o3) * fixed(0.390180644);
    o0 = o0 * fixed(0.298631336) + z1 + z3;
    o1 = o1 * fixed(2.053119869) + z2 + z4;
    o2 = o2 * fixed(3.072711026) + z2 + z3;
    o3 = o3 * fixed(1.501321110) + z1 + z4;
    out[0] = (a0 + o3) >> Shift, out[7 * out_step] = (a0 - o3) >> Shift;
    out[out_step] = (a1 + o2) >> Shift, out[6 * out_step] = (a1 - o2) >> Shift;
    out[2 * out_step] = (a2 + o1) >> Shift, out[5 * out_step] = (a2 - o1) >> Shift;
    out[3 * out_step] = (a3 + o0) >> Shift, out[4 * out_step] = (a3 - o0) >> Shift;
}
void inverse_transform(std::int32_t* block) {
    constexpr int kKept = 2;                               // bits behind the point between the two passes
    std::int32_t half[64];
    for (int row = 0; row < 8; ++row) {
        const std::int32_t* const in = block + row * 8;
        if (!(in[1] | in[2] | in[3] | in[4] | in[5] | in[6] | in[7])) std::fill_n(half + row * 8, 8, in[0] * (1 << kKept));
        else transform<kFine - kKept>(in, 1, half + row * 8, 1);
    }
    for (int column = 0; column < 8; ++column) transform<kFine + kKept + 3>(half + column, 8, block + column, 8);
}
} // namespace

// ---- the stream -------------------------------------------------------------------------------------------------------------------------
struct MpegVideo::Decoder {
    enum StartCode : std::uint8_t { PictureStart = 0x00, FirstSlice = 0x01, LastSlice = 0xaf, UserData = 0xb2, SequenceStart = 0xb3, ExtensionStart = 0xb5, SequenceEnd = 0xb7, GroupStart = 0xb8 };
    enum PictureType : std::uint32_t { I = 1, P = 2, B = 3 };
    struct Motion {
        unsigned bits = 0;                                 // that follow a code
        int last[2] = {};                                  // the vector before, in half points
    };
    using Picture = std::unique_ptr<VideoPicture>;

    std::vector<std::uint8_t> stream;                      // that is not decoded yet
    std::size_t at = 0;
    bool finished = false;
    std::string error;

    std::uint32_t width = 0, height = 0, columns = 0, rows = 0; // the last two in macroblocks
    double rate = 0;
    std::uint8_t intra_weights[64], weights[64];

    // `older` and `newer` are the two pictures that others are made from; B pictures lie between them and nobody refers to them.
    Picture older, newer, between;
    bool newer_is_due = false;

    std::uint32_t type = 0;
    VideoPicture* now = nullptr;
    Motion forward, backward;
    int scale = 1;
    int mean[3] = {};                                      // of the block before, for each plane
    int block_number = 0, last_kind = 0;
    alignas(16) std::int32_t block[64] = {};

    // ---- parts of the stream
    std::size_t start_code(std::size_t from) const {       // where 00 00 01 xx is; the size of the stream when there is none
        for (std::size_t i = from; i + 4 <= stream.size(); ++i) {
            const void* const one = std::memchr(stream.data() + i + 2, 1, stream.size() - i - 3);
            if (!one) break;
            i = std::size_t(static_cast<const std::uint8_t*>(one) - stream.data()) - 2;
            if (!stream[i] && !stream[i + 1]) return i;
        }
        return stream.size();
    }
    Bytes part(std::size_t from, std::size_t to) const { return Bytes(stream).subspan(from, to - from); }

    Result<const VideoPicture*> next();
    bool read_sequence(Bytes);
    bool read_picture(std::size_t from, std::size_t to);
    bool read_slice(Bytes, std::uint32_t row);
    bool read_block(Bits&, int which, bool intra);
    static void read_motion(Bits&, Motion&);
    void add_block(int which, bool intra, bool only_mean);
    void predict(int kind);
    static void copy_area(const VideoPicture::Plane& from, VideoPicture::Plane& to, int x, int y, int right, int down, int size, bool mixes);
    bool skip_blocks(int count);
    Picture new_picture() const;
};

MpegVideo::MpegVideo() : decoder_(std::make_unique<Decoder>()) {}
MpegVideo::~MpegVideo() = default;
MpegVideo::MpegVideo(MpegVideo&&) noexcept = default;
MpegVideo& MpegVideo::operator=(MpegVideo&&) noexcept = default;
double MpegVideo::rate() const { return decoder_->rate; }
void MpegVideo::finish() { decoder_->finished = true; }
void MpegVideo::feed(Bytes data) {
    Decoder& d = *decoder_;
    if (d.at > d.stream.size() / 2) {                      // not each time, so that nothing is moved often
        d.stream.erase(d.stream.begin(), d.stream.begin() + std::ptrdiff_t(d.at));
        d.at = 0;
    }
    d.stream.insert(d.stream.end(), data.begin(), data.end());
}
Result<const VideoPicture*> MpegVideo::next() { return decoder_->next(); }

Result<const VideoPicture*> MpegVideo::Decoder::next() {
    if (!error.empty()) return std::unexpected(error);
    const auto wrong = [&](std::string_view what) {
        error = what;
        return std::unexpected(error);
    };
    for (;;) {
        const std::size_t from = start_code(at);
        if (from + 4 > stream.size()) break;
        std::size_t to = start_code(from + 4);
        const std::uint8_t code = stream[from + 3];
        if (code == PictureStart) // with all its slices, up to the first other thing
            while (to + 4 <= stream.size() && ((stream[to + 3] >= FirstSlice && stream[to + 3] <= LastSlice) || stream[to + 3] == UserData || stream[to + 3] == ExtensionStart))
                to = start_code(to + 4);
        if (to + 4 > stream.size()) {
            if (!finished) break;                          // it may go on
            to = stream.size();
        }
        at = to;
        if (code == SequenceStart) {
            if (!read_sequence(part(from + 4, to))) return wrong("a wrong header of the video");
            continue;
        }
        if (code != PictureStart) continue;
        if (!columns) return wrong("a picture before the header of the video");
        if (!read_picture(from + 4, to)) return wrong("a damaged picture, or one of a kind that films do not use");
        if (type == B) return between.get();
        // A picture that others are made from comes before those that are shown earlier: it is shown when the next one of its kind arrives.
        const bool shows = newer_is_due;
        newer_is_due = true;
        if (shows) return older.get();
    }
    if (finished && newer_is_due) {
        newer_is_due = false;
        return newer.get();
    }
    return nullptr;
}
MpegVideo::Decoder::Picture MpegVideo::Decoder::new_picture() const {
    auto made = std::make_unique<VideoPicture>();
    made->width = width;
    made->height = height;
    for (std::uint32_t i = 0; i < 3; ++i) {
        VideoPicture::Plane& p = made->planes[i];
        const std::uint32_t size = i ? 8 : 16;
        p.width = columns * size;
        p.height = rows * size;
        p.points.assign(std::size_t{p.width} * p.height, i ? 128 : 16);
    }
    return made;
}
bool MpegVideo::Decoder::read_sequence(Bytes data) {
    constexpr std::uint32_t kLargest = 4096;
    Bits bits(data);
    const std::uint32_t w = bits.take(12), h = bits.take(12);
    bits.take(4);                                          // shape of a point
    const double pictures = kRates[bits.take(4)];
    bits.take(30);                                         // data rate, size of the buffer, a flag
    std::copy_n(kUsualIntraWeights, 64, intra_weights);
    std::fill_n(weights, 64, kUsualWeight);
    for (std::uint8_t* const table : {intra_weights, weights})
        if (bits.flag()) for (const std::uint8_t place : kZigzag) table[place] = std::uint8_t(bits.take(8));
    if (bits.overrun() || !w || !h || w > kLargest || h > kLargest || pictures == 0) return false;
    if (w == width && h == height && columns) return true;
    width = w, height = h, rate = pictures;
    columns = (w + 15) / 16, rows = (h + 15) / 16;
    older = new_picture(), newer = new_picture(), between = new_picture();
    newer_is_due = false;
    return true;
}
bool MpegVideo::Decoder::read_picture(std::size_t from, std::size_t to) {
    std::size_t end = std::min(start_code(from), to);
    Bits bits(part(from, end));
    bits.take(10);                                         // its number in the group
    type = bits.take(3);
    bits.take(16);                                         // fill of the buffer
    if (type < I || type > B) return false;
    for (Motion* const m : {&forward, &backward}) {
        if (type == I || (m == &backward && type != B)) continue;
        if (bits.flag()) return false;                     // in whole points
        const unsigned range = bits.take(3);
        if (!range) return false;
        m->bits = range - 1;
    }
    if (bits.overrun()) return false;
    if (type == B) now = between.get();
    else {
        std::swap(older, newer);
        now = newer.get();
    }
    block_number = -1;
    while (end + 4 <= to) {
        const std::uint8_t code = stream[end + 3];
        const std::size_t begin = end + 4;
        end = std::min(start_code(begin), to);
        if (code >= FirstSlice && code <= LastSlice && !read_slice(part(begin, end), code - 1u)) return false;
    }
    return true;
}

// ---- macroblocks ------------------------------------------------------------------------------------------------------------------------
void MpegVideo::Decoder::read_motion(Bits& bits, Motion& m) {
    const int range = 16 << m.bits;
    for (int& v : m.last) {
        int change = bits.code(kMotion);
        if (change) {
            const bool negative = bits.flag();
            if (m.bits) change = ((change - 1) << m.bits) + int(bits.take(m.bits)) + 1;
            if (negative) change = -change;
        }
        v += change;
        if (v >= range) v -= 2 * range;
        else if (v < -range) v += 2 * range;
    }
}
// Macroblocks without data: in a P picture as before, in a B picture with the vectors of the one before.
bool MpegVideo::Decoder::skip_blocks(int count) {
    if (!count) return true;
    if (type == I || block_number + count >= int(columns * rows)) return false;
    if (type == P) {
        forward.last[0] = forward.last[1] = 0;
        last_kind = Forward;
    } else if (last_kind & Intra) return false;
    for (; count; --count) {
        ++block_number;
        predict(last_kind);
    }
    return true;
}
bool MpegVideo::Decoder::read_slice(Bytes data, std::uint32_t row) {
    if (row >= rows) return false;
    Bits bits(data);
    const auto forget_means = [&] { mean[0] = mean[1] = mean[2] = 128; };
    const auto forget_motion = [&] {
        for (Motion* const m : {&forward, &backward}) m->last[0] = m->last[1] = 0;
    };
    forget_means();
    forget_motion();
    scale = int(bits.take(5));
    while (bits.flag()) bits.take(8);                      // extra bytes
    block_number = int(row * columns) - 1;
    const int last = int(columns * rows) - 1;
    for (bool first = true; first || bits.peek(23); first = false) { // 23 zeros: only the next start code follows
        int distance = 0, code = 0;
        while ((code = bits.code(kDistance)) >= kStuffing) {
            if (code == kFartherOn) distance += 33;
            if (bits.overrun()) return false;
        }
        distance += code;
        if (distance < 1) return false;                    // no such code
        if (first) block_number += distance - 1;
        else if (distance > 1) {
            forget_means();
            if (!skip_blocks(distance - 1)) return false;
        }
        if (++block_number > last) return false;

        const int kind = type == I ? bits.code(kKindOfI) : type == P ? bits.code(kKindOfP) : bits.code(kKindOfB);
        if (kind & NewScale) scale = int(bits.take(5));
        if (kind & Intra) forget_motion();
        else {
            forget_means();
            if (kind & Forward) read_motion(bits, forward);
            else if (type == P) forget_motion();
            if (kind & Backward) read_motion(bits, backward);
            predict(type == P ? int(Forward) : kind);
        }
        last_kind = type == P && !(kind & Intra) ? int(Forward) : kind;
        const int pattern = kind & Intra ? 63 : kind & HasPattern ? bits.code(kPattern) : 0;
        for (int which = 0; which < 6; ++which)
            if (pattern & 32 >> which && !read_block(bits, which, kind & Intra)) return false;
        if (bits.overrun()) return false;
    }
    return true;
}
bool MpegVideo::Decoder::read_block(Bits& bits, int which, bool intra) {
    const int plane = which < 4 ? 0 : which - 3;
    const std::uint8_t* const table = intra ? intra_weights : weights;
    int at_coefficient = 0;
    bool only_mean = true;
    if (intra) {
        const unsigned size = unsigned(plane ? bits.code(kSizeOfColor) : bits.code(kSizeOfBrightness));
        if (size) {
            const int change = int(bits.take(size));
            mean[plane] += change >> (size - 1) ? change : change - (1 << size) + 1;
        }
        block[0] = mean[plane] * 8;
        at_coefficient = 1;
    } else if (bits.peek(1)) {                             // as the first coefficient, one bit less
        bits.take(1);
        const int amount = 3 * scale * table[0] / 16;
        const int odd = amount && !(amount & 1) ? amount - 1 : amount;
        block[0] = bits.flag() ? -odd : odd;
        at_coefficient = 1;
    }
    for (;;) {
        const int found = bits.code(kCoefficient);
        if (found == kEndOfBlock) break;
        int zeros = found >> 8, amount = found & 0xff;
        bool negative;
        if (found == kEscape) {
            zeros = int(bits.take(6));
            amount = int(bits.take(8));
            if (amount > 127) amount -= 256;                  // a signed byte
            if (amount == 0) amount = int(bits.take(8));
            else if (amount == -128) amount = int(bits.take(8)) - 256;
            negative = amount < 0;
            amount = std::abs(amount);
        } else negative = bits.flag();
        at_coefficient += zeros;
        if (at_coefficient > 63 || !amount) return false;
        const std::uint8_t place = kZigzag[at_coefficient++];
        amount = (2 * amount + (intra ? 0 : 1)) * scale * table[place] / 16;
        if (amount && !(amount & 1)) --amount;             // always odd, so that errors of the transform do not add up
        block[place] = negative ? -std::min(amount, 2048) : std::min(amount, 2047);
        if (place) only_mean = false;
    }
    add_block(which, intra, only_mean);
    return true;
}
void MpegVideo::Decoder::add_block(int which, bool intra, bool only_mean) {
    VideoPicture::Plane& plane = now->planes[std::size_t(which < 4 ? 0 : which - 3)];
    const std::uint32_t column = std::uint32_t(block_number) % columns, row = std::uint32_t(block_number) / columns;
    const std::uint32_t x = which < 4 ? column * 16 + (which & 1) * 8u : column * 8, y = which < 4 ? row * 16 + (which >> 1) * 8u : row * 8;
    std::uint8_t* to = &plane.points[std::size_t{y} * plane.width + x];
    if (only_mean) {
        const int level = (block[0] + 4) >> 3;
        block[0] = 0;
        for (int i = 0; i < 8; ++i, to += plane.width) {
            if (intra) std::fill_n(to, 8, limited(level));
            else for (int j = 0; j < 8; ++j) to[j] = limited(to[j] + level);
        }
        return;
    }
    inverse_transform(block);
    const std::int32_t* from = block;
    for (int i = 0; i < 8; ++i, to += plane.width, from += 8) {
        if (intra) for (int j = 0; j < 8; ++j) to[j] = limited(from[j]);
        else for (int j = 0; j < 8; ++j) to[j] = limited(to[j] + from[j]);
    }
    std::fill_n(block, 64, 0);
}

// ---- moved parts of other pictures --------------------------------------------------------------------------------------------------------
void MpegVideo::Decoder::copy_area(const VideoPicture::Plane& from, VideoPicture::Plane& to, int x, int y, int right, int down, int size, bool mixes) {
    const int row = int(from.width);
    // A picture of one block, which only a damaged file has, leaves no room for half points.
    const bool between_columns = right & 1 && row > size, between_rows = down & 1 && int(from.height) > size;
    const int left = std::clamp(x + (right >> 1), 0, row - size - between_columns), top = std::clamp(y + (down >> 1), 0, int(from.height) - size - between_rows);
    const std::uint8_t* in = &from.points[std::size_t(top) * std::size_t(row) + std::size_t(left)];
    std::uint8_t* out = &to.points[std::size_t(y) * std::size_t(row) + std::size_t(x)];
    const auto each = [&](auto&& value) {
        for (int i = 0; i < size; ++i, in += row, out += row) {
            if (mixes) for (int j = 0; j < size; ++j) out[j] = std::uint8_t((out[j] + value(in + j) + 1) >> 1);
            else for (int j = 0; j < size; ++j) out[j] = std::uint8_t(value(in + j));
        }
    };
    if (between_columns && between_rows) each([row](const std::uint8_t* p) { return (p[0] + p[1] + p[row] + p[row + 1] + 2) >> 2; });
    else if (between_columns) each([](const std::uint8_t* p) { return (p[0] + p[1] + 1) >> 1; });
    else if (between_rows) each([row](const std::uint8_t* p) { return (p[0] + p[row] + 1) >> 1; });
    else each([](const std::uint8_t* p) { return int(p[0]); });
}
void MpegVideo::Decoder::predict(int kind) {
    const int x = block_number % int(columns), y = block_number / int(columns);
    bool mixes = false;
    for (const int way : {int(Forward), int(Backward)}) {
        if (!(kind & way)) continue;
        const Motion& m = way == Forward ? forward : backward;
        // A P picture is made from the one before it, a B picture from the one before and the one behind it.
        const VideoPicture& from = type == P || way == Forward ? *older : *newer;
        for (std::size_t i = 0; i < 3; ++i) {
            const int size = i ? 8 : 16, part_of = i ? 2 : 1;
            copy_area(from.planes[i], now->planes[i], x * size, y * size, m.last[0] / part_of, m.last[1] / part_of, size, mixes);
        }
        mixes = true;
    }
}

// ---- colours ----------------------------------------------------------------------------------------------------------------------------
namespace {
struct ColorTables {
    static constexpr int kParts = 64;
    std::array<std::int16_t, 256> light, red, green_of_red, green_of_blue, blue;
    constexpr ColorTables() {
        const auto fill = [](std::array<std::int16_t, 256>& to, double factor, int middle) {
            for (int i = 0; i < 256; ++i) {
                const double v = factor * (i - middle) * kParts;
                to[std::size_t(i)] = std::int16_t(v < 0 ? v - 0.5 : v + 0.5);
            }
        };
        fill(light, 1.164, 16);
        fill(red, 1.596, 128);
        fill(green_of_red, -0.813, 128);
        fill(green_of_blue, -0.391, 128);
        fill(blue, 2.017, 128);
    }
};
constexpr ColorTables kColors;
} // namespace
void paint(const VideoPicture& p, std::uint8_t* to, std::size_t row) {
    const auto color = [](int sum) { return limited(sum >> std::countr_zero(unsigned(ColorTables::kParts))); };
    for (std::uint32_t y = 0; y < p.height; ++y, to += row) {
        const std::uint8_t* const light = &p.planes[0].points[std::size_t{y} * p.planes[0].width];
        const std::uint8_t* const blue = &p.planes[1].points[std::size_t{y / 2} * p.planes[1].width];
        const std::uint8_t* const red = &p.planes[2].points[std::size_t{y / 2} * p.planes[2].width];
        for (std::uint32_t x = 0; x < p.width; ++x) {
            const int l = kColors.light[light[x]], b = blue[x / 2], r = red[x / 2];
            std::uint8_t* const point = to + x * std::size_t{4};
            point[0] = color(l + kColors.blue[std::size_t(b)]);
            point[1] = color(l + kColors.green_of_blue[std::size_t(b)] + kColors.green_of_red[std::size_t(r)]);
            point[2] = color(l + kColors.red[std::size_t(r)]);
            point[3] = 255;
        }
    }
}
} // namespace xmn::formats
