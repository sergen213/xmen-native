#include "formats/lzo.h"

#include <algorithm>

namespace xmn::formats {
namespace {
struct Unpacked { std::size_t used, made; };
Result<Unpacked> unpack(Bytes input, std::span<std::uint8_t> output) {
    std::size_t in = 0, out = 0;
    // Literals that followed the last match: 0 to 3, or 4 after a long run. It selects the meaning of the codes below 16.
    std::size_t state = 0;
    const auto have = [&](std::size_t count) { return count <= input.size() - in; };
    const auto literals = [&](std::size_t count) {
        if (!have(count) || count > output.size() - out) return false;
        std::copy_n(input.begin() + in, count, output.begin() + out);
        in += count;
        out += count;
        return true;
    };
    // A length of zero in the code byte continues in the next bytes, 255 for each zero byte.
    const auto length = [&](std::size_t base) -> std::size_t {
        std::size_t total = base;
        while (have(1) && input[in] == 0) {
            total += 255;
            ++in;
        }
        return have(1) ? total + input[in++] : 0;
    };

    if (input.empty()) return fail("LZO: no input");
    if (input[0] > 17) {
        const std::size_t count = input[in++] - 17u;
        if (!literals(count)) return fail("LZO: first literals leave the buffer");
        state = std::min<std::size_t>(count, 4);
    }
    for (;;) {
        if (!have(1)) return fail("LZO: input ends without the end mark");
        const std::size_t code = input[in++];
        std::size_t count = 0, distance = 0, trailing = 0;
        if (code < 16 && state == 0) {
            count = code ? code + 3 : length(15);
            if (code == 0) {
                if (count == 0) return fail("LZO: input ends in a length");
                count += 3;
            }
            if (!literals(count)) return fail("LZO: literals leave the buffer at input byte {}", in);
            state = 4;
            continue;
        }
        if (code < 16 || code >= 64) {
            if (!have(1)) return fail("LZO: input ends in a match");
            const std::size_t next = input[in++];
            trailing = code & 3;
            if (code >= 64) {
                distance = (code >> 2 & 7) + (next << 3) + 1;
                count = (code >> 5) + 1;
            } else {
                distance = (code >> 2) + (next << 2) + (state == 4 ? 2049 : 1);
                count = state == 4 ? 3 : 2;
            }
        } else {
            const std::size_t mask = code >= 32 ? 31 : 7;
            count = code & mask;
            if (count == 0 && (count = length(mask)) == 0) return fail("LZO: input ends in a length");
            count += 2;
            if (!have(2)) return fail("LZO: input ends in a match");
            const std::size_t word = input[in] | input[in + 1] << 8;
            in += 2;
            trailing = word & 3;
            if (code >= 32) {
                distance = (word >> 2) + 1;
            } else {
                distance = ((code & 8) << 11) + (word >> 2);
                if (distance == 0) {
                    return Unpacked{in, out};
                }
                distance += 16384;
            }
        }
        if (distance > out) return fail("LZO: match before the start at input byte {}", in);
        if (count > output.size() - out) return fail("LZO: match leaves the buffer at input byte {}", in);
        for (; count; --count, ++out) output[out] = output[out - distance]; // source and target may overlap
        if (!literals(trailing)) return fail("LZO: literals leave the buffer at input byte {}", in);
        state = trailing;
    }
}

} // namespace

Result<std::size_t> lzo_decompress(Bytes input, std::span<std::uint8_t> output) {
    const auto done = unpack(input, output);
    if (!done) return std::unexpected(done.error());
    if (done->made != output.size()) return fail("LZO: {} bytes instead of {}", done->made, output.size());
    return done->used;
}

Result<std::size_t> lzo_unpack(Bytes input, std::span<std::uint8_t> room) {
    const auto done = unpack(input, room);
    if (!done) return std::unexpected(done.error());
    return done->made;
}

Result<std::vector<std::uint8_t>> lzo_decompress(Bytes input, std::size_t output_size) {
    // One input byte gives at most 255 bytes, plus the start of one match. The largest resource of the game has 5 MB.
    if (output_size > 64 << 20 || output_size > input.size() * 255 + 64) return fail("LZO: {} bytes cannot come from {}", output_size, input.size());
    std::vector<std::uint8_t> output(output_size);
    if (auto used = lzo_decompress(input, std::span(output)); !used) return std::unexpected(std::move(used.error()));
    return output;
}
} // namespace xmn::formats
