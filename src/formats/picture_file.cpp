#include "formats/picture_file.h"

#include <algorithm>
#include <array>
#include <bit>
#include <fstream>
#include <iterator>
#include <zlib.h>

namespace xmn::formats {
namespace {
constexpr std::uint32_t max_side = 16384;

std::uint32_t big_endian(Bytes b) { return std::uint32_t{b[0]} << 24 | std::uint32_t{b[1]} << 16 | std::uint32_t{b[2]} << 8 | b[3]; }
} // namespace

// ---- reading ---------------------------------------------------------------------------------------------------------
Result<Image> read_png(Bytes file) {
    static constexpr std::array<std::uint8_t, 8> magic{0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
    if (file.size() < 33 || !std::equal(magic.begin(), magic.end(), file.begin())) return fail("not a PNG file");
    Reader in(file, 8);
    std::uint32_t width = 0, height = 0, bits = 0, kind = 0;
    std::vector<std::uint8_t> packed;
    std::array<std::array<std::uint8_t, 4>, 256> palette{};
    for (auto& c : palette) c[3] = 255;
    std::array<int, 3> key{-1, -1, -1};
    while (in.remaining() >= 12) {
        const std::uint32_t size = big_endian(in.take(4)), name = big_endian(in.take(4));
        const Bytes data = in.take(size);
        in.skip(4);
        if (!in.ok()) return fail("the PNG file ends early");
        if (name == 0x49484452) { // IHDR
            if (size != 13) return fail("damaged PNG header");
            width = big_endian(data), height = big_endian(data.subspan(4));
            bits = data[8], kind = data[9];
            if (!width || !height || width > max_side || height > max_side) return fail("PNG picture of {}x{}", width, height);
            if (data[12]) return fail("interlaced PNG pictures are not supported; save it without interlacing");
        } else if (name == 0x504c5445) { // PLTE
            for (std::size_t i = 0; i < std::min<std::size_t>(256, size / 3); ++i) std::copy_n(&data[3 * i], 3, palette[i].begin());
        } else if (name == 0x74524e53) { // tRNS
            if (kind == 3)
                for (std::size_t i = 0; i < std::min<std::size_t>(256, size); ++i) palette[i][3] = data[i];
            else
                for (std::size_t i = 0; i < std::min<std::size_t>(3, size / 2); ++i) key[i] = data[2 * i] << 8 | data[2 * i + 1];
        } else if (name == 0x49444154) { // IDAT
            packed.insert(packed.end(), data.begin(), data.end());
        } else if (name == 0x49454e44) {
            break;
        }
    }
    static constexpr std::uint32_t channels_of[] = {1, 0, 3, 1, 2, 0, 4};
    const std::uint32_t channels = kind < 7 ? channels_of[kind] : 0;
    if (!width || !channels || !std::has_single_bit(bits) || bits > 16 || (bits < 8 && kind != 0 && kind != 3) || (kind == 3 && bits > 8))
        return fail("PNG picture with {} bits of kind {}", bits, kind);
    const std::size_t row = (std::size_t{width} * channels * bits + 7) / 8, step = std::max(1u, channels * bits / 8);
    std::vector<std::uint8_t> raw((row + 1) * height);
    uLongf size = raw.size();
    if (uncompress(raw.data(), &size, packed.data(), packed.size()) != Z_OK || size != raw.size()) return fail("the pixels of the PNG file are damaged");
    Image image{width, height, std::vector<std::uint8_t>(std::size_t{width} * height * 4)};
    const std::uint8_t* before = nullptr;
    for (std::uint32_t y = 0; y < height; ++y) {
        std::uint8_t* line = &raw[(row + 1) * y];
        const int filter = *line++;
        if (filter > 4) return fail("the pixels of the PNG file are damaged");
        for (std::size_t x = 0; filter && x < row; ++x) {
            const int left = x >= step ? line[x - step] : 0, up = before ? before[x] : 0, corner = before && x >= step ? before[x - step] : 0;
            int add = 0;
            if (filter == 1) add = left;
            else if (filter == 2) add = up;
            else if (filter == 3) add = (left + up) / 2;
            else {
                const int p = left + up - corner, a = std::abs(p - left), b = std::abs(p - up), c = std::abs(p - corner);
                add = a <= b && a <= c ? left : b <= c ? up : corner;
            }
            line[x] = static_cast<std::uint8_t>(line[x] + add);
        }
        before = line;
        std::uint8_t* out = &image.rgba[std::size_t{y} * width * 4];
        const auto sample = [&](std::uint32_t x, std::uint32_t c) -> int { // as stored
            const std::size_t i = std::size_t{x} * channels + c;
            if (bits == 16) return line[2 * i] << 8 | line[2 * i + 1];
            if (bits == 8) return line[i];
            return line[i * bits / 8] >> (8 - bits - i * bits % 8) & ((1 << bits) - 1);
        };
        const int full = (1 << bits) - 1;
        const auto byte = [&](int v) { return static_cast<std::uint8_t>((v * 255 + full / 2) / full); };
        for (std::uint32_t x = 0; x < width; ++x, out += 4) {
            if (kind == 3) {
                std::ranges::copy(palette[static_cast<std::size_t>(sample(x, 0))], out);
                continue;
            }
            const bool grey = channels < 3;
            const std::array<int, 3> c{sample(x, 0), sample(x, grey ? 0 : 1), sample(x, grey ? 0 : 2)};
            for (std::size_t i = 0; i < 3; ++i) out[i] = byte(c[i]);
            const bool keyed = key[0] >= 0 && c[0] == key[0] && (grey || (c[1] == key[1] && c[2] == key[2]));
            out[3] = channels == 2 || channels == 4 ? byte(sample(x, channels - 1)) : keyed ? 0 : 255;
        }
    }
    return image;
}

Result<Image> read_targa(Bytes file) {
    Reader in(file);
    const auto comment = in.u8(), map = in.u8(), kind = in.u8();
    in.skip(9);
    const std::uint32_t width = in.u16(), height = in.u16();
    const auto bits = in.u8(), flags = in.u8();
    in.skip(comment);
    const bool grey = kind == 3 || kind == 11, runs = kind == 10 || kind == 11;
    if (!in.ok() || map || !(kind == 2 || grey || runs) || !width || !height || width > max_side || height > max_side || (grey ? bits != 8 : bits != 24 && bits != 32))
        return fail("only true-colour and grey TGA pictures of 8, 24 or 32 bits are supported");
    Image image{width, height, std::vector<std::uint8_t>(std::size_t{width} * height * 4)};
    const std::size_t step = bits / 8, count = std::size_t{width} * height;
    const auto store = [&](std::size_t i, Bytes p) {
        const std::size_t x = flags & 0x10 ? width - 1 - i % width : i % width, y = flags & 0x20 ? i / width : height - 1 - i / width;
        std::uint8_t* out = &image.rgba[(y * width + x) * 4];
        out[0] = p[grey ? 0 : 2], out[1] = p[grey ? 0 : 1], out[2] = p[0], out[3] = step == 4 ? p[3] : 255;
    };
    for (std::size_t i = 0; i < count;) {
        const std::uint8_t head = runs ? in.u8() : 0;
        const std::size_t length = runs ? (head & 127) + std::size_t{1} : count;
        const bool same = head & 128;
        const Bytes pixels = in.take(same ? step : length * step);
        if (!in.ok() || length > count - i) return fail("the TGA file ends early");
        for (std::size_t k = 0; k < length; ++k) store(i++, pixels.subspan(same ? 0 : k * step, step));
    }
    return image;
}

Result<Image> read_picture(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return fail("{} cannot be read", path.string());
    const std::vector<std::uint8_t> data{std::istreambuf_iterator<char>(in), {}};
    auto image = data.size() > 4 && data[0] == 0x89 ? read_png(data) : read_targa(data);
    if (!image) return fail("{}: {}", path.filename().string(), image.error());
    return image;
}

// ---- writing ---------------------------------------------------------------------------------------------------------
std::string save_png(const Image& image, const std::filesystem::path& path) {
    std::vector<std::uint8_t> raw;
    raw.reserve((std::size_t{image.width} * 4 + 1) * image.height);
    for (std::uint32_t y = 0; y < image.height; ++y) {
        raw.push_back(0);
        const auto* row = &image.rgba[std::size_t{y} * image.width * 4];
        raw.insert(raw.end(), row, row + std::size_t{image.width} * 4);
    }
    uLongf size = compressBound(raw.size());
    std::vector<std::uint8_t> packed(size);
    if (compress2(packed.data(), &size, raw.data(), raw.size(), 6) != Z_OK) return "the picture could not be compressed";
    packed.resize(size);
    std::ofstream out(path, std::ios::binary);
    const auto word = [](std::uint32_t v) { return std::array<char, 4>{char(v >> 24), char(v >> 16), char(v >> 8), char(v)}; };
    const auto chunk = [&](std::string_view name, Bytes data) {
        uLong sum = crc32(0, reinterpret_cast<const Bytef*>(name.data()), 4);
        if (!data.empty()) sum = crc32(sum, data.data(), static_cast<uInt>(data.size()));
        out.write(word(static_cast<std::uint32_t>(data.size())).data(), 4);
        out << name;
        out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
        out.write(word(static_cast<std::uint32_t>(sum)).data(), 4);
    };
    out << "\x89PNG\r\n\x1a\n";
    std::array<std::uint8_t, 13> header{};
    for (std::size_t i = 0; i < 4; ++i) {
        header[i] = static_cast<std::uint8_t>(word(image.width)[i]);
        header[4 + i] = static_cast<std::uint8_t>(word(image.height)[i]);
    }
    header[8] = 8, header[9] = 6;
    chunk("IHDR", header);
    chunk("IDAT", packed);
    chunk("IEND", {});
    out.flush();
    return out ? "" : std::format("{} cannot be written", path.string());
}
} // namespace xmn::formats
