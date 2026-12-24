#include "editor/write.h"

#include "editor/picture.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <functional>

namespace xmn::editor {
using namespace formats;

namespace {
template <class T> void patch(Blob& data, std::size_t offset, const std::optional<T>& value) {
    if (value) std::memcpy(&data[offset], &*value, sizeof(T));
}
std::string no_such(std::string_view what, Target t) { return std::format("there is no {} 0x{:08x} ({}) in this file", what, t.id, t.copy); }
} // namespace

Writer& Writer::text(std::string_view text, std::size_t field) {
    text = text.substr(0, field - 1);
    out.insert(out.end(), text.begin(), text.end());
    out.resize(out.size() + field - text.size());
    return *this;
}

// ---- chunks ----------------------------------------------------------------------------------------------------------
Result<Parts> read_parts(Bytes data) {
    const auto list = split_chunks(data);
    if (!list) return std::unexpected(list.error());
    Parts parts;
    parts.reserve(list->chunks.size());
    for (const auto& [name, body] : list->chunks) parts.push_back({name, {body.begin(), body.end()}});
    return parts;
}
Result<Parts> read_parts(Bytes file, std::uint32_t outer) {
    const auto container = open_container(file, outer);
    if (!container) return std::unexpected(container.error());
    return read_parts(container->body);
}
Blob write_parts(const Parts& parts) {
    Writer w;
    std::size_t size = 0;
    for (const auto& p : parts) size += p.data.size() + 8;
    w.out.reserve(size);
    for (const auto& p : parts) w.chunk(p.tag, p.data);
    return std::move(w.out);
}
Blob write_parts(const Parts& parts, std::uint32_t outer) {
    Writer w;
    const auto start = w.open(outer);
    for (const auto& p : parts) w.chunk(p.tag, p.data);
    w.close(start);
    return std::move(w.out);
}
Part* find_part(Parts& parts, std::uint32_t name) {
    const auto it = std::ranges::find(parts, name, &Part::tag);
    return it == parts.end() ? nullptr : &*it;
}

// ---- textures --------------------------------------------------------------------------------------------------------
Result<std::vector<Picture>> make_levels(const Image& image, PixelFormat format) {
    if (!std::has_single_bit(image.width) || !std::has_single_bit(image.height)) return fail("a texture of {}x{} has no power of two as side", image.width, image.height);
    std::vector<Picture> levels;
    Image level = image;
    for (;;) {
        levels.push_back(compress(level, format));
        if (level.width == 1 && level.height == 1) return levels;
        level = half_size(level);
    }
}

PixelFormat format_for(const Image& image) {
    for (std::size_t i = 3; i < image.rgba.size(); i += 4)
        if (image.rgba[i] < 250) return PixelFormat::Dxt5;
    return PixelFormat::Dxt1;
}

Result<Blob> write_xpr(const std::vector<Picture>& levels) {
    if (levels.empty()) return fail("a texture needs pixels");
    const auto format = levels[0].format;
    const std::uint32_t code = format == PixelFormat::Dxt1 ? 0x0c : format == PixelFormat::Dxt3 ? 0x0e : format == PixelFormat::Dxt5 ? 0x0f : 0;
    if (!code) return fail("the program reads only DXT pictures here, not {}", format_name(format));
    if (!std::has_single_bit(levels[0].width) || !std::has_single_bit(levels[0].height) || levels.size() > 13) return fail("the texture has an unusable size");
    constexpr std::uint32_t header = 2048;
    Writer w;
    w.put(tag("XPR0")).put(std::uint32_t{0}).put(header);
    w.put(std::uint32_t{0x00040001}).put(std::uint32_t{0}).put(std::uint32_t{0}); // a texture with one user
    w.put(static_cast<std::uint32_t>(0x29 | code << 8 | levels.size() << 16 | std::countr_zero(levels[0].width) << 20 | std::countr_zero(levels[0].height) << 24));
    w.put(std::uint32_t{0}).put(~std::uint32_t{0});
    w.out.resize(header, 0xad);
    for (const auto& level : levels) {
        if (level.format != format) return fail("the levels differ in their format");
        w.bytes(level.pixels);
    }
    w.out.resize((w.out.size() + 2047) / 2048 * 2048, 0xad);
    const auto total = static_cast<std::uint32_t>(w.out.size());
    std::memcpy(&w.out[4], &total, 4);
    return std::move(w.out);
}

namespace {
Result<Blob> write_txpr(const std::vector<Picture>& levels, std::uint32_t flag) {
    const auto xpr = write_xpr(levels);
    if (!xpr) return std::unexpected(xpr.error());
    Writer w;
    w.put(flag).bytes(*xpr);
    return std::move(w.out);
}

// Calls `change` for each texture, through all kinds of parents. It returns an error text, or nullopt to go on.
using TextureVisitor = std::function<std::optional<std::string>(Blob& txrc)>;
std::optional<std::string> visit_textures(Blob& data, bool& changed, const TextureVisitor& visit) {
    auto parts = read_parts(data);
    if (!parts) return parts.error();
    for (auto& part : *parts) {
        std::optional<std::string> done;
        if (part.tag == tag("TXRC")) done = visit(part.data), changed |= done && done->empty();
        else if (part.tag == tag("MODL") || part.tag == tag("UAST") || part.tag == tag("UMTL") || part.tag == tag("UFNT")) done = visit_textures(part.data, changed, visit);
        if (!done) continue;
        if (changed) data = write_parts(*parts);
        return done;
    }
    return std::nullopt;
}
} // namespace

Result<Blob> write_texture(std::uint32_t id, std::string_view name, const std::vector<Picture>& levels) {
    const auto pixels = write_txpr(levels, 0);
    if (!pixels) return pixels;
    Writer header;
    header.put(id).put(static_cast<std::uint16_t>(levels[0].width)).put(static_cast<std::uint16_t>(levels[0].height));
    header.put(std::uint32_t{0}).put(std::uint32_t{0}).put(std::uint32_t{0}).text(name, 32);
    Writer w;
    w.chunk(tag("TXRH"), header.out).chunk(tag("TXPR"), *pixels);
    return std::move(w.out);
}

std::string replace_texture(Blob& file, Target target, const std::vector<Picture>& levels) {
    const std::uint32_t outer = file.size() >= 4 ? Reader(file).u32() : 0;
    if (outer != tag("FORM") && outer != tag("FMDL") && outer != tag("ULIB")) return "the editor cannot change the textures of this kind of file";
    const auto container = open_container(file, outer);
    if (!container) return container.error();
    Blob body(container->body.begin(), container->body.end());
    std::uint32_t seen = 0;
    bool changed = false;
    const auto done = visit_textures(body, changed, [&](Blob& txrc) -> std::optional<std::string> {
        auto parts = read_parts(txrc);
        if (!parts) return parts.error();
        Part* header = find_part(*parts, tag("TXRH"));
        if (!header || header->data.size() < 8 || Reader(header->data).u32() != target.id || seen++ != target.copy) return std::nullopt;
        std::uint32_t flag = 0, width = 0, height = 0;
        if (const Part* old = find_part(*parts, tag("TXPR")); old && old->data.size() >= 32) {
            flag = Reader(old->data).u32();
            const std::uint32_t format = Reader(old->data, 28).u32();
            width = 1u << (format >> 20 & 15), height = 1u << (format >> 24 & 15);
        }
        auto pixels = write_txpr(levels, flag);
        if (!pixels) return pixels.error();
        if (levels[0].width != width || levels[0].height != height) { // some headers differ from their pixels in the original too
            patch(header->data, 4, std::optional(static_cast<std::uint16_t>(levels[0].width)));
            patch(header->data, 6, std::optional(static_cast<std::uint16_t>(levels[0].height)));
        }
        const Part kept = *header;
        *parts = {kept, {tag("TXPR"), std::move(*pixels)}};
        txrc = write_parts(*parts);
        return "";
    });
    if (!done) return no_such("texture", target);
    if (!done->empty()) return *done;
    Writer w;
    w.chunk(outer, body);
    file = std::move(w.out);
    return {};
}

std::string change_material(Blob& txr, Target target, const MaterialChange& change) {
    auto parts = read_parts(txr, tag("FORM"));
    if (!parts) return parts.error();
    std::uint32_t seen = 0;
    for (auto& list : *parts) {
        if (list.tag != tag("SMTL")) continue;
        auto materials = read_parts(list.data);
        if (!materials) return materials.error();
        for (auto& material : *materials) {
            if (material.tag != tag("MTL2")) continue;
            auto body = read_parts(material.data);
            if (!body) return body.error();
            Part* data = find_part(*body, tag("MTLD"));
            if (!data || data->data.size() < 16 || Reader(data->data, 8).u32() != target.id || seen++ != target.copy) continue;
            if (change.color && data->data.size() < 20) return "this material has no colour that could be changed";
            patch(data->data, 12, change.texture);
            patch(data->data, 16, change.color);
            material.data = write_parts(*body);
            list.data = write_parts(*materials);
            txr = write_parts(*parts, tag("FORM"));
            return {};
        }
    }
    return no_such("material", target);
}

// ---- records of a scene ----------------------------------------------------------------------------------------------
namespace {
struct Place {
    std::uint32_t outer = 0; // chunk with the records, 0: they are at the top of the file
    std::uint32_t item = 0, record = 0; // the chunk of the thing and the one in it with its values, 0: the thing itself
    std::size_t id = 0, size = 0;
};
constexpr Place instance_place{0, tag("TGIN"), tag("TGIH"), 72, 112};
constexpr Place light_place{tag("ZLIT"), tag("LITO"), 0, 0, 68};
constexpr Place point_place{0, tag("SDPT"), 0, 8, 48};
constexpr Place particle_place{0, tag("ZPEI"), tag("ZPID"), 4, 80};

enum class Action { Change, Remove, Copy };
// Finds the record and lets `change` write into it. A copy goes behind its original.
std::string edit_record(Blob& file, const Place& place, std::string_view what, Target target, Action action, const std::function<void(Blob&)>& change) {
    auto top = read_parts(file, tag("FORM"));
    if (!top) return top.error();
    std::uint32_t seen = 0;
    const auto in_list = [&](Parts& list) -> std::optional<std::string> {
        for (std::size_t i = 0; i < list.size(); ++i) {
            if (list[i].tag != place.item) continue;
            Parts inner;
            Blob* record = &list[i].data;
            if (place.record) {
                auto parts = read_parts(list[i].data);
                if (!parts) return parts.error();
                inner = std::move(*parts);
                Part* found = find_part(inner, place.record);
                if (!found) continue;
                record = &found->data;
            }
            if (record->size() < place.size || Reader(*record, place.id).u32() != target.id || seen++ != target.copy) continue;
            if (action == Action::Remove) {
                list.erase(list.begin() + static_cast<std::ptrdiff_t>(i));
                return "";
            }
            const Part original = list[i];
            change(*record);
            if (place.record) list[i].data = write_parts(inner);
            if (action == Action::Copy) list.insert(list.begin() + static_cast<std::ptrdiff_t>(i), original);
            return "";
        }
        return std::nullopt;
    };
    std::optional<std::string> done;
    if (!place.outer) done = in_list(*top);
    else
        for (auto& part : *top) {
            if (part.tag != place.outer || done) continue;
            auto list = read_parts(part.data);
            if (!list) return list.error();
            done = in_list(*list);
            if (done && done->empty()) part.data = write_parts(*list);
        }
    if (!done) return no_such(what, target);
    if (done->empty()) file = write_parts(*top, tag("FORM"));
    return *done;
}

void apply(Blob& r, const InstanceChange& c) {
    patch(r, 8, c.rotation);
    patch(r, 24, c.position);
    patch(r, 36, c.bounds);
}
void apply(Blob& r, const LightChange& c) {
    patch(r, 16, c.position);
    patch(r, 28, c.direction);
    patch(r, 40, c.range);
    patch(r, 44, c.inner_angle);
    patch(r, 48, c.outer_angle);
    patch(r, 56, c.color);
    patch(r, 64, c.strength); // the number at 60 only counts the lights in the tool
}
} // namespace

Result<std::vector<LightReach>> read_light_reach(Bytes dat) {
    const auto top = read_parts(dat, tag("FORM"));
    if (!top) return std::unexpected(top.error());
    std::vector<LightReach> out;
    for (const auto& part : *top) {
        if (part.tag != tag("ZLIT")) continue;
        const auto lights = read_parts(part.data);
        if (!lights) return std::unexpected(lights.error());
        for (const auto& light : *lights) {
            if (light.tag != tag("LITO")) continue;
            LightReach r;
            r.range = Reader(light.data, 40).f32();
            r.strength = Reader(light.data, 64).f32();
            out.push_back(r);
        }
    }
    return out;
}

std::string change_instance(Blob& ins, Target t, const InstanceChange& c) {
    return edit_record(ins, instance_place, "object", t, Action::Change, [&](Blob& r) { apply(r, c); });
}
std::string hide_instance(Blob& ins, Target t) {
    return edit_record(ins, instance_place, "object", t, Action::Change, [](Blob& r) { r[0] &= 0xfc; });
}
std::string copy_instance(Blob& ins, Target t, std::string_view name, const InstanceChange& c) {
    return edit_record(ins, instance_place, "object", t, Action::Copy, [&](Blob& r) {
        apply(r, c);
        patch(r, 72, std::optional(name_hash(name.substr(0, 31))));
        Writer field;
        field.text(name, 32);
        std::ranges::copy(field.out, r.begin() + 80);
    });
}
std::string change_light(Blob& dat, Target t, const LightChange& c) {
    return edit_record(dat, light_place, "light", t, Action::Change, [&](Blob& r) { apply(r, c); });
}
std::string remove_light(Blob& dat, Target t) { return edit_record(dat, light_place, "light", t, Action::Remove, {}); }
std::string copy_light(Blob& dat, Target t, std::string_view name, const LightChange& c) {
    return edit_record(dat, light_place, "light", t, Action::Copy, [&](Blob& r) {
        apply(r, c);
        patch(r, 0, std::optional(name_hash(name)));
    });
}
std::string change_point(Blob& dat, Target t, const PlaceChange& c) {
    return edit_record(dat, point_place, "place", t, Action::Change, [&](Blob& r) {
        patch(r, 20, c.position);
        patch(r, 32, c.rotation);
    });
}
std::string change_particle_instance(Blob& dat, Target t, const PlaceChange& c) {
    return edit_record(dat, particle_place, "particle system", t, Action::Change, [&](Blob& r) {
        patch(r, 20, c.position);
        patch(r, 32, c.rotation);
    });
}

// ---- compiled XML ----------------------------------------------------------------------------------------------------
namespace {
// As the compiler of the game stored values: without line ends, with tabs as they are, nothing blank at the ends.
std::string compact(std::string_view value) {
    std::string out;
    for (const char c : value)
        if (c != '\r' && c != '\n') out += c;
    const auto first = out.find_first_not_of(" \t"), last = out.find_last_not_of(" \t");
    return first == out.npos ? "" : out.substr(first, last - first + 1);
}
} // namespace

Result<Blob> write_xbf(const std::vector<XmlNode>& nodes) {
    if (nodes.empty() || nodes[0].depth != 0) return fail("no root element");
    std::vector<std::vector<std::size_t>> children(nodes.size());
    std::vector<std::size_t> open;
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        if (nodes[i].depth > open.size() || (i && !nodes[i].depth)) return fail("element {} has no parent", i);
        open.resize(nodes[i].depth);
        if (!open.empty()) children[open.back()].push_back(i);
        open.push_back(i);
    }
    Writer w;
    w.put(tag("ZXBF")).put(std::uint32_t{0x10001}).put(std::uint32_t{0}).put(std::uint32_t{1}).put(std::uint32_t{20});
    const auto store = [&w](std::size_t at, std::size_t value) {
        const auto v = static_cast<std::uint32_t>(value);
        std::memcpy(&w.out[at], &v, 4);
    };
    const auto element = [&](const auto& self, std::size_t index, std::size_t parent) -> void {
        w.out.resize((w.out.size() + 3) / 4 * 4);
        const auto& node = nodes[index];
        const std::size_t at = w.out.size();
        w.put(name_hash(node.name)).put(static_cast<std::uint32_t>(parent));
        w.put(static_cast<std::uint16_t>(children[index].size())).put(static_cast<std::uint16_t>(node.attributes.size()));
        w.put(std::uint32_t{0}).put(std::uint32_t{0});
        const std::size_t child_table = w.out.size(), attribute_table = child_table + 4 * children[index].size();
        w.out.resize(attribute_table + 8 * node.attributes.size());
        if (!children[index].empty()) store(at + 12, child_table);
        if (!node.attributes.empty()) store(at + 16, attribute_table);
        for (std::size_t i = 0; i < node.attributes.size(); ++i) {
            store(attribute_table + 8 * i, name_hash(node.attributes[i].first));
            store(attribute_table + 8 * i + 4, w.out.size());
            const auto value = compact(node.attributes[i].second);
            w.bytes({reinterpret_cast<const std::uint8_t*>(value.data()), value.size()}).put(std::uint8_t{0});
        }
        for (std::size_t i = 0; i < children[index].size(); ++i) {
            store(child_table + 4 * i, (w.out.size() + 3) / 4 * 4);
            self(self, children[index][i], at);
        }
    };
    for (std::size_t i = 0; i < nodes.size(); ++i)
        if (children[i].size() > 0xffff || nodes[i].attributes.size() > 0xffff) return fail("<{}> has too many parts", nodes[i].name);
    element(element, 0, 0);
    store(8, (w.out.size() + 3) / 4 * 4);
    return std::move(w.out);
}

// ---- archives --------------------------------------------------------------------------------------------------------
namespace {
// An LZO1X stream without any match: one run of literals and the end mark.
Blob store_lzo(Bytes data) {
    Writer w;
    if (data.size() >= 4 && data.size() <= 238) {
        w.put(static_cast<std::uint8_t>(data.size() + 17));
    } else if (!data.empty()) {
        if (data.size() < 4) w.put(static_cast<std::uint8_t>(data.size() + 17));
        else {
            w.put(std::uint8_t{0});
            std::size_t rest = data.size() - 18;
            for (; rest > 255; rest -= 255) w.put(std::uint8_t{0});
            w.put(static_cast<std::uint8_t>(rest));
        }
    }
    w.bytes(data).put(std::uint8_t{0x11}).put(std::uint16_t{0});
    return std::move(w.out);
}
} // namespace

Result<Blob> replace_entries(Bytes file, const std::map<std::size_t, Blob>& replaced) {
    const auto archive = read_archive(file);
    if (!archive) return std::unexpected(archive.error());
    auto tables = read_parts(file, tag("ZDIR"));
    if (!tables) return std::unexpected(tables.error());
    Part* sizes = find_part(*tables, tag("DLEN"));
    Part* offsets = find_part(*tables, tag("OFST"));
    Part* stored = find_part(*tables, tag("CLEN"));
    if (!replaced.empty() && replaced.rbegin()->first >= archive->entries.size()) return fail("the archive has only {} entries", archive->entries.size());
    const auto set = [](Part* table, std::size_t index, std::uint32_t value, std::uint32_t keep) {
        std::uint32_t old = 0;
        std::memcpy(&old, &table->data[4 * index], 4);
        value |= old & keep;
        std::memcpy(&table->data[4 * index], &value, 4);
    };
    const std::size_t alignment = archive->compressed ? 16 : 64;
    // Entries can overlap or lie in another order than their directory, so the file is written anew in the old order.
    std::vector<std::size_t> order(archive->entries.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::ranges::stable_sort(order, {}, [&](std::size_t i) { return archive->entries[i].offset; });
    Blob directory = write_parts(*tables, tag("ZDIR"));
    Blob body;
    for (const std::size_t i : order) {
        const auto& entry = archive->entries[i];
        while ((directory.size() + body.size()) % alignment) body.push_back(0);
        const auto at = static_cast<std::uint32_t>(directory.size() + body.size());
        const auto it = replaced.find(i);
        const Blob packed = it != replaced.end() && archive->compressed ? store_lzo(it->second) : Blob{};
        const Bytes data = it == replaced.end() ? file.subspan(entry.offset, entry.stored_size) : archive->compressed ? Bytes(packed) : Bytes(it->second);
        body.insert(body.end(), data.begin(), data.end());
        set(offsets, i, at, 0);
        if (it == replaced.end()) continue;
        set(sizes, i, static_cast<std::uint32_t>(it->second.size()), 0xf0000000);
        if (stored) set(stored, i, static_cast<std::uint32_t>(data.size()), 0xf0000000);
    }
    directory = write_parts(*tables, tag("ZDIR"));
    directory.insert(directory.end(), body.begin(), body.end());
    return directory;
}

// ---- mathematics -----------------------------------------------------------------------------------------------------
Vec3 rotate(const Quat& q, const Vec3& v) {
    const Vec3 t{2 * (q.y * v.z - q.z * v.y), 2 * (q.z * v.x - q.x * v.z), 2 * (q.x * v.y - q.y * v.x)};
    return {v.x + q.w * t.x + q.y * t.z - q.z * t.y, v.y + q.w * t.y + q.z * t.x - q.x * t.z, v.z + q.w * t.z + q.x * t.y - q.y * t.x};
}
Quat multiply(const Quat& a, const Quat& b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
            a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
Quat normalized(const Quat& q) {
    const float length = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return length > 0 ? Quat{q.x / length, q.y / length, q.z / length, q.w / length} : Quat{0, 0, 0, 1};
}

Box placed_bounds(const Geometry& geometry, const Vec3& position, const Quat& rotation) {
    Box box{{1e30f, 1e30f, 1e30f}, {-1e30f, -1e30f, -1e30f}};
    const auto add = [&](const Vec3& p) {
        const Vec3 r = rotate(rotation, p), v{r.x + position.x, r.y + position.y, r.z + position.z};
        box.min = {std::min(box.min.x, v.x), std::min(box.min.y, v.y), std::min(box.min.z, v.z)};
        box.max = {std::max(box.max.x, v.x), std::max(box.max.y, v.y), std::max(box.max.z, v.z)};
    };
    for (const auto& mesh : geometry.levels)
        for (const auto& p : mesh.positions) add(p);
    if (box.min.x > box.max.x)
        for (int corner = 0; corner < 8; ++corner)
            add({corner & 1 ? geometry.bounds.max.x : geometry.bounds.min.x, corner & 2 ? geometry.bounds.max.y : geometry.bounds.min.y, corner & 4 ? geometry.bounds.max.z : geometry.bounds.min.z});
    return box;
}
} // namespace xmn::editor
