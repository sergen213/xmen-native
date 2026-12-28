// Films: their shape, the introduction, the texts and the voices; docs/engine.md, "Movies".
#include "films/films.h"
#include "game/internal.h"

namespace xmn::game {
void films_update() {
    films::Options& o = films::options();
    o.skips_intro = options().skip_intro;
    o.follows_language = options().localized_films;
    o.subtitles = options().subtitles == Subtitles::Game ? films::Subtitles::AsInProfile : options().subtitles == Subtitles::On ? films::Subtitles::On : films::Subtitles::Off;
    o.centre_shift = cells().centre_shift;
    o.size = [](int32_t width, int32_t height) {
        const Size s = film_size(width, height);
        return std::pair{s.width, s.height};
    };
}
} // namespace xmn::game
