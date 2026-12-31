#include "films/bindings.h"
#include "films/films.h"

namespace xmn::films {
namespace {
using port::function;
constexpr port::Binding kGame[] = {
    function<&play_or_enter>(0x4d85e0, "films::play_or_enter"),
    function<&is_film_name>(0x4db260, "films::is_film_name"),
    function<&play_by_itself>(0x4d8cc0, "films::play_by_itself"),
    function<&set_film_over>(0x4d86c0, "films::set_film_over"),
};
// These take the place of the library CRI Sofdec, or use our player that does: there is nothing to compare them with.
constexpr port::Binding kPlayer[] = {
    port::bind_library<&start_movies>("xmen", 0x4b80f0, "films::start_movies"),
    port::bind_library<&end_movies>("xmen", 0x4b81f0, "films::end_movies"),
    port::bind_library<&update_movies>("xmen", 0x4b7aa0, "films::update_movies"),
    port::bind_library<&movie_runs>("xmen", 0x44ae60, "films::movie_runs"),
    port::bind_library<&begin_film>("xmen", 0x4d9020, "films::begin_film"),
    port::bind_library<&update_film>("xmen", 0x4d8d90, "films::update_film"),
    port::bind_library<&end_film>("xmen", 0x4d8f90, "films::end_film"),
    port::bind_library<&draw_film>("xmen", 0x4d86e0, "films::draw_film"),
};
}
std::vector<std::span<const port::Binding>> bindings() { return {kGame, kPlayer}; }
} // namespace xmn::films
