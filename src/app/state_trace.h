#pragma once
// A binary trace of the running level, one record per simulation step, for scripts/parity/compare-state.py. The same code runs in
// xmen-native and, inside the original under Wine, in the probe of scripts/reference; so it uses nothing but guest addresses.
//
// XMN_STATE_TRACE=FILE        records, see write_step()
// XMN_STATE_DUMP=N[,N...]     also writes FILE.N, all variables of the program (kDumpFirst to kDumpEnd) before step N
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace xmn::state_trace {
using Addr = uint32_t;
inline constexpr Addr kDumpFirst = 0x81f000, kDumpEnd = 0x4be1000;

template <class T> T at(Addr a) { T v; std::memcpy(&v, reinterpret_cast<const void*>(uintptr_t(a)), sizeof v); return v; }

// Calls the virtual function without arguments at this offset of the table; returns eax.
using Method = Addr (*)(Addr object, uint32_t offset);

struct Entity { uint32_t table, name, serial; float position[3]; };
struct Step {
    uint32_t mark, step, updates, random, booked, state, sub_state, level;
    float dt, health, player[3], camera[16];
    uint32_t entities;                            // so many Entity follow
};

inline bool is_entity(Addr object) {              // by the type information in front of the table of virtual functions
    const Addr table = object >= 0x10000 ? at<Addr>(object) : 0;
    if (table < 0x7aa004 || table >= 0x81e200) return false;
    const Addr locator = at<Addr>(table - 4);
    if (locator < 0x7aa000 || locator >= 0x81e200) return false;
    const Addr hierarchy = at<Addr>(locator + 16), list = at<Addr>(hierarchy + 12);
    for (uint32_t i = 0; i < at<uint32_t>(hierarchy + 8); ++i)
        if (!std::strcmp(reinterpret_cast<const char*>(uintptr_t(at<Addr>(at<Addr>(list + 4 * i)) + 8)), ".?AVzentity@@")) return true;
    return false;
}

inline void write_step(uint32_t step, Method method) {
    static const char* path = std::getenv("XMN_STATE_TRACE");
    if (!path) return;
    static std::FILE* file = std::fopen(path, "wb");
    if (!file) return;

    static const std::string dumps = [] {
        const char* steps = std::getenv("XMN_STATE_DUMP");
        return "," + std::string(steps ? steps : "") + ",";
    }();
    if (dumps.find("," + std::to_string(step) + ",") != std::string::npos)
        if (std::FILE* dump = std::fopen((std::string(path) + "." + std::to_string(step)).c_str(), "wb")) {
            std::fwrite(reinterpret_cast<const void*>(uintptr_t(kDumpFirst)), 1, kDumpEnd - kDumpFirst, dump);
            std::fclose(dump);
        }

    Step s{};
    s.mark = 0x50455453;                          // "STEP"
    s.step = step; s.updates = at<uint32_t>(0x4bdf17c); s.random = at<uint32_t>(0x4bdf178); s.booked = at<uint32_t>(0x49cf1fc);
    s.state = at<uint32_t>(0x8bdd3c); s.level = at<uint32_t>(0x8bd9fc); s.dt = at<float>(0x8c1908);
    const Addr game = s.state == 0 ? at<Addr>(0x822e40) : 0, sub = game ? at<Addr>(game + 8) : 0, level = game ? at<Addr>(game + 0xc) : 0;
    s.sub_state = sub ? at<uint32_t>(sub) : 0;
    const Addr slot = level ? at<Addr>(level + 0xac) : 0, player = slot ? at<Addr>(slot + 0xd4) : 0;
    const auto place = [&](Addr object, float* to) {
        if (!at<uint32_t>(object + 0x14) && !at<uint32_t>(object + 0x18) && !at<uint32_t>(object + 0x20)) return;
        if (const Addr p = method(object, 0x34); p >= 0x10000) std::memcpy(to, reinterpret_cast<const void*>(uintptr_t(p)), 12);
    };
    if (player) {
        s.health = at<float>(player + 0xd8);
        place(player, s.player);
        const Addr camera = at<Addr>(0x8bdd48), node = camera ? at<Addr>(camera + 0x20) : 0, view = node ? at<Addr>(node + 0x38) : 0;
        if (view) std::memcpy(s.camera, reinterpret_cast<const void*>(uintptr_t(view + 0xc0)), sizeof s.camera);
    }
    const long begin = std::ftell(file);
    std::fwrite(&s, sizeof s, 1, file);
    if (!player) return;
    const Addr head = level + 0x80;
    uint32_t guard = 0;
    for (Addr n = at<Addr>(head); n && n != head && ++guard < 20000; n = at<Addr>(n)) {
        if (!is_entity(n - 4)) continue;
        Entity e{at<uint32_t>(n - 4), at<uint32_t>(n - 4 + 0xc), at<uint32_t>(n - 4 + 0x10), {}};
        place(n - 4, e.position);
        std::fwrite(&e, sizeof e, 1, file);
        ++s.entities;
    }
    std::fseek(file, begin, SEEK_SET);
    std::fwrite(&s, sizeof s, 1, file);
    std::fseek(file, 0, SEEK_END);
}
} // namespace xmn::state_trace
