#pragma once
#include "builder.h"
#include "common/describe.h"

// One small valid file of each kind. The names and numbers are made up.
namespace xmn::test {
using tools::Kind;

struct Sample {
    std::string name; // with the extension that the game uses
    Kind kind;
    Data data;
};

inline Data form(Bytes content) { return chunk("FORM", content); }

// 4x4 pixels: DXT1 with the colours red (index 0) and blue (index 1) in columns.
inline Data xpr() {
    Builder pixels;
    pixels.u16(0xf800).u16(0x001f).u32(0x44444444);
    Builder out;
    out.u32(formats::tag("XPR0")).u32(2048 + 8).u32(2048);
    out.u32(0x00040001).u32(0).u32(0).u32(0x02210c29).u32(0).u32(0xffffffff);
    out.zeros(2048 - out.size());
    return out.bytes(pixels);
}

// 2x2 pixels with a palette; the bottom row comes first.
inline Data bmp() {
    Builder out;
    out.u8('B').u8('M').u32(0).u32(0).u32(54 + 4 * 4);
    out.u32(40).u32(2).u32(2).u16(1).u16(8).u32(0).u32(8).u32(0).u32(0).u32(4).u32(0);
    out.u32(0x10000000).u32(0x200000ff).u32(0x3000ff00).u32(0x40ff0000); // alpha, red, green, blue
    return out.u8(0).u8(1).u16(0).u8(2).u8(3).u16(0);
}

inline Data tga() {
    Builder out;
    out.u8(0).u8(0).u8(2).zeros(9).u16(2).u16(1).u8(24).u8(0);
    return out.u8(1).u8(2).u8(3).u8(4).u8(5).u8(6);
}

inline Data texture(std::string_view name) {
    const Data header = Builder().u32(id(name)).u16(4).u16(4).zeros(12).text(name, 32);
    return chunk("TXRC", Builder().chunk("TXRH", header).chunk("TXPR", Builder().u32(0).bytes(xpr())));
}
inline Data material(std::string_view name, std::string_view texture) {
    const Data header = Builder().u32(0).u32(0).u32(id(name)).u32(id(texture)).u32(0xff969696);
    return chunk("MTL2", Builder().chunk("MTLD", header).chunk("MTLS", Builder().zeros(12)));
}
inline Data texture_file() {
    Builder content;
    content.bytes(packed(texture("metal")));
    const Data list = Builder().chunk("SMTH", Builder().u32(1)).bytes(material("shiny", "metal"));
    return Builder().bytes(form(content.chunk("SMTL", list))).u32(0x12345678); // with left-over bytes
}

// A square of two triangles with everything that a mesh can have.
inline Data mesh(bool skinned, std::uint16_t flags = 0) {
    Builder m;
    m.chunk("TGPH", Builder().u16(flags | (skinned ? 2 : 1)).u8(4).u8(0).u16(4).u16(2).u16(1).u16(0).u8(skinned ? (flags & 0x800 ? 1 : 2) : 0).u8(0).u8(1).u8(0).u32(77));
    m.chunk("TIVC", Builder().chunk("TIDA", Builder().u32(0xff0000ff).u32(0xff00ff00)).chunk("TII8", Builder().u8(0).u8(1).u8(1).u8(0)));
    m.chunk("TIVN", Builder().chunk("TIDA", Builder().floats({0, 0, 1})).chunk("TII6", Builder().zeros(8)));
    m.chunk("TGVU", Builder().floats({0, 0, 1, 0, 0, 1, 1, 1}));
    m.chunk("TGVP", Builder().floats({0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 1, 0}));
    if (skinned) {
        Builder weights;
        for (int i = 0; i < 4; ++i) weights.u8(1).u8(200).u8(2).u8(55).u8(9).u8(0).zeros(2);
        m.chunk("TGVI", weights);
        if (!(flags & 0x800)) m.chunk("TGPB", Builder().u32(1).floats({0, 0, 0})).chunk("TGPB", Builder().u32(2).floats({0, 1, 0}));
        m.chunk("TGBP", Builder().u16(2).u16(1).u8(1).u16(2).u8(2).u8(1).u8(0));
    }
    m.chunk("TGFP", Builder().u8(0).u8(0x33).u16(0).u16(1).u16(2).u8(0).u8(0x33).u16(2).u16(1).u16(3));
    m.chunk("TGFM", Builder().u8(skinned ? 4 : 0).u8(0).u16(4).u16(0).u16(1).u16(2).u16(3));
    return chunk("TGPT", m);
}
inline Data geometry(std::string_view name, bool skinned) {
    Builder g;
    g.chunk("TGHD", Builder().floats({0, 0, 0, 1, 1, 0}).u32(id(name)).text(name, 32).u32(id(name)).u32(id(name)));
    g.chunk("TGTD", Builder().u32(id("PropDef")).u32(5)).chunk("TGFR", Builder().u16(0).u16(1));
    g.bytes(packed(mesh(skinned)));
    if (skinned) g.bytes(packed(mesh(true, 0x800))); // says one bone, uses both of the drawn mesh
    g.chunk("TGLO", Builder().f32(250).f32(0).u32(77));
    if (skinned) g.bytes(chunk("TMTB", material("skin", "metal")));
    else g.chunk("TMT2", Builder().u16(0).u16(0xffff));
    Builder body;
    body.chunk("HR1D", Builder().zeros(104)).chunk("HBOS", Builder().floats({1, 2, 3, 0}));
    body.chunk("HCOS", Builder().u16(1).u16(0).u32(0).floats({4, 5, 6}));
    body.chunk("HMOS", chunk("HTMS", chunk("HT1S", mesh(false))));
    return chunk("TGEO", g.chunk("HRBM", chunk("HRBD", body)));
}
inline Data geometry_file() { return form(Builder().chunk("HMTD", Builder().u32(1).u32(1).u32(0)).bytes(packed(geometry("box", false)))); }

inline Data instance(std::string_view name, std::string_view of) {
    // Turned by a quarter around y, moved to 10, 20, 30.
    const Data header = Builder().u32(0x63).u32(0).floats({0, 0.70710678f, 0, 0.70710678f}).floats({10, 20, 30}).floats({10, 20, 29, 10, 21, 30})
                            .u32(id(name)).u32(id(of)).u32(0).u32(id(name)).u32(0).text(name, 32);
    return chunk("TGIN", Builder().chunk("TGIH", header).chunk("TGIT", Builder().u32(id("prop")).u32(9)));
}
inline Data skeleton() {
    Builder bones;
    bones.u16(2).u16(60).u32(0).u32(id("rig"));
    bones.u16(1).u16(0).floats({0, 0, 0}).u32(id("Root")).text("Root", 32).u32(0).u32(id("Root"));
    return bones.u16(2).u16(1).floats({0, 1, 0}).u32(id("Head")).text("Head", 32).u32(id("Root")).u32(id("Head"));
}
inline Data instance_file() { return form(Builder().bytes(packed(instance("box_1", "box"))).bytes(chunk("MDL2", chunk("MDLB", skeleton())))); }
inline Data character() {
    return chunk("FMDL", chunk("MODL", Builder().bytes(packed(texture("metal"))).bytes(packed(geometry("body", true))).bytes(instance("body", "body")).chunk("HRDM", {})));
}

inline Data animation() {
    Builder a;
    a.chunk("DEFI", Builder().u32(id("wave")).text("Root", 28).f32(0).u32(id("Root")).text("Head", 28).f32(0).u32(id("Head")));
    a.chunk("AFLR", Builder().u32(8)).chunk("AROT", Builder().u32(1).floats({0, 0, 0, 0, 1}).floats({0.5f, 0, 1, 0, 0}));
    a.chunk("ATRA", Builder().u32(0).floats({0, 1, 2, 3}).floats({2, 4, 5, 6})).chunk("ASCA", Builder().u32(0).floats({0, 1, 1, 1}));
    a.chunk("AGCB", Builder().u32(0).u32(id("FOV")).u32(1).floats({0, 45, 1, 60}));
    a.chunk("ACBI", Builder().u32(0)).chunk("ACBH", Builder().u32(id("sound")).u32(4).u32(id("name")).u32(8).u32(0).u32(0).u32(0));
    a.chunk("ACBD", Builder().u32(id("sound")).f32(1.5f).u32(id("step")).u32(0));
    return chunk("ANIM", a);
}
inline Data animation_file() { return form(Builder().chunk("ZAFE", Builder().text("Wave_Anim", 64)).bytes(animation())); }
inline Data blend_file() { return Builder().u32(formats::tag("madd")).u32(1).u32(0).u32(0).u32(0x800000).u32(id("run")).u32(0).u32(0x400000); }

inline Data archive(bool compressed) {
    const Data first = animation_file(), second = form(animation());
    const Data stored[2] = {compressed ? lzo_store(first) : first, compressed ? lzo_store(second) : second};
    Builder directory;
    directory.chunk("DIDF", Builder().u32(2).u32(compressed ? 3 : 2)).chunk("GRID", Builder().u32(id("walk")).u32(id("run.fast")));
    directory.chunk("DLEN", Builder().u32(0x60000000 | static_cast<std::uint32_t>(first.size())).u32(0x60000000 | static_cast<std::uint32_t>(second.size())));
    const std::size_t offsets = 8 + directory.size() + 8;
    directory.chunk("OFST", Builder().u32(0).u32(0));
    if (compressed) directory.chunk("CLEN", Builder().u32(0x60000000 | static_cast<std::uint32_t>(stored[0].size())).u32(0x60000000 | static_cast<std::uint32_t>(stored[1].size())));
    directory.chunk("NAME", Builder().text("walk", 5).text("run.fast", 9));
    Builder out;
    out.chunk("ZDIR", directory);
    for (std::size_t i = 0; i < 2; ++i) {
        out.zeros((64 - out.size() % 64) % 64);
        out.patch(offsets + 4 * i, static_cast<std::uint32_t>(out.size()));
        out.bytes(stored[i]);
    }
    return out;
}

inline Data scene_file() {
    Builder terrain;
    terrain.chunk("TEHD", Builder().floats({50, 50, 50, -50, -50, -50}).zeros(24));
    terrain.chunk("ZFTX", Builder().text("Room.TXR", 12)).chunk("ZFGE", Builder().text("Room.GEO", 12)).chunk("ZFIS", Builder().text("Room.INS", 12));
    terrain.chunk("ZFSD", Builder().text("Room.DAT", 12)).chunk("ZFAN", Builder().text("Room.ZAN", 12)).chunk("NMFE", Builder().text("Room.NAV", 12));
    return chunk("FSCN", chunk("TERR", terrain));
}
inline Data index_file() {
    constexpr std::string_view text = "239786112\tRoom__TOP\tTXR\t         0\t          -1\t1140568827\r\n73855665\tbox_1_t_TGIN\tINS\t        16\t     1234972\t1140568827\r\n";
    return Data(text.begin(), text.end());
}
// 3x3 squares; the middle one and the last one are walkable.
inline Data navigation_file() {
    return form(chunk("SDNM", Builder().u16(1).u16(1).floats({-1, 0, -1, 2, 3, 2, 1}).u32(4).u8(0x10).u8(0x01).u16(0)));
}
inline Data scene_data() {
    Builder s;
    s.chunk("SDPT", Builder().u32(48).u32(0).u32(id("spot")).u32(0).u32(0).floats({1, 2, 3, 0, 0, 0, 1}).u32(id("Pickup")).u32(3));
    s.chunk("SDDA", Builder().u32(44).u32(id("hand")).u32(id("box_1")).u32(id("Root")).floats({4, 5, 6, 0, 0, 0, 1}));
    s.bytes(chunk("ZLIT", chunk("LITO", Builder().u32(id("lamp")).u32(1).zeros(8).floats({1, 2, 3, 0, -1, 0, 12, 30, 45, 0}).u32(0xffff8000).u32(7).f32(2).zeros(28))));
    s.chunk("SPLN", Builder().u16(56).u16(1).u32(id("path")).u32(0).u32(1).u32(2).floats({1, 2, 3, 0, 0, 0, 4, 5, 6}).u32(1));
    Builder graph;
    graph.u16(3).u16(2).u16(2).u16(0);
    graph.floats({1, 0, 0, 0, 0, 0, 1}).u32(id("n1")).u32(8).floats({1, 1}).u16(1).u16(0).u16(0).u8(1).u8(0).u32(id("Pickup")).u32(6);
    graph.floats({2, 0, 0, 0, 0, 0, 1}).u32(id("n2")).u32(0).floats({1, 1}).u16(1).u16(1).u16(0).u8(1).u8(0);
    s.chunk("SDNP", graph.u16(1).u16(0));
    s.bytes(chunk("ZPVS", chunk("PVSO", Builder().u32(id("room")).floats({0, 0, 0, 1, 1, 1}).u32(1).zeros(20).u32(id("hall")))));
    s.bytes(chunk("WSMC", chunk("WSMO", Builder().u32(id("wind")).u32(1).floats({0, 0.5f, 0}).zeros(72))));
    const Data system = Builder().u32(396).u32(257).u32(id("smoke")).zeros(8).u32(id("puff")).u32(0).text("smoke", 32).zeros(204).u32(id("wind")).zeros(128);
    s.bytes(chunk("ZPEF", Builder().chunk("ZPED", system).bytes(material("smoke_m", "metal"))));
    const Data place = Builder().u32(80).u32(id("smoke_1")).u32(id("smoke")).zeros(8).floats({7, 8, 9, 0, 0, 0, 1}).text("smoke_1", 32);
    s.bytes(chunk("ZPEI", chunk("ZPID", place)));
    return form(s.chunk("ZSCD", Builder().zeros(8)));
}

// <Weapon><Type Kind="Ranged"/><Sound/></Weapon>
inline Data xbf() {
    // root at 20 with its children at 40; Type at 48 with its attribute at 68; Sound at 76; text at 96
    Builder nodes;
    nodes.u32(id("Weapon")).u32(0).u16(2).u16(0).u32(40).u32(0);
    nodes.u32(48).u32(76);
    nodes.u32(id("Type")).u32(20).u16(0).u16(1).u32(0).u32(68);
    nodes.u32(id("Kind")).u32(96);
    nodes.u32(id("Sound")).u32(20).u16(0).u16(0).u32(0).u32(0).text("Ranged", 7);
    return Builder().u32(formats::tag("ZXBF")).u32(0x10001).u32(104).u32(1).u32(20).bytes(nodes);
}
inline Data xml() {
    constexpr std::string_view text = "<?xml version=\"1.0\"?>\n<!-- a > b -->\n<weapon>\n  <Type Kind='Ranged'/><Sound></Sound>\n</weapon>\n";
    return Data(text.begin(), text.end());
}

inline Data string_table() {
    Builder out;
    out.u32(formats::tag("ZSTR")).u32(1).u32(0).u32(2);
    out.u32(id("A")).u32(1).u32(id("B")).u32(0).u32(40).u32(43).text("Ja", 3).text("Na\xefve", 6);
    out.patch(8, static_cast<std::uint32_t>(out.size()));
    return out;
}

inline Data sound_bank() {
    // Header with nine tables (seven are described), ids, records, then 4 + 4 bytes of sound.
    constexpr std::uint32_t start = 0x84, sample_ids = start, samples = sample_ids + 16, file_ids = samples + 56, files = file_ids + 16, cue_ids = files + 168,
                            cues = cue_ids + 8, end = cues + 16;
    Builder out;
    out.u32(formats::tag("ZSND")).u32(formats::tag("XBOX")).u32(0x1000).u32(end);
    out.u32(0).u32(start).u32(start);
    out.u32(2).u32(sample_ids).u32(samples).u32(2).u32(file_ids).u32(files);
    out.u32(0).u32(cue_ids).u32(cue_ids).u32(1).u32(cue_ids).u32(cues);
    out.zeros(start - out.size());
    out.u32(100).u32(1).u32(200).u32(0);
    out.u16(0).u16(1).u32(22050).u32(0).u32(0).u32(6).u32(0).u32(1);
    out.u16(1).u16(0).u32(44100).u32(0).u32(0).u32(0).u32(0).u32(2);
    out.u32(300).u32(0).u32(400).u32(1);
    out.u32(end).u32(4).u32(0x6a).zeros(8).text("tick.wav", 64);
    out.u32(end + 4).u32(4).u32(0x6a).zeros(8).text("tock.wav", 64);
    out.u32(500).u32(0).u32(0xffff007f).u32(0).u32(end).u32(0);
    return out.u8(0x07).u8(0x00).u8(0x0f).u8(0x00).u8(0x07).u8(0x70).u8(0x0f).u8(0xf0);
}

inline Data movie() {
    const auto big = [](Builder& out, std::uint32_t value, int bytes) {
        while (bytes--) out.u8(static_cast<std::uint8_t>(value >> 8 * bytes));
    };
    const auto stamp = [&](Builder& out, std::uint32_t time) { // 90000 to the second
        big(out, 0x21 | (time >> 30) << 1, 1);
        big(out, (time >> 15 & 0x7fff) << 1 | 1, 2);
        big(out, (time & 0x7fff) << 1 | 1, 2);
    };
    const auto packet = [&](Builder& out, std::uint32_t stream, const Data& content) {
        big(out, 0x100 | stream, 4);
        big(out, static_cast<std::uint32_t>(content.size()), 2);
        out.bytes(content);
    };
    Builder out;
    big(out, 0x1ba, 4);
    out.zeros(8);
    Builder video;
    stamp(video, 90000);
    big(video, 0x1b3, 4);
    big(video, 640u << 20 | 448u << 8 | 0x14, 4);
    packet(out, 0xe0, video);
    Builder audio;
    audio.u8(0xff).u8(0x0f);
    big(audio, 0x80000020, 4);
    audio.u8(3).u8(18).u8(4).u8(2);
    big(audio, 48000, 4);
    big(audio, 96000, 4);
    big(audio, 500, 2);
    audio.u8(4).u8(0);
    packet(out, 0xc0, audio);
    Builder last;
    stamp(last, 270000);
    packet(out, 0xe0, last.zeros(4));
    big(out, 0x1b9, 4);
    return out;
}

inline Data ui_library() {
    Builder font;
    font.chunk("HFNT", Builder().u16(20).u16(1).zeros(5).text("page.zmp", 37).u16('A').u16(3).u16(4).u16(0).u16(10).u16(12));
    font.bytes(texture("page"));
    Builder asset;
    asset.chunk("HAST", Builder().text("C:\\ui\\page.zft", 164)).chunk("UFNT", font);
    return chunk("ULIB", Builder().chunk("HLIB", Builder().zeros(164)).chunk("UAST", asset));
}
inline Data ui_package() {
    Builder picture; // 2x1 pixels, 32 bits
    picture.u32(0).u32(4).u32(8).u32(0x24).u32(0x2c).u32(0x2c).u32(2).u32(1).u32(32).u32(0xff112233).u32(0x80445566);
    const std::uint32_t header = 0x1c + 3 * 16;
    const auto size = static_cast<std::uint32_t>(picture.size());
    const Data table = Builder().u32(0).u32(0).u32(1).u32(0).u32(0).u32(size).u32(0x0080029a).u32(size);
    const Data names = Builder().u32(1).u32(0).u32(12).text("logo", 5);
    Builder out;
    out.u32(header).zeros(20).u32(3);
    std::uint32_t at = header;
    const auto section = [&](std::size_t bytes, std::uint32_t kind) {
        out.u32(at).u32(static_cast<std::uint32_t>(bytes)).u32(kind).u32(1);
        at += static_cast<std::uint32_t>(bytes);
    };
    section(size, 0x29a0000);
    section(table.size(), 1);
    section(names.size(), 2);
    return out.bytes(picture).bytes(table).bytes(names);
}
inline Data font() { return Builder().u32(4).u32(20).u32(128).u32(256).u32(16).u16('a').u16('b').u32(1).floats({0, 0.25f, 0.5f, 0.75f}).u16(0).u16(1).u16(9).u16(2); }

inline Data save() {
    Builder out;
    out.u32(0xdeadbeef).zeros(8);
    out.text("Tester", 32).u8(1).u8(4).u16(0).u32(0x1f).u8(2).u8(0).u8(1);
    for (std::uint8_t i = 0; i < 15; ++i) out.u8(i % 6);
    out.zeros(9).u8(0).u32(1234);
    for (std::uint32_t i = 0; i < 9; ++i) out.u32(100 + i);
    out.zeros(4).u32(1).u32(0).u32(1).u32(0).zeros(4);
    for (std::uint8_t i = 0; i < 31; ++i) out.u8(i < 4).u8(5).u8(1).u8(2).u32(0).u32(i);
    out.u8(1).zeros(8);
    return out.zeros(12 + 4 * 520 - out.size());
}

inline std::vector<Sample> samples() {
    return {{"a.zal", Kind::Archive, archive(false)},       {"b.zal", Kind::Archive, archive(true)},      {"a.TXR", Kind::Texture, texture_file()},
            {"a.zmp", Kind::Bitmap, bmp()},                 {"a.xpr", Kind::Xpr, xpr()},                  {"a.raw", Kind::RawScreen, Data(512 * 3 * 2, 9)},
            {"a.tga", Kind::Tga, tga()},                    {"a.GEO", Kind::Geometry, geometry_file()},   {"a.INS", Kind::Instances, instance_file()},
            {"hero", Kind::Character, character()},         {"a.ZAN", Kind::Animation, animation_file()}, {"a.mad", Kind::Blend, blend_file()},
            {"a.NAV", Kind::Navigation, navigation_file()}, {"a.DAT", Kind::SceneData, scene_data()},     {"a.ZIT", Kind::Scene, scene_file()},
            {"a.ZIX", Kind::Index, index_file()},           {"a.xbf", Kind::Xbf, xbf()},                  {"a.xml", Kind::Xml, xml()},
            {"a.zst", Kind::Strings, string_table()},       {"a.zss", Kind::Sound, sound_bank()},         {"a.sfd", Kind::Movie, movie()},
            {"a.zif", Kind::UiLibrary, ui_library()},       {"a.pkg", Kind::UiPackage, ui_package()},     {"a.abc", Kind::Font, font()},
            {"Data.Dat", Kind::Save, save()},               {"b.DAT", Kind::EmptyForm, form({})}};
}
} // namespace xmn::test
