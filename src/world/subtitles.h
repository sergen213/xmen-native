#pragma once
// Subtitles: a text is cut into lines, each waits, is shown and fades; one at a time.
#include "world/loaders.h"

namespace xmn::world {
struct SubtitleStyle {                                     // seconds; by default from the number of words
    uint32_t name;
    float unknown_04, delay, display, release;
};
struct SubtitleLine {
    enum State : uint32_t { Waits = 1, Shown, Fades };
    static constexpr uint32_t kLetters = 0x78;
    char letters[kLetters + 4];
    uint32_t name;                                         // of the whole text
    SubtitleStyle style;
    float by_words;                                        // seconds
    float time;                                            // in this state
    uint32_t state;
    zge::Link link;

    static void leave(SubtitleLine*, uint32_t stays_active);
};
static_assert(sizeof(SubtitleLine) == 0xa8 && offsetof(SubtitleLine, style) == 0x80 && offsetof(SubtitleLine, link) == 0xa0);

const char* next_word(const char* from, Ptr<const char>* end); // from where to where; end stays unset without a word
void make_subtitle_lines();
void forget_subtitle_lines();
SubtitleStyle* find_style(SubtitleStyle*, const uint32_t* name, const int32_t* count);
void sort_styles(SubtitleStyle*, uint32_t first, uint32_t end);
void say_subtitle(uint32_t name, uint32_t begins);         // else the sound has ended
void update_subtitles(float dt);
void end_subtitles();
void reset_subtitles();
uint8_t read_subtitle_style(zge::XmlScope*, zge::XmlDocument*, void*, uint32_t);
void create_subtitle_loader();
void delete_subtitle_loader();
} // namespace xmn::world
