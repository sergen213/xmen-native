// Disc images: sector formats, ISO 9660 with Joliet, CUE sheets.
#include "installer/internal.h"
#include <algorithm>
#include <cerrno>
#include <charconv>
#include <climits> // CDSL_CURRENT needs it
#include <cstring>
#include <fcntl.h>
#include <linux/cdrom.h>
#include <linux/fs.h>
#include <set>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace xmn::installer::detail {
namespace {
constexpr uint32_t kFrame = 2352; // bytes of one CD audio frame, 1/75 s
constexpr uint32_t kBlock = 2048;

uint32_t le32(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
uint16_t le16(const uint8_t* p) { return uint16_t(p[0] | p[1] << 8); }

class File final : public ByteSource {
public:
    explicit File(const fs::path& path) : path_(path), fd_(::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK)) {
        struct stat st{};
        if (fd_ < 0 || ::fstat(fd_, &st) != 0) {
            const int error = errno;
            if (fd_ >= 0) ::close(fd_);
            throw Failure(error == ENOENT ? Error::NotFound : Error::Io, std::format("\"{}\" cannot be opened: {}.", path.string(), std::strerror(error)));
        }
        if (S_ISREG(st.st_mode)) size_ = uint64_t(st.st_size);
        else if (!S_ISBLK(st.st_mode) || ::ioctl(fd_, BLKGETSIZE64, &size_) != 0) {
            ::close(fd_);
            throw Failure(Error::Io, std::format("\"{}\" is neither a file nor a disc drive.", path.string()));
        }
    }
    ~File() override { ::close(fd_); }
    uint64_t size() const override { return size_; }
    void read(uint64_t at, void* to, size_t count) const override {
        if (at > size_ || count > size_ - at) throw Failure(Error::InvalidData, std::format("\"{}\" ends too early; the file is incomplete.", path_.filename().string()));
        for (auto* p = static_cast<uint8_t*>(to); count > 0;) {
            const ssize_t n = ::pread(fd_, p, count, off_t(at));
            if (n < 0 && errno == EINTR) continue;
            if (n < 0) throw Failure(Error::InvalidData, std::format("\"{}\" cannot be read: {}.", path_.string(), std::strerror(errno)));
            if (n == 0) throw Failure(Error::InvalidData, std::format("\"{}\" became shorter while it was read.", path_.filename().string()));
            p += n; at += uint64_t(n); count -= size_t(n);
        }
    }
private:
    fs::path path_;
    int fd_;
    uint64_t size_ = 0;
};

class Slice final : public ByteSource {
public:
    Slice(Source s, uint64_t at, uint64_t count) : source_(std::move(s)), at_(at), count_(count) {}
    uint64_t size() const override { return count_; }
    void read(uint64_t at, void* to, size_t count) const override {
        if (at > count_ || count > count_ - at) throw Failure(Error::InvalidData, "The medium ends too early; it is incomplete.");
        source_->read(at_ + at, to, count);
    }
private:
    Source source_;
    uint64_t at_, count_;
};

class UserData final : public ByteSource {
public:
    UserData(Source raw, SectorLayout layout) : raw_(std::move(raw)), layout_(layout) {}
    uint64_t size() const override { return raw_->size() / layout_.stride * kBlock; }
    void read(uint64_t at, void* to, size_t count) const override {
        if (at > size() || count > size() - at) throw Failure(Error::InvalidData, "The disc image ends too early; it is incomplete.");
        std::vector<uint8_t> raw;
        for (auto* p = static_cast<uint8_t*>(to); count > 0;) {
            const uint64_t sector = at / kBlock;
            const size_t skip = size_t(at % kBlock), sectors = std::min<size_t>((skip + count + kBlock - 1) / kBlock, 128);
            raw.resize(sectors * layout_.stride);
            // The last sector of a truncated image may lack its checksum area; size() has excluded it.
            raw_->read(sector * layout_.stride, raw.data(), raw.size());
            for (size_t i = 0; i < sectors && count > 0; ++i) {
                const size_t from = i == 0 ? skip : 0, n = std::min<size_t>(kBlock - from, count);
                std::memcpy(p, raw.data() + i * layout_.stride + layout_.header + from, n);
                p += n; at += n; count -= n;
            }
        }
    }
private:
    Source raw_;
    SectorLayout layout_;
};
} // namespace

Source open_file(const fs::path& path) { return std::make_shared<File>(path); }
Source slice(Source source, uint64_t at, uint64_t count) {
    if (at > source->size() || count > source->size() - at) throw Failure(Error::InvalidData, "The medium ends too early; it is incomplete.");
    return std::make_shared<Slice>(std::move(source), at, count);
}
Source user_data(Source raw, SectorLayout layout) {
    if (layout == SectorLayout{}) return raw;
    return std::make_shared<UserData>(std::move(raw), layout);
}

void copy(const ByteSource& from, const Sink& to, const Context& context) {
    std::vector<uint8_t> buffer(size_t(std::min<uint64_t>(from.size(), 128 * kBlock)));
    for (uint64_t at = 0; at < from.size();) {
        context.check();
        const size_t n = size_t(std::min<uint64_t>(buffer.size(), from.size() - at));
        from.read(at, buffer.data(), n);
        to({buffer.data(), n});
        at += n;
    }
}

std::vector<uint8_t> read_all(const ByteSource& from, uint64_t limit) {
    if (from.size() > limit) throw Failure(Error::InvalidData, "A control file is far larger than it can be.");
    std::vector<uint8_t> out(size_t(from.size()));
    from.read(0, out.data(), out.size());
    return out;
}

// ---- ISO 9660 ------------------------------------------------------------------------------------------------
std::optional<SectorLayout> detect_sectors(const ByteSource& raw) {
    static constexpr SectorLayout kLayouts[] = {{2048, 0}, {2352, 16}, {2352, 24}, {2336, 8}, {2448, 16}, {2448, 24}};
    for (const auto& l : kLayouts) {
        char id[5];
        const uint64_t at = 16ull * l.stride + l.header + 1;
        if (raw.size() < at + kBlock) continue;
        raw.read(at, id, sizeof id);
        if (std::memcmp(id, "CD001", 5) == 0) return l;
    }
    return std::nullopt;
}

const TreeFile* Tree::find(std::string_view path) const {
    const auto it = index_.find(ascii_lower(path));
    return it == index_.end() ? nullptr : &files[it->second];
}
void Tree::add(TreeFile f) {
    if (index_.emplace(ascii_lower(f.path), files.size()).second) files.push_back(std::move(f));
}

namespace {
std::string ucs2_to_utf8(const uint8_t* p, size_t bytes) {
    std::string out;
    for (size_t i = 0; i + 1 < bytes; i += 2) {
        uint32_t c = uint32_t(p[i]) << 8 | p[i + 1];
        if (c >= 0xD800 && c < 0xDC00 && i + 3 < bytes) {
            const uint32_t low = uint32_t(p[i + 2]) << 8 | p[i + 3];
            if (low >= 0xDC00 && low < 0xE000) { c = 0x10000 + ((c - 0xD800) << 10) + (low - 0xDC00); i += 2; }
        }
        if (c < 0x80) out += char(c);
        else if (c < 0x800) { out += char(0xC0 | c >> 6); out += char(0x80 | (c & 63)); }
        else if (c < 0x10000) { out += char(0xE0 | c >> 12); out += char(0x80 | (c >> 6 & 63)); out += char(0x80 | (c & 63)); }
        else { out += char(0xF0 | c >> 18); out += char(0x80 | (c >> 12 & 63)); out += char(0x80 | (c >> 6 & 63)); out += char(0x80 | (c & 63)); }
    }
    return out;
}

class Iso final : public Tree {
public:
    explicit Iso(Source data) : data_(std::move(data)) {
        std::optional<Record> root;
        for (uint32_t sector = 16; sector < 48; ++sector) {
            uint8_t d[kBlock];
            data_->read(uint64_t(sector) * kBlock, d, sizeof d);
            if (std::memcmp(d + 1, "CD001", 5) != 0 || d[0] == 255) break;
            // The first primary descriptor counts; a Joliet one is better, because its names are not cut to 8.3.
            const bool joliet = d[0] == 2 && d[88] == '%' && d[89] == '/' && (d[90] == '@' || d[90] == 'C' || d[90] == 'E');
            if ((d[0] == 1 && !root) || (joliet && !joliet_)) {
                if (le16(d + 128) != kBlock) throw Failure(Error::InvalidData, "The disc image has an unusual block size and cannot be read.");
                root = Record{le32(d + 156 + 2), le32(d + 156 + 10)};
                joliet_ = joliet;
            }
        }
        if (!root) throw Failure(Error::InvalidData, "The disc image has no readable file system.");
        directory(*root, "", 0);
    }
    Source open(const TreeFile& f) const override {
        const uint64_t at = f.at * kBlock;
        if (at > data_->size() || f.size > data_->size() - at) throw Failure(Error::InvalidData, std::format("The disc image is incomplete: \"{}\" lies behind its end.", f.path));
        return slice(data_, at, f.size);
    }
private:
    struct Record { uint32_t sector, bytes; };
    void directory(Record dir, const std::string& prefix, int depth) {
        if (depth > kMaxDepth || !seen_.insert(dir.sector).second) throw Failure(Error::InvalidData, "The disc image has a damaged directory.");
        if (dir.bytes > 4u << 20) throw Failure(Error::InvalidData, "The disc image has a damaged directory.");
        std::vector<uint8_t> raw(dir.bytes);
        data_->read(uint64_t(dir.sector) * kBlock, raw.data(), raw.size());
        for (size_t i = 0; i < raw.size();) {
            const size_t length = raw[i];
            if (length == 0) { i = (i / kBlock + 1) * kBlock; continue; } // records do not cross sectors
            if (length < 34 || length > raw.size() - i) throw Failure(Error::InvalidData, "The disc image has a damaged directory.");
            const uint8_t* r = raw.data() + i;
            i += length;
            const size_t name_length = r[32];
            if (33 + name_length > length) throw Failure(Error::InvalidData, "The disc image has a damaged directory.");
            if (name_length == 1 && r[33] <= 1) continue; // "." and ".."
            std::string name = joliet_ ? ucs2_to_utf8(r + 33, name_length) : latin1_to_utf8({reinterpret_cast<const char*>(r + 33), name_length});
            const uint8_t flags = r[25];
            if (!(flags & 2)) {
                name = name.substr(0, name.rfind(';'));
                if (name.ends_with('.')) name.pop_back();
            }
            const std::string path = prefix + name;
            if (!is_safe_relative(path) || name.contains('/')) throw Failure(Error::InvalidData, "The disc image contains an unsafe file name.");
            if (++entries_ > kMaxEntries) throw Failure(Error::InvalidData, "The disc image has far too many files.");
            const Record at{le32(r + 2), le32(r + 10)};
            if (flags & 2) directory(at, path + "/", depth + 1);
            else if (!(flags & 0x80)) add({path, at.bytes, at.sector}); // only files of 4 GiB and more have several extents
        }
    }
    Source data_;
    bool joliet_ = false;
    std::set<uint32_t> seen_;
    size_t entries_ = 0;
};

class Directory final : public Tree {
public:
    explicit Directory(fs::path root) : root_(std::move(root)) {
        for (auto& [lower, f] : list_folder(root_)) add({std::move(f.path), f.size, 0});
    }
    Source open(const TreeFile& f) const override { return open_file(root_ / f.path); }
    std::optional<fs::path> native(const TreeFile& f) const override { return root_ / f.path; }
private:
    fs::path root_;
};
} // namespace

std::shared_ptr<Tree> open_iso(Source data) { return std::make_shared<Iso>(std::move(data)); }
std::shared_ptr<Tree> open_directory(const fs::path& root) { return std::make_shared<Directory>(root); }

// ---- CUE sheets ----------------------------------------------------------------------------------------------
namespace {
std::vector<std::string> cue_words(std::string_view line) {
    std::vector<std::string> out;
    for (size_t i = 0; i < line.size();) {
        if (line[i] == ' ' || line[i] == '\t') { ++i; continue; }
        const bool quoted = line[i] == '"';
        const size_t begin = i + quoted, end = std::min(quoted ? line.find('"', begin) : line.find_first_of(" \t", begin), line.size());
        out.emplace_back(line.substr(begin, end - begin));
        i = end + quoted;
    }
    return out;
}
std::optional<int> number(std::string_view s) {
    int v = 0;
    const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    return ec == std::errc{} && end == s.data() + s.size() && v >= 0 ? std::optional(v) : std::nullopt;
}
uint32_t cue_time(std::string_view s) {
    const size_t a = s.find(':'), b = s.rfind(':');
    const auto m = a < b ? number(s.substr(0, a)) : std::nullopt, sec = m ? number(s.substr(a + 1, b - a - 1)) : std::nullopt, f = sec ? number(s.substr(b + 1)) : std::nullopt;
    if (!f || *m > 200 || *sec > 59 || *f > 74) throw Failure(Error::InvalidData, std::format("The CUE sheet has an invalid time \"{}\".", s));
    return uint32_t((*m * 60 + *sec) * 75 + *f);
}
} // namespace

CueSheet parse_cue(std::string_view text) {
    if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);
    CueSheet out;
    bool has_index1 = true;
    while (!text.empty()) {
        const size_t end = std::min(text.find_first_of("\r\n"), text.size());
        auto words = cue_words(text.substr(0, end));
        text.remove_prefix(std::min(end + 1, text.size()));
        if (words.empty()) continue;
        const std::string command = ascii_lower(words[0]);
        if (command == "file" && words.size() >= 2) {
            // An unquoted name with blanks: everything up to the type.
            std::string name = words[1];
            for (size_t i = 2; i + 1 < words.size(); ++i) name += " " + words[i];
            if (!valid_utf8(name)) name = latin1_to_utf8(name);
            std::ranges::replace(name, '\\', '/');
            out.files.push_back({name, words.size() > 2 ? ascii_lower(words.back()) : "binary"});
        } else if (command == "track" && words.size() >= 3) {
            const auto n = number(words[1]);
            if (!n || *n < 1 || *n > 99 || out.files.empty() || !has_index1 || (!out.tracks.empty() && *n <= out.tracks.back().number)) throw Failure(Error::InvalidData, "The CUE sheet is damaged: its tracks are out of order.");
            out.tracks.push_back({*n, ascii_lower(words[2]), out.files.size() - 1, {}, 0});
            has_index1 = false;
        } else if (command == "index" && words.size() >= 3 && !out.tracks.empty()) {
            const auto n = number(words[1]);
            CueTrack& t = out.tracks.back();
            if (n == 0) t.index0 = cue_time(words[2]);
            if (n == 1) {
                t.index1 = cue_time(words[2]);
                // An index 00 can lie in the file before; then it says nothing about this one.
                if (t.file != out.files.size() - 1) t.index0.reset();
                t.file = out.files.size() - 1;
                has_index1 = true;
            }
        }
    }
    if (out.tracks.empty() || !has_index1) throw Failure(Error::InvalidData, "The CUE sheet names no usable tracks.");
    return out;
}

uint32_t sector_size(std::string_view mode) {
    if (mode == "audio") return kFrame;
    const size_t slash = mode.find('/');
    const auto n = slash == mode.npos ? std::nullopt : number(mode.substr(slash + 1));
    return n == 2048 || n == 2324 || n == 2336 || n == 2352 || n == 2448 ? uint32_t(*n) : 0;
}

Extent track_extent(const CueSheet& cue, size_t track, uint64_t file_size) {
    const size_t file = cue.tracks[track].file;
    uint64_t at = 0, begin = 0;
    uint32_t frame = 0, stride = 0;
    std::optional<uint64_t> end;
    // Tracks of one file can have different sector sizes, so times only turn into bytes track by track.
    const auto advance = [&](uint32_t to) {
        if (to < frame) throw Failure(Error::InvalidData, "The CUE sheet is damaged: its times are out of order.");
        at += uint64_t(to - frame) * stride;
        frame = to;
    };
    for (size_t i = 0; i < cue.tracks.size() && !end; ++i) {
        const CueTrack& t = cue.tracks[i];
        if (t.file != file) continue;
        if (stride == 0) stride = sector_size(t.mode);
        advance(t.index0.value_or(t.index1));
        if (i > track) { end = at; break; }
        stride = sector_size(t.mode);
        if (stride == 0) throw Failure(Error::InvalidData, std::format("The CUE sheet has a track of the unknown kind \"{}\".", t.mode));
        advance(t.index1);
        if (i == track) begin = at;
    }
    const uint64_t stop = std::min(end.value_or(file_size), file_size);
    if (begin >= stop) throw Failure(Error::InvalidData, std::format("Track {} lies behind the end of its file; the image is incomplete.", cue.tracks[track].number));
    const uint32_t unit = sector_size(cue.tracks[track].mode);
    return {begin, (stop - begin) / unit * unit}; // NOLINT(clang-analyzer-core.DivideZero): the loop has refused this track if its sector size is unknown
}

// ---- drives --------------------------------------------------------------------------------------------------
bool disc_present(const fs::path& device) {
    const int fd = ::open(device.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return false;
    const bool there = ::ioctl(fd, CDROM_DRIVE_STATUS, CDSL_CURRENT) == CDS_DISC_OK;
    ::close(fd);
    return there;
}
} // namespace xmn::installer::detail
