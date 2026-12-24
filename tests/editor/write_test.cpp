#include "samples.h"

#include "editor/level.h"
#include "editor/model_import.h"
#include "editor/picture.h"
#include "editor/shader_text.h"
#include "shader/shader.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <bit>

namespace xmn::editor {
namespace {
using namespace formats;

double difference(const Image& a, const Image& b, std::size_t channel) {
    double sum = 0;
    for (std::size_t i = channel; i < a.rgba.size(); i += 4) sum += std::abs(int(a.rgba[i]) - int(b.rgba[i]));
    return sum / (double(a.rgba.size()) / 4);
}

TEST(Picture, PngComesBackAsItWas) {
    samples::Folder folder;
    const Image image = samples::picture(37, 19, true);
    ASSERT_EQ(save_png(image, folder.path / "a.png"), "");
    const auto back = read_picture(folder.path / "a.png");
    ASSERT_TRUE(back) << back.error();
    EXPECT_EQ(back->width, 37u);
    EXPECT_EQ(back->rgba, image.rgba);
}

TEST(Picture, DamagedPngIsRefused) {
    samples::Folder folder;
    ASSERT_EQ(save_png(samples::picture(16, 16), folder.path / "a.png"), "");
    std::ifstream in(folder.path / "a.png", std::ios::binary);
    std::vector<std::uint8_t> data{std::istreambuf_iterator<char>(in), {}};
    for (const std::size_t size : {std::size_t{0}, std::size_t{20}, std::size_t{33}, data.size() / 2}) EXPECT_FALSE(read_png(Bytes(data).first(size)));
    data[60] ^= 0xff;
    data[61] ^= 0xff;
    EXPECT_FALSE(read_png(data));
}

TEST(Picture, RunLengthTargaIsRead) {
    // 4x1, 24 bits, top row first: three equal blue pixels, then one red
    const std::vector<std::uint8_t> file{0, 0, 10, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 0, 1, 0, 24, 0x20, 0x82, 255, 0, 0, 0x00, 0, 0, 255};
    const auto image = read_targa(file);
    ASSERT_TRUE(image) << image.error();
    EXPECT_EQ(image->rgba, (std::vector<std::uint8_t>{0, 0, 255, 255, 0, 0, 255, 255, 0, 0, 255, 255, 255, 0, 0, 255}));
    EXPECT_FALSE(read_targa(Bytes(file).first(file.size() - 2)));
}

TEST(Picture, BlockCompressionKeepsTheColours) {
    const Image image = samples::picture(64, 64, true);
    for (const auto format : {PixelFormat::Dxt3, PixelFormat::Dxt5}) {
        const auto back = decode(compress(image, format));
        ASSERT_TRUE(back);
        for (std::size_t c = 0; c < 4; ++c) EXPECT_LT(difference(image, *back, c), c == 3 && format == PixelFormat::Dxt3 ? 9 : 4) << format_name(format) << " channel " << c;
    }
    const auto solid = decode(compress(samples::picture(64, 64), PixelFormat::Dxt1));
    ASSERT_TRUE(solid);
    for (std::size_t c = 0; c < 3; ++c) EXPECT_LT(difference(samples::picture(64, 64), *solid, c), 4);
    EXPECT_EQ(difference(samples::picture(64, 64), *solid, 3), 0);
}

TEST(Picture, Dxt1KeepsHoles) {
    Image image = samples::picture(8, 8);
    for (std::size_t i = 0; i < 64; i += 3) image.rgba[4 * i + 3] = 0;
    const auto back = decode(compress(image, PixelFormat::Dxt1));
    ASSERT_TRUE(back);
    for (std::size_t i = 0; i < 64; ++i) EXPECT_EQ(back->rgba[4 * i + 3], i % 3 ? 255 : 0) << i;
}

TEST(Texture, ContainerIsReadBack) {
    const auto levels = make_levels(samples::picture(32, 8), PixelFormat::Dxt1);
    ASSERT_TRUE(levels);
    ASSERT_EQ(levels->size(), 6u); // 32x8 to 1x1
    const auto xpr = write_xpr(*levels);
    ASSERT_TRUE(xpr) << xpr.error();
    EXPECT_EQ(xpr->size() % 2048, 0u);
    const auto back = read_xpr(*xpr);
    ASSERT_TRUE(back) << back.error();
    ASSERT_EQ(back->size(), 1u);
    ASSERT_EQ((*back)[0].levels.size(), levels->size());
    for (std::size_t i = 0; i < levels->size(); ++i) {
        EXPECT_EQ((*back)[0].levels[i].pixels, (*levels)[i].pixels);
        EXPECT_EQ((*back)[0].levels[i].width, (*levels)[i].width);
    }
    EXPECT_FALSE(make_levels(samples::picture(30, 8), PixelFormat::Dxt1));
}

TEST(Texture, ReplacingOneLeavesTheOthers) {
    auto files = samples::scene();
    auto second = samples::box("Barrel");
    second.surfaces[0].texture = *make_levels(samples::picture(8, 8), PixelFormat::Dxt1);
    ASSERT_EQ(add_model(files, second, {}, {0, 0, 0, 1}, Collision::None), "");
    const auto before = read_texture_file(files.textures);
    ASSERT_TRUE(before);
    ASSERT_EQ(before->textures.size(), 2u);
    const std::uint32_t id = before->textures[1].id, other = before->textures[0].id;
    const auto levels = make_levels(samples::picture(64, 64, true), PixelFormat::Dxt5);
    ASSERT_EQ(replace_texture(files.textures, {id, 0}, *levels), "");
    const auto after = read_texture_file(files.textures);
    ASSERT_TRUE(after) << after.error();
    ASSERT_EQ(after->textures.size(), 2u);
    EXPECT_EQ(after->textures[1].id, id);
    EXPECT_EQ(after->textures[1].name, before->textures[1].name);
    EXPECT_EQ(after->textures[1].width, 64u);
    EXPECT_EQ(after->textures[1].levels[0].pixels, (*levels)[0].pixels);
    EXPECT_EQ(after->textures[0].id, other);
    EXPECT_EQ(after->textures[0].levels[0].pixels, before->textures[0].levels[0].pixels);
    EXPECT_EQ(after->materials.size(), before->materials.size());
    const Blob kept = files.textures;
    EXPECT_NE(replace_texture(files.textures, {id, 1}, *levels), "");
    EXPECT_EQ(files.textures, kept);
}

TEST(Scene, ObjectsMoveCopyAndGo) {
    auto files = samples::scene();
    const std::uint32_t id = name_hash("Crate");
    const Quat turned = normalized({0, 1, 0, 1});
    ASSERT_EQ(change_instance(files.instances, {id, 0}, {Vec3{5, 6, 7}, turned, Box{{4, 5, 6}, {6, 7, 8}}}), "");
    ASSERT_EQ(copy_instance(files.instances, {id, 0}, "Crate_c1", {Vec3{9, 9, 9}, std::nullopt, std::nullopt}), "");
    auto list = read_instance_file(files.instances);
    ASSERT_TRUE(list) << list.error();
    ASSERT_EQ(list->instances.size(), 2u);
    const auto find = [&](std::string_view name) { return *std::ranges::find(list->instances, name, &Instance::name); };
    EXPECT_EQ(find("Crate").position.y, 6);
    EXPECT_FLOAT_EQ(find("Crate").rotation.y, turned.y);
    EXPECT_EQ(find("Crate").bounds.max.z, 8);
    EXPECT_EQ(find("Crate_c1").id, name_hash("Crate_c1"));
    EXPECT_EQ(find("Crate_c1").position.x, 9);
    EXPECT_EQ(find("Crate_c1").geometry, id);
    ASSERT_EQ(hide_instance(files.instances, {id, 0}), "");
    list = read_instance_file(files.instances);
    ASSERT_EQ(list->instances.size(), 2u);
    EXPECT_EQ(find("Crate").flags & 3, 0u);
    EXPECT_EQ(find("Crate_c1").flags & 3, 3u);
    EXPECT_NE(hide_instance(files.instances, {id, 1}), "");
}

TEST(Scene, LightsWithTheSameIdAreToldApart) {
    Blob file = samples::values();
    ASSERT_EQ(change_light(file, {77, 1}, {.position = Vec3{8, 8, 8}, .direction = {}, .inner_angle = {}, .outer_angle = 90.f, .range = 5.f, .strength = 2.f, .color = 0xff0000ffu}), "");
    const auto data = read_scene_data(file);
    ASSERT_TRUE(data) << data.error();
    ASSERT_EQ(data->lights.size(), 2u);
    EXPECT_EQ(data->lights[0].position.x, 1);
    EXPECT_EQ(data->lights[1].position.x, 8);
    EXPECT_EQ(data->lights[1].direction.y, 1);
    EXPECT_EQ(data->lights[1].inner_angle, 30);
    EXPECT_EQ(data->lights[1].outer_angle, 90);
    EXPECT_EQ(data->lights[1].color, 0xff0000ffu);
    const auto reach = read_light_reach(file);
    ASSERT_TRUE(reach);
    EXPECT_EQ((*reach)[0].range, 4);
    EXPECT_EQ((*reach)[0].strength, 1.5f);
    EXPECT_EQ((*reach)[1].range, 5);
    EXPECT_EQ((*reach)[1].strength, 2);
    EXPECT_EQ(data->points.size(), 1u);
    EXPECT_EQ(data->skipped.size(), 1u); // chunks that nobody understands stay
}

TEST(Scene, PlacesAndParticlesMove) {
    Blob file = samples::values();
    ASSERT_EQ(change_point(file, {88, 0}, {Vec3{1, 1, 1}, Quat{1, 0, 0, 0}}), "");
    ASSERT_EQ(change_particle_instance(file, {99, 0}, {Vec3{2, 2, 2}, std::nullopt}), "");
    const auto data = read_scene_data(file);
    ASSERT_TRUE(data) << data.error();
    EXPECT_EQ(data->points[0].position.z, 1);
    EXPECT_EQ(data->points[0].rotation.x, 1);
    EXPECT_EQ(data->points[0].type, name_hash("CameraPoint"));
    EXPECT_EQ(data->points[0].parameters.size(), 4u);
    EXPECT_EQ(data->particle_instances[0].position.x, 2);
    EXPECT_EQ(data->particle_instances[0].system, 98u);
    EXPECT_EQ(data->particle_instances[0].name, "Smoke");
}

TEST(Scene, MaterialsChange) {
    auto files = samples::scene();
    const auto before = read_texture_file(files.textures);
    ASSERT_EQ(change_material(files.textures, {before->materials[0].id, 0}, {0x80402010u, std::nullopt}), "");
    const auto after = read_texture_file(files.textures);
    ASSERT_TRUE(after);
    EXPECT_EQ(after->materials[0].color, 0x80402010u);
    EXPECT_EQ(after->materials[0].texture, before->materials[0].texture);
}

// The same triangles with the same winding, whatever corner they begin with.
std::vector<std::array<std::uint16_t, 3>> sorted(std::vector<std::array<std::uint16_t, 3>> faces) {
    for (auto& f : faces) std::ranges::rotate(f, std::ranges::min_element(f));
    std::ranges::sort(faces);
    return faces;
}

TEST(Model, StripsDrawTheSameTriangles) {
    // A bent sheet of 12 x 12 squares and, apart from it, a box: long strips, turns and jumps.
    NewModel model = samples::box("Sheet");
    const auto base = static_cast<std::uint32_t>(model.positions.size());
    for (int z = 0; z <= 12; ++z)
        for (int x = 0; x <= 12; ++x) model.positions.push_back({float(x), std::sin(float(x + z)), float(z)}), model.normals.push_back({0, -1, 0}), model.uvs.push_back({}), model.colors.push_back(~0u);
    for (std::uint32_t z = 0; z < 12; ++z)
        for (std::uint32_t x = 0; x < 12; ++x) {
            const std::uint32_t a = base + z * 13 + x;
            model.surfaces[0].faces.push_back({a, a + 1, a + 14}), model.surfaces[0].faces.push_back({a, a + 14, a + 13});
        }
    auto files = samples::scene();
    ASSERT_EQ(add_model(files, model, {}, {0, 0, 0, 1}, Collision::None), "");
    const auto geometry = read_geometry_file(files.geometry);
    ASSERT_TRUE(geometry) << geometry.error();
    const Mesh& mesh = geometry->geometry.back().levels.at(0);
    std::vector<std::array<std::uint16_t, 3>> faces, drawn;
    for (const auto& f : mesh.faces) faces.push_back(f.vertex);
    std::size_t indices = 0;
    for (const auto& s : mesh.strips) {
        const auto part = strip_faces(s);
        drawn.insert(drawn.end(), part.begin(), part.end());
        indices += s.indices.size();
    }
    EXPECT_EQ(faces.size(), model.surfaces[0].faces.size());
    EXPECT_EQ(sorted(drawn), sorted(faces));
    EXPECT_LT(indices, faces.size() * 2);
}

TEST(Model, SceneNamesEverythingOfANewModel) {
    const auto files = samples::scene();
    const auto geometry = read_geometry_file(files.geometry);
    const auto textures = read_texture_file(files.textures);
    const auto instances = read_instance_file(files.instances);
    ASSERT_TRUE(geometry && textures && instances);
    const auto& mesh = geometry->geometry[0].levels.at(0);
    ASSERT_EQ(mesh.material_slots.size(), 1u);
    const auto& material = textures->materials.at(mesh.material_slots[0]);
    EXPECT_EQ(material.texture, textures->textures.at(0).id);
    EXPECT_EQ(instances->instances[0].geometry, geometry->geometry[0].id);
    EXPECT_FLOAT_EQ(instances->instances[0].bounds.min.x, 0);
    EXPECT_FLOAT_EQ(instances->instances[0].bounds.max.z, 4);
    const auto bodies = read_bodies(files.geometry);
    ASSERT_TRUE(bodies);
    ASSERT_EQ((*bodies)[0].size(), 1u);
    EXPECT_FLOAT_EQ((*bodies)[0][0].half.y, 1);
}

TEST(Model, HullOnlyForConvexModels) {
    auto files = samples::scene();
    ASSERT_EQ(add_model(files, samples::box("Convex"), {}, {0, 0, 0, 1}, Collision::Hull), "");
    const auto bodies = read_bodies(files.geometry);
    ASSERT_TRUE(bodies);
    ASSERT_EQ((*bodies)[1].size(), 1u);
    EXPECT_EQ((*bodies)[1][0].points.size(), 8u);
    EXPECT_EQ((*bodies)[1][0].faces.size(), 12u);
    auto dented = samples::box("Dented");
    dented.positions.push_back({0, 0, 0}), dented.normals.push_back({}), dented.uvs.push_back({}), dented.colors.push_back(0);
    dented.surfaces[0].faces.push_back({0, 1, 24});
    const auto before = files.geometry;
    EXPECT_NE(add_model(files, dented, {}, {0, 0, 0, 1}, Collision::Hull), "");
    EXPECT_NE(add_model(files, samples::box("Convex"), {}, {0, 0, 0, 1}, Collision::None), ""); // the name is taken
    EXPECT_EQ(files.geometry, before);
}

TEST(Import, ObjWithMaterial) {
    samples::Folder folder;
    ASSERT_EQ(save_png(samples::picture(20, 20), folder.path / "wood.png"), "");
    samples::write(folder.path / "a.mtl", "newmtl wood\nKd 1 0.5 0\nmap_Kd wood.png\n");
    samples::write(folder.path / "a.obj", "mtllib a.mtl\nv 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nvt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\nusemtl wood\nf 1/1 2/2 3/3 4/4\n");
    const auto model = import_model(folder.path / "a.obj", 2);
    ASSERT_TRUE(model) << model.error();
    EXPECT_EQ(model->positions.size(), 4u);
    ASSERT_EQ(model->surfaces.size(), 1u);
    EXPECT_EQ(model->surfaces[0].faces.size(), 2u);
    EXPECT_EQ(model->surfaces[0].color, 0xff0080ffu);
    ASSERT_FALSE(model->surfaces[0].texture.empty());
    EXPECT_EQ(model->surfaces[0].texture[0].width, 16u);
    EXPECT_FLOAT_EQ(model->positions[2].y, -2); // y points down in the game
    EXPECT_FLOAT_EQ(model->normals[0].z, -1);   // it faced the viewer at +z
    EXPECT_FLOAT_EQ(model->uvs[0][1], 1);
    EXPECT_EQ(model->colors[0], 0xff0080ffu); // the game draws the colours of the vertices
    samples::write(folder.path / "two.mtl", "newmtl a\nKd 1 0 0\nnewmtl b\nKd 0 1 0\n");
    samples::write(folder.path / "two.obj", "mtllib two.mtl\nv 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nusemtl a\nf 1 2 3\nusemtl b\nf 1 3 4\n");
    const auto two = import_model(folder.path / "two.obj");
    ASSERT_TRUE(two) << two.error();
    EXPECT_EQ(two->positions.size(), 6u); // the shared edge has two colours
    for (const auto& [surface, color] : {std::pair(0u, 0xff0000ffu), std::pair(1u, 0xff00ff00u)})
        for (const auto v : two->surfaces[surface].faces[0]) EXPECT_EQ(two->colors[v], color);
    samples::write(folder.path / "b.obj", "v 0 0 0\nf 1 2 3\n");
    EXPECT_FALSE(import_model(folder.path / "b.obj"));
}

TEST(Import, GltfWithTransform) {
    samples::Folder folder;
    Writer data;
    for (const Vec3& p : {Vec3{0, 0, 0}, Vec3{1, 0, 0}, Vec3{0, 1, 0}}) data.put(p);
    for (const std::uint16_t i : {0, 1, 2}) data.put(i);
    samples::write(folder.path / "a.bin", data.out);
    samples::write(folder.path / "a.gltf", R"({"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"translation":[0,0,5],"scale":[2,2,2],"mesh":0}],
        "meshes":[{"primitives":[{"attributes":{"POSITION":0},"indices":1,"material":0}]}],"materials":[{"name":"m","pbrMetallicRoughness":{"baseColorFactor":[1,0,0,1]}}],
        "accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"},{"bufferView":1,"componentType":5123,"count":3,"type":"SCALAR"}],
        "bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":6}],"buffers":[{"uri":"a.bin","byteLength":42}]})");
    const auto model = import_model(folder.path / "a.gltf");
    ASSERT_TRUE(model) << model.error();
    ASSERT_EQ(model->positions.size(), 3u);
    EXPECT_FLOAT_EQ(model->positions[1].x, 2);
    EXPECT_FLOAT_EQ(model->positions[2].y, -2);
    EXPECT_FLOAT_EQ(model->positions[0].z, -5);
    EXPECT_FLOAT_EQ(model->normals[0].z, -1);
    ASSERT_EQ(model->surfaces.size(), 1u);
    EXPECT_EQ(model->surfaces[0].color, 0xff0000ffu);
    samples::write(folder.path / "b.gltf", R"({"scenes":[{"nodes":[0]}],"nodes":[{"children":[0]}]})");
    EXPECT_FALSE(import_model(folder.path / "b.gltf"));
}

TEST(Xbf, CompiledXmlHasTheSameValues) {
    const auto nodes = read_xml(samples::tuning);
    ASSERT_TRUE(nodes);
    const auto file = write_xbf(*nodes);
    ASSERT_TRUE(file) << file.error();
    const auto back = read_xbf(*file);
    ASSERT_TRUE(back) << back.error();
    EXPECT_EQ(compare_xml(*back, *nodes), "");
    EXPECT_EQ((*back)[3].attributes[1].value, "a \t b & c");
}

TEST(Archive, OtherEntriesStay) {
    // An uncompressed archive with three named entries.
    for (const std::size_t size : {std::size_t{0}, std::size_t{3}, std::size_t{200}, std::size_t{70000}}) {
        const std::array<Blob, 3> content{Blob(10, 1), Blob(100, 2), Blob(1000, 3)};
        Writer flags, ids, lengths, offsets, names;
        flags.put(std::uint32_t{3}).put(std::uint32_t{2});
        std::uint32_t at = 0;
        for (std::uint32_t i = 0; i < 3; ++i) ids.put(i + 1), lengths.put(std::uint32_t(content[i].size()) | 0x60000000), names.text(std::string(1, char('a' + i)), 2);
        const auto directory = [&] { return write_parts({{tag("DIDF"), flags.out}, {tag("GRID"), ids.out}, {tag("DLEN"), lengths.out}, {tag("OFST"), offsets.out}, {tag("NAME"), names.out}}, tag("ZDIR")); };
        offsets.out.resize(12);
        at = std::uint32_t(directory().size());
        offsets.out.clear();
        for (const auto& c : content) offsets.put(at), at += std::uint32_t(c.size());
        Blob file = directory();
        for (const auto& c : content) file.insert(file.end(), c.begin(), c.end());
        const Blob fresh(size, 9);
        const auto changed = replace_entries(file, {{1, fresh}});
        ASSERT_TRUE(changed) << changed.error();
        const auto archive = read_archive(*changed);
        ASSERT_TRUE(archive) << archive.error();
        EXPECT_EQ(*read_entry(*changed, *archive, archive->entries[0]), content[0]);
        EXPECT_EQ(*read_entry(*changed, *archive, archive->entries[1]), fresh);
        EXPECT_EQ(*read_entry(*changed, *archive, archive->entries[2]), content[2]);
    }
    EXPECT_FALSE(replace_entries(Blob(20, 0), {}));
}

TEST(ShaderText, MacrosModifiersAndPairs) {
    const auto vertex = assemble("vs.1.1\n#define c_M c[INDEX+3]\n#define INDEX a0.x\n#define c_1 c4\n#define ONE c_1.z\ndcl_position v0 ; comment\ndcl_texcoord1 v3\nmov a0.x, v0.w\ndp4 r0.xy, v0, c_M\nmov oPos, -ONE\nmov oT1.xy, v3.yxzw\n");
    ASSERT_TRUE(vertex) << vertex.error();
    const std::string text = shader::disassemble(*vertex);
    EXPECT_NE(text.find("dcl_texcoord1 v3"), text.npos) << text;
    EXPECT_NE(text.find("-c4.z"), text.npos) << text;
    EXPECT_NE(text.find("c[a0.x + 3]"), text.npos) << text;
    EXPECT_TRUE(shader::translate_vertex(*vertex, {}).ok);
    const auto sum = assemble("vs.1.1\n#define TABLE 40\nmov r0, c[TABLE + 2].w\nmov oPos, r0\n");
    ASSERT_TRUE(sum) << sum.error();
    EXPECT_NE(shader::disassemble(*sum).find("c42.w"), text.npos);
    const auto pixel = assemble("ps.1.1\ndef c0, 0.5f, 1, -2, 0\ntex t0\nmul_x2_sat r0.rgb, 1-t0, v0_bx2\n+ mov r0.a, t0\n");
    ASSERT_TRUE(pixel) << pixel.error();
    const auto result = shader::translate_pixel(*pixel, {});
    EXPECT_TRUE(result.ok) << result.error;
    EXPECT_FALSE(assemble("vs.1.1\nfoo r0, r1\n"));
    EXPECT_FALSE(assemble("mov r0, r1\n"));
}
} // namespace
} // namespace xmn::editor
