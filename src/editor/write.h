#pragma once
// Writers for the game's file formats, the counterpart of src/formats. They change what they are asked to change and copy every
// other byte, except that compressed chunks come out uncompressed: the loader (0x449fc0) takes both.
#include "formats/archive.h"
#include "formats/image.h"
#include "formats/mesh.h"
#include "formats/scene.h"
#include "formats/texture.h"
#include "formats/xbf.h"

#include <map>
#include <optional>

namespace xmn::editor {
using formats::Box;
using formats::Image;
using formats::Bytes;
using formats::Quat;
using formats::Result;
using formats::Vec3;
using Blob = std::vector<std::uint8_t>;

// Little-endian output with chunks.
class Writer {
public:
    template <class T> Writer& put(const T& value) {
        static_assert(std::is_trivially_copyable_v<T>);
        const auto* raw = reinterpret_cast<const std::uint8_t*>(&value);
        out.insert(out.end(), raw, raw + sizeof(T));
        return *this;
    }
    Writer& bytes(Bytes data) {
        out.insert(out.end(), data.begin(), data.end());
        return *this;
    }
    Writer& text(std::string_view text, std::size_t field); // cut to leave a zero byte
    std::size_t open(std::uint32_t tag) {
        put(tag).put(std::uint32_t{0});
        return out.size();
    }
    void close(std::size_t start) {
        const auto size = static_cast<std::uint32_t>(out.size() - start);
        std::memcpy(&out[start - 4], &size, 4);
    }
    Writer& chunk(std::uint32_t tag, Bytes data) { return put(tag).put(static_cast<std::uint32_t>(data.size())).bytes(data); }

    Blob out;
};

// A list of chunks that can be changed.
struct Part {
    std::uint32_t tag = 0;
    Blob data;
};
using Parts = std::vector<Part>;
Result<Parts> read_parts(Bytes data);
Result<Parts> read_parts(Bytes file, std::uint32_t outer); // content of a FORM or FMDL file
Blob write_parts(const Parts&);
Blob write_parts(const Parts&, std::uint32_t outer);
Part* find_part(Parts&, std::uint32_t tag);

// ---- changes of existing files -------------------------------------------------------------------------------------
// An object of a file: its id and which one of those with the same id.
struct Target {
    std::uint32_t id = 0;
    std::uint32_t copy = 0;
    bool operator==(const Target&) const = default;
};

// "XPR0" with one block-compressed texture; the levels go from the largest down to 1x1 or 4x4, as they are given.
Result<Blob> write_xpr(const std::vector<formats::Picture>& levels);
// Compresses a picture and makes its smaller levels. The sides must be powers of two.
Result<std::vector<formats::Picture>> make_levels(const formats::Image&, formats::PixelFormat);
// DXT1 without transparent pixels, DXT5 otherwise.
formats::PixelFormat format_for(const formats::Image&);

// "TXRC"
Result<Blob> write_texture(std::uint32_t id, std::string_view name, const std::vector<formats::Picture>& levels);
// Replaces the pixels of a texture in a .txr, a character or an interface library.
std::string replace_texture(Blob& file, Target, const std::vector<formats::Picture>& levels);

struct MaterialChange {
    std::optional<std::uint32_t> color, texture;
};
std::string change_material(Blob& txr, Target, const MaterialChange&);

struct InstanceChange {
    std::optional<Vec3> position;
    std::optional<Quat> rotation;
    std::optional<Box> bounds;
};
std::string change_instance(Blob& ins, Target, const InstanceChange&);
// Makes it invisible and not solid. The record stays: without it the program crashes when it leaves the level (0x42dea3).
std::string hide_instance(Blob& ins, Target);
// A second instance of the same thing under a new name.
std::string copy_instance(Blob& ins, Target, std::string_view name, const InstanceChange&);

struct LightChange {
    std::optional<Vec3> position, direction;
    std::optional<float> inner_angle, outer_angle, range, strength;
    std::optional<std::uint32_t> color;
};
// Two numbers of each light of a .dat that formats::Light does not have, in the order of formats::SceneData::lights.
struct LightReach { float range = 0, strength = 0; }; // range in metres
Result<std::vector<LightReach>> read_light_reach(Bytes dat);
std::string change_light(Blob& dat, Target, const LightChange&);
std::string remove_light(Blob& dat, Target);
std::string copy_light(Blob& dat, Target, std::string_view name, const LightChange&);

struct PlaceChange {
    std::optional<Vec3> position;
    std::optional<Quat> rotation;
};
std::string change_point(Blob& dat, Target, const PlaceChange&);              // "SDPT"
std::string change_particle_instance(Blob& dat, Target, const PlaceChange&);  // "ZPEI"

// ---- new things -----------------------------------------------------------------------------------------------------
// A model made by the user, in the axes of the game.
struct NewModel {
    struct Surface {
        std::string name;
        std::uint32_t color = 0xffffffff;
        std::vector<formats::Picture> texture; // empty: white
        std::vector<std::array<std::uint32_t, 3>> faces; // counter-clockwise from outside
    };
    std::string name;
    std::vector<Vec3> positions, normals;
    std::vector<std::array<float, 2>> uvs;
    std::vector<std::uint32_t> colors; // red in the low byte
    std::vector<Surface> surfaces;
};
constexpr std::size_t max_model_vertices = 0x3fff; // two bits of a strip index are flags
constexpr std::size_t max_model_surfaces = 255;

// Adds the model to the files of a scene and places it once.
struct SceneFiles {
    Blob textures, geometry, instances;
};
enum class Collision { None, Box, Hull }; // Hull: only for convex models with at most 64 corners
std::string add_model(SceneFiles&, const NewModel&, const Vec3& position, const Quat& rotation, Collision);

// ---- whole files ----------------------------------------------------------------------------------------------------
// Compiled XML. Byte for byte what the tool of the game made from the same elements.
Result<Blob> write_xbf(const std::vector<formats::XmlNode>&);

// An archive with other content for some entries, by index.
Result<Blob> replace_entries(Bytes archive, const std::map<std::size_t, Blob>& entries);

Vec3 rotate(const Quat&, const Vec3&);
Quat multiply(const Quat&, const Quat&);
Quat normalized(const Quat&);
Box placed_bounds(const formats::Geometry&, const Vec3& position, const Quat&);
} // namespace xmn::editor
