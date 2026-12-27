#include "zge/random.h"
#include "zge/original.h"

namespace xmn::zge {
namespace { uint32_t& state() { return guest::ref<uint32_t>(original::kRandomState); } }
void set_random_state(uint32_t s) { state() = s; }
uint32_t random_state() { return state(); }
uint32_t next_random() { return state() = random_after(state()); }
float random_part(uint32_t* state) {
    *state = random_after(*state);
    return float(int32_t(*state & 0x7fffffff)) * 0x1p-31f;
}
float random_part() { return random_part(&state()); }
} // namespace xmn::zge
