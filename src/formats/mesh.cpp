#include "formats/mesh.h"

#include <algorithm>

namespace xmn::formats {
namespace {
template <class T> bool read_exact(Bytes data, std::size_t count, std::vector<T>& out) {
    Reader in(data);
    out = in.array<T>(count);
    return in.ok();
}

// "TIVN" and its relatives: a table of values ("TIDA") and one index of 8 or 16 bits for each element.
template <class T> Result<std::vector<T>> read_indexed(Bytes chunk, std::size_t count) {
    const auto parts = split_chunks(chunk);
    if (!parts) return std::unexpected(parts.error());
    const Chunk* values = parts->find(tag("TIDA"));
    const Chunk* narrow = parts->find(tag("TII8"));
    const Chunk* wide = parts->find(tag("TII6"));
    if (!values || !(narrow || wide)) return fail("indexed values without a table");
    const auto table = Reader(values->data).array<T>(values->data.size() / sizeof(T));
    std::vector<T> result;
    Reader in((narrow ? narrow : wide)->data);
    if (count > in.remaining() / (narrow ? 1 : 2)) return fail("{} indices, not {}", in.remaining() / (narrow ? 1 : 2), count);
    result.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t index = narrow ? in.u8() : in.u16();
        if (index >= table.size()) return fail("index {} in a table of {}", index, table.size());
        result.push_back(table[index]);
    }
    return result;
}

Result<std::vector<Strip>> read_strips(Bytes data, std::size_t vertices) {
    std::vector<Strip> strips;
    Reader in(data);
    while (in.remaining()) {
        Strip strip;
        strip.palette = in.u8() / 4;
        strip.slot = in.u8();
        const auto count = in.u16();
        strip.indices = in.array<std::uint16_t>(count);
        if (in.position() % 4) in.skip(4 - in.position() % 4);
        if (!in.ok()) return fail("a strip of {} indices leaves its chunk", count);
        // Meshes with more than 0x4000 vertices do not exist, so the two flags never touch an index.
        for (const auto index : strip.indices)
            if ((index & 0x3fff) >= vertices) return fail("strip index {} of {} vertices", index & 0x3fff, vertices);
        strips.push_back(std::move(strip));
    }
    return strips;
}

// The file stores for each influence a position, from 1, in the list of the strip that draws the vertex. Meshes without lists store the
// number of the bone, also from 1. Turns both into indices of bones.
std::string resolve_bones(Mesh& mesh, std::size_t bones) {
    for (auto& palette : mesh.palettes)
        for (auto& bone : palette)
            if (bone-- == 0 || bone >= bones) return std::format("a list has a bone outside of the {} bones", bones);
    constexpr int none = -1;
    std::vector<int> used(mesh.weights.size(), none);
    for (const auto& strip : mesh.strips) {
        if (!mesh.palettes.empty() && strip.palette >= mesh.palettes.size())
            return std::format("bone list {} of {}", strip.palette, mesh.palettes.size());
        for (const auto index : strip.indices) {
            // The shadow of one character draws a few vertices with two lists, so with two bones. The first strip decides.
            int& palette = used[index & 0x3fff];
            if (palette == none) palette = strip.palette;
        }
    }
    for (std::size_t v = 0; v < mesh.weights.size(); ++v)
        for (auto& [bone, weight] : mesh.weights[v]) {
            if (weight == 0 || (used[v] == none && !mesh.palettes.empty())) { // no effect, or a vertex that no strip draws
                bone = 0;
                continue;
            }
            const auto* list = mesh.palettes.empty() ? nullptr : &mesh.palettes[static_cast<std::size_t>(used[v])];
            const std::size_t limit = list ? list->size() : bones;
            if (bone == 0 || bone > limit) return std::format("vertex {} uses bone {} of {}", v, bone, limit);
            bone = list ? (*list)[bone - 1u] : static_cast<std::uint8_t>(bone - 1);
        }
    return {};
}

// A shadow mesh uses the bones of the drawn mesh before it; its own count only says how many of them.
Result<Mesh> read_mesh(Bytes tgpt, std::size_t drawn_bones = 0) {
    const auto parts = split_chunks(tgpt);
    if (!parts) return std::unexpected(parts.error());
    const Chunk* header = parts->find(tag("TGPH"));
    if (!header) return fail("mesh without TGPH");
    Reader in(header->data);
    Mesh mesh;
    mesh.flags = in.u16();
    in.skip(2);
    const std::size_t vertices = in.u16();
    const std::size_t faces = in.u16();
    const std::size_t strips = in.u16();
    in.skip(2);
    const std::size_t bones = in.u8();
    in.skip(1);
    const std::size_t slots = in.u8();
    in.skip(1);
    mesh.checksum = in.u32();
    if (!in.ok()) return fail("TGPH has only {} bytes", header->data.size());

    // An indexed attribute replaces the target; every error names its chunk.
    const auto indexed = [](Bytes data, std::size_t count, auto& target) -> std::string {
        auto values = read_indexed<typename std::remove_reference_t<decltype(target)>::value_type>(data, count);
        if (!values) return values.error();
        target = std::move(*values);
        return {};
    };
    const auto exact = [](Bytes data, std::size_t count, auto& target) -> std::string {
        return read_exact(data, count, target) ? std::string{} : std::format("{} bytes for {} elements", data.size(), count);
    };
    for (const auto& [name, data] : parts->chunks) {
        std::string error;
        switch (name) {
        case tag("TGVP"): error = exact(data, vertices, mesh.positions); break;
        case tag("TGVN"): error = exact(data, vertices, mesh.normals); break;
        case tag("TGVC"): error = exact(data, vertices, mesh.colors); break;
        case tag("TGVU"): error = exact(data, vertices, mesh.uvs); break;
        case tag("TGVI"): error = exact(data, vertices, mesh.weights); break;
        case tag("TGFN"): error = exact(data, faces, mesh.face_normals); break;
        case tag("TIVN"): error = indexed(data, vertices, mesh.normals); break;
        case tag("TIVC"): error = indexed(data, vertices, mesh.colors); break;
        case tag("TIVU"): error = indexed(data, vertices, mesh.uvs); break;
        case tag("TIFN"): error = indexed(data, faces, mesh.face_normals); break;
        case tag("TGFP"): error = exact(data, faces, mesh.faces); break;
        case tag("TGFM"): {
            auto list = read_strips(data, vertices);
            if (list) mesh.strips = std::move(*list);
            else error = list.error();
            break;
        }
        case tag("TGPB"): {
            Reader bone(data);
            const std::size_t index = bone.u32() & 0xffff; // from 1
            const auto pivot = bone.get<Vec3>();
            if (!bone.ok() || index == 0 || index > bones) error = std::format("bone {} of {}", index, bones);
            if (error.empty()) {
                mesh.bone_pivots.resize(bones);
                mesh.bone_pivots[index - 1] = pivot;
            }
            break;
        }
        case tag("TGBP"): {
            Reader list(data);
            const auto count = list.u16();
            for (std::size_t i = 0; i < count && list.ok(); ++i) mesh.palettes.push_back(list.array<std::uint8_t>(list.u16()));
            if (!list.ok()) error = std::format("{} palettes in {} bytes", count, data.size());
            break;
        }
        case tag("MOBO"): {
            auto skeleton = read_skeleton(data);
            if (skeleton) mesh.skeleton = std::move(*skeleton);
            else error = skeleton.error();
            break;
        }
        default: break; // edge tables, which only the shadows need
        }
        if (!error.empty()) return fail("{}: {}", tag_name(name), error);
    }
    if (mesh.positions.size() != vertices || mesh.faces.size() != faces) return fail("mesh without its vertices or faces");
    if (mesh.strips.size() != strips) return fail("{} strips instead of {}", mesh.strips.size(), strips);
    for (const auto& face : mesh.faces)
        if (std::ranges::max(face.vertex) >= vertices) return fail("face index {} of {} vertices", std::ranges::max(face.vertex), vertices);
    for (const auto& strip : mesh.strips)
        if (slots && strip.slot >= slots) return fail("material slot {} of {}", strip.slot, slots);
    if (!mesh.weights.empty())
        if (const auto error = resolve_bones(mesh, mesh.flags & 0x800 ? std::max(bones, drawn_bones) : bones); !error.empty()) return fail("TGVI: {}", error);
    return mesh;
}

constexpr int max_shape_depth = 8; // the files use four

std::string read_shapes(const ChunkList& list, std::vector<CollisionShape>& out, int depth) {
    if (depth > max_shape_depth) return "collision shapes are nested too deep";
    for (const auto& [name, data] : list.chunks) {
        switch (name) {
        case tag("HRBD"):
        case tag("HMOS"):
        case tag("HTMS"):
        case tag("HLIS"):
        case tag("HCFS"):
        case tag("HCLS"): { // shapes that hold others
            const auto inner = split_chunks(data);
            if (!inner) return inner.error();
            if (auto error = read_shapes(*inner, out, depth + 1); !error.empty()) return error;
            break;
        }
        case tag("HBOS"):
        case tag("HSPS"):
        case tag("HCAS"):
        case tag("HCYS"):
        case tag("HCOS"):
        case tag("HBVS"):
        case tag("HT2S"):
        case tag("HT1S"): {
            CollisionShape shape;
            shape.kind = name;
            Reader in(data);
            if (name == tag("HBOS")) shape.half_extent = in.get<Vec3>();
            if (name == tag("HSPS")) shape.radius = in.f32();
            if (name == tag("HCOS")) {
                const auto points = in.u16();
                in.skip(6);
                shape.points = in.array<Vec3>(points);
            }
            if (!in.ok()) return std::format("{} has only {} bytes", tag_name(name), data.size());
            if (name == tag("HT1S")) {
                const auto inner = split_chunks(data);
                if (!inner) return inner.error();
                for (const auto& part : inner->chunks) {
                    if (part.tag != tag("TGPT")) continue;
                    auto mesh = read_mesh(part.data);
                    if (!mesh) return mesh.error();
                    shape.meshes.push_back(std::move(*mesh));
                }
            }
            out.push_back(std::move(shape));
            break;
        }
        default: break; // body properties, transforms and the search tree of Havok
        }
    }
    return {};
}

Result<Instance> read_instance(Bytes tgin) {
    const auto parts = split_chunks(tgin);
    if (!parts) return std::unexpected(parts.error());
    const Chunk* header = parts->find(tag("TGIH"));
    if (!header) return fail("instance without TGIH");
    Reader in(header->data);
    Instance instance;
    instance.flags = in.u32();
    in.skip(4);
    instance.rotation = in.get<Quat>();
    instance.position = in.get<Vec3>();
    instance.bounds = in.get<Box>();
    in.skip(4);
    instance.geometry = in.u32();
    instance.parent = in.u32();
    instance.id = in.u32();
    in.skip(4);
    instance.name = in.text(32);
    if (!in.ok()) return fail("TGIH has only {} bytes", header->data.size());
    if (const Chunk* type = parts->find(tag("TGIT")); type && type->data.size() >= 4) {
        Reader reader(type->data);
        instance.type = reader.u32();
        instance.parameters = reader.array<std::uint8_t>(reader.remaining());
    }
    return instance;
}
} // namespace

Result<Skeleton> read_skeleton(Bytes mdlb) {
    Reader in(mdlb);
    const auto count = in.u16();
    const auto stride = in.u16();
    in.skip(4);
    Skeleton skeleton;
    skeleton.model = in.u32();
    if (!in.ok() || stride != 60) return fail("skeleton with records of {} bytes", stride);
    if (count > in.remaining() / stride) return fail("skeleton of {} bones in {} bytes", count, mdlb.size());
    skeleton.bones.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        Bone bone;
        const auto index = in.u16();
        const auto parent = in.u16(); // both from 1; 0: no parent
        bone.offset = in.get<Vec3>();
        bone.id = in.u32();
        bone.name = in.text(32);
        in.skip(8); // ids of the parent and of the bone
        if (index != i + 1 || parent > i) return fail("bone {} has the number {} and the parent {}", i + 1, index, parent);
        bone.parent = std::int32_t{parent} - 1;
        skeleton.bones.push_back(std::move(bone));
    }
    return skeleton;
}

std::vector<std::array<std::uint16_t, 3>> strip_faces(const Strip& strip) {
    std::vector<std::array<std::uint16_t, 3>> faces;
    const auto& in = strip.indices;
    const bool flagged = !in.empty() && in[0] & 0x8000;
    for (std::size_t i = 2; i < in.size(); ++i) {
        if (flagged && in[i] & 0x8000) continue;
        const bool turned = flagged ? in[i] & 0x4000 : i & 1;
        std::array<std::uint16_t, 3> face{};
        for (std::size_t k = 0; k < 3; ++k) face[k] = in[i - 2 + k] & 0x3fff;
        if (turned) std::swap(face[0], face[1]);
        if (face[0] != face[1] && face[1] != face[2] && face[0] != face[2]) faces.push_back(face);
    }
    return faces;
}

Result<Geometry> read_geometry(Bytes tgeo) {
    const auto parts = split_chunks(tgeo);
    if (!parts) return std::unexpected(parts.error());
    const Chunk* header = parts->find(tag("TGHD"));
    if (!header) return fail("geometry without TGHD");
    Geometry geometry;
    Reader in(header->data);
    geometry.bounds = in.get<Box>();
    geometry.id = in.u32();
    geometry.name = in.text(32);
    if (!in.ok()) return fail("TGHD has only {} bytes", header->data.size());
    for (const auto& [name, data] : parts->chunks) {
        const auto located = [&](std::string_view error) { return fail("geometry {}: {}: {}", geometry.name, tag_name(name), error); };
        Reader body(data);
        if (name == tag("TGTD") && data.size() >= 4) {
            geometry.type = body.u32();
            geometry.parameters = body.array<std::uint8_t>(body.remaining());
        } else if (name == tag("TGPT")) {
            auto mesh = read_mesh(data, geometry.levels.empty() ? 0 : geometry.levels.back().bone_pivots.size());
            if (!mesh) return located(mesh.error());
            // 0x447a00 joins such a mesh to the one before it.
            const bool shadow = mesh->flags & 0x800 && !geometry.levels.empty();
            (shadow ? geometry.levels.back().shadow : geometry.levels).push_back(std::move(*mesh));
        } else if (name == tag("HRBM")) {
            const auto bodies = split_chunks(data);
            if (!bodies) return located(bodies.error());
            if (const auto error = read_shapes(*bodies, geometry.collision, 0); !error.empty()) return located(error);
        } else if (name == tag("TGLO") || name == tag("TMT2") || name == tag("TMTB")) { // belong to the mesh before them
            if (geometry.levels.empty()) return located("comes before the first mesh");
            Mesh& mesh = geometry.levels.back();
            if (name == tag("TGLO")) {
                mesh.distance = body.f32();
            } else if (name == tag("TMT2")) {
                mesh.material_slots = body.array<std::uint16_t>(data.size() / 2);
                if (!mesh.material_slots.empty() && mesh.material_slots.back() == 0xffff) mesh.material_slots.pop_back(); // padding
            } else {
                const auto materials = split_chunks(data);
                if (!materials) return located(materials.error());
                for (const auto& entry : materials->chunks) {
                    if (entry.tag != tag("MTL2")) continue;
                    auto material = read_material(entry.data);
                    if (!material) return located(material.error());
                    mesh.materials.push_back(std::move(*material));
                }
            }
        }
    }
    return geometry;
}

Result<GeometryFile> read_geometry_file(Bytes file) {
    const auto form = open_container(file, tag("FORM"));
    if (!form) return std::unexpected(form.error());
    const auto list = split_chunks(form->body);
    if (!list) return std::unexpected(list.error());
    GeometryFile result;
    result.slack = form->slack;
    for (const auto& [name, data] : list->chunks) {
        if (name != tag("TGEO")) {
            result.skipped.push_back(name);
            continue;
        }
        auto geometry = read_geometry(data);
        if (!geometry) return std::unexpected(geometry.error());
        result.geometry.push_back(std::move(*geometry));
    }
    return result;
}

Result<InstanceFile> read_instance_file(Bytes file) {
    const auto form = open_container(file, tag("FORM"));
    if (!form) return std::unexpected(form.error());
    const auto list = split_chunks(form->body);
    if (!list) return std::unexpected(list.error());
    InstanceFile result;
    result.slack = form->slack;
    for (const auto& [name, data] : list->chunks) {
        if (name == tag("TGIN")) {
            auto instance = read_instance(data);
            if (!instance) return std::unexpected(instance.error());
            result.instances.push_back(std::move(*instance));
        } else if (name == tag("MDL2")) {
            const auto parts = split_chunks(data);
            if (!parts) return std::unexpected(parts.error());
            const Chunk* bones = parts->find(tag("MDLB"));
            if (!bones) return fail("model without MDLB");
            auto skeleton = read_skeleton(bones->data);
            if (!skeleton) return std::unexpected(skeleton.error());
            result.skeletons.push_back(std::move(*skeleton));
        } else {
            return fail("unknown chunk {} in an instance file", tag_name(name));
        }
    }
    return result;
}

Result<Character> read_character(Bytes file) {
    const auto outer = open_container(file, tag("FMDL"));
    if (!outer) return std::unexpected(outer.error());
    const auto models = split_chunks(outer->body);
    if (!models) return std::unexpected(models.error());
    Character result;
    for (const auto& model : models->chunks) {
        if (model.tag != tag("MODL")) {
            result.skipped.push_back(model.tag);
            continue;
        }
        const auto parts = split_chunks(model.data);
        if (!parts) return std::unexpected(parts.error());
        for (const auto& [name, data] : parts->chunks) {
            if (name == tag("TXRC")) {
                auto texture = read_texture(data);
                if (!texture) return std::unexpected(texture.error());
                result.textures.push_back(std::move(*texture));
            } else if (name == tag("TGEO")) {
                auto geometry = read_geometry(data);
                if (!geometry) return std::unexpected(geometry.error());
                result.geometry.push_back(std::move(*geometry));
            } else if (name == tag("TGIN")) {
                auto instance = read_instance(data);
                if (!instance) return std::unexpected(instance.error());
                result.instances.push_back(std::move(*instance));
            } else {
                result.skipped.push_back(name);
            }
        }
    }
    return result;
}
} // namespace xmn::formats
