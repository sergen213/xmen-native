// Films: their shape, the introduction and the subtitles; docs/engine.md, "Movies".
#include "game/internal.h"
#include <cstring>

namespace xmn::game {
namespace {
guest::addr g_play = 0;

// 0x44af10(film, float* width, float* height)
void film_picture(guest::Call& c) {
    Size s;
    if (global<uint32_t>(0x49cf3b0) && c.args[0]) s = film_size(global<int32_t>(at::window_width), global<int32_t>(at::window_height));
    global<float>(c.args[1]) = s.width;
    global<float>(c.args[2]) = s.height;
}
// 0x4d85e0(name, next state, ...): without films it goes to the next state at once.
void play_film(guest::Call& c) {
    uint32_t& none = global<uint32_t>(0x8c3a04);
    const uint32_t old = none;
    if (options().skip_intro && c.args[0] && std::string_view(guest::ptr<char>(c.args[0])) == "intro") none = 1;
    c.r.eax = guest::call(g_play, {c.args[0], c.args[1], c.args[2], c.args[3], c.args[4], c.args[5]});
    none = old;
}
// Where eax points to the options of the profile and the next instruction reads one of the two subtitle switches.
void subtitles(guest::Call& c) {
    if (options().subtitles == Subtitles::Game) return;
    cells().subtitles[5] = cells().subtitles[6] = options().subtitles == Subtitles::On;
    c.r.eax = address(cells().subtitles);
}
} // namespace

void plan_films(Plan& plan) {
    plan.instead(0x44af10, "a1b0f39c0485c0", "film picture", &film_picture, 0);
    plan.operand(0x4d895c, "d80df4e87a00", at::one); // factors on the height that film_size has taken care of
    plan.operand(0x4d897b, "d80dece87a00", at::one);
    // The decoder is created for pictures up to the size of the window; a film in a smaller one than its 640x352 stayed black for ever.
    plan.patch(0x4b7b0c, "8b0d7c858300", "b9e001000090"); // 480
    plan.patch(0x4b7b15, "a178858300", "b880020000");     // 640
    plan.instead(0x4d85e0, "a1043a8c00", "play film", &play_film, 0, &g_play);
    plan.before(0x4d85bf, "8b481485c9", "film subtitles", &subtitles);
    plan.before(0x619355, "8b481485c9", "film subtitles", &subtitles);
    plan.before(0x61943f, "8b481885c9", "game subtitles", &subtitles);
}
} // namespace xmn::game
