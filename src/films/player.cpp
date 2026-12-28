#include "films/player.h"
#include "win32/sound.h"
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace xmn::films {
using formats::VideoPicture;
namespace {
constexpr uint32_t kRing = 1u << 17;               // frames, 2.7 s
constexpr uint32_t kAhead = 1u << 16;              // so much is written before it is played
constexpr double kLead = 0.06;                     // the sound begins so long after the first picture, as with the original's buffers
}

// ---- file -----------------------------------------------------------------------------------------------------------------------------------
std::expected<MappedFile, std::string> MappedFile::open(const std::filesystem::path& path) {
    const auto wrong = [&] { return std::unexpected(path.string() + ": " + std::strerror(errno)); };
    const int file = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (file < 0) return wrong();
    struct stat about;
    void* data = MAP_FAILED;
    const bool known = fstat(file, &about) == 0;
    if (known && about.st_size > 0) data = mmap(nullptr, size_t(about.st_size), PROT_READ, MAP_PRIVATE, file, 0);
    else if (known) errno = EINVAL;
    const int error = errno;
    ::close(file);
    errno = error;
    if (data == MAP_FAILED) return wrong();
    madvise(data, size_t(about.st_size), MADV_SEQUENTIAL);
    return MappedFile({static_cast<const uint8_t*>(data), size_t(about.st_size)});
}
MappedFile::~MappedFile() {
    if (!data_.empty()) munmap(const_cast<uint8_t*>(data_.data()), data_.size());
}

// ---- opening ---------------------------------------------------------------------------------------------------------------------------------
Player::Player(MappedFile file, uint32_t subtitle_channel) : file_(std::move(file)), packets_(file_.data()), subtitle_channel_(subtitle_channel) {}
std::expected<std::unique_ptr<Player>, std::string> Player::open(const std::filesystem::path& path, const std::vector<uint32_t>& tracks, uint32_t subtitle_channel) {
    auto file = MappedFile::open(path);
    if (!file) return std::unexpected(file.error());
    std::unique_ptr<Player> made(new Player(std::move(*file), subtitle_channel));
    if (auto found = made->find_tracks(tracks); !found) return std::unexpected(path.string() + ": " + found.error());
    return made;
}
Player::~Player() {
    if (voice_) win32::sound_mixer().remove(*voice_);
}
// Every track has a packet near the start of the file.
std::expected<void, std::string> Player::find_tracks(const std::vector<uint32_t>& wanted) {
    constexpr size_t kStart = 1 << 20;
    formats::PacketReader start(file_.data());
    std::vector<uint32_t> present;
    for (;;) {
        const auto p = start.next();
        if (!p) return std::unexpected(p.error());
        if (!*p || (*p)->position > kStart) break;
        if ((*p)->is_sound() && std::ranges::find(present, (*p)->stream) == present.end()) present.push_back((*p)->stream);
    }
    for (const uint32_t t : wanted)
        if (const uint32_t stream = formats::Packet::FirstSound + t; std::ranges::find(present, stream) != present.end()) tracks_.push_back({stream, {}});
    return {};
}

// ---- reading ----------------------------------------------------------------------------------------------------------------------------------
std::expected<bool, std::string> Player::read_packet() {
    if (read_all_) return false;
    const auto next = packets_.next();
    if (!next) return std::unexpected(next.error());
    if (!*next) {
        read_all_ = true;
        video_.finish();
        return false;
    }
    const formats::Packet& p = **next;
    if (p.is_video()) video_.feed(p.data);
    else if (p.stream == formats::Packet::Private2) {
        tags_.insert(tags_.end(), p.data.begin(), p.data.end());
        texts_ = formats::read_subtitles(tags_, subtitle_channel_); // three small packets at the start
    } else if (p.is_sound())
        for (Track& t : tracks_)
            if (t.stream == p.stream)
                if (const auto fed = t.decoder.feed(p.data); !fed) return std::unexpected(fed.error());
    return true;
}
std::expected<const VideoPicture*, std::string> Player::decode_picture() {
    for (;;) {
        const auto p = video_.next();
        if (!p || *p) return p;
        const auto more = read_packet();
        if (!more) return std::unexpected(more.error());
        if (!*more && video_over_) return nullptr;
        if (!*more) video_over_ = true;             // one more question: the last picture waits for the end of the stream
    }
}

// ---- sound ------------------------------------------------------------------------------------------------------------------------------------
bool Player::sound_lacks() const {
    return !read_all_ && std::ranges::any_of(tracks_, [](const Track& t) { return t.decoder.samples().empty() && !t.decoder.finished(); });
}
std::expected<void, std::string> Player::fill_sound() {
    if (tracks_.empty()) return {};
    while (tracks_[0].decoder.header().samples == 0) {
        const auto more = read_packet();
        if (!more) return std::unexpected(more.error());
        if (!*more) { tracks_.clear(); return {}; } // there is none after all
    }
    if (ring_.empty()) {
        channels_ = tracks_[0].decoder.header().channels;
        rate_ = tracks_[0].decoder.header().rate;
        ring_.assign(size_t{kRing} * channels_, 0);
        written_ = uint64_t(kLead * rate_);
        voice_ = std::make_unique<audio::Voice>(ring_.data(), uint32_t(ring_.size() * sizeof(float)), audio::Format{int(rate_), int(channels_), 32, true}, audio::Group::Movie);
        win32::running_mixer().add(*voice_);
        set_volume(gain_);
    }
    const uint64_t played = started_ ? win32::running_mixer().cursor(*voice_).total : 0;
    while (written_ < played + kAhead) {
        while (sound_lacks())
            if (const auto more = read_packet(); !more) return std::unexpected(more.error());
        size_t frames = played + kAhead - written_;
        for (const Track& t : tracks_) {
            if (t.decoder.header().samples && (t.decoder.header().channels != channels_ || t.decoder.header().rate != rate_)) return std::unexpected("sound tracks of different kinds");
            if (const size_t has = t.decoder.samples().size() / channels_) frames = std::min(frames, has);
        }
        for (size_t i = 0; i < frames; ++i, ++written_) {
            float* const to = &ring_[written_ % kRing * channels_];
            std::fill_n(to, channels_, 0.0f);
            for (const Track& t : tracks_)
                if (!t.decoder.samples().empty())
                    for (uint32_t c = 0; c < channels_; ++c) to[c] += float(t.decoder.samples()[i * channels_ + c]) / 32768;
        }
        for (Track& t : tracks_) {
            auto& s = t.decoder.samples();
            s.erase(s.begin(), s.begin() + std::ptrdiff_t(std::min(s.size(), frames * channels_)));
        }
    }
    win32::sound_mixer().data_written();
    return {};
}
void Player::set_volume(float gain) {
    gain_ = gain;
    if (voice_) win32::sound_mixer().set_gain(*voice_, {.volume = gain});
}

// ---- time -------------------------------------------------------------------------------------------------------------------------------------
double Player::time() const {
    if (!started_ || !voice_) return 0;
    return std::max(double(win32::running_mixer().cursor(*voice_).total) / rate_ - kLead, 0.0);
}
std::string_view Player::text() const {
    const double now = time();
    for (const formats::Subtitle& s : texts_)
        if (now >= s.from && now < s.until) return s.text;
    return {};
}
std::expected<const VideoPicture*, std::string> Player::step() {
    if (const auto filled = fill_sound(); !filled) return std::unexpected(filled.error());
    const VideoPicture* due = nullptr;
    // Pictures that nobody could see any more are decoded all the same: others are made from them.
    while (!started_ || (!ended_ && time() * video_.rate() >= double(shown_))) {
        const auto p = decode_picture();
        if (!p) return p;
        if (!*p) {
            ended_ = true;
            break;
        }
        due = *p;
        ++shown_;
        if (started_) continue;
        started_ = true;
        if (voice_) win32::sound_mixer().play(*voice_, true);
        else return std::unexpected("a film without sound");
    }
    return due;
}
} // namespace xmn::films
