#include "films/films.h"
#include "core/log.h"
#include "films/player.h"
#include "films/screen.h"
#include "win32/host.h"
#include "zge/shapes.h"
#include "zge/files.h"
#include <cmath>
#include <cstring>

namespace xmn::films {
using namespace original;
namespace {
// Is it a film of the game, on the disc, and of the size that the game expects (0: any)?
struct Film { port::Ptr<const char> name; uint32_t bytes; };
Options g_options;
struct Movie {                                     // the one that plays; the game never has two
    std::unique_ptr<Player> player;
    std::unique_ptr<Screen> screen;                // made with the first picture
    std::string text;                              // on the screen now
    bool runs = true;
};
std::unique_ptr<Movie> g_movie;
constexpr uint32_t kMovie = 1;                     // what FilmState::movie holds while there is one

// The order of the texts in the files. German and the sixth language of the game have none there; they get English.
enum class Channel : uint32_t { English, French, Spanish, Italian };
Channel channel_of_language() {
    switch (language()) {
    case 2: return Channel::French;
    case 3: return Channel::Spanish;
    case 5: return Channel::Italian;
    default: return Channel::English;
    }
}
// Track 0 is silent, 1 to 4 are the voices with music and effects, in the order of the texts. The introduction has four equal tracks, of which
// the original plays two at once.
std::vector<uint32_t> tracks() {
    const uint32_t voice = g_options.follows_language ? uint32_t(channel_of_language()) : 0;
    return {0, 1 + voice};
}
void show_text(const std::string& text) {
    struct Line { char text[256]; };
    const port::Temporary<Line> room;
    std::strncpy(room->text, text.c_str(), sizeof room->text - 1);
    port::virtual_call<void>(guest::ptr<void>(film().subtitle), PropertySlot::SetText, room->text);
}
bool shows_texts() {
    if (g_options.subtitles != Subtitles::AsInProfile) return g_options.subtitles == Subtitles::On;
    return profile_options()->movie_subtitles != 0;
}
// The original means decibels here, but its library takes tenths of them: the slider of the game changes films only a little.
float gain_of_volume() {
    const int32_t part = int32_t(film_volume() * 255.0f);
    const double tenths = part > 0 ? std::nearbyint(20 * std::log10(part / 255.0)) : -960;
    return float(std::pow(10, tenths / 200));
}
bool begin_movie(const char* path) {
    auto player = Player::open(win32::host_path(path, false), tracks(), uint32_t(channel_of_language()));
    if (!player) {
        log::error(log::Cat::Compat, "film: {}", player.error());
        return false;
    }
    g_movie = std::make_unique<Movie>();
    g_movie->player = std::move(*player);
    g_movie->player->set_volume(gain_of_volume());
    page_takes_input() = 0;
    film_takes_input() = 1;
    return true;
}
void end_playing() {
    if (g_movie) g_movie->runs = false;
    film_takes_input() = 0;
}
// Ends the film, if one plays, and leaves the state "movie". 0: somebody else has already asked for the next state.
uint32_t stop_film() {
    FilmState& f = film();
    if (f.movie) {
        f.material = 0;
        remove_frame_call(f.frame_call);
        end_playing();
        g_movie.reset();
        f.movie = 0;
        f.has_ended = 1;
    }
    if (f.is_over) {
        ends_front_end() = 1;
        return 0;
    }
    f.is_over = 1;
    change_mode(f.next_state);
    return 1;
}
addr text_address(const char* s) { return guest::to_guest(s); }
} // namespace
uint8_t is_film_name(const char* name) {
    constexpr uint32_t kFilms = 44;
    const Film* const films = guest::ptr<const Film>(kFilmNames);
    uint32_t i = 0;
    while (i < kFilms && std::strcmp(name, films[i].name.get()) != 0) ++i;
    if (i == kFilms) return 0;
    struct Path { char text[0x400]; };
    port::Temporary<Path> path;
    std::snprintf(path->text, sizeof path->text, "assets\\movie\\%s.sfd", name);
    port::Temporary<int32_t> there;
    zge::exists(path->text, &*there);
    if (!*there) return 0;
    if (!films[i].bytes) return 1;
    zge::File* const file = zge::open(path->text, 1);
    port::Temporary<uint32_t> bytes;
    zge::size(file, &*bytes);
    zge::close(file);
    return *bytes == films[i].bytes;
}

Options& options() { return g_options; }
bool is_playing() { return g_movie && g_movie->runs; }
uint32_t movie_runs(uint32_t movie) { return movie && is_playing(); }
uint32_t start_movies() { return 1; }
uint32_t end_movies() {
    g_movie.reset();
    return 1;
}
uint32_t update_movies() {
    if (!is_playing()) return 1;
    Movie& m = *g_movie;
    const auto picture = m.player->step();
    if (!picture) {
        log::error(log::Cat::Compat, "film: {}", picture.error());
        end_playing();
        return 0;
    }
    if (const formats::VideoPicture* const p = *picture) {
        if (!m.screen) m.screen = std::make_unique<Screen>(p->width, p->height);
        m.screen->show(*p);
    }
    std::string text(shows_texts() ? m.player->text() : std::string_view{});
    if (text != m.text) show_text(m.text = std::move(text));
    if (m.player->has_ended()) end_playing();
    return 1;
}

// ---- the state "movie" -----------------------------------------------------------------------------------------------------------------------
void play_or_enter(const char* name, uint32_t next_state, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    FilmState& f = film();
    constexpr uint32_t kMovieState = 4;
    const bool wanted = !f.switched_off && name && *name && !(g_options.skips_intro && std::string_view(name) == "intro");
    if (!wanted || !is_film_name(name)) return enter_state(next_state);
    f.name = text_address(name);
    f.next_state = next_state;
    f.unused_10[0] = a, f.unused_10[1] = b, f.unused_10[2] = c, f.unused_10[3] = d;
    enter_state(kMovieState);
    f.unused_20 = f.repeats = 0;
}
bool play_by_itself(const char* name) {
    constexpr int32_t kExtras = 2;
    constexpr uint32_t kFrontEndState = 1;
    set_first_screen(kExtras);
    play_or_enter(name, kFrontEndState, 0, 0, 0, 0);
    return true;
}
void set_film_over(uint32_t over) { film().is_over = over; }

uint32_t begin_film() {
    FilmState& f = film();
    if (f.switched_off) return 1;
    MenuScreen& screen = *menu_screen();
    f.runs = 1;
    f.is_over = f.has_ended = f.material = 0;

    screen.width = float(usual_width());
    screen.height = float(usual_height());
    begin_gui_pictures();
    f.gui = load_gui(&screen, f.gui_root, screen.pack, kPauseMenu);
    end_gui_pictures();
    f.subtitle = guest::to_guest(gui_property(guest::to_guest(menu_screen()), kSubtitleText));
    port::virtual_call<void>(guest::ptr<void>(f.subtitle), PropertySlot::SetText, kEmpty);
    if (is_wide()) {
        const float x = float(port::virtual_call<zge::x87>(gui_property(f.gui, kSubtitleX), PropertySlot::Number));
        port::virtual_call<void>(gui_property(f.gui, kSubtitleX), PropertySlot::SetNumber, x + g_options.centre_shift);
    }
    forget_scene();

    // A camera that stands still.
    constexpr uint32_t kCameraBytes = 0xa0, kPlace = 0x20;
    void* const room = zge::operator_new(kCameraBytes);
    f.camera = room ? construct_still_camera(room, game_camera()) : 0;
    std::memcpy(guest::ptr<void>(f.camera + kPlace), guest::ptr<const void>(kOrigin), 3 * sizeof(float));
    set_axes(f.camera, kAxes);
    use_camera(game_camera(), f.camera, 1);
    return 1;
}
uint32_t update_film(float) {
    FilmState& f = film();
    if (f.switched_off) return 1;
    if (f.movie) f.material = g_movie && g_movie->screen ? g_movie->screen->material() : 0;
    else {
        f.material = 0;
        const auto open = [&] {
            const char* const name = guest::ptr<const char>(f.name);
            if (!f.name || !*name) return false;
            std::snprintf(f.path, sizeof f.path, "assets\\Movie\\%s.sfd", name);
            const port::Temporary<uint32_t> bytes;
            return file_exists(f.path, &*bytes, 0) == 1 && *bytes && begin_movie(f.path);
        };
        if (!open()) {
            stop_film();
            return 0;
        }
        constexpr uint32_t kEveryPicture = 0x3f, kLine = 0x208;
        f.movie = kMovie;
        f.frame_call = add_frame_call(1, kDrawFilm, 0, kEveryPicture, kFile, kLine);
    }
    constexpr uint32_t kSkips = 0x4000, kAccepts = 0x80;
    const uint32_t buttons = buttons_held() | buttons_changed();
    const bool waits_for_player = std::string_view(guest::ptr<const char>(f.name)) == "attract"; // shown when nobody plays
    if (!is_playing() || buttons & kSkips || (buttons & kAccepts && waits_for_player)) stop_film();
    return 1;
}
uint32_t end_film() {
    FilmState& f = film();
    if (f.switched_off || stop_film()) return 1;
    f.runs = f.is_over = 0;
    if (f.gui) port::virtual_call<void>(guest::ptr<void>(f.gui), PropertySlot::Destroy, 1u);
    f.gui = 0;
    forget_gui_changes(menu_screen());
    end_movies();
    leave_camera(game_camera());
    f.camera = 0;
    MenuScreen& screen = *menu_screen();
    screen.width = float(usual_width());
    screen.height = float(usual_height());
    return 1;
}
// Black everywhere, the picture in the middle.
uint32_t draw_film() {
    const FilmState& f = film();
    if (f.switched_off || !f.runs) return 1;
    const float width = float(window_width()), height = float(window_height());
    struct Room { ScreenQuad quad; uint32_t unused[3]; ScreenPoint points[4]; zge::Matrix turn; };
    const port::Temporary<Room> room;
    const auto draw = [&](addr material, float left, float top, float right, float bottom, float across, uint8_t light) {
        for (uint32_t i = 0; i < 4; ++i) {
            const bool is_right = i == 1 || i == 2, is_low = i >= 2;
            room->points[i] = {is_right ? right : left, is_low ? bottom : top, 1, 0, is_right ? across : 0, is_low ? across : 0, {light, light, light, 255}, 0};
            room->quad.points[i] = {guest::to_guest(&room->points[i])};
        }
        room->quad.material = material;
        for (uint32_t i = 0; i < 4; ++i) reinterpret_cast<float*>(&room->turn)[i * 5] = 1;
        zge::draw_quads(&room->turn, kOverEverything, reinterpret_cast<zge::QuadShape*>(&room->quad), 1);
    };
    draw(0, 0, 0, width, height, 0, 0);
    if (!f.material) return 1;
    const auto [w, h] = g_options.size ? g_options.size(window_width(), window_height()) : std::pair{width, height};
    const float left = (width - w) * 0.5f, top = (height - h) * 0.5f;
    draw(f.material, left, top, left + w, top + h, 1, 255);
    return 1;
}
} // namespace xmn::films
