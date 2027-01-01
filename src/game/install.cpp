#include "core/log.h"
#include "d3d9/frame.h"
#include "game/internal.h"
#include "zge/scene_view.h"
#include <mutex>

namespace xmn::game {
namespace {
std::mutex g_mutex;
Options g_next, g_now;
std::atomic<bool> g_changed{false};

Options options_of(const Settings& s) {
    Options o;
    o.fov = s.fov;
    o.camera_distance = s.camera_distance;
    o.draw_distance = s.graphics().draw_distance;
    o.hud_scale = s.hud_scale;
    o.screen_shake = s.screen_shake;
    o.draw_once = s.graphics().frame_interpolation;
    o.skip_intro = s.skip_intro;
    o.localized_films = s.localized_films;
    o.reduced_flashing = s.reduced_flashing;
    o.subtitles = s.subtitles;
    return o;
}
} // namespace

Cells& cells() {
    static Cells& c = global<Cells>(guest::alloc(sizeof(Cells)));
    return c;
}
const Options& options() {
    if (g_changed.exchange(false)) { std::lock_guard l(g_mutex); g_now = g_next; }
    return g_now;
}
void apply(const Settings& s) {
    const Options o = options_of(s);
    { std::lock_guard l(g_mutex); g_next = o; }
    g_changed = true;
}

bool install(const Settings& settings, const StartOptions& start, std::string& error) {
    apply(settings);
    set_arguments(start.arguments);
    Plan plan;
    plan_state(plan);
    plan_loop(plan);
    zge::view_options().culling_fits_picture = true; // in a wide window the view volume is as wide as the picture
    plan_menus(plan);
    plan_guards(plan);
    plan_leftovers(plan);
    if (start.program_code && !plan.apply(error)) { log::error(log::Cat::Compat, "{}", error); return false; }
    interface_update();
    frame_hook_install();
    return true;
}
} // namespace xmn::game
