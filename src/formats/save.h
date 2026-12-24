#pragma once
#include "formats/reader.h"

#include <array>

namespace xmn::formats {
struct SaveMission {
    bool completed = false;
    std::uint8_t sentinel_tech = 0, weapon_x_files = 0, mutations = 0;
    std::uint32_t unknown = 0, value = 0; // not understood; value is set when a mission ends
};
struct SaveProfile {
    std::string name;
    bool valid = false;
    std::uint8_t current_mission = 0;
    std::uint32_t danger_room = 0;
    std::array<std::uint8_t, 3> costume{};                // Wolverine, Iceman, Nightcrawler
    std::array<std::array<std::uint8_t, 5>, 3> mutations{}; // levels
    std::array<std::array<std::uint8_t, 3>, 3> costume_locked{};
    std::uint32_t points = 0;
    std::uint32_t music_volume = 0, sfx_volume = 0, dialog_volume = 0, sound_mode = 0, brightness = 0;
    std::uint32_t movie_subtitles = 0, game_subtitles = 0, widescreen = 0, difficulty = 0;
    std::uint32_t rumble = 0, invert_x = 0, invert_y = 0, invert_pitch = 0;
    std::array<SaveMission, 31> missions{};
    std::array<std::uint8_t, 9> bonus_locked{};
};
struct Save {
    std::array<SaveProfile, 4> profiles;
};
// "Data.Dat". Its first word is meant for a checksum, but the PC game writes whatever was in memory and never checks it.
Result<Save> read_save(Bytes file);
} // namespace xmn::formats
