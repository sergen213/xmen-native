// Reads the running level; docs/campaign-testing.md.
#include "game/world.h"
#include "game/internal.h"
#include <algorithm>
#include <cmath>
#include <format>
#include <unordered_map>
#include <unordered_set>

namespace xmn::game {
float length(Vec v) { return std::sqrt(dot(v, v)); }
float flat_distance(Vec a, Vec b) { return std::hypot(a.x - b.x, a.z - b.z); }

uint32_t name_hash(std::string_view text) {
    uint32_t h = 0;
    for (char c : text) {
        if (c >= 'a' && c <= 'z') c -= 32;
        h = (h << 4) + uint8_t(c);
        if (const uint32_t top = h & 0xf0000000) h = (h ^ top >> 24) & ~top;
    }
    return h;
}

namespace {
using guest::addr;
bool readable(addr a) { return a >= 0x10000 && a < 0xfffff000; }

std::string_view interned(std::string_view text) {
    static std::unordered_set<std::string> texts;
    return *texts.emplace(text).first;
}

// Microsoft's type information, found one word before a table of virtual functions.
struct Type {
    std::string_view name;
    std::vector<std::pair<std::string_view, uint32_t>> bases; // with their place in the object
    uint32_t place = 0;                           // of this table in the object
    int base(std::string_view wanted) const {
        for (const auto& [n, at] : bases) if (n == wanted) return int(at);
        return -1;
    }
};
std::string_view type_name(addr descriptor) {     // ".?AVxmenTrigger@@"
    std::string_view s = guest::ptr<char>(descriptor + 8);
    if (s.starts_with(".?AV")) s.remove_prefix(4);
    if (s.ends_with("@@")) s.remove_suffix(2);
    return s;
}
const Type* type_of(addr object) {
    static std::unordered_map<addr, Type> known;
    const addr table = readable(object) ? global<addr>(object) : 0;
    if (table < 0x7aa000 || table >= 0x81e200) return nullptr; // the read-only data
    const auto it = known.find(table);
    if (it != known.end()) return it->second.name.empty() ? nullptr : &it->second;
    Type& t = known[table];
    const addr locator = global<addr>(table - 4);
    if (locator < 0x7aa000 || locator >= 0x81e200) return nullptr;
    t.place = global<uint32_t>(locator + 4);
    t.name = type_name(global<addr>(locator + 12));
    const addr hierarchy = global<addr>(locator + 16), list = global<addr>(hierarchy + 12);
    for (uint32_t i = 0; i < global<uint32_t>(hierarchy + 8); ++i) {
        const addr base = global<addr>(list + 4 * i);
        t.bases.emplace_back(type_name(global<addr>(base)), global<uint32_t>(base + 8));
    }
    return &t;
}

addr method(addr object, uint32_t offset) { return global<addr>(global<addr>(object) + offset); }

// Guest calls hand back floating point numbers in a processor register; this stores the result: (function, this, argument, float*).
float call_float(addr object, uint32_t offset, uint32_t argument) {
    static const addr code = place_code("55 89e5 8b4d0c ff7510 ff5508 8b4514 d918 89ec 5d c3");
    static const addr out = guest::alloc(16);
    guest::call(code, {method(object, offset), object, argument, out});
    return global<float>(out);
}

Vec vec_at(addr a) { return {global<float>(a), global<float>(a + 4), global<float>(a + 8)}; }
Frame frame_at(addr a) { return {vec_at(a), vec_at(a + 16), vec_at(a + 32)}; }

Thing read_thing(addr object, const Type& type) {
    static const addr matrix = (guest::alloc(0x60) + 31) & ~31u;
    Thing t;
    t.address = object; t.name = global<uint32_t>(object + 0xc); t.serial = global<uint32_t>(object + 0x10); t.kind = type.name;
    const bool placed = global<uint32_t>(object + 0x18) || global<uint32_t>(object + 0x14) || global<uint32_t>(object + 0x20);
    if (!placed) return t;
    if (const addr at = guest::thiscall(method(object, 0x34), object); readable(at)) t.position = vec_at(at);
    if (const int at = type.base("xmenDamageableInterface"); at >= 0) {
        const addr d = object + uint32_t(at);
        t.has_health = true;
        t.health = call_float(d, 4, 0);
        t.max_health = call_float(d, 8, 0);
        t.dead = guest::thiscall(method(d, 0x14), d) != 0;
    }
    t.targetable = type.base("xmenTargetable") >= 0;
    if (type.base("xmenAIEntity") >= 0 || type.base("xmenCharacter") >= 0) {
        std::memset(guest::ptr(matrix), 0, 0x40);
        guest::thiscall(method(object, 0x38), object, {matrix});
        t.axes = frame_at(matrix);
    }
    if (type.base("xmenAIEntity") >= 0) {
        t.team = global<int>(object + 0x514);
        if (const addr tasks = global<addr>(object + 0x4e4)) t.task = global<int>(tasks + 4);
        if (const addr kind = global<addr>(object + 0x4d0); readable(kind)) t.brain = interned(guest::ptr<char>(kind + 0x80));
    }
    return t;
}

// The mission's own program is an object of a class xmen<Level>DLL_Mission with its state at +4. Only its update function knows
// where it is: the entity "funcUpdate" (hash 0x8a03ca5) calls it, and it starts with mov ecx, [address of the object].
int mission_step(addr level) {
    const addr function = guest::thiscall(0x43abd0, level + 0x38, {0x8a03ca5}), code = function ? global<addr>(function + 0x2c) : 0;
    if (code < 0x401000 || code >= 0x7a5000) return -1;
    for (addr a = code; a < code + 16; ++a)
        if (global<uint8_t>(a) == 0x8b && global<uint8_t>(a + 1) == 0x0d)
            if (const addr mission = global<addr>(global<addr>(a + 2))) return global<int>(mission + 4);
    return -1;
}

World read(bool everything) {
    World w;
    w.step = step();
    w.state = [] {
        for (const std::string_view s : {"start", "menu", "movie", "loading", "play", "cutscene", "pause", "message", "failed"}) if (in_state(s)) return s;
        return std::string_view{};
    }();
    w.level = global<int>(at::level);
    w.character = global<uint32_t>(at::character);
    if (global<uint32_t>(at::state) != 0) return w;
    const addr game = global<addr>(at::state_table + 16), level = game ? global<addr>(game + 0xc) : 0, slot = level ? global<addr>(level + 0xac) : 0;
    const addr player = slot ? global<addr>(slot + 0xd4) : 0;
    const Type* type = type_of(player);
    if (!type) return w;
    w.valid = true;
    w.player = read_thing(player, *type);
    if (type->base("xmenWolverine") >= 0) {
        w.power = global<float>(player + 0xf30);
        w.power_on = global<uint8_t>(player + 0xf34) != 0;
        w.can_heal = guest::thiscall(0x5db6d0, player) != 0;
    }
    w.mission_step = mission_step(level);
    if (const addr camera = global<addr>(at::camera)) {
        const addr node = global<addr>(camera + 0x20), view = node ? global<addr>(node + 0x38) : 0;
        if (view) { w.view = frame_at(view + 0xc0); w.camera = vec_at(view + 0xf0); }
    }
    if (const addr manager = global<addr>(0x8cad90)) {
        const addr list = global<addr>(manager + 0x28);
        for (uint32_t i = 0; list && i < global<uint32_t>(manager + 0x2c); ++i)
            if (const addr g = global<addr>(list + 4 * i)) w.goals.push_back({global<uint32_t>(g), global<uint32_t>(g + 4), global<uint32_t>(g + 0xc), global<uint32_t>(g + 8) == 0xa69e3f4});
        w.mission_state = global<uint32_t>(manager + 0x5c);
        const auto required = [](const Goal& g) { return g.required && g.mission(); };
        w.won = std::ranges::any_of(w.goals, required) && std::ranges::all_of(w.goals, [&](const Goal& g) { return !required(g) || g.complete(); });
    }
    if (!everything) return w;

    std::unordered_map<addr, int> marked;
    static const addr place = guest::alloc(16);
    for (uint32_t i = 0; i < std::min(global<uint32_t>(0x8dddb8), 128u); ++i) {
        const addr mark = global<addr>(0x8ddbb8 + 4 * i);
        const Type* t = type_of(mark);
        if (!t || !(guest::thiscall(method(mark, 4), mark) & 0xff)) continue;
        Mark m;
        m.kind = int(guest::thiscall(method(mark, 8), mark));
        m.objective = t->base("xmenObjectiveRadarBlip") >= 0;
        if (const int at = t->base("zentity"); at >= 0) { m.owner = mark - t->place; marked[m.owner] = m.kind; }
        global<uint32_t>(place) = global<uint32_t>(place + 4) = global<uint32_t>(place + 8) = 0;
        guest::thiscall(method(mark, 0), mark, {place});
        m.position = vec_at(place);
        w.marks.push_back(m);
    }
    const addr head = level + 0x80;               // all objects of the level, linked through +4
    size_t guard = 0;
    for (addr node = global<addr>(head); node && node != head && ++guard < 20000; node = global<addr>(node)) {
        const addr object = node - 4;
        const Type* t = object == player ? nullptr : type_of(object);
        if (!t || t->base("zentity") < 0) continue;
        w.things.push_back(read_thing(object, *t));
        if (const auto it = marked.find(object); it != marked.end()) w.things.back().radar = it->second;
    }
    return w;
}
} // namespace

World read_world() { return read(true); }
World read_player() { return read(false); }

const Thing* World::find(uint32_t name) const {
    const Thing* any = nullptr;
    for (const Thing& t : things) if (t.name == name) { if (!t.dead) return &t; if (!any) any = &t; }
    return any;
}
const Goal* World::goal(uint32_t name) const {
    const auto it = std::ranges::find(goals, name, &Goal::name);
    return it == goals.end() ? nullptr : &*it;
}

std::string describe(const World& w, std::string_view kinds) {
    std::string out;
    const auto line = [&](const Thing& t) {
        out += std::format("{} {:07x} #{} at {:.1f} {:.1f} {:.1f}", t.kind, t.name, t.serial, t.position.x, t.position.y, t.position.z);
        if (t.has_health) out += std::format(" health {:.0f}/{:.0f}{}", t.health, t.max_health, t.dead ? " dead" : "");
        if (!t.brain.empty()) out += std::format(" brain {} team {}", t.brain, t.team);
        if (t.radar >= 0) out += std::format(" radar {}", t.radar);
        out += '\n';
    };
    out += std::format("camera {:.1f} {:.1f} {:.1f} looks {:.2f} {:.2f} {:.2f}, mission step {}\n", w.camera.x, w.camera.y, w.camera.z, w.view.forward.x, w.view.forward.y, w.view.forward.z, w.mission_step);
    line(w.player);
    for (const Goal& g : w.goals) out += std::format("goal {:07x} type {:07x} state {:07x}{}\n", g.name, g.type, g.state, g.required ? " required" : "");
    for (const Mark& m : w.marks) out += std::format("mark {}{} at {:.1f} {:.1f} {:.1f}\n", m.kind, m.objective ? " objective" : "", m.position.x, m.position.y, m.position.z);
    for (const Thing& t : w.things) if (kinds.empty() || kinds.contains(t.kind)) line(t);
    return out;
}
} // namespace xmn::game
