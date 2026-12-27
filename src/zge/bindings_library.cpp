#include "zge/bindings.h"
#include "zge/library_math.h"

namespace xmn::zge {
namespace {
using port::function_std;
Matrix* multiply(Matrix* to, const Matrix* a, const Matrix* b) { library::multiply(to, *a, *b); return to; }
Matrix* transpose(Matrix* to, const Matrix* m) { *to = library::transposed(*m); return to; }

// The game calls them through a table at 0x842f10 that the library fills for the processor.
constexpr port::Binding kLibrary[] = {
    function_std<&multiply>(0x6a47c6, "zge::library::multiply"),
    function_std<&transpose>(0x66a8b5, "zge::library::transpose"),
    function_std<&library::transform>(0x6a4706, "zge::library::transform"),
    function_std<&library::transform_point>(0x6a5eb6, "zge::library::transform_point"),
    function_std<&library::transform_direction>(0x6a807a, "zge::library::transform_direction"),
    function_std<&library::normalize>(0x6a4ee7, "zge::library::normalize"),
    function_std<&library::normalize_xyz>(0x6a7bc7, "zge::library::normalize_xyz"),
    function_std<&library::invert>(0x6a4a32, "zge::library::invert"),
    function_std<&library::look_at>(0x66bcf9, "zge::library::look_at"),
    function_std<&library::orthographic>(0x66be51, "zge::library::orthographic"),
};
}
std::vector<std::span<const port::Binding>> library_bindings() { return {kLibrary}; }
} // namespace xmn::zge
