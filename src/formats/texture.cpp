#include "formats/texture.h"

namespace xmn::formats {
Result<Texture> read_texture(Bytes txrc) {
    const auto parts = split_chunks(txrc);
    if (!parts) return std::unexpected(parts.error());
    const Chunk* header = parts->find(tag("TXRH"));
    if (!header) return fail("texture without TXRH");
    Reader in(header->data);
    Texture texture;
    texture.id = in.u32();
    texture.width = in.u16();
    texture.height = in.u16();
    in.skip(4);
    texture.kind = in.u32();
    in.skip(4);
    texture.name = in.text(32);
    if (!in.ok()) return fail("TXRH has only {} bytes", header->data.size());
    for (const auto& [name, data] : parts->chunks) {
        if (name == tag("TXRH")) continue;
        texture.source = name;
        if (name == tag("TXPR")) {
            if (data.size() < 4) return fail("texture {}: empty TXPR", texture.name);
            auto xpr = read_xpr(data.subspan(4)); // the first word is a flag
            if (!xpr) return fail("texture {}: {}", texture.name, xpr.error());
            for (auto& t : *xpr)
                for (auto& level : t.levels) texture.levels.push_back(std::move(level));
        } else if (name == tag("TBMP") || name == tag("TZMP") || name == tag("TTGA")) {
            auto picture = name == tag("TTGA") ? read_tga(data) : read_bmp(data, name == tag("TZMP"));
            if (!picture) return fail("texture {}: {}", texture.name, picture.error());
            texture.levels.push_back(std::move(*picture));
        } else {
            return fail("texture {}: unknown pixels {}", texture.name, tag_name(name));
        }
    }
    return texture;
}

Result<Material> read_material(Bytes mtl2) {
    const auto parts = split_chunks(mtl2);
    if (!parts) return std::unexpected(parts.error());
    const Chunk* data = parts->find(tag("MTLD"));
    if (!data) return fail("material without MTLD");
    Reader in(data->data);
    Material material;
    material.flags = in.u32();
    in.skip(4);
    material.id = in.u32();
    material.texture = in.u32();
    if (!in.ok()) return fail("MTLD has only {} bytes", data->data.size());
    if (in.remaining() >= 4) material.color = in.u32(); // older files end before it
    if (const Chunk* shader = parts->find(tag("MTLS"))) material.shader.assign(shader->data.begin(), shader->data.end());
    if (const Chunk* trailer = parts->find(tag("MTLT"))) material.trailer.assign(trailer->data.begin(), trailer->data.end());
    return material;
}

Result<TextureFile> read_texture_file(Bytes file) {
    const auto form = open_container(file, tag("FORM"));
    if (!form) return std::unexpected(form.error());
    const auto list = split_chunks(form->body);
    if (!list) return std::unexpected(list.error());
    TextureFile result;
    result.slack = form->slack;
    for (const auto& [name, data] : list->chunks) {
        if (name == tag("TXRC")) {
            auto texture = read_texture(data);
            if (!texture) return std::unexpected(texture.error());
            result.textures.push_back(std::move(*texture));
        } else if (name == tag("SMTL")) {
            const auto materials = split_chunks(data);
            if (!materials) return std::unexpected(materials.error());
            const Chunk* header = materials->find(tag("SMTH"));
            if (!header || header->data.size() < 4) return fail("SMTL without its count");
            for (const auto& [kind, body] : materials->chunks) {
                if (kind != tag("MTL2")) continue;
                auto material = read_material(body);
                if (!material) return std::unexpected(material.error());
                result.materials.push_back(std::move(*material));
            }
            if (const auto count = Reader(header->data).u32(); count != result.materials.size())
                return fail("SMTL says {} materials and has {}", count, result.materials.size());
        } else {
            return fail("unknown chunk {} in a texture file", tag_name(name));
        }
    }
    return result;
}
} // namespace xmn::formats
