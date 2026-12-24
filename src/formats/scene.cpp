#include "formats/scene.h"

#include <charconv>
#include <cmath>

namespace xmn::formats {
Result<SceneFile> read_scene_file(Bytes file) {
    const auto outer = open_container(file, tag("FSCN"));
    if (!outer) return std::unexpected(outer.error());
    const auto scenes = split_chunks(outer->body);
    if (!scenes) return std::unexpected(scenes.error());
    const Chunk* terrain = scenes->find(tag("TERR"));
    if (!terrain) return fail("scene without TERR");
    const auto parts = split_chunks(terrain->data);
    if (!parts) return std::unexpected(parts.error());
    SceneFile scene;
    for (const auto& [name, data] : parts->chunks) {
        Reader in(data);
        switch (name) {
        case tag("TEHD"):
            scene.bounds.max = in.get<Vec3>();
            scene.bounds.min = in.get<Vec3>();
            if (!in.ok()) return fail("TEHD has only {} bytes", data.size());
            break;
        case tag("ZFTX"): scene.textures = in.text(data.size()); break;
        case tag("ZFGE"): scene.geometry = in.text(data.size()); break;
        case tag("ZFIS"): scene.instances = in.text(data.size()); break;
        case tag("ZFSD"): scene.data = in.text(data.size()); break;
        case tag("ZFAN"): scene.animations = in.text(data.size()); break;
        case tag("NMFE"): scene.navigation = in.text(data.size()); break;
        default: scene.skipped.push_back(name); break;
        }
    }
    return scene;
}

Result<std::vector<IndexEntry>> read_index_file(Bytes file) {
    std::string_view text(reinterpret_cast<const char*>(file.data()), file.size());
    std::vector<IndexEntry> entries;
    std::size_t number = 0;
    while (!text.empty()) {
        ++number;
        const auto end = std::min(text.find('\n'), text.size());
        auto line = text.substr(0, end);
        text.remove_prefix(std::min(end + 1, text.size()));
        if (line.ends_with('\r')) line.remove_suffix(1);
        if (line.empty()) continue;
        std::string_view fields[6];
        for (std::size_t i = 0; i < 6; ++i) {
            const auto tab = line.find('\t');
            if ((tab == line.npos) != (i == 5)) return fail("line {} does not have six fields", number);
            auto& field = fields[i] = line.substr(0, tab);
            while (field.starts_with(' ')) field.remove_prefix(1);
            while (field.ends_with(' ')) field.remove_suffix(1);
            line.remove_prefix(tab == line.npos ? line.size() : tab + 1);
        }
        IndexEntry entry{0, std::string(fields[1]), std::string(fields[2]), 0};
        const auto id = std::from_chars(fields[0].data(), fields[0].data() + fields[0].size(), entry.id);
        const auto offset = std::from_chars(fields[3].data(), fields[3].data() + fields[3].size(), entry.offset);
        if (id.ec != std::errc{} || offset.ec != std::errc{}) return fail("line {} has no number", number);
        entries.push_back(std::move(entry));
    }
    return entries;
}

Result<std::vector<WalkGrid>> read_navigation_file(Bytes file) {
    const auto form = open_container(file, tag("FORM"));
    if (!form) return std::unexpected(form.error());
    const auto list = split_chunks(form->body);
    if (!list) return std::unexpected(list.error());
    std::vector<WalkGrid> grids;
    for (const auto& [name, data] : list->chunks) {
        if (name != tag("SDNM")) return fail("unknown chunk {} in a navigation file", tag_name(name));
        Reader in(data);
        const auto version = in.u16();
        const auto count = in.u16();
        if (!in.ok() || version != 1) return fail("SDNM version {}", version);
        for (std::size_t i = 0; i < count; ++i) {
            WalkGrid grid;
            grid.min = in.get<Vec3>();
            grid.max = in.get<Vec3>();
            grid.cell = in.f32();
            const auto size = in.u32();
            const float width = (grid.max.x - grid.min.x) / grid.cell, depth = (grid.max.z - grid.min.z) / grid.cell;
            // Written so that NaN fails too.
            if (!in.ok() || !(width >= 0 && width <= 65536 && depth >= 0 && depth <= 65536)) return fail("grid {} has no valid size", i);
            grid.width = static_cast<std::uint32_t>(std::lround(width));
            grid.depth = static_cast<std::uint32_t>(std::lround(depth));
            if (size < (std::uint64_t{grid.width} * grid.depth + 7) / 8)
                return fail("grid {} has {} bytes for {}x{} squares", i, size, grid.width, grid.depth);
            grid.bits = in.array<std::uint8_t>(size);
            if (!in.ok()) return fail("grid {} leaves its chunk", i);
            grids.push_back(std::move(grid));
        }
    }
    return grids;
}

namespace {
Result<ScenePoint> read_point(Bytes data) {
    Reader in(data);
    ScenePoint point;
    const auto size = in.u32();
    if (size == 44) { // SDDA
        point.id = in.u32();
        point.parent = in.u32();
        point.bone = in.u32();
    } else if (size == 48) { // SDPT
        in.skip(4);
        point.id = in.u32();
        in.skip(8);
    } else {
        return fail("header of {} bytes", size);
    }
    point.position = in.get<Vec3>();
    point.rotation = in.get<Quat>();
    in.seek(size);
    if (in.remaining() >= 4) {
        point.type = in.u32();
        point.parameters = in.array<std::uint8_t>(in.remaining());
    }
    if (!in.ok()) return fail("{} bytes are too few", data.size());
    return point;
}

Result<Light> read_light(Bytes data) {
    Reader in(data);
    Light light;
    light.id = in.u32();
    light.flags = in.u32();
    in.skip(8);
    light.position = in.get<Vec3>();
    light.direction = in.get<Vec3>();
    light.range = in.f32();
    light.inner_angle = in.f32();
    light.outer_angle = in.f32();
    in.skip(4);
    light.color = in.u32();
    in.skip(4); // a number that counts up in the file
    light.strength = in.f32();
    if (!in.ok()) return fail("{} bytes are too few", data.size());
    return light;
}

Result<Spline> read_spline(Bytes data) {
    Reader in(data);
    in.skip(4);
    Spline spline;
    spline.id = in.u32();
    in.skip(4);
    const auto count = in.u32();
    in.skip(4);
    struct Record {
        Vec3 position, in, out;
        std::uint32_t flags;
    };
    const auto records = in.array<Record>(count);
    if (!in.ok()) return fail("{} points in {} bytes", count, data.size());
    for (const auto& r : records) spline.points.push_back({r.position, r.in, r.out, r.flags});
    return spline;
}

Result<NavigationGraph> read_graph(Bytes data) {
    Reader in(data);
    const auto version = in.u16();
    const std::size_t count = in.u16();
    const std::size_t link_count = in.u16();
    in.skip(2);
    if (!in.ok() || (version != 2 && version != 3)) return fail("version {}", version);
    NavigationGraph graph;
    std::vector<std::pair<std::size_t, std::size_t>> ranges;
    for (std::size_t i = 0; i < count && in.ok(); ++i) {
        NavigationGraph::Node node;
        node.position = in.get<Vec3>();
        in.skip(16);
        node.id = in.u32();
        const auto parameters = in.u32();
        in.skip(8);
        if (version == 3) in.skip(2);
        const std::size_t first = in.u16();
        in.skip(2); // first link in a second list, whose use is unknown
        const std::size_t links = in.u8();
        in.skip(version == 3 ? 1 : 3);
        if (parameters >= 4) node.type = in.u32();
        node.parameters = in.array<std::uint8_t>(parameters >= 4 ? parameters - 4 : parameters);
        ranges.emplace_back(first, links);
        graph.nodes.push_back(std::move(node));
    }
    const auto links = in.array<std::uint16_t>(link_count);
    if (!in.ok()) return fail("{} nodes and {} links in {} bytes", count, link_count, data.size());
    for (std::size_t i = 0; i < count; ++i) {
        const auto [first, size] = ranges[i];
        if (first + size > links.size()) return fail("node {} has the links {} to {} of {}", i, first, first + size, links.size());
        graph.nodes[i].links.assign(links.begin() + static_cast<std::ptrdiff_t>(first), links.begin() + static_cast<std::ptrdiff_t>(first + size));
        for (const auto link : graph.nodes[i].links)
            if (link >= count) return fail("node {} leads to {} of {}", i, link, count);
    }
    return graph;
}

Result<VisibilityVolume> read_volume(Bytes data) {
    Reader in(data);
    VisibilityVolume volume;
    volume.id = in.u32();
    volume.bounds = in.get<Box>();
    const auto count = in.u32();
    in.skip(20);
    volume.visible = in.array<std::uint32_t>(count);
    if (!in.ok()) return fail("{} neighbours in {} bytes", count, data.size());
    return volume;
}

Result<ParticleSystem> read_particles(Bytes data) {
    const auto parts = split_chunks(data);
    if (!parts) return std::unexpected(parts.error());
    const Chunk* definition = parts->find(tag("ZPED"));
    if (!definition) return fail("no ZPED");
    Reader in(definition->data);
    ParticleSystem system;
    in.skip(8);
    system.id = in.u32();
    in.skip(8);
    system.geometry = in.u32();
    in.skip(4);
    system.name = in.text(32);
    in.seek(264);
    system.force = in.u32();
    if (!in.ok()) return fail("ZPED has only {} bytes", definition->data.size());
    system.definition.assign(definition->data.begin(), definition->data.end());
    for (const auto& [name, body] : parts->chunks) {
        if (name != tag("MTL2")) continue;
        auto material = read_material(body);
        if (!material) return std::unexpected(material.error());
        system.materials.push_back(std::move(*material));
    }
    return system;
}

Result<ParticleInstance> read_particle_instance(Bytes data) {
    const auto parts = split_chunks(data);
    if (!parts) return std::unexpected(parts.error());
    const Chunk* record = parts->find(tag("ZPID"));
    if (!record) return fail("no ZPID");
    Reader in(record->data);
    ParticleInstance instance;
    in.skip(4);
    instance.id = in.u32();
    instance.system = in.u32();
    in.skip(8);
    instance.position = in.get<Vec3>();
    instance.rotation = in.get<Quat>();
    instance.name = in.text(32);
    if (!in.ok()) return fail("ZPID has only {} bytes", record->data.size());
    return instance;
}
} // namespace

Result<SceneData> read_scene_data(Bytes file) {
    const auto form = open_container(file, tag("FORM"));
    if (!form) return std::unexpected(form.error());
    const auto list = split_chunks(form->body);
    if (!list) return std::unexpected(list.error());
    SceneData scene;
    std::string error;
    const auto add = [&error](auto item, auto& target) {
        if (item) target.push_back(std::move(*item));
        else error = item.error();
    };
    for (std::size_t i = 0; i < list->chunks.size(); ++i) {
        const auto& [name, data] = list->chunks[i];
        switch (name) {
        case tag("SDPT"): add(read_point(data), scene.points); break;
        case tag("SDDA"): add(read_point(data), scene.attachments); break;
        case tag("SPLN"): add(read_spline(data), scene.splines); break;
        case tag("SDNP"): add(read_graph(data), scene.graphs); break;
        case tag("ZPEF"): add(read_particles(data), scene.particles); break;
        case tag("ZPEI"): add(read_particle_instance(data), scene.particle_instances); break;
        case tag("ZLIT"):
        case tag("ZPVS"):
        case tag("WSMC"): {
            const auto parts = split_chunks(data);
            if (!parts) {
                error = parts.error();
                break;
            }
            for (const auto& part : parts->chunks) {
                if (part.tag == tag("LITO")) add(read_light(part.data), scene.lights);
                if (part.tag == tag("PVSO")) add(read_volume(part.data), scene.volumes);
                if (part.tag == tag("WSMO")) {
                    Reader in(part.data);
                    Force force{in.u32(), {}};
                    in.skip(4);
                    force.acceleration = in.get<Vec3>();
                    if (in.ok()) scene.forces.push_back(force);
                    else error = "WSMO is too short";
                }
            }
            break;
        }
        default: scene.skipped.emplace_back(name, data.size()); break;
        }
        if (!error.empty()) return fail("chunk {} ({}): {}", i, tag_name(name), error);
    }
    return scene;
}
} // namespace xmn::formats
