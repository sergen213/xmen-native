// ZIP, 7z, RAR and CAB through libarchive, in one file or in parts. Only plain files come out, below a directory of ours,
// and never more than listed.
#include "installer/internal.h"
#include <algorithm>
#include <archive.h>
#include <archive_entry.h>
#include <cerrno>
#include <clocale>
#include <cstring>
#include <set>

namespace xmn::installer::detail {
namespace {
// libarchive converts names to the character set of the thread's locale and drops those that do not fit.
class Utf8Locale {
public:
    Utf8Locale() : locale_(::newlocale(LC_CTYPE_MASK, "C.UTF-8", nullptr)), old_(locale_ ? ::uselocale(locale_) : locale_t{}) {}
    ~Utf8Locale() { if (locale_) { ::uselocale(old_); ::freelocale(locale_); } }
    Utf8Locale(const Utf8Locale&) = delete;
    Utf8Locale& operator=(const Utf8Locale&) = delete;
private:
    locale_t locale_, old_;
};

// The parts of an archive that was cut into files: "x.part1.rar", "x.rar" with "x.r00", or "x.7z.001".
std::vector<std::string> parts_of(const fs::path& path) {
    const std::string name = path.filename().string(), lower = ascii_lower(name);
    const auto part = [&](size_t from, size_t digits) {
        std::vector<std::string> out;
        for (int n = 1; n <= 1000; ++n) {
            std::string number = std::to_string(n);
            if (number.size() < digits) number.insert(0, digits - number.size(), '0');
            const std::string at = name.substr(0, from) + number + name.substr(from + digits);
            std::error_code ec;
            const auto found = resolve_nocase(path.parent_path().empty() ? "." : path.parent_path(), at);
            if (!found || !fs::is_regular_file(*found, ec)) break;
            out.push_back(found->string());
        }
        return out;
    };
    const auto digits_before = [&](size_t end) { size_t at = end; while (at > 0 && lower[at - 1] >= '0' && lower[at - 1] <= '9') --at; return end - at; };
    std::vector<std::string> out;
    if (lower.ends_with(".rar")) {
        const size_t digits = digits_before(lower.size() - 4), at = lower.size() - 4 - digits;
        if (digits > 0 && lower.substr(0, at).ends_with(".part")) out = part(at, digits);
        else {
            const std::string stem = name.substr(0, name.size() - 3);
            out.push_back(path.string());
            for (int n = 0; n < 100; ++n) {
                const auto found = resolve_nocase(path.parent_path().empty() ? "." : path.parent_path(), stem + std::format("r{:02}", n));
                if (!found) break;
                out.push_back(found->string());
            }
        }
    } else if (const size_t digits = digits_before(lower.size()); digits == 3 && lower[lower.size() - 4] == '.') out = part(lower.size() - 3, 3);
    if (out.empty()) out.push_back(path.string());
    return out;
}

class Reader {
public:
    Reader(const fs::path& path, const Context& context) : path_(path), context_(context), archive_(::archive_read_new()) {
        if (!archive_) throw Failure(Error::Io, "Not enough memory to read the archive.");
        ::archive_read_support_filter_all(archive_);
        ::archive_read_support_format_zip(archive_);
        ::archive_read_support_format_7zip(archive_);
        ::archive_read_support_format_rar(archive_);
        ::archive_read_support_format_rar5(archive_);
        ::archive_read_support_format_tar(archive_);
        ::archive_read_support_format_cab(archive_);
        const auto parts = parts_of(path);
        std::vector<const char*> names;
        for (const auto& p : parts) names.push_back(p.c_str());
        names.push_back(nullptr);
        if (::archive_read_open_filenames(archive_, names.data(), 1u << 18) != ARCHIVE_OK) {
            const Failure f(Error::UnknownMedia, std::format("\"{}\" is not a readable archive.", path.filename().string()));
            ::archive_read_free(archive_);
            throw f;
        }
    }
    ~Reader() { ::archive_read_free(archive_); }
    Reader(const Reader&) = delete;
    Reader& operator=(const Reader&) = delete;

    // The next plain file; its name is checked. Links and devices have no business in a game archive and are skipped.
    std::optional<Member> next() {
        for (;;) {
            context_.check();
            const int status = ::archive_read_next_header(archive_, &entry_);
            if (status == ARCHIVE_EOF) return std::nullopt;
            if (status < ARCHIVE_WARN) damaged();
            if (++entries_ > kMaxEntries) throw Failure(Error::InvalidData, "The archive has far too many files.");
            if (::archive_entry_filetype(entry_) != AE_IFREG || ::archive_entry_hardlink(entry_)) continue;
            if (::archive_entry_is_data_encrypted(entry_) == 1) throw Failure(Error::InvalidData, "The archive is protected with a password. Unpack it first and choose the folder.");
            const char* raw = ::archive_entry_pathname_utf8(entry_);
            if (!raw) raw = ::archive_entry_pathname(entry_);
            std::string name = raw ? raw : "";
            if (!valid_utf8(name)) name = latin1_to_utf8(name);
            std::ranges::replace(name, '\\', '/');
            while (name.starts_with("./")) name.erase(0, 2);
            if (!is_safe_relative(name)) throw Failure(Error::InvalidData, "Refusing this archive: it contains an unsafe file name.");
            if (name.starts_with("__MACOSX/") || name.substr(name.rfind('/') + 1).starts_with("._")) continue;
            return Member{std::move(name), ::archive_entry_size_is_set(entry_) ? uint64_t(std::max<int64_t>(0, ::archive_entry_size(entry_))) : 0};
        }
    }
    // The content of the current file. Returns false from the sink to stop early.
    void content(const std::function<bool(std::span<const uint8_t>)>& sink) {
        for (;;) {
            context_.check();
            const ssize_t n = ::archive_read_data(archive_, buffer_.data(), buffer_.size());
            if (n < 0) damaged();
            if (n == 0 || !sink({buffer_.data(), size_t(n)})) return;
        }
    }
private:
    [[noreturn]] void damaged() {
        const char* text = ::archive_error_string(archive_);
        const std::string reason = text ? text : "unknown error";
        if (ascii_lower(reason).contains("multi")) throw Failure(Error::MissingCompanion, "This archive has several parts, and not all of them can be read. Choose the first part with the others next to it, or unpack it and choose the folder.");
        throw Failure(Error::InvalidData, std::format("The archive \"{}\" is damaged or of an unsupported kind. ({})", path_.filename().string(), reason));
    }
    const Utf8Locale locale_;
    const fs::path& path_;
    const Context& context_;
    ::archive* archive_;
    ::archive_entry* entry_ = nullptr;
    size_t entries_ = 0;
    std::vector<uint8_t> buffer_ = std::vector<uint8_t>(1u << 20);
};
} // namespace

bool looks_like_archive(const fs::path& path) {
    try {
        const Source f = open_file(path);
        uint8_t m[8]{};
        f->read(0, m, size_t(std::min<uint64_t>(sizeof m, f->size())));
        const auto is = [&](std::string_view s) { return std::memcmp(m, s.data(), s.size()) == 0; };
        return is("PK\x03\x04") || is("PK\x05\x06") || is("7z\xBC\xAF\x27\x1C") || is("Rar!\x1A\x07") || is("\x1F\x8B") || is("\xFD" "7zXZ") || is("BZh") || is("\x28\xB5\x2F\xFD") || is("MSCF");
    } catch (const Failure&) {
        return false;
    }
}

std::vector<Member> list_archive(const fs::path& path, const Context& context) {
    Reader reader(path, context);
    std::vector<Member> out;
    while (auto m = reader.next()) out.push_back(std::move(*m));
    return out;
}

std::vector<uint8_t> read_member(const fs::path& path, const std::string& member, size_t limit, const Context& context) {
    Reader reader(path, context);
    std::vector<uint8_t> out;
    while (const auto m = reader.next()) {
        if (m->path != member) continue;
        reader.content([&](std::span<const uint8_t> data) {
            out.insert(out.end(), data.begin(), data.begin() + std::ptrdiff_t(std::min(data.size(), limit - out.size())));
            return out.size() < limit;
        });
        break;
    }
    return out;
}

std::vector<FileEntry> unpack_members(const fs::path& path, const std::vector<Target>& targets, const fs::path& below, Stage stage, const Context& context) {
    std::map<std::string_view, const Target*> wanted;
    uint64_t total = 0, done = 0;
    for (const auto& t : targets) { wanted[t.member.path] = &t; total += t.member.size; }
    if (total > kMaxTotal) throw Failure(Error::InvalidData, "The archive is far larger than the game.");
    Reader reader(path, context);
    std::vector<FileEntry> out;
    std::set<std::string> written; // two names that differ only in case would hide one another later
    while (out.size() < wanted.size()) {
        const auto m = reader.next();
        if (!m) break;
        const auto it = wanted.find(m->path);
        if (it == wanted.end()) continue;
        const std::string& to = it->second->to;
        if (!written.insert(ascii_lower(to)).second) throw Failure(Error::InvalidData, std::format("Refusing this archive: \"{}\" is in it twice.", m->path));
        uint64_t size = 0;
        Hasher hasher;
        // Formats without a size in the listing stay below the general bound.
        const uint64_t listed = it->second->member.size, limit = listed ? listed : kMaxFile;
        write_new_file(below / to, [&](const Sink& sink) {
            reader.content([&](std::span<const uint8_t> data) {
                size += data.size();
                if (size > limit || (done += data.size()) > kMaxTotal) throw Failure(Error::InvalidData, std::format("Refusing this archive: \"{}\" is larger than it claims.", m->path));
                hasher.add(data);
                sink(data);
                context.report(stage, total ? std::min(1.0, double(done) / double(total)) : 0, to);
                return true;
            });
        });
        if (size != listed && listed) throw Failure(Error::InvalidData, std::format("The archive is damaged: \"{}\" is incomplete.", m->path));
        out.push_back({to, size, hasher.hex()});
    }
    if (out.size() < wanted.size()) throw Failure(Error::InvalidData, "The archive is damaged: files in its list are missing.");
    return out;
}
} // namespace xmn::installer::detail
