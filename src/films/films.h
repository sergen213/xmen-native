#pragma once
// Films of the game: the state "movie", its picture on the screen and its texts.
#include <cstdint>
#include <utility>

namespace xmn::films {
uint8_t is_film_name(const char* name);                     // one of the game's films, there and whole
enum class Subtitles { AsInProfile, On, Off };
struct Options {                                   // what the host decides; set before a film begins
    bool skips_intro = false;
    Subtitles subtitles = Subtitles::AsInProfile;
    bool follows_language = false;                 // the voices speak the language of the game; else English, as in the original
    float centre_shift = 100;                      // of the texts on a wide canvas
    std::pair<float, float> (*size)(int32_t width, int32_t height) = nullptr; // of the picture in a window of this size
};
Options& options();
bool is_playing();

// ---- functions of the original
uint32_t start_movies(), end_movies();             // with the renderer
uint32_t update_movies();                          // for each picture that is drawn; 0: the film is broken
void play_or_enter(const char* name, uint32_t next_state, uint32_t, uint32_t, uint32_t, uint32_t); // without the film: the state at once
bool play_by_itself(const char* name);             // from the menu, back to the menu
uint32_t movie_runs(uint32_t movie);
void set_film_over(uint32_t);
uint32_t begin_film(), update_film(float seconds), end_film(), draw_film();
} // namespace xmn::films
