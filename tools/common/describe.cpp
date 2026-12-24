#include "common/describe.h"

#include "formats/animation.h"
#include "formats/archive.h"
#include "formats/audio.h"
#include "formats/interface.h"
#include "formats/mesh.h"
#include "formats/movie.h"
#include "formats/save.h"
#include "formats/scene.h"
#include "formats/xbf.h"

#include <algorithm>

namespace xmn::tools {
using namespace formats;

std::string_view kind_name(Kind kind) {
    switch (kind) {
    case Kind::Unknown: return "unknown";
    case Kind::Archive: return "archive (ZDIR)";
    case Kind::Texture: return "textures and materials";
    case Kind::Bitmap: return "bitmap";
    case Kind::Xpr: return "Xbox textures (XPR0)";
    case Kind::RawScreen: return "raw screen";
    case Kind::Tga: return "TGA picture";
    case Kind::Geometry: return "geometry";
    case Kind::Instances: return "instances";
    case Kind::Character: return "character model";
    case Kind::Animation: return "animation";
    case Kind::Blend: return "blend times";
    case Kind::Navigation: return "walk grid";
    case Kind::SceneData: return "scene data";
    case Kind::Scene: return "scene";
    case Kind::Index: return "resource index";
    case Kind::Xbf: return "compiled XML";
    case Kind::Xml: return "XML";
    case Kind::Strings: return "string table";
    case Kind::Sound: return "sound bank (ZSND)";
    case Kind::Movie: return "movie (Sofdec)";
    case Kind::UiLibrary: return "interface library";
    case Kind::UiPackage: return "Sidecar package";
    case Kind::Font: return "font table";
    case Kind::Save: return "saved game";
    case Kind::EmptyForm: return "empty resource file";
    case Kind::Sqlite: return "SQLite database";
    case Kind::Havok: return "Havok data";
    case Kind::ShaderCache: return "Xbox shaders";
    case Kind::Text: return "text";
    case Kind::Foreign: return "common file type";
    }
    return "?";
}

bool has_parser(Kind kind) { return kind != Kind::Unknown && kind < Kind::Sqlite; }

Kind identify(Bytes data, const fs::path& name) {
    const auto extension = lower_extension(name);
    const auto starts = [&](std::string_view magic) {
        return data.size() >= magic.size() && std::equal(magic.begin(), magic.end(), data.begin(), [](char a, std::uint8_t b) { return static_cast<std::uint8_t>(a) == b; });
    };
    if (starts("ZDIR")) return Kind::Archive;
    if (starts("ZXBF")) return Kind::Xbf;
    if (starts("ZSTR")) return Kind::Strings;
    if (starts("ZSND")) return Kind::Sound;
    if (starts("FSCN")) return Kind::Scene;
    if (starts("FMDL")) return Kind::Character;
    if (starts("ULIB")) return Kind::UiLibrary;
    if (starts("XPR0")) return Kind::Xpr;
    if (starts("madd")) return Kind::Blend;
    if (starts("BM")) return Kind::Bitmap;
    if (starts("SQLite format 3")) return Kind::Sqlite;
    if (starts("\x33\x5a\x0d\xf0")) return Kind::Havok;
    if (starts(std::string_view("\0\0\1\xba", 4))) return Kind::Movie;
    if (starts("FORM")) {
        if (data.size() == 8) return Kind::EmptyForm;
        // The first chunk names the content. A compressed one shows it behind the sizes and the first LZO code.
        const std::size_t at = data.size() >= 25 && Reader(data, 8).u32() == tag("ZLZO") ? 21 : 8;
        switch (Reader(data, std::min(at, data.size())).u32()) {
        case tag("TXRC"):
        case tag("SMTL"): return Kind::Texture;
        case tag("TGEO"):
        case tag("HMTD"): return Kind::Geometry;
        case tag("TGIN"):
        case tag("MDL2"): return Kind::Instances;
        case tag("ANIM"):
        case tag("ZAFE"): return Kind::Animation;
        case tag("SDNM"): return Kind::Navigation;
        default: break;
        }
        // Some first literals are too short to show the name.
        return extension == ".txr"   ? Kind::Texture
               : extension == ".geo" ? Kind::Geometry
               : extension == ".ins" ? Kind::Instances
               : extension == ".nad" || extension == ".zan" ? Kind::Animation
                                     : Kind::SceneData;
    }
    if (extension == ".zix") return Kind::Index;
    if (extension == ".pkg") return Kind::UiPackage;
    if (extension == ".abc") return Kind::Font;
    if (extension == ".tga") return Kind::Tga;
    if (extension == ".raw") return Kind::RawScreen;
    if (extension == ".xml" || starts("<?xml")) return Kind::Xml;
    if (extension == ".dat" && data.size() == 2092) return Kind::Save;
    if (name.filename() == "shaders.dat") return Kind::ShaderCache;
    for (const auto* known : {".png", ".pdf", ".doc", ".htm", ".html", ".ico", ".dll", ".exe"})
        if (extension == known) return Kind::Foreign;
    if (std::ranges::all_of(data.first(std::min<std::size_t>(data.size(), 4096)), [](std::uint8_t c) { return c >= 32 || (c >= 9 && c <= 13); }))
        return Kind::Text;
    return Kind::Unknown;
}

Names::Names() {
    for (const auto* name :
         {"terrain",       "prop",          "PropDef",  "animObj",   "destructible", "Trigger",
          "Dynamic",       "AISpawn",       "Wall",     "Floor",     "TriggerHurt",  "Tracer",
          "PointSound",    "Pickup",        "Spawn",    "Turret",    "TDestructible", "AIMeleeAttackGroup",
          "Globals",       "TOProp",        "Button",   "TriggerDoor", "EnableSplineTriggerCamera", "Oob180Trigger",
          "MobSpawn",      "TriggerNotify", "AttachPt", "CameraPoint", "Objective",   "sound",
          "tracer_start",  "TracerName",    "TracerObj", "part",      "director",     "library",
          "type",          "open",          "Multiplier", "Color",    "Map Range",    "Map Size",
          "Map Bias",      "Shadow Color",  "FOV",      "Contrast",  "Decay Falloff", "Target Distance",
          "Diffuse Soften", "Atmosphere Opacity", "Atmosphere Color Amount", "Attenuation Near Start", "Attenuation Near End",
          "Attenuation Far Start", "Attenuation Far End", "bias", "visibility",
          "Cloth", "TriggerDeathPlane", "AIOperationalRegion", "skin", "TriggerTeleport", "Sensor", "target", "DestructibleIceTrail",
          "Mobile", "ChaseDestructible", "Ceiling", "TriggerLevel", "StormSpawn", "TriggerWater", "Vehicle"})
        add(name);
}

void Names::add(std::string_view name) { names_.try_emplace(name_hash(name), name); }

void Names::add_folder_of(const fs::path& file) {
    const auto folder = file.parent_path();
    if (std::ranges::find(folders_, folder) != folders_.end()) return;
    folders_.push_back(folder);
    std::error_code error;
    for (const auto& entry : fs::directory_iterator(folder.empty() ? fs::path(".") : folder, error)) {
        if (lower_extension(entry.path()) != ".zix") continue;
        const auto data = MappedFile::open(entry.path());
        if (!data) continue;
        const auto index = read_index_file(data->bytes());
        if (!index) continue;
        for (const auto& item : *index) { // "Name_t_TGIN"
            const auto end = item.name.rfind("_t_");
            if (end != item.name.npos) add(std::string_view(item.name).substr(0, end));
        }
    }
}

std::string Names::operator()(std::uint32_t id) const {
    if (id == 0) return "";
    const auto it = names_.find(id);
    return it == names_.end() ? std::format("0x{:08x}", id) : it->second;
}

json to_json(const Vec3& v) { return {v.x, v.y, v.z}; }
json to_json(const Quat& q) { return {q.x, q.y, q.z, q.w}; }

namespace {
json hex(Bytes data, std::size_t limit = 64) {
    std::string text;
    const Bytes shown = data.first(std::min(limit, data.size()));
    for (const auto byte : shown) text += std::format("{:02x}", byte);
    if (data.size() > limit) text += "...";
    return text;
}

json tags(const std::vector<std::uint32_t>& list) {
    std::map<std::string, int> counts;
    for (const auto t : list) ++counts[tag_name(t)];
    return counts;
}

json describe_picture(const Picture& p) {
    return {{"width", p.width}, {"height", p.height}, {"format", format_name(p.format)}};
}

json describe_texture(const Texture& t) {
    json result{{"name", utf8(t.name)}, {"id", std::format("0x{:08x}", t.id)}};
    if (!t.levels.empty()) result.update(describe_picture(t.levels[0]));
    result["levels"] = t.levels.size();
    result["source"] = tag_name(t.source);
    return result;
}

json describe_material(const Material& m, const Names& names) {
    return {{"id", names(m.id)},
            {"texture", names(m.texture)},
            {"flags", std::format("0x{:08x}", m.flags)},
            {"color", std::format("#{:08x}", std::byteswap(m.color))},
            {"shader_bytes", m.shader.size()}};
}

json describe_geometry(const Geometry& g, const Names& names) {
    json result{{"name", utf8(g.name)}, {"type", names(g.type)}, {"parameter_bytes", g.parameters.size()}};
    json levels = json::array();
    for (const auto& m : g.levels) {
        json level{{"distance", m.distance}, {"vertices", m.positions.size()}, {"faces", m.faces.size()}, {"strips", m.strips.size()},
                   {"materials", std::max(m.material_slots.size(), m.materials.size())}, {"flags", std::format("0x{:04x}", m.flags)}};
        std::string parts;
        if (!m.normals.empty()) parts += "normals ";
        if (!m.colors.empty()) parts += "colors ";
        if (!m.uvs.empty()) parts += "uvs ";
        if (!m.weights.empty()) parts += "weights ";
        level["has"] = parts;
        if (!m.shadow.empty()) level["shadow_faces"] = m.shadow[0].faces.size();
        level["bones"] = std::max(m.bone_pivots.size(), m.skeleton.bones.size());
        levels.push_back(std::move(level));
    }
    result["min"] = to_json(g.bounds.min);
    result["max"] = to_json(g.bounds.max);
    std::vector<std::uint32_t> shapes;
    for (const auto& shape : g.collision) shapes.push_back(shape.kind);
    if (!shapes.empty()) result["collision"] = tags(shapes);
    result["levels"] = std::move(levels);
    return result;
}

json describe_skeleton(const Skeleton& s, const Names& names) {
    json bones = json::array();
    for (const auto& b : s.bones)
        bones.push_back({{"name", utf8(b.name)}, {"parent", b.parent < 0 ? "" : utf8(s.bones[static_cast<std::size_t>(b.parent)].name)}, {"offset", to_json(b.offset)}});
    return {{"model", names(s.model)}, {"bones", std::move(bones)}};
}

json describe_instance(const Instance& i, const Names& names) {
    return {{"name", utf8(i.name)}, {"geometry", names(i.geometry)}, {"type", names(i.type)}, {"position", to_json(i.position)},
            {"rotation", to_json(i.rotation)}, {"parent", names(i.parent)}, {"flags", std::format("0x{:08x}", i.flags)}};
}

struct Sums {
    std::size_t meshes = 0, vertices = 0, faces = 0;
    void add(const Geometry& g) {
        meshes += g.levels.size();
        for (const auto& m : g.levels) {
            vertices += m.positions.size();
            faces += m.faces.size();
        }
    }
};

// Turns the results of a parser into JSON or hands on its error.
template <class T, class F> Result<json> with(const Result<T>& value, F&& f) {
    if (!value) return std::unexpected(value.error());
    json result = json::object();
    f(*value, result);
    return result;
}

template <class T, class F> json list_of(const T& items, F&& f) {
    json list = json::array();
    for (const auto& item : items) list.push_back(f(item));
    return list;
}

json describe_animation(const Animation& a, const Names& names, bool detail) {
    std::size_t keys = 0;
    for (const auto& track : a.tracks) keys += track.keys.size();
    json result;
    if (!a.name.empty()) result["name"] = utf8(a.name);
    else result["id"] = names(a.id);
    result["duration"] = a.duration();
    result["nodes"] = a.nodes.size();
    result["tracks"] = a.tracks.size();
    result["keys"] = keys;
    result["events"] = a.events.size();
    if (!detail) return result;
    result["track_list"] = list_of(a.tracks, [&](const Track& t) {
        return json{{"node", utf8(a.nodes[t.node].name)}, {"kind", track_name(t.kind)}, {"parameter", names(t.parameter)}, {"keys", t.keys.size()},
                    {"from", t.keys.empty() ? 0 : t.keys.front().time}, {"to", t.keys.empty() ? 0 : t.keys.back().time}};
    });
    result["event_list"] = list_of(a.events, [&](const AnimationEvent& e) {
        json event{{"time", e.time}, {"event", names(e.kind)}};
        event["data"] = e.data.size() == 4 ? json(names(Reader(e.data).u32())) : hex(e.data);
        return event;
    });
    return result;
}

json describe_profile(const SaveProfile& p) {
    static constexpr const char* heroes[] = {"Wolverine", "Iceman", "Nightcrawler"};
    json characters = json::array();
    for (std::size_t i = 0; i < 3; ++i)
        characters.push_back({{"character", heroes[i]}, {"costume", p.costume[i]}, {"mutations", p.mutations[i]}, {"costume_locked", p.costume_locked[i]}});
    json missions = json::array();
    for (std::size_t i = 0; i < p.missions.size(); ++i) {
        const auto& m = p.missions[i];
        missions.push_back({{"mission", i + 1}, {"completed", m.completed}, {"sentinel_tech", m.sentinel_tech}, {"weapon_x_files", m.weapon_x_files},
                            {"mutations", m.mutations}, {"value", m.value}});
    }
    return {{"name", utf8(p.name)},
            {"valid", p.valid},
            {"current_mission", p.current_mission + 1},
            {"points", p.points},
            {"danger_room", std::format("0x{:08x}", p.danger_room)},
            {"difficulty", p.difficulty},
            {"bonus_locked", p.bonus_locked},
            {"options",
             {{"music_volume", p.music_volume}, {"sfx_volume", p.sfx_volume}, {"dialog_volume", p.dialog_volume}, {"sound_mode", p.sound_mode},
              {"brightness", p.brightness}, {"movie_subtitles", p.movie_subtitles}, {"game_subtitles", p.game_subtitles}, {"widescreen", p.widescreen},
              {"rumble", p.rumble}, {"invert_x", p.invert_x}, {"invert_y", p.invert_y}, {"invert_pitch", p.invert_pitch}}},
            {"characters", std::move(characters)},
            {"missions", std::move(missions)}};
}
} // namespace

Result<json> describe(Kind kind, Bytes data, const Names& names, bool detail) {
    switch (kind) {
    case Kind::Archive:
        return with(read_archive(data), [&](const Archive& a, json& out) {
            std::uint64_t size = 0;
            for (const auto& e : a.entries) size += e.size;
            out["compressed"] = a.compressed;
            out["entries"] = a.entries.size();
            out["size"] = size;
            if (detail)
                out["entry_list"] = list_of(a.entries, [&](const ArchiveEntry& e) {
                    return json{{"name", e.name.empty() ? names(e.id) : utf8(e.name)}, {"id", std::format("0x{:08x}", e.id)}, {"offset", e.offset},
                                {"stored", e.stored_size}, {"size", e.size}};
                });
        });
    case Kind::Texture:
        return with(read_texture_file(data), [&](const TextureFile& f, json& out) {
            out["textures"] = f.textures.size();
            out["materials"] = f.materials.size();
            if (f.slack) out["bytes_after_the_end"] = f.slack;
            if (detail) {
                out["texture_list"] = list_of(f.textures, describe_texture);
                out["material_list"] = list_of(f.materials, [&](const Material& m) { return describe_material(m, names); });
            }
        });
    case Kind::Bitmap:
    case Kind::Tga:
    case Kind::RawScreen: {
        const auto picture = kind == Kind::Bitmap ? read_bmp(data, true) : kind == Kind::Tga ? read_tga(data) : read_raw_screen(data);
        return with(picture, [](const Picture& p, json& out) { out = describe_picture(p); });
    }
    case Kind::Xpr:
        return with(read_xpr(data), [](const std::vector<XprTexture>& list, json& out) {
            out["textures"] = list_of(list, [](const XprTexture& t) {
                json item = describe_picture(t.levels[0]);
                item["levels"] = t.levels.size();
                return item;
            });
        });
    case Kind::Geometry:
        return with(read_geometry_file(data), [&](const GeometryFile& f, json& out) {
            Sums sums;
            for (const auto& g : f.geometry) sums.add(g);
            out["geometry"] = f.geometry.size();
            out["meshes"] = sums.meshes;
            out["vertices"] = sums.vertices;
            out["faces"] = sums.faces;
            if (!f.skipped.empty()) out["not_decoded"] = tags(f.skipped);
            if (f.slack) out["bytes_after_the_end"] = f.slack;
            if (detail) out["geometry_list"] = list_of(f.geometry, [&](const Geometry& g) { return describe_geometry(g, names); });
        });
    case Kind::Instances:
        return with(read_instance_file(data), [&](const InstanceFile& f, json& out) {
            out["instances"] = f.instances.size();
            out["skeletons"] = f.skeletons.size();
            if (f.slack) out["bytes_after_the_end"] = f.slack;
            if (detail) {
                out["instance_list"] = list_of(f.instances, [&](const Instance& i) { return describe_instance(i, names); });
                out["skeleton_list"] = list_of(f.skeletons, [&](const Skeleton& s) { return describe_skeleton(s, names); });
            }
        });
    case Kind::Character:
        return with(read_character(data), [&](const Character& c, json& out) {
            Sums sums;
            for (const auto& g : c.geometry) sums.add(g);
            out["textures"] = c.textures.size();
            out["geometry"] = c.geometry.size();
            out["meshes"] = sums.meshes;
            out["vertices"] = sums.vertices;
            out["faces"] = sums.faces;
            out["not_decoded"] = tags(c.skipped);
            if (detail) {
                out["texture_list"] = list_of(c.textures, describe_texture);
                out["geometry_list"] = list_of(c.geometry, [&](const Geometry& g) { return describe_geometry(g, names); });
                json skeletons = json::array();
                for (const auto& g : c.geometry)
                    if (!g.levels.empty() && !g.levels[0].skeleton.bones.empty()) skeletons.push_back(describe_skeleton(g.levels[0].skeleton, names));
                out["skeleton_list"] = std::move(skeletons);
            }
        });
    case Kind::Animation:
        return with(read_animation_file(data), [&](const std::vector<Animation>& list, json& out) {
            out["animations"] = list.size();
            std::size_t tracks = 0, events = 0;
            float longest = 0;
            for (const auto& a : list) {
                tracks += a.tracks.size();
                events += a.events.size();
                longest = std::max(longest, a.duration());
            }
            out["tracks"] = tracks;
            out["events"] = events;
            out["longest"] = longest;
            if (detail) out["animation_list"] = list_of(list, [&](const Animation& a) { return describe_animation(a, names, true); });
        });
    case Kind::Blend:
        return with(read_blend_file(data), [&](const std::vector<Blend>& list, json& out) {
            out["blends"] = list.size();
            if (detail)
                out["blend_list"] = list_of(list, [&](const Blend& b) { return json{{"from", b.from ? names(b.from) : "any"}, {"to", b.to ? names(b.to) : "any"}, {"seconds", b.seconds}}; });
        });
    case Kind::Navigation:
        return with(read_navigation_file(data), [&](const std::vector<WalkGrid>& grids, json& out) {
            out["grids"] = grids.size();
            if (detail)
                out["grid_list"] = list_of(grids, [&](const WalkGrid& g) {
                    std::size_t walkable = 0;
                    for (std::uint32_t z = 0; z < g.depth; ++z)
                        for (std::uint32_t x = 0; x < g.width; ++x) walkable += g.walkable(x, z);
                    return json{{"min", to_json(g.min)}, {"max", to_json(g.max)}, {"cell", g.cell}, {"width", g.width}, {"depth", g.depth}, {"walkable", walkable}};
                });
        });
    case Kind::SceneData:
        return with(read_scene_data(data), [&](const SceneData& s, json& out) {
            std::vector<std::uint32_t> skipped;
            for (const auto& [name, size] : s.skipped) skipped.push_back(name);
            out["points"] = s.points.size();
            out["attachments"] = s.attachments.size();
            out["lights"] = s.lights.size();
            out["splines"] = s.splines.size();
            out["navigation_graphs"] = s.graphs.size();
            out["visibility_volumes"] = s.volumes.size();
            out["forces"] = s.forces.size();
            out["particle_systems"] = s.particles.size();
            out["particle_instances"] = s.particle_instances.size();
            if (!skipped.empty()) out["not_decoded"] = tags(skipped);
            if (!detail) return;
            const auto point = [&](const ScenePoint& p) {
                return json{{"name", names(p.id)}, {"type", names(p.type)}, {"position", to_json(p.position)}, {"parent", names(p.parent)}, {"bone", names(p.bone)}, {"parameters", hex(p.parameters)}};
            };
            out["point_list"] = list_of(s.points, point);
            out["attachment_list"] = list_of(s.attachments, point);
            out["light_list"] = list_of(s.lights, [&](const Light& l) {
                return json{{"name", names(l.id)}, {"flags", std::format("0x{:08x}", l.flags)}, {"position", to_json(l.position)}, {"direction", to_json(l.direction)},
                            {"inner", l.inner_angle}, {"outer", l.outer_angle}, {"color", std::format("#{:08x}", std::byteswap(l.color))}, {"range", l.range}, {"strength", l.strength}};
            });
            out["spline_list"] = list_of(s.splines, [&](const Spline& p) { return json{{"name", names(p.id)}, {"points", p.points.size()}, {"start", p.points.empty() ? json() : to_json(p.points[0].position)}}; });
            out["navigation_list"] = list_of(s.graphs, [&](const NavigationGraph& g) {
                std::size_t links = 0;
                for (const auto& n : g.nodes) links += n.links.size();
                return json{{"nodes", g.nodes.size()}, {"links", links}};
            });
            out["volume_list"] = list_of(s.volumes, [&](const VisibilityVolume& v) {
                return json{{"name", names(v.id)}, {"min", to_json(v.bounds.min)}, {"max", to_json(v.bounds.max)}, {"visible", list_of(v.visible, [&](auto id) { return names(id); })}};
            });
            out["force_list"] = list_of(s.forces, [&](const Force& f) { return json{{"name", names(f.id)}, {"acceleration", to_json(f.acceleration)}}; });
            out["particle_list"] = list_of(s.particles, [&](const ParticleSystem& p) {
                return json{{"name", utf8(p.name)}, {"geometry", names(p.geometry)}, {"force", names(p.force)}, {"texture", p.materials.empty() ? "" : names(p.materials[0].texture)}};
            });
            out["particle_instance_list"] = list_of(s.particle_instances, [&](const ParticleInstance& p) {
                return json{{"name", utf8(p.name)}, {"system", names(p.system)}, {"position", to_json(p.position)}, {"rotation", to_json(p.rotation)}};
            });
        });
    case Kind::Scene:
        return with(read_scene_file(data), [&](const SceneFile& s, json& out) {
            out = {{"textures", s.textures}, {"geometry", s.geometry}, {"instances", s.instances}, {"data", s.data}, {"animations", s.animations}, {"navigation", s.navigation},
                   {"min", to_json(s.bounds.min)}, {"max", to_json(s.bounds.max)}};
            if (!s.skipped.empty()) out["not_decoded"] = tags(s.skipped);
        });
    case Kind::Index:
        return with(read_index_file(data), [&](const std::vector<IndexEntry>& list, json& out) {
            out["entries"] = list.size();
            if (detail) out["entry_list"] = list_of(list, [](const IndexEntry& e) { return json{{"name", utf8(e.name)}, {"type", e.type}, {"offset", e.offset}}; });
        });
    case Kind::Xbf:
        return with(read_xbf(data), [&](const std::vector<XbfNode>& nodes, json& out) {
            out["elements"] = nodes.size();
            if (detail)
                out["element_list"] = list_of(nodes, [&](const XbfNode& n) {
                    std::string text;
                    for (const auto& a : n.attributes) text += std::format("{}=\"{}\" ", names(a.name), utf8(a.value));
                    return json{{"element", std::string(2 * n.depth, ' ') + names(n.name)}, {"attributes", text}};
                });
        });
    case Kind::Xml:
        return with(read_xml({reinterpret_cast<const char*>(data.data()), data.size()}), [](const std::vector<XmlNode>& nodes, json& out) { out["elements"] = nodes.size(); });
    case Kind::Strings:
        return with(read_string_table(data), [&](const StringTable& t, json& out) {
            out["ids"] = t.texts.size();
            out["strings"] = t.strings;
            if (detail) out["text_list"] = list_of(t.texts, [&](const auto& e) { return json{{"id", names(e.first)}, {"text", utf8(e.second)}}; });
        });
    case Kind::Sound:
        return with(read_sound_bank(data), [&](const SoundBank& b, json& out) {
            double seconds = 0;
            for (const auto& s : b.sounds) seconds += s.rate ? static_cast<double>(s.frames()) / s.rate : 0;
            out["sounds"] = b.sounds.size();
            out["cues"] = b.cues.size();
            out["seconds"] = seconds;
            out["codec"] = "IMA ADPCM, 4 bit";
            if (detail) {
                out["sound_list"] = list_of(b.sounds, [&](const Sound& s) {
                    return json{{"file", utf8(s.file)}, {"id", std::format("0x{:08x}", s.id)}, {"rate", s.rate}, {"channels", s.channels}, {"loop", s.loop},
                                {"loop_end", s.loop_end}, {"seconds", s.rate ? static_cast<double>(s.frames()) / s.rate : 0}, {"offset", s.offset}, {"size", s.size}};
                });
                out["cue_list"] = list_of(b.cues, [&](const SoundCue& c) { return json{{"id", names(c.id)}, {"track_offset", c.track_offset}}; });
            }
        });
    case Kind::Movie:
        return with(read_movie(data), [](const Movie& m, json& out) {
            out = {{"width", m.width}, {"height", m.height}, {"frame_rate", m.frame_rate}, {"duration", m.duration}, {"video", "MPEG-1"}, {"video_bytes", m.video_bytes}, {"audio_bytes", m.audio_bytes}};
            out["audio"] = list_of(m.audio, [](const Movie::Audio& a) {
                return json{{"stream", std::format("0x{:02x}", a.stream)}, {"codec", a.rate ? "ADX" : "unknown"}, {"channels", a.channels}, {"rate", a.rate}, {"samples", a.samples}};
            });
        });
    case Kind::UiLibrary:
        return with(read_ui_library(data), [&](const std::vector<UiAsset>& assets, json& out) {
            out["assets"] = assets.size();
            if (detail)
                out["asset_list"] = list_of(assets, [](const UiAsset& a) {
                    json item{{"path", utf8(a.path)}, {"textures", a.textures.size()}, {"glyphs", a.fonts.empty() ? 0 : a.fonts[0].glyphs.size()}};
                    if (!a.textures.empty() && !a.textures[0].levels.empty()) item.update(describe_picture(a.textures[0].levels[0]));
                    return item;
                });
        });
    case Kind::UiPackage:
        return with(read_ui_package(data), [&](const UiPackage& p, json& out) {
            out["sections"] = p.sections.size();
            out["resources"] = p.resources.size();
            out["pictures"] = std::ranges::count_if(p.resources, [](const auto& r) { return r.picture.width > 0; });
            if (detail)
                out["resource_list"] = list_of(p.resources, [](const UiPackage::Resource& r) {
                    json item{{"name", utf8(r.name)}, {"kind", std::format("0x{:08x}", r.kind)}, {"offset", r.offset}, {"size", r.size}};
                    if (r.picture.width) item.update(describe_picture(r.picture));
                    return item;
                });
        });
    case Kind::Font:
        return with(read_abc_font(data), [](const Font& f, json& out) { out = {{"height", f.height}, {"glyphs", f.glyphs.size()}}; });
    case Kind::Save:
        return with(read_save(data), [&](const Save& s, json& out) {
            int valid = 0;
            for (const auto& p : s.profiles) valid += p.valid;
            out["profiles"] = valid;
            if (detail) {
                json list = json::array();
                for (const auto& p : s.profiles)
                    if (p.valid) list.push_back(describe_profile(p));
                out["profile_list"] = std::move(list);
            }
        });
    default: return json::object();
    }
}

Result<json> inspect(const fs::path& path, Bytes data, std::initializer_list<Kind> accepted, bool detail) {
    const Kind kind = identify(data, path);
    if (std::ranges::find(accepted, kind) == accepted.end()) return fail("this tool does not read this kind of file ({})", kind_name(kind));
    static Names names;
    names.add_folder_of(path);
    json result{{"kind", kind_name(kind)}};
    auto content = describe(kind, data, names, detail);
    if (!content) return content;
    result.update(*content);
    return result;
}
} // namespace xmn::tools
