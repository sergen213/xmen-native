#include "editor/model_import.h"

#include "editor/picture.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <nlohmann/json.hpp>
#include <numbers>

namespace xmn::editor {
using namespace formats;
namespace fs = std::filesystem;
using nlohmann::json;
namespace {
Vec3 turned(const Vec3& v) { return {v.x, -v.y, -v.z}; } // y up to y down, still right-handed

std::vector<std::uint8_t> read_all(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

Result<std::vector<Picture>> texture_levels(const Result<Image>& image) {
    if (!image) return std::unexpected(image.error());
    const Image ready = power_of_two(*image, 1024);
    return make_levels(ready, format_for(ready));
}

// Normals from the faces for models that have none.
void add_normals(NewModel& model) {
    model.normals.assign(model.positions.size(), {});
    for (const auto& surface : model.surfaces)
        for (const auto& face : surface.faces) {
            const Vec3 &a = model.positions[face[0]], &b = model.positions[face[1]], &c = model.positions[face[2]];
            const Vec3 u{b.x - a.x, b.y - a.y, b.z - a.z}, v{c.x - a.x, c.y - a.y, c.z - a.z};
            const Vec3 n{u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x};
            for (const auto i : face) model.normals[i].x += n.x, model.normals[i].y += n.y, model.normals[i].z += n.z;
        }
}

void bake_colors(NewModel&);
Result<NewModel> checked(NewModel model, const std::string& name) {
    std::erase_if(model.surfaces, [](const auto& s) { return s.faces.empty(); });
    if (model.positions.empty() || model.surfaces.empty()) return fail("{} has no triangles", name);
    for (const auto& p : model.positions)
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return fail("{} has unusable positions", name);
    if (model.normals.empty()) add_normals(model);
    for (auto& n : model.normals) {
        const float length = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
        n = length > 0 ? Vec3{n.x / length, n.y / length, n.z / length} : Vec3{0, -1, 0};
    }
    if (model.uvs.empty()) model.uvs.assign(model.positions.size(), {0, 0});
    if (model.colors.empty()) model.colors.assign(model.positions.size(), 0xffffffff);
    bake_colors(model);
    if (model.positions.size() > max_model_vertices) return fail("{} has {} vertices; a model of the game can have {}", name, model.positions.size(), max_model_vertices);
    if (model.surfaces.size() > max_model_surfaces) return fail("{} has {} materials; a model of the game can have {}", name, model.surfaces.size(), max_model_surfaces);
    return model;
}

// The game draws the colours of the vertices and leaves out that of the material, so it goes into the vertices.
void bake_colors(NewModel& model) {
    constexpr std::size_t nobody = ~std::size_t{0};
    std::vector<std::size_t> owner(model.positions.size(), nobody);
    for (std::size_t s = 0; s < model.surfaces.size(); ++s) {
        std::map<std::uint32_t, std::uint32_t> own; // a corner that two surfaces share becomes two
        for (auto& face : model.surfaces[s].faces)
            for (auto& v : face) {
                if (owner[v] == s) continue;
                if (owner[v] == nobody) {
                    owner[v] = s;
                } else {
                    const auto [it, fresh] = own.try_emplace(v, static_cast<std::uint32_t>(model.positions.size()));
                    if (fresh) {
                        model.positions.push_back(model.positions[v]), model.normals.push_back(model.normals[v]), model.uvs.push_back(model.uvs[v]);
                        model.colors.push_back(model.colors[v]), owner.push_back(s);
                    }
                    v = it->second;
                }
            }
    }
    for (std::size_t v = 0; v < owner.size(); ++v) {
        if (owner[v] == nobody) continue;
        const std::uint32_t a = model.colors[v], b = model.surfaces[owner[v]].color;
        std::uint32_t c = 0;
        for (int shift = 0; shift < 32; shift += 8) c |= ((a >> shift & 255) * (b >> shift & 255) + 127) / 255 << shift;
        model.colors[v] = c;
    }
}

std::uint32_t pack(float r, float g, float b, float a) {
    const auto part = [](float v) { return static_cast<std::uint32_t>(std::clamp(v, 0.f, 1.f) * 255 + 0.5f); };
    return part(r) | part(g) << 8 | part(b) << 16 | part(a) << 24;
}

// ---- OBJ -------------------------------------------------------------------------------------------------------------
std::vector<std::string_view> words(std::string_view line) {
    std::vector<std::string_view> out;
    for (std::size_t at = 0; (at = line.find_first_not_of(" \t\r", at)) != line.npos;) {
        const auto end = std::min(line.find_first_of(" \t\r", at), line.size());
        out.push_back(line.substr(at, end - at));
        at = end;
    }
    return out;
}
float number(std::string_view text) {
    float v = 0;
    std::from_chars(text.data(), text.data() + text.size(), v);
    return v;
}
void each_line(const fs::path& path, const std::function<void(std::string_view, const std::vector<std::string_view>&)>& f) {
    std::ifstream in(path);
    for (std::string line; std::getline(in, line);) {
        const auto w = words(line);
        if (!w.empty() && w[0][0] != '#') f(line, w);
    }
}

Result<NewModel> read_obj(const fs::path& path, float scale) {
    NewModel model;
    model.name = path.stem().string();
    std::vector<Vec3> positions, normals;
    std::vector<std::uint32_t> colors;
    std::vector<std::array<float, 2>> uvs;
    std::map<std::string, NewModel::Surface> materials;
    std::map<std::array<long, 3>, std::uint32_t> corners;
    std::map<std::string, std::size_t> used;
    std::string error, current;
    bool have_normals = true;
    each_line(path, [&](std::string_view line, const std::vector<std::string_view>& w) {
        if (!error.empty()) return;
        const auto rest = [&] { return std::string(line.substr(std::size_t(w[1].data() - line.data()), std::size_t(w.back().data() + w.back().size() - w[1].data()))); };
        if (w[0] == "v" && w.size() >= 4) {
            positions.push_back(turned({number(w[1]) * scale, number(w[2]) * scale, number(w[3]) * scale}));
            colors.push_back(w.size() >= 7 ? pack(number(w[4]), number(w[5]), number(w[6]), 1) : 0xffffffff);
        } else if (w[0] == "vn" && w.size() >= 4) {
            normals.push_back(turned({number(w[1]), number(w[2]), number(w[3])}));
        } else if (w[0] == "vt" && w.size() >= 3) {
            uvs.push_back({number(w[1]), 1 - number(w[2])});
        } else if (w[0] == "mtllib" && w.size() >= 2) {
            std::string name;
            each_line(path.parent_path() / rest(), [&](std::string_view l, const std::vector<std::string_view>& m) {
                if (m[0] == "newmtl" && m.size() >= 2) name = m[1], materials[name].name = name;
                if (m[0] == "Kd" && m.size() >= 4) materials[name].color = pack(number(m[1]), number(m[2]), number(m[3]), 1);
                if (m[0] == "map_Kd" && m.size() >= 2) {
                    const std::string file(l.substr(std::size_t(m[1].data() - l.data()), std::size_t(m.back().data() + m.back().size() - m[1].data())));
                    auto levels = texture_levels(read_picture(path.parent_path() / file));
                    if (levels) materials[name].texture = std::move(*levels);
                    else error = levels.error();
                }
            });
        } else if (w[0] == "usemtl" && w.size() >= 2) {
            current = w[1];
        } else if (w[0] == "f" && w.size() >= 4) {
            const auto [it, fresh] = used.try_emplace(current, model.surfaces.size());
            if (fresh) {
                model.surfaces.push_back(materials.contains(current) ? materials[current] : NewModel::Surface{});
                if (model.surfaces.back().name.empty()) model.surfaces.back().name = "material";
            }
            std::vector<std::uint32_t> polygon;
            for (std::size_t i = 1; i < w.size(); ++i) {
                std::array<long, 3> key{-1, -1, -1};
                std::string_view text = w[i];
                const std::array<std::size_t, 3> counts{positions.size(), uvs.size(), normals.size()};
                for (std::size_t k = 0; k < 3 && !text.empty(); ++k) {
                    const std::string_view digits = text.substr(0, text.find('/'));
                    long v = 0;
                    std::from_chars(digits.data(), digits.data() + digits.size(), v);
                    key[k] = v > 0 ? v - 1 : v < 0 ? long(counts[k]) + v : -1;
                    if (key[k] >= long(counts[k])) key[k] = -2;
                    text.remove_prefix(std::min(digits.size() + 1, text.size()));
                }
                if (key[0] < 0 || key[1] == -2 || key[2] == -2) {
                    error = "a face names a corner that does not exist";
                    return;
                }
                const auto [corner, added] = corners.try_emplace(key, static_cast<std::uint32_t>(model.positions.size()));
                if (added) {
                    model.positions.push_back(positions[std::size_t(key[0])]);
                    model.colors.push_back(colors[std::size_t(key[0])]);
                    model.uvs.push_back(key[1] >= 0 ? uvs[std::size_t(key[1])] : std::array<float, 2>{});
                    if (key[2] >= 0) model.normals.push_back(normals[std::size_t(key[2])]);
                    else have_normals = false, model.normals.push_back({});
                }
                polygon.push_back(corner->second);
            }
            for (std::size_t i = 2; i < polygon.size(); ++i) model.surfaces[it->second].faces.push_back({polygon[0], polygon[i - 1], polygon[i]});
        }
    });
    if (!error.empty()) return fail("{}: {}", path.filename().string(), error);
    if (!have_normals) model.normals.clear();
    return checked(std::move(model), path.filename().string());
}

// ---- glTF ------------------------------------------------------------------------------------------------------------
std::vector<std::uint8_t> from_base64(std::string_view text) {
    std::vector<std::uint8_t> out;
    std::uint32_t bits = 0;
    int have = 0;
    for (const char c : text) {
        const int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
        if (v < 0) continue;
        bits = bits << 6 | std::uint32_t(v);
        if ((have += 6) >= 8) out.push_back(static_cast<std::uint8_t>(bits >> (have -= 8)));
    }
    return out;
}

class Gltf {
public:
    Result<NewModel> read(const fs::path& path, float scale) {
        path_ = path;
        const auto file = read_all(path);
        std::string_view text(reinterpret_cast<const char*>(file.data()), file.size());
        if (text.starts_with("glTF")) {
            Reader in(file, 12);
            const auto json_size = in.u32();
            in.skip(4);
            const Bytes part = in.take(json_size);
            text = {reinterpret_cast<const char*>(part.data()), part.size()};
            const auto binary_size = in.u32();
            in.skip(4);
            const Bytes binary = in.take(binary_size);
            binary_.assign(binary.begin(), binary.end());
        }
        root_ = json::parse(text, nullptr, false);
        if (!root_.is_object()) return fail("{} is no glTF file", path.filename().string());
        try {
            for (const auto& b : list("buffers")) buffers_.push_back(b.contains("uri") ? resource(b["uri"].get<std::string>()) : binary_);
            for (const auto& m : list("materials")) surfaces_.push_back(material(m));
            surfaces_.push_back({"material", 0xffffffff, {}, {}});
            model_.surfaces = surfaces_;
            model_.name = path.stem().string();
            const auto& scenes = list("scenes");
            const std::size_t scene = root_.value("scene", 0u);
            const Transform base{{scale, 0, 0, 0, 0, scale, 0, 0, 0, 0, scale, 0}};
            if (scene < scenes.size())
                for (const auto& n : scenes[scene].value("nodes", json::array())) node(n.get<std::size_t>(), base, 0);
        } catch (const std::exception& e) {
            return fail("{}: {}", path.filename().string(), e.what());
        }
        if (!normals_) model_.normals.clear();
        return checked(std::move(model_), path.filename().string());
    }

private:
    using Transform = std::array<float, 12>; // three rows of four
    const json& list(const char* key) const {
        static const json none = json::array();
        const auto it = root_.find(key);
        return it == root_.end() ? none : *it;
    }
    std::vector<std::uint8_t> resource(const std::string& uri) const {
        if (uri.starts_with("data:")) return from_base64(std::string_view(uri).substr(uri.find(',') + 1));
        std::string name; // percent signs stand for bytes
        for (std::size_t i = 0; i < uri.size(); ++i) {
            unsigned v = 0;
            if (uri[i] == '%' && i + 2 < uri.size() && std::from_chars(&uri[i + 1], &uri[i + 3], v, 16).ec == std::errc{}) name += char(v), i += 2;
            else name += uri[i];
        }
        if (fs::path(name).is_absolute() || name.find("..") != name.npos) throw std::runtime_error("a file outside the folder of the model: " + name);
        auto data = read_all(path_.parent_path() / name);
        if (data.empty()) throw std::runtime_error(name + " is missing");
        return data;
    }
    NewModel::Surface material(const json& m) const {
        NewModel::Surface out{m.value("name", "material"), 0xffffffff, {}, {}};
        const json pbr = m.value("pbrMetallicRoughness", json::object());
        const auto c = pbr.value("baseColorFactor", std::vector<float>{1, 1, 1, 1});
        if (c.size() == 4) out.color = pack(c[0], c[1], c[2], c[3]);
        if (!pbr.contains("baseColorTexture")) return out;
        const auto& texture = list("textures").at(pbr["baseColorTexture"].at("index").get<std::size_t>());
        const auto& image = list("images").at(texture.at("source").get<std::size_t>());
        std::vector<std::uint8_t> data;
        if (image.contains("uri")) data = resource(image["uri"].get<std::string>());
        else {
            const auto& view = list("bufferViews").at(image.at("bufferView").get<std::size_t>());
            const auto& buffer = buffers_.at(view.at("buffer").get<std::size_t>());
            const std::size_t offset = view.value("byteOffset", 0u), size = view.at("byteLength").get<std::size_t>();
            if (offset > buffer.size() || size > buffer.size() - offset) throw std::runtime_error("a picture leaves its buffer");
            data.assign(buffer.begin() + std::ptrdiff_t(offset), buffer.begin() + std::ptrdiff_t(offset + size));
        }
        if (data.size() > 2 && data[0] == 0xff && data[1] == 0xd8) throw std::runtime_error("the texture " + image.value("name", "") + " is a JPEG; save it as PNG");
        auto levels = texture_levels(read_png(data));
        if (!levels) throw std::runtime_error(levels.error());
        out.texture = std::move(*levels);
        return out;
    }
    // Any accessor as rows of floats; normalised integers become 0 to 1.
    std::vector<float> values(std::size_t index, std::size_t& width) const {
        const auto& a = list("accessors").at(index);
        if (a.contains("sparse")) throw std::runtime_error("sparse data is not supported");
        const std::string type = a.at("type").get<std::string>();
        width = type == "SCALAR" ? 1 : type == "VEC2" ? 2 : type == "VEC3" ? 3 : 4;
        const int component = a.at("componentType").get<int>();
        const std::size_t size = component == 5126 || component == 5125 ? 4 : component == 5123 || component == 5122 ? 2 : 1, count = a.at("count").get<std::size_t>();
        const auto& view = list("bufferViews").at(a.at("bufferView").get<std::size_t>());
        const auto& buffer = buffers_.at(view.at("buffer").get<std::size_t>());
        const std::size_t offset = view.value("byteOffset", std::size_t{0}) + a.value("byteOffset", std::size_t{0}), stride = std::max(view.value("byteStride", std::size_t{0}), size * width);
        if (count > buffer.size() || offset > buffer.size() || (count && (count - 1) * stride + size * width > buffer.size() - offset)) throw std::runtime_error("the data leave their buffer");
        const bool normalised = a.value("normalized", false);
        std::vector<float> out(count * width);
        for (std::size_t i = 0; i < count; ++i)
            for (std::size_t c = 0; c < width; ++c) {
                Reader in(buffer, offset + i * stride + c * size);
                float v = 0;
                switch (component) {
                case 5126: v = in.f32(); break;
                case 5125: v = float(in.u32()); break;
                case 5123: v = float(in.u16()) / (normalised ? 65535.f : 1.f); break;
                case 5121: v = float(in.u8()) / (normalised ? 255.f : 1.f); break;
                default: throw std::runtime_error("signed integers are not supported");
                }
                out[i * width + c] = v;
            }
        return out;
    }
    static Transform multiply(const Transform& a, const Transform& b) {
        Transform out{};
        for (std::size_t r = 0; r < 3; ++r)
            for (std::size_t c = 0; c < 4; ++c) out[r * 4 + c] = a[r * 4] * b[c] + a[r * 4 + 1] * b[4 + c] + a[r * 4 + 2] * b[8 + c] + (c == 3 ? a[r * 4 + 3] : 0);
        return out;
    }
    void node(std::size_t index, const Transform& parent, int depth) {
        if (depth > 32) throw std::runtime_error("the nodes are nested too deep");
        const auto& n = list("nodes").at(index);
        Transform local{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
        if (n.contains("matrix")) {
            const auto m = n["matrix"].get<std::vector<float>>();
            for (std::size_t r = 0; r < 3; ++r)
                for (std::size_t c = 0; c < 4; ++c) local[r * 4 + c] = m.at(c * 4 + r);
        } else {
            const auto t = n.value("translation", std::vector<float>{0, 0, 0}), q = n.value("rotation", std::vector<float>{0, 0, 0, 1}), s = n.value("scale", std::vector<float>{1, 1, 1});
            for (std::size_t c = 0; c < 3; ++c) {
                const Vec3 axis = rotate({q.at(0), q.at(1), q.at(2), q.at(3)}, {c == 0 ? s.at(0) : 0.f, c == 1 ? s.at(1) : 0.f, c == 2 ? s.at(2) : 0.f});
                local[c] = axis.x, local[4 + c] = axis.y, local[8 + c] = axis.z;
                local[4 * c + 3] = t.at(c);
            }
        }
        const Transform world = multiply(parent, local);
        if (n.contains("mesh"))
            for (const auto& p : list("meshes").at(n["mesh"].get<std::size_t>()).at("primitives")) primitive(p, world);
        for (const auto& child : n.value("children", json::array())) node(child.get<std::size_t>(), world, depth + 1);
    }
    void primitive(const json& p, const Transform& m) {
        if (p.value("mode", 4) != 4) throw std::runtime_error("only triangles are supported");
        const auto& attributes = p.at("attributes");
        std::size_t width = 0;
        const auto positions = values(attributes.at("POSITION").get<std::size_t>(), width);
        const std::size_t count = positions.size() / 3;
        const auto base = static_cast<std::uint32_t>(model_.positions.size());
        const auto optional = [&](const char* key, std::size_t& w) { return attributes.contains(key) ? values(attributes[key].get<std::size_t>(), w) : std::vector<float>{}; };
        std::size_t normal_width = 3, uv_width = 2, color_width = 4;
        const auto normals = optional("NORMAL", normal_width), uvs = optional("TEXCOORD_0", uv_width), colors = optional("COLOR_0", color_width);
        // Normals turn with the inverse transpose; the cofactors are that up to a factor.
        std::array<float, 9> k{m[5] * m[10] - m[6] * m[9], m[6] * m[8] - m[4] * m[10], m[4] * m[9] - m[5] * m[8], m[2] * m[9] - m[1] * m[10], m[0] * m[10] - m[2] * m[8],
                               m[1] * m[8] - m[0] * m[9], m[1] * m[6] - m[2] * m[5], m[2] * m[4] - m[0] * m[6], m[0] * m[5] - m[1] * m[4]};
        const bool mirrored = m[0] * k[0] + m[1] * k[1] + m[2] * k[2] < 0;
        if (normals.size() < count * 3) normals_ = false;
        for (std::size_t i = 0; i < count; ++i) {
            const float *v = &positions[3 * i];
            model_.positions.push_back(turned({m[0] * v[0] + m[1] * v[1] + m[2] * v[2] + m[3], m[4] * v[0] + m[5] * v[1] + m[6] * v[2] + m[7], m[8] * v[0] + m[9] * v[1] + m[10] * v[2] + m[11]}));
            Vec3 n{};
            if (normals.size() >= count * 3) {
                const float* s = &normals[3 * i];
                const float sign = mirrored ? -1.f : 1.f;
                n = turned({sign * (k[0] * s[0] + k[1] * s[1] + k[2] * s[2]), sign * (k[3] * s[0] + k[4] * s[1] + k[5] * s[2]), sign * (k[6] * s[0] + k[7] * s[1] + k[8] * s[2])});
            }
            model_.normals.push_back(n);
            model_.uvs.push_back(uvs.size() >= count * uv_width ? std::array<float, 2>{uvs[i * uv_width], uvs[i * uv_width + 1]} : std::array<float, 2>{});
            const float* c = colors.size() >= count * color_width ? &colors[i * color_width] : nullptr;
            model_.colors.push_back(c ? pack(c[0], c[1], c[2], color_width == 4 ? c[3] : 1) : 0xffffffff);
        }
        std::vector<std::uint32_t> indices;
        if (p.contains("indices"))
            for (const float v : values(p["indices"].get<std::size_t>(), width)) indices.push_back(static_cast<std::uint32_t>(v));
        else
            for (std::uint32_t i = 0; i < count; ++i) indices.push_back(i);
        auto& surface = model_.surfaces.at(p.value("material", surfaces_.size() - 1));
        for (std::size_t i = 0; i + 2 < indices.size(); i += 3) {
            std::array<std::uint32_t, 3> face{indices[i], indices[i + 1], indices[i + 2]};
            if (std::ranges::max(face) >= count) throw std::runtime_error("a triangle names a corner that does not exist");
            if (mirrored) std::swap(face[0], face[1]);
            for (auto& v : face) v += base;
            surface.faces.push_back(face);
        }
    }

    fs::path path_;
    json root_;
    std::vector<std::uint8_t> binary_;
    std::vector<std::vector<std::uint8_t>> buffers_;
    std::vector<NewModel::Surface> surfaces_;
    NewModel model_;
    bool normals_ = true;
};
} // namespace

Result<NewModel> import_model(const fs::path& path, float scale) {
    std::error_code error;
    if (!fs::is_regular_file(path, error)) return fail("{} is missing", path.string());
    std::string extension = path.extension().string();
    for (char& c : extension) c = c >= 'A' && c <= 'Z' ? char(c + 32) : c;
    if (extension == ".obj") return read_obj(path, scale);
    if (extension == ".gltf" || extension == ".glb") return Gltf().read(path, scale);
    return fail("{}: only .obj, .gltf and .glb files are supported", path.filename().string());
}
} // namespace xmn::editor
