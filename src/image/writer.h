#pragma once
// Where start values are written to: the program's own range (XMN_IMAGE=own), or a shadow of it to compare with the loaded
// program. The values are declared beside their use (image/start.h).
#include "runtime/guest.h"
#include <array>
#include <cstdint>
#include <cstring>
#include <map>
#include <span>
#include <string_view>
#include <vector>

namespace xmn::image {
using guest::addr;
struct Table;
struct Library;
struct Method;

inline constexpr addr kBase = 0x400000;                 // where the program stood; its data keep their addresses
inline constexpr uint32_t kSize = 0x47e2000;

struct Range { addr at; uint32_t size; };
struct Difference { addr at; uint32_t size; const char* reason; }; // where the own values are meant to differ from the program's
struct Entry { addr at; const void* key; const char* name; }; // a word of a class table, and the function it names
struct Bound {                                          // the addresses under which each function is bound
    std::multimap<const void*, addr> keys;
    std::multimap<std::string_view, addr> names;
    std::vector<addr> at(const void* key, const char* name) const {
        std::vector<addr> out;
        const auto take = [&](auto range) { for (auto i = range.first; i != range.second; ++i) out.push_back(i->second); };
        if (name) take(names.equal_range(name));
        else take(keys.equal_range(key));
        return out;
    }
};

class Writer {
public:
    // memory: what stands for the address kBase, the program's memory itself or a picture of it to compare with.
    Writer(uint8_t* memory, const Bound& bound) : memory_(memory), bound_(bound) {}

    void put(addr at, const void* data, uint32_t size) { std::memcpy(area(at, size), data, size); }
    std::span<uint8_t> block(addr at, uint32_t size) { return {area(at, size), size}; } // for computed contents
    void differs(addr at, uint32_t size, const char* reason) { differences_.push_back({at, size, reason}); }

    const std::vector<Range>& ranges() const { return ranges_; }
    const std::vector<Difference>& differences() const { return differences_; }
    const std::vector<Entry>& entries() const { return entries_; }

private:
    friend struct Table;
    friend struct Library;
    addr function(const Method&, addr table, uint32_t index);
    uint8_t* area(addr at, uint32_t size) {
        ranges_.push_back({at, size});
        return memory_ + (at - kBase);
    }

    uint8_t* memory_;
    const Bound& bound_;
    std::vector<Range> ranges_;
    std::vector<Difference> differences_;
    std::vector<Entry> entries_;
};
} // namespace xmn::image
