#include "formats/audio.h"

#include "formats/chunk.h"

#include <algorithm>
#include <array>

namespace xmn::formats {
namespace {
constexpr std::array<int, 89> steps = {
    7,    8,    9,    10,   11,   12,   13,   14,   16,   17,   19,   21,   23,    25,    28,    31,    34,    37,
    41,   45,   50,   55,   60,   66,   73,   80,   88,   97,   107,  118,  130,   143,   157,   173,   190,   209,
    230,  253,  279,  307,  337,  371,  408,  449,  494,  544,  598,  658,  724,   796,   876,   963,   1060,  1166,
    1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026,  4428,  4871,  5358,  5894,  6484,
    7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
constexpr std::array<int, 8> step_change = {-1, -1, -1, -1, 2, 4, 6, 8};

std::int16_t next(AdpcmState& s, int code) {
    const int step = steps[std::size_t(s.index)];
    int change = step >> 3;
    if (code & 4) change += step;
    if (code & 2) change += step >> 1;
    if (code & 1) change += step >> 2;
    s.sample = std::clamp(code & 8 ? s.sample - change : s.sample + change, -32768, 32767);
    s.index = std::clamp(s.index + step_change[std::size_t(code & 7)], 0, 88);
    return static_cast<std::int16_t>(s.sample);
}

struct IdPair { // the tables of ids are sorted; the second number is the index of the element
    std::uint32_t id, index;
};
} // namespace

Result<SoundBank> read_sound_bank(Bytes file) {
    Reader in(file);
    const auto magic = in.u32();
    const auto platform = in.u32();
    in.skip(4); // size of the bank with room to grow
    SoundBank bank;
    bank.data_start = in.u32();
    if (!in.ok() || magic != tag("ZSND")) return fail("not a sound bank");
    if (platform != tag("XBOX")) return fail("sound bank for the platform {}", tag_name(platform));

    struct Table {
        std::uint32_t count, ids, records;
    };
    const auto tables = in.array<Table>(7);
    if (!in.ok()) return fail("sound bank ends in its header");
    const Table samples = tables[1], files = tables[2], cues = tables[4];
    if (samples.count != files.count) return fail("{} sounds and {} files", samples.count, files.count);

    const auto read_ids = [&](const Table& table, auto store) {
        in.seek(table.ids);
        for (const auto& [id, index] : in.array<IdPair>(table.count))
            if (index < table.count) store(index, id);
    };
    struct FileRecord {
        std::uint32_t offset, size, codec, unused[2];
        char name[64];
    };
    in.seek(files.records);
    const auto file_records = in.array<FileRecord>(files.count);
    in.seek(samples.records);
    struct SampleRecord {
        std::uint16_t file, flags;
        std::uint32_t rate, unused[2], loop_end, unused2, channels;
    };
    static_assert(sizeof(FileRecord) == 84 && sizeof(SampleRecord) == 28);
    const auto records = in.array<SampleRecord>(samples.count);
    if (!in.ok()) return fail("the tables leave the file");
    for (std::size_t i = 0; i < records.size(); ++i) {
        const auto& r = records[i];
        if (r.file >= file_records.size()) return fail("sound {} uses file {} of {}", i, r.file, file_records.size());
        const auto& f = file_records[r.file];
        Sound sound;
        sound.file = std::string(f.name, std::find(f.name, f.name + sizeof f.name, '\0'));
        sound.rate = r.rate;
        sound.channels = r.channels & 0xff;
        sound.loop = r.flags & 1;
        sound.loop_end = r.loop_end;
        sound.offset = f.offset;
        sound.size = f.size;
        if (f.codec != 0x6a) return fail("sound {} ({}) has the codec 0x{:x}", i, sound.file, f.codec);
        if (sound.channels != 1 && sound.channels != 2) return fail("sound {} ({}) has {} channels", i, sound.file, sound.channels);
        if (sound.offset + sound.size > file.size()) return fail("sound {} ({}) leaves the file", i, sound.file);
        bank.sounds.push_back(std::move(sound));
    }
    read_ids(samples, [&](std::uint32_t i, std::uint32_t id) { bank.sounds[i].id = id; });
    std::vector<std::uint32_t> file_ids(files.count);
    read_ids(files, [&](std::uint32_t i, std::uint32_t id) { file_ids[i] = id; });
    for (std::size_t i = 0; i < records.size(); ++i) bank.sounds[i].file_id = file_ids[records[i].file];

    struct CueRecord {
        std::uint32_t volume, unused, track, unused2;
    };
    in.seek(cues.records);
    for (const auto& r : in.array<CueRecord>(cues.count)) bank.cues.push_back({0, r.track});
    if (!in.ok()) return fail("the table of cues leaves the file");
    read_ids(cues, [&](std::uint32_t i, std::uint32_t id) { bank.cues[i].id = id; });
    if (!in.ok()) return fail("a table of ids leaves the file");
    return bank;
}

std::int16_t* decode_adpcm(Bytes data, std::uint32_t channels, AdpcmState* states, std::int16_t* to) {
    AdpcmState& second = states[channels == 2 ? 1 : 0];
    for (const auto byte : data) {
        *to++ = next(states[0], byte & 15);
        *to++ = next(second, byte >> 4);
    }
    return to;
}
std::vector<std::int16_t> decode_adpcm(Bytes data, std::uint32_t channels) {
    std::vector<std::int16_t> samples(data.size() * 2);
    std::array<AdpcmState, 2> states;
    decode_adpcm(data, channels, states.data(), samples.data());
    return samples;
}
} // namespace xmn::formats
