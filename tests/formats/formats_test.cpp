#include "samples.h"

#include "formats/animation.h"
#include "formats/archive.h"
#include "formats/audio.h"
#include "formats/interface.h"
#include "formats/lzo.h"
#include "formats/mesh.h"
#include "formats/movie.h"
#include "formats/save.h"
#include "formats/scene.h"
#include "formats/xbf.h"

#include <gtest/gtest.h>
#include <string>

using namespace xmn;
using namespace xmn::formats;
using namespace xmn::test;

#define ASSERT_READ(value) ASSERT_TRUE(value) << (value).error()

namespace {
std::string text_of(const std::vector<std::uint8_t>& data) { return {data.begin(), data.end()}; }

using Pixel = std::array<int, 4>;
Pixel pixel(const Image& image, std::uint32_t x, std::uint32_t y) {
    const std::uint8_t* p = &image.rgba[(std::size_t{y} * image.width + x) * 4];
    return {p[0], p[1], p[2], p[3]};
}
} // namespace

TEST(Lzo, literals_and_short_matches) {
    // "abc", then eight bytes from three back, then the end mark.
    const Data stream = {20, 'a', 'b', 'c', 0xe8, 0x00, 0x11, 0, 0};
    const auto out = lzo_decompress(stream, 11);
    ASSERT_READ(out);
    EXPECT_EQ(text_of(*out), "abcabcabcab");
    EXPECT_FALSE(lzo_decompress(stream, 10));
    EXPECT_FALSE(lzo_decompress(stream, 12));
}

TEST(Lzo, long_and_far_matches) {
    // "wxyz", 20000 bytes from four back (length code 32 with extension), then five from 16385 back (code 16).
    Data stream = {21, 'w', 'x', 'y', 'z', 32};
    std::size_t rest = 20000 - 2 - 31;
    for (; rest > 255; rest -= 255) stream.push_back(0);
    stream.push_back(static_cast<std::uint8_t>(rest));
    stream.insert(stream.end(), {3 << 2, 0, 16 | 3, 1 << 2, 0, 0x11, 0, 0});
    const auto out = lzo_decompress(stream, 4 + 20000 + 5);
    ASSERT_READ(out);
    for (std::size_t i = 0; i < 20004; ++i) ASSERT_EQ((*out)[i], "wxyz"[i % 4]) << i;
    for (std::size_t i = 20004; i < out->size(); ++i) ASSERT_EQ((*out)[i], (*out)[i - 16385]) << i;
}

TEST(Lzo, refuses_matches_before_the_start_and_impossible_sizes) {
    EXPECT_FALSE(lzo_decompress(Data{18, 'a', 0xe8, 0x00, 0x11, 0, 0}, 9));
    EXPECT_FALSE(lzo_decompress(Data{18, 'a', 0x11, 0, 0}, 1u << 30));
}

TEST(Chunk, hash_ignores_case) {
    // Computed by hand: 'A' = 0x41, then 0x410 + 0x42 = 0x452.
    EXPECT_EQ(name_hash("ab"), 0x452u);
    EXPECT_EQ(name_hash("Prop_Box01"), name_hash("PROP_BOX01"));
    EXPECT_LT(name_hash("a name that is long enough to fold"), 0x10000000u);
}

TEST(Chunk, compressed_chunks_are_replaced_by_their_content) {
    const Data inner = chunk("TGVP", Data(40, 7));
    const Data all = Builder().chunk("AAAA", Data{1}).bytes(packed(inner)).chunk("BBBB", {});
    const auto list = split_chunks(all);
    ASSERT_READ(list);
    ASSERT_EQ(list->chunks.size(), 3u);
    EXPECT_EQ(tag_name(list->chunks[1].tag), "TGVP");
    EXPECT_EQ(list->chunks[1].data.size(), 40u);
    EXPECT_EQ(list->chunks[1].data[39], 7);
}

TEST(Chunk, a_chunk_must_fit) {
    Data data = chunk("AAAA", Data(8));
    data.pop_back();
    EXPECT_FALSE(split_chunks(data));
}

TEST(Archive, reads_stored_and_compressed_entries) {
    for (const bool compressed : {false, true}) {
        const Data file = archive(compressed);
        const auto directory = read_archive(file);
        ASSERT_READ(directory);
        ASSERT_EQ(directory->entries.size(), 2u);
        EXPECT_EQ(directory->entries[1].name, "run.fast");
        EXPECT_EQ(directory->entries[1].id, name_hash("run.fast"));
        const auto entry = read_entry(file, *directory, directory->entries[0]);
        ASSERT_READ(entry);
        EXPECT_EQ(*entry, animation_file());
    }
}

TEST(Texture, reads_file_with_material_and_slack) {
    const Data data = texture_file();
    const auto file = read_texture_file(data);
    ASSERT_READ(file);
    EXPECT_EQ(file->slack, 4u);
    ASSERT_EQ(file->textures.size(), 1u);
    EXPECT_EQ(file->textures[0].name, "metal");
    const auto image = decode(file->textures[0].levels.at(0));
    ASSERT_READ(image);
    EXPECT_EQ(pixel(*image, 0, 0), (Pixel{255, 0, 0, 255}));
    EXPECT_EQ(pixel(*image, 1, 3), (Pixel{0, 0, 255, 255}));
    ASSERT_EQ(file->materials.size(), 1u);
    EXPECT_EQ(file->materials[0].texture, name_hash("metal"));
}

TEST(Image, dxt5_alpha_ramp) {
    // Alpha 200 and 100 with the indices 0, 1, 2 in the first pixels.
    const Data block = Builder().u8(200).u8(100).u8(0b10001000).zeros(5).u16(0xffff).u16(0).u32(0);
    const auto image = decode(Picture{PixelFormat::Dxt5, 4, 4, block, {}});
    ASSERT_READ(image);
    EXPECT_EQ(pixel(*image, 0, 0)[3], 200);
    EXPECT_EQ(pixel(*image, 1, 0)[3], 100);
    EXPECT_EQ(pixel(*image, 2, 0)[3], (6 * 200 + 100) / 7);
}

TEST(Image, dxt1_with_the_smaller_colour_first_is_transparent) {
    const Data block = Builder().u16(0).u16(0xffff).u32(0xffffffff);
    const auto image = decode(Picture{PixelFormat::Dxt1, 4, 4, block, {}});
    ASSERT_READ(image);
    EXPECT_EQ(pixel(*image, 0, 0), (Pixel{0, 0, 0, 0}));
}

TEST(Image, bitmap_rows_and_alpha) {
    const Data file = bmp();
    const auto with_alpha = read_bmp(file, true);
    ASSERT_READ(with_alpha);
    const auto image = decode(*with_alpha);
    ASSERT_READ(image);
    EXPECT_EQ(pixel(*image, 0, 0), (Pixel{0, 255, 0, 0x30})); // the second row of the file
    EXPECT_EQ(pixel(*image, 1, 1), (Pixel{0, 0, 255, 0x20}));
    const auto opaque = decode(*read_bmp(file, false));
    ASSERT_READ(opaque);
    EXPECT_EQ(pixel(*opaque, 0, 0)[3], 255);
}

TEST(Image, xbox_textures_are_unswizzled) {
    // 4x2 pixels of 16 bits (V8U8), stored in the order (0,0) (1,0) (0,1) (1,1) (2,0) (3,0) (2,1) (3,1).
    Builder out;
    out.u32(tag("XPR0")).u32(64 + 16).u32(64).u32(0x00040001).u32(0).u32(0).u32(0x01212829).u32(0).u32(0xffffffff);
    out.zeros(64 - out.size());
    for (std::uint16_t i = 0; i < 8; ++i) out.u16(i);
    const Data file = out;
    const auto textures = read_xpr(file);
    ASSERT_READ(textures);
    const auto& level = textures->at(0).levels.at(0);
    ASSERT_EQ(level.width, 4u);
    ASSERT_EQ(level.height, 2u);
    std::vector<int> order;
    for (std::size_t i = 0; i < 16; i += 2) order.push_back(level.pixels[i]);
    EXPECT_EQ(order, (std::vector<int>{0, 1, 4, 5, 2, 3, 6, 7}));
}

TEST(Mesh, reads_a_model) {
    const Data data = geometry_file();
    const auto file = read_geometry_file(data);
    ASSERT_READ(file);
    ASSERT_EQ(file->geometry.size(), 1u);
    const auto& box = file->geometry[0];
    EXPECT_EQ(box.name, "box");
    EXPECT_EQ(box.type, name_hash("propdef"));
    ASSERT_EQ(box.levels.size(), 1u);
    const auto& m = box.levels[0];
    EXPECT_EQ(m.distance, 250);
    EXPECT_EQ(m.positions[3].x, 1);
    EXPECT_EQ(m.colors, (std::vector<std::uint32_t>{0xff0000ff, 0xff00ff00, 0xff00ff00, 0xff0000ff}));
    EXPECT_EQ(m.normals[2].z, 1);
    EXPECT_EQ(m.faces[1].vertex, (std::array<std::uint16_t, 3>{2, 1, 3}));
    EXPECT_EQ(m.material_slots, std::vector<std::uint16_t>{0}); // without the padding
    ASSERT_EQ(box.collision.size(), 3u);
    EXPECT_EQ(box.collision[0].half_extent.y, 2);
    EXPECT_EQ(box.collision[1].points.at(0).z, 6);
    EXPECT_EQ(box.collision[2].meshes.at(0).faces.size(), 2u);
}

TEST(Mesh, strips_alternate_or_follow_their_flags) {
    using Faces = std::vector<std::array<std::uint16_t, 3>>;
    EXPECT_EQ(strip_faces({0, {0, 1, 2, 3}}), (Faces{{0, 1, 2}, {2, 1, 3}}));
    EXPECT_EQ(strip_faces({0, {0, 1, 1, 2, 3}}), (Faces{{1, 2, 3}})); // two faces without an area
    // Bit 15: no face; bit 14: turned.
    EXPECT_EQ(strip_faces({0, {0x8000, 0x8001, 0x4002, 0x8003, 4}}), (Faces{{1, 0, 2}, {2, 3, 4}}));
}

TEST(Mesh, refuses_indices_outside_the_mesh) {
    // The last strip index, 3, becomes 4: search the strip 0 1 2 3 behind its count of 4.
    const Data strip = Builder().u16(4).u16(0).u16(1).u16(2).u16(3);
    Data m = mesh(false);
    const auto found = std::ranges::search(m, strip);
    ASSERT_FALSE(found.empty());
    *(found.end() - 2) = 4;
    const Data bad = form(chunk("TGEO", Builder().chunk("TGHD", Builder().zeros(68)).bytes(m)));
    const auto file = read_geometry_file(bad);
    ASSERT_FALSE(file);
    EXPECT_NE(file.error().find("strip index 4 of 4"), std::string::npos) << file.error();
}

TEST(Mesh, reads_instances_and_skeletons) {
    const Data data = instance_file();
    const auto file = read_instance_file(data);
    ASSERT_READ(file);
    ASSERT_EQ(file->instances.size(), 1u);
    EXPECT_EQ(file->instances[0].geometry, name_hash("box"));
    EXPECT_EQ(file->instances[0].position.z, 30);
    EXPECT_EQ(file->instances[0].parameters.size(), 4u);
    ASSERT_EQ(file->skeletons.size(), 1u);
    EXPECT_EQ(file->skeletons[0].bones[0].parent, -1);
    EXPECT_EQ(file->skeletons[0].bones[1].parent, 0);
    EXPECT_EQ(file->skeletons[0].bones[1].offset.y, 1);
}

TEST(Mesh, reads_a_character) {
    const Data data = character();
    const auto hero = read_character(data);
    ASSERT_READ(hero);
    EXPECT_EQ(hero->textures.size(), 1u);
    ASSERT_EQ(hero->geometry.at(0).levels.size(), 1u);
    const auto& m = hero->geometry[0].levels[0];
    EXPECT_EQ(m.shadow.at(0).faces.size(), 2u);
    EXPECT_EQ(m.shadow[0].weights.at(0)[0].bone, 1); // of the skeleton of the drawn mesh
    EXPECT_EQ(m.distance, 250); // of the mesh, not of its shadow
    // Positions 1 and 2 in the second list, which holds the bones 2 and 1.
    EXPECT_EQ(m.weights.at(3)[0].weight, 200);
    EXPECT_EQ(m.weights[3][0].bone, 1);
    EXPECT_EQ(m.weights[3][1].bone, 0);
    EXPECT_EQ(m.weights[3][2].bone, 0); // without weight
    EXPECT_EQ(m.bone_pivots.size(), 2u);
    EXPECT_EQ(m.materials.at(0).id, name_hash("skin"));
    EXPECT_EQ(hero->skipped, std::vector<std::uint32_t>{tag("HRDM")});
}

TEST(Mesh, skin_without_lists_names_the_bones) {
    const auto read = [](std::uint8_t bone) {
        Builder weights;
        for (int i = 0; i < 3; ++i) weights.u8(bone).u8(255).zeros(6);
        Builder m;
        m.chunk("TGPH", Builder().u16(2).u8(4).u8(0).u16(3).u16(1).u16(1).u16(0).u8(2).u8(0).u8(1).u8(0).u32(1));
        m.chunk("TGVP", Builder().zeros(36)).chunk("TGVI", weights).chunk("TGFP", Builder().u16(0).u16(0).u16(1).u16(2));
        m.chunk("TGFM", Builder().u8(0).u8(0).u16(3).u16(0).u16(1).u16(2).u16(0));
        return read_geometry_file(form(chunk("TGEO", Builder().chunk("TGHD", Builder().zeros(68)).chunk("TGPT", m))));
    };
    const auto file = read(2);
    ASSERT_READ(file);
    EXPECT_EQ(file->geometry[0].levels.at(0).weights.at(2)[0].bone, 1);
    EXPECT_FALSE(read(0));
    EXPECT_FALSE(read(3));
}

TEST(Animation, reads_tracks_and_events) {
    const Data data = animation_file();
    const auto list = read_animation_file(data);
    ASSERT_READ(list);
    ASSERT_EQ(list->size(), 1u);
    const auto& a = list->at(0);
    EXPECT_EQ(a.name, "Wave_Anim");
    EXPECT_EQ(a.nodes.at(1).name, "Head");
    ASSERT_EQ(a.tracks.size(), 4u);
    EXPECT_EQ(a.tracks[0].kind, TrackKind::Rotation);
    EXPECT_EQ(a.tracks[0].node, 1u);
    EXPECT_EQ(a.tracks[0].keys[1].value[1], 1);
    EXPECT_EQ(a.tracks[1].flags, 0u); // the flags belong to the track right behind them
    EXPECT_EQ(a.tracks[3].parameter, name_hash("fov"));
    EXPECT_EQ(a.tracks[3].keys[1].value[0], 60);
    EXPECT_EQ(a.duration(), 2);
    ASSERT_EQ(a.events.size(), 1u);
    EXPECT_EQ(a.events[0].time, 1.5f);
}

TEST(Animation, names_the_damage_of_a_text_mode_copy) {
    Builder content;
    content.chunk("DEFI", Builder().u32(1).text("Root", 28).f32(0).u32(0x0a0a));
    content.chunk("AROT", Builder().u32(0).floats({0, 0, 0, 0, 1}));
    const Data good = form(chunk("ANIM", content));
    ASSERT_READ(read_animation_file(good));
    Data copied;
    for (const auto byte : good) {
        if (byte == 0x0a) copied.push_back(0x0d);
        copied.push_back(byte);
    }
    const auto result = read_animation_file(copied);
    ASSERT_FALSE(result);
    EXPECT_NE(result.error().find("text mode: 2 bytes"), std::string::npos) << result.error();
}

TEST(Animation, reads_blend_times) {
    const Data data = blend_file();
    const auto blends = read_blend_file(data);
    ASSERT_READ(blends);
    ASSERT_EQ(blends->size(), 2u);
    EXPECT_EQ((*blends)[0].seconds, 0.5f);
    EXPECT_EQ((*blends)[1].from, name_hash("run"));
}

TEST(Scene, reads_scene_and_index) {
    const Data zit = scene_file(), zix = index_file();
    const auto scene = read_scene_file(zit);
    ASSERT_READ(scene);
    EXPECT_EQ(scene->instances, "Room.INS");
    EXPECT_EQ(scene->navigation, "Room.NAV");
    EXPECT_EQ(scene->bounds.min.y, -50);
    const auto index = read_index_file(zix);
    ASSERT_READ(index);
    ASSERT_EQ(index->size(), 2u);
    EXPECT_EQ((*index)[1].name, "box_1_t_TGIN");
    EXPECT_EQ((*index)[1].offset, 16);
}

TEST(Scene, reads_walk_grid) {
    const Data data = navigation_file();
    const auto grids = read_navigation_file(data);
    ASSERT_READ(grids);
    const auto& grid = grids->at(0);
    EXPECT_EQ(grid.width, 3u);
    EXPECT_EQ(grid.depth, 3u);
    EXPECT_TRUE(grid.walkable(1, 1));
    EXPECT_TRUE(grid.walkable(2, 2));
    EXPECT_FALSE(grid.walkable(0, 0));
}

TEST(Scene, reads_objects) {
    const Data data = scene_data();
    const auto scene = read_scene_data(data);
    ASSERT_READ(scene);
    EXPECT_EQ(scene->points.at(0).type, name_hash("pickup"));
    EXPECT_EQ(scene->points[0].position.y, 2);
    EXPECT_EQ(scene->attachments.at(0).parent, name_hash("box_1"));
    EXPECT_EQ(scene->lights.at(0).outer_angle, 45);
    EXPECT_EQ(scene->lights[0].color, 0xffff8000u);
    EXPECT_EQ(scene->lights[0].range, 12);
    EXPECT_EQ(scene->lights[0].strength, 2);
    EXPECT_EQ(scene->splines.at(0).points.at(0).out.z, 6);
    const auto& nodes = scene->graphs.at(0).nodes; // the first node has parameters behind it
    EXPECT_EQ(nodes.at(0).type, name_hash("pickup"));
    EXPECT_EQ(nodes[1].position.x, 2);
    EXPECT_EQ(nodes[0].links, std::vector<std::uint16_t>{1});
    EXPECT_EQ(nodes[1].links, std::vector<std::uint16_t>{0});
    EXPECT_EQ(scene->volumes.at(0).visible.at(0), name_hash("hall"));
    EXPECT_EQ(scene->forces.at(0).acceleration.y, 0.5f);
    EXPECT_EQ(scene->particles.at(0).force, name_hash("wind"));
    EXPECT_EQ(scene->particles[0].materials.size(), 1u);
    EXPECT_EQ(scene->particle_instances.at(0).system, name_hash("smoke"));
    ASSERT_EQ(scene->skipped.size(), 1u);
}

TEST(Xbf, equals_its_source) {
    const Data compiled = xbf(), source = xml();
    const auto nodes = read_xbf(compiled);
    ASSERT_READ(nodes);
    ASSERT_EQ(nodes->size(), 3u);
    EXPECT_EQ((*nodes)[1].attributes.at(0).value, "Ranged");
    EXPECT_EQ((*nodes)[2].depth, 1u);
    auto elements = read_xml(text_of(source));
    ASSERT_READ(elements);
    EXPECT_EQ(compare_xml(*nodes, *elements), "");
    (*elements)[1].attributes[0].second = "Melee";
    EXPECT_NE(compare_xml(*nodes, *elements), "");
}

TEST(Xbf, refuses_an_element_that_is_its_own_child) {
    Data data = xbf();
    data[40] = 20; // the first child of the root
    EXPECT_FALSE(read_xbf(data));
}

TEST(Xml, says_the_line_of_an_error) {
    const auto bad = read_xml("<a>\n<b x=1/>\n</a>");
    ASSERT_FALSE(bad);
    EXPECT_TRUE(bad.error().starts_with("line 2")) << bad.error();
    EXPECT_FALSE(read_xml("<a><b></a>"));
    EXPECT_FALSE(read_xml("<a/><b/>"));
    const auto entities = read_xml("<a t=\"1 &lt; 2 &amp;&quot;\"/>");
    ASSERT_READ(entities);
    EXPECT_EQ((*entities)[0].attributes[0].second, "1 < 2 &\"");
}

TEST(Interface, reads_texts) {
    const Data data = string_table();
    const auto table = read_string_table(data);
    ASSERT_READ(table);
    EXPECT_EQ(table->texts.at(name_hash("a")), "Na\xefve");
    EXPECT_EQ(table->texts.at(name_hash("b")), "Ja");
}

TEST(Interface, reads_library_package_and_font) {
    const Data library = ui_library(), package = ui_package(), abc = font();
    const auto assets = read_ui_library(library);
    ASSERT_READ(assets);
    EXPECT_EQ(assets->at(0).textures.size(), 1u);
    const auto& glyph = assets->at(0).fonts.at(0).glyphs.at(0);
    EXPECT_EQ(glyph.code, 'A');
    EXPECT_EQ(glyph.u1, 13);
    EXPECT_EQ(glyph.v1, 16);
    const auto content = read_ui_package(package);
    ASSERT_READ(content);
    ASSERT_EQ(content->resources.size(), 1u);
    EXPECT_EQ(content->resources[0].name, "logo");
    const auto image = decode(content->resources[0].picture);
    ASSERT_READ(image);
    EXPECT_EQ(pixel(*image, 1, 0), (Pixel{0x66, 0x55, 0x44, 0x80}));
    const auto letters = read_abc_font(abc);
    ASSERT_READ(letters);
    EXPECT_EQ(letters->glyphs.at(0).code, 'a');
    EXPECT_EQ(letters->glyphs[0].width, 9);
}

TEST(Audio, reads_bank_and_decodes) {
    const Data data = sound_bank();
    const auto bank = read_sound_bank(data);
    ASSERT_READ(bank);
    ASSERT_EQ(bank->sounds.size(), 2u);
    // The table of ids says that 100 is the second sound.
    EXPECT_EQ(bank->sounds[0].id, 200u);
    EXPECT_EQ(bank->sounds[1].id, 100u);
    EXPECT_EQ(bank->sounds[1].file_id, 400u);
    EXPECT_EQ(bank->sounds[0].file, "tick.wav");
    EXPECT_TRUE(bank->sounds[0].loop);
    EXPECT_EQ(bank->sounds[0].frames(), 8u);
    EXPECT_EQ(bank->sounds[1].channels, 2u);
    EXPECT_EQ(bank->sounds[1].frames(), 4u);
    EXPECT_EQ(bank->cues.at(0).id, 500u);

    // Step 7, code 7: 7/8 + 7 + 7/2 + 7/4 = 0 + 7 + 3 + 1 = 11. Then step 16, code 0: 2 more.
    const auto mono = decode_adpcm(Data{0x07}, 1);
    EXPECT_EQ(mono, (std::vector<std::int16_t>{11, 13}));
    // Left has the low nibbles, right the high ones, each with its own state.
    const auto stereo = decode_adpcm(Data{0xf7, 0x00}, 2);
    EXPECT_EQ(stereo, (std::vector<std::int16_t>{11, -11, 13, -9}));
    // Two parts give the same as one.
    AdpcmState states[2];
    std::int16_t parts[4];
    EXPECT_EQ(decode_adpcm(Data{0x00}, 2, states, decode_adpcm(Data{0xf7}, 2, states, parts)), parts + 4);
    EXPECT_TRUE(std::ranges::equal(parts, stereo));
}

TEST(Movie, reads_streams) {
    const Data data = movie();
    const auto info = read_movie(data);
    ASSERT_READ(info);
    EXPECT_EQ(info->width, 640u);
    EXPECT_EQ(info->height, 448u);
    EXPECT_NEAR(info->frame_rate, 29.97, 0.001);
    EXPECT_NEAR(info->duration, 2 + 1 / 29.97, 0.001);
    ASSERT_EQ(info->audio.size(), 1u);
    EXPECT_EQ(info->audio[0].channels, 2u);
    EXPECT_EQ(info->audio[0].rate, 48000u);
}

TEST(Save, reads_profile) {
    const Data data = save();
    const auto file = read_save(data);
    ASSERT_READ(file);
    const auto& p = file->profiles[0];
    EXPECT_EQ(p.name, "Tester");
    EXPECT_TRUE(p.valid);
    EXPECT_FALSE(file->profiles[1].valid);
    EXPECT_EQ(p.current_mission, 4);
    EXPECT_EQ(p.danger_room, 0x1fu);
    EXPECT_EQ(p.costume[0], 2);
    EXPECT_EQ(p.mutations[2][4], 14 % 6);
    EXPECT_EQ(p.points, 1234u);
    EXPECT_EQ(p.music_volume, 100u);
    EXPECT_EQ(p.difficulty, 108u);
    EXPECT_EQ(p.rumble, 1u);
    EXPECT_EQ(p.invert_y, 1u);
    EXPECT_TRUE(p.missions[3].completed);
    EXPECT_FALSE(p.missions[4].completed);
    EXPECT_EQ(p.missions[30].value, 30u);
    EXPECT_EQ(p.bonus_locked[0], 1);
}
