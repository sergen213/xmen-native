// The registry, kept in a file in the format that regedit exports, so that settings can be moved from and to Windows.
#include "core/atomic_file.h"
#include "win32/internal.h"
#include <charconv>
#include <fstream>
#include <map>
#include <mutex>
#include <strings.h>
#include <vector>

namespace xmn::win32 {
namespace {
// NOLINTNEXTLINE(bugprone-suspicious-stringview-data-usage): compares no more than the shorter text has
struct Less { using is_transparent = void; bool operator()(std::string_view a, std::string_view b) const { const int c = strncasecmp(a.data(), b.data(), std::min(a.size(), b.size())); return c ? c < 0 : a.size() < b.size(); } };
struct Value { uint32_t type = 1; std::string data; };         // text includes the terminating NUL, in code page 1252
using Key = std::map<std::string, Value, Less>;
std::mutex g_mutex;
std::map<std::string, Key, Less> g_keys;                       // "HKCU\Software\..."
std::filesystem::path g_file;
bool g_dirty = false;

class KeyObject final : public Object { public: explicit KeyObject(std::string p) : path(std::move(p)) {} std::string path; };

constexpr std::pair<uint32_t, const char*> kRoots[] = {{0x80000000, "HKCR"}, {0x80000001, "HKCU"}, {0x80000002, "HKLM"}, {0x80000003, "HKU"}};
constexpr std::pair<const char*, const char*> kLong[] = {{"HKCR", "HKEY_CLASSES_ROOT"}, {"HKCU", "HKEY_CURRENT_USER"}, {"HKLM", "HKEY_LOCAL_MACHINE"}, {"HKU", "HKEY_USERS"}};

std::string path_of(uint32_t key, const char* sub) {
    std::string p;
    for (auto [h, name] : kRoots) if (h == key) p = name;
    if (p.empty()) { auto o = handles().as<KeyObject>(key); if (!o) return {}; p = o->path; }
    if (sub && *sub) { p += '\\'; p += to_utf8(sub); }
    while (p.ends_with('\\')) p.pop_back();
    return p;
}
bool exists(const std::string& path) { // a parent of an existing key exists too
    const auto it = g_keys.lower_bound(path);
    if (it == g_keys.end()) return false;
    return it->first.size() >= path.size() && strncasecmp(it->first.data(), path.data(), path.size()) == 0 && (it->first.size() == path.size() || it->first[path.size()] == '\\');
}
std::string quote(std::string_view s) { std::string r = "\""; for (char c : s) { if (c == '"' || c == '\\') r += '\\'; r += c; } return r + '"'; }
bool unquote(std::string_view& s, std::string& out) {
    if (!s.starts_with('"')) return false;
    size_t i = 1;
    for (; i < s.size() && s[i] != '"'; ++i) { if (s[i] == '\\' && i + 1 < s.size()) ++i; out += s[i]; }
    if (i >= s.size()) return false;
    s.remove_prefix(i + 1);
    return true;
}
std::string text_of() {
    std::string out = "Windows Registry Editor Version 5.00\n";
    for (const auto& [path, key] : g_keys) {
        const auto cut = path.find('\\');
        std::string root = path.substr(0, cut);
        for (auto [s, l] : kLong) if (root == s) root = l;
        out += "\n[" + root + (cut == path.npos ? "" : path.substr(cut)) + "]\n";
        for (const auto& [name, v] : key) {
            out += name.empty() ? "@" : quote(name);
            if (v.type == 4 && v.data.size() == 4) { uint32_t n; std::memcpy(&n, v.data.data(), 4); out += std::format("=dword:{:08x}\n", n); }
            else if (v.type == 1) out += "=" + quote(to_utf8(std::string_view(v.data.c_str()))) + "\n";
            else { out += std::format("=hex({:x}):", v.type); for (size_t i = 0; i < v.data.size(); ++i) out += std::format("{}{:02x}", i ? "," : "", uint8_t(v.data[i])); out += '\n'; }
        }
    }
    return out;
}
void flush_locked() {
    if (!g_dirty || g_file.empty()) return;
    if (write_file_atomic(g_file, text_of())) g_dirty = false;
    else log::error(Cat::Compat, "the registry file {} cannot be written", g_file.string());
}

uint32_t open(uint32_t key, const char* sub, uint32_t* out, bool create, uint32_t* disposition) {
    const std::string path = path_of(key, sub);
    if (!out) return 87;
    *out = 0;
    if (path.empty()) return 6;
    std::lock_guard l(g_mutex);
    const bool there = exists(path);
    if (!there && !create) return 2;
    if (!there) { g_keys[path]; g_dirty = true; }
    if (disposition) *disposition = there ? 2 : 1;
    *out = handles().add(new KeyObject(path));
    return 0;
}
uint32_t RegOpenKeyA(uint32_t key, const char* sub, uint32_t* out) { return open(key, sub, out, false, nullptr); }
uint32_t RegOpenKeyExA(uint32_t key, const char* sub, uint32_t, uint32_t, uint32_t* out) { return open(key, sub, out, false, nullptr); }
uint32_t RegCreateKeyA(uint32_t key, const char* sub, uint32_t* out) { return open(key, sub, out, true, nullptr); }
uint32_t RegCreateKeyExA(uint32_t key, const char* sub, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t* out, uint32_t* disposition) { return open(key, sub, out, true, disposition); }
uint32_t RegCloseKey(uint32_t key) {
    if (key >= 0x80000000) return 0;
    { std::lock_guard l(g_mutex); flush_locked(); }
    return handles().close(key) ? 0 : 6;
}
uint32_t RegSetValueExA(uint32_t key, const char* name, uint32_t, uint32_t type, const char* data, uint32_t bytes) {
    const std::string path = path_of(key, nullptr);
    if (path.empty()) return 6;
    std::string content(data, data ? bytes : 0);
    if (type == 1 && !content.ends_with('\0')) content += '\0';
    std::lock_guard l(g_mutex);
    Value& v = g_keys[path][name ? to_utf8(name) : ""];
    if (v.type == type && v.data == content) return 0;
    v = {type, std::move(content)};
    g_dirty = true;
    return 0;
}
uint32_t RegQueryValueExA(uint32_t key, const char* name, uint32_t, uint32_t* type, char* data, uint32_t* bytes) {
    const std::string path = path_of(key, nullptr);
    if (path.empty()) return 6;
    std::lock_guard l(g_mutex);
    const auto k = g_keys.find(path);
    if (k == g_keys.end()) return 2;
    const auto v = k->second.find(name ? to_utf8(name) : "");
    if (v == k->second.end()) { log::trace(Cat::Compat, "no registry value {} {}", path, name ? name : ""); return 2; }
    if (type) *type = v->second.type;
    if (!bytes) return data ? 87 : 0;
    const uint32_t room = *bytes, size = uint32_t(v->second.data.size());
    *bytes = size;
    if (!data) return 0;
    if (room < size) return 234;
    std::memcpy(data, v->second.data.data(), size); // NOLINT(bugprone-not-null-terminated-result): a stored text includes its terminating NUL
    return 0;
}
uint32_t RegDeleteValueA(uint32_t key, const char* name) {
    const std::string path = path_of(key, nullptr);
    std::lock_guard l(g_mutex);
    const auto k = g_keys.find(path);
    if (k == g_keys.end() || !k->second.erase(name ? to_utf8(name) : "")) return 2;
    g_dirty = true;
    return 0;
}
uint32_t SHDeleteKeyA(uint32_t key, const char* sub) {
    const std::string path = path_of(key, sub);
    if (path.find('\\') == path.npos) return 5;              // never a whole root
    std::lock_guard l(g_mutex);
    if (!exists(path)) return 2;
    std::erase_if(g_keys, [&](const auto& k) { return k.first.size() >= path.size() && strncasecmp(k.first.data(), path.data(), path.size()) == 0 && (k.first.size() == path.size() || k.first[path.size()] == '\\'); });
    g_dirty = true;
    return 0;
}
} // namespace

bool load_registry(const std::filesystem::path& file) {
    std::lock_guard l(g_mutex);
    g_file = file;
    g_keys.clear();
    g_dirty = false;
    std::ifstream in(file, std::ios::binary);
    if (!in) return false;
    Key* key = nullptr;
    for (std::string line; std::getline(in, line);) {
        while (line.ends_with('\r') || line.ends_with(' ')) line.pop_back();
        std::string_view s(line);
        if (s.starts_with('[') && s.ends_with(']')) {
            std::string path(s.substr(1, s.size() - 2));
            for (auto [shorter, longer] : kLong) if (path.starts_with(longer)) path.replace(0, std::strlen(longer), shorter);
            key = &g_keys[path];
            continue;
        }
        std::string name;
        if (!key || s.empty() || (s[0] == '@' ? (s.remove_prefix(1), false) : !unquote(s, name)) || !s.starts_with('=')) continue;
        s.remove_prefix(1);
        Value v;
        if (std::string text; unquote(s, text)) v.data = to_cp1252(text) + '\0';
        else if (s.starts_with("dword:")) {
            uint32_t n = 0;
            std::from_chars(s.data() + 6, s.data() + s.size(), n, 16);
            v.type = 4; v.data.assign(reinterpret_cast<char*>(&n), 4);
        } else if (s.starts_with("hex")) {
            v.type = 3;
            if (s.size() > 4 && s[3] == '(') std::from_chars(s.data() + 4, s.data() + s.size(), v.type, 16);
            for (size_t i = s.find(':'); i != s.npos && i + 2 < s.size() + 0 && i + 1 < s.size(); i = s.find(',', i + 1)) { uint8_t b = 0; std::from_chars(s.data() + i + 1, s.data() + s.size(), b, 16); v.data += char(b); }
        } else continue;
        (*key)[name] = std::move(v);
    }
    return true;
}
void set_registry_dword(std::string_view key, std::string_view name, uint32_t value) {
    std::lock_guard l(g_mutex);
    g_keys[std::string(key)][std::string(name)] = {4, std::string(reinterpret_cast<char*>(&value), 4)};
    g_dirty = true;
}
void set_registry_text(std::string_view key, std::string_view name, std::string_view value) {
    std::lock_guard l(g_mutex);
    g_keys[std::string(key)][std::string(name)] = {1, to_cp1252(value) + '\0'};
    g_dirty = true;
}
std::string registry_text(std::string_view key, std::string_view name, std::string_view fallback) {
    std::lock_guard l(g_mutex);
    const auto k = g_keys.find(key);
    if (k == g_keys.end()) return std::string(fallback);
    const auto v = k->second.find(name);
    if (v == k->second.end()) return std::string(fallback);
    if (v->second.type == 4 && v->second.data.size() == 4) { uint32_t n; std::memcpy(&n, v->second.data.data(), 4); return std::to_string(n); }
    return to_utf8(std::string_view(v->second.data.c_str()));
}
void flush_registry() { std::lock_guard l(g_mutex); flush_locked(); }

void register_registry() {
    constexpr const char* a = "advapi32";
    XMN_EXPORT(a, RegOpenKeyA); XMN_EXPORT(a, RegOpenKeyExA); XMN_EXPORT(a, RegCreateKeyA); XMN_EXPORT(a, RegCreateKeyExA); XMN_EXPORT(a, RegCloseKey);
    XMN_EXPORT(a, RegSetValueExA); XMN_EXPORT(a, RegQueryValueExA); XMN_EXPORT(a, RegDeleteValueA); XMN_EXPORT("shlwapi", SHDeleteKeyA);
}
} // namespace xmn::win32
