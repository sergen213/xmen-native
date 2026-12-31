// A table of the start values that is computed: how much of the old value a camera keeps after some frames.
#include "image/writer.h"

namespace xmn::heroes {
void start_tables(image::Writer& w) {
    // 201 rows of 8: (row / 200) to the power of 1 to 8, rounded half up to six places, as the program's source wrote them.
    constexpr guest::addr kSmoothings = 0x7c8fe8;
    constexpr uint32_t kRows = 201, kFrames = 8;
    for (uint32_t row = 0; row < kRows; ++row) {
        unsigned __int128 power = 1, scale = 1;
        for (uint32_t frames = 0; frames < kFrames; ++frames) {
            power *= row, scale *= 200;
            const uint64_t millionths = uint64_t((power * 2000000 + scale) / (2 * scale));
            const float kept = float(double(millionths) / 1e6);
            w.put(kSmoothings + 4 * (row * kFrames + frames), &kept, 4);
        }
    }
}
} // namespace xmn::heroes
