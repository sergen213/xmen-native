#include "formats/save.h"

namespace xmn::formats {
Result<Save> read_save(Bytes file) {
    constexpr std::size_t profile_size = 520, header_size = 12;
    Save save;
    if (file.size() != header_size + profile_size * save.profiles.size()) return fail("a save has 2092 bytes, this file {}", file.size());
    for (std::size_t i = 0; i < save.profiles.size(); ++i) { // names and offsets: 0x614620
        Reader in(file.subspan(header_size + profile_size * i, profile_size));
        SaveProfile& p = save.profiles[i];
        p.name = in.text(32);
        p.valid = in.u8() != 0;
        p.current_mission = in.u8();
        in.seek(0x24);
        p.danger_room = in.u32();
        p.costume = in.get<decltype(p.costume)>();
        p.mutations = in.get<decltype(p.mutations)>();
        p.costume_locked = in.get<decltype(p.costume_locked)>();
        in.seek(0x44);
        p.points = in.u32();
        p.music_volume = in.u32();
        p.sfx_volume = in.u32();
        p.dialog_volume = in.u32();
        p.sound_mode = in.u32();
        p.brightness = in.u32();
        p.movie_subtitles = in.u32();
        p.game_subtitles = in.u32();
        p.widescreen = in.u32();
        p.difficulty = in.u32();
        in.seek(0x70);
        p.rumble = in.u32();
        p.invert_x = in.u32();
        p.invert_y = in.u32();
        p.invert_pitch = in.u32();
        in.seek(0x84);
        for (auto& mission : p.missions) {
            mission.completed = in.u8() != 0;
            mission.sentinel_tech = in.u8();
            mission.weapon_x_files = in.u8();
            mission.mutations = in.u8();
            mission.unknown = in.u32();
            mission.value = in.u32();
        }
        p.bonus_locked = in.get<decltype(p.bonus_locked)>();
    }
    return save;
}
} // namespace xmn::formats
