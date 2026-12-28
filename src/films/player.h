#pragma once
// Plays one film (.sfd): picture, sound and texts. Knows nothing of the game. Its time is that of the sound, so that both stay together
// whatever the number of pictures the game draws.
#include "audio/mixer.h"
#include "formats/mpeg_video.h"
#include "formats/program_stream.h"
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace xmn::films {
class MappedFile {                                 // read by the system while the film plays, not all at once
public:
    static std::expected<MappedFile, std::string> open(const std::filesystem::path&);
    MappedFile(MappedFile&& other) noexcept : data_(std::exchange(other.data_, {})) {}
    MappedFile& operator=(MappedFile&& other) noexcept { std::swap(data_, other.data_); return *this; }
    ~MappedFile();
    formats::Bytes data() const { return data_; }
private:
    explicit MappedFile(formats::Bytes data) : data_(data) {}
    formats::Bytes data_;
};

class Player {
public:
    // tracks: which sound tracks play together, counted from 0; those that the film does not have are left out.
    static std::expected<std::unique_ptr<Player>, std::string> open(const std::filesystem::path&, const std::vector<uint32_t>& tracks, uint32_t subtitle_channel);
    ~Player();
    Player(const Player&) = delete;
    Player& operator=(const Player&) = delete;

    // To call often, at best for each picture that is drawn. The film begins with the first call. The answer is a picture that has
    // just become due, or nullptr; it stays valid until the next call. An error is final.
    std::expected<const formats::VideoPicture*, std::string> step();
    bool has_ended() const { return ended_; }
    double time() const;                           // seconds since the first picture
    std::string_view text() const;                 // that is due now, Latin-1; empty: none
    void set_volume(float gain);                   // 1: as in the file

private:
    struct Track { uint32_t stream; formats::AdxDecoder decoder; };
    Player(MappedFile, uint32_t subtitle_channel);
    std::expected<void, std::string> find_tracks(const std::vector<uint32_t>& wanted);
    std::expected<bool, std::string> read_packet(); // false: the file has no more
    std::expected<const formats::VideoPicture*, std::string> decode_picture();
    std::expected<void, std::string> fill_sound();
    bool sound_lacks() const;                      // a track needs more of the file for what is played next

    MappedFile file_;
    formats::PacketReader packets_;
    uint32_t subtitle_channel_;
    std::vector<uint8_t> tags_;
    std::vector<formats::Subtitle> texts_;
    std::vector<Track> tracks_;
    bool read_all_ = false, ended_ = false, started_ = false;

    formats::MpegVideo video_;
    uint64_t shown_ = 0;                           // pictures so far
    bool video_over_ = false;

    std::vector<float> ring_;                      // interleaved, all tracks together; the mixer reads it round and round
    uint64_t written_ = 0;                         // frames of sound since the start
    uint32_t channels_ = 0, rate_ = 0;
    float gain_ = 1;
    std::unique_ptr<audio::Voice> voice_;
};
} // namespace xmn::films
