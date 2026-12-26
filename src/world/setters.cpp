#include "world/setters.h"
#include "world/original.h"

namespace xmn::world {
void set_effect_matrix(addr effect, const Matrix* to) {
    constexpr uint8_t kMoved = 2;
    guest::ref<Matrix>(effect + 0x40) = *to;
    guest::ref<uint8_t>(effect + 0x91) |= kMoved;
}
} // namespace xmn::world
