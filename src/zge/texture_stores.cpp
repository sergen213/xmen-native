#include "zge/texture_stores.h"
#include "zge/device.h"
#include "zge/files.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/text.h"
#include <cstring>
#include <strings.h>

namespace xmn::zge {
namespace {
using guest::ref;
TextureChain& chain_of(const TextureStore* s, uint32_t name) { return s->chains.get()[name % s->chain_count]; }
TextureEntry* any_entry(const TextureStore* s) {
    for (uint32_t i = 0; i < s->chain_count; ++i) if (s->chains.get()[i].count > 0) return s->chains.get()[i].first.get();
    return nullptr;
}
Texture* texture_named(const TextureStore* s, uint32_t name) {
    for (TextureEntry* e = chain_of(s, name).first.get(); e; e = e->next.get()) if (e->name == name) return e->texture.get();
    return nullptr;
}
void release(guest::addr& object) {
    if (!object) return;
    device::release(object);
    object = 0;
}
} // namespace

void destroy_texture_store(TextureStore* s) {
    for (TextureEntry* e = s->chain_count ? any_entry(s) : nullptr; e; e = any_entry(s)) {
        if (Texture* const t = e->texture.get()) drop_texture(t);
        TextureChain& chain = chain_of(s, e->name);
        if (e->previous) e->previous->next = e->next;
        else chain.first = e->next;
        if (e->next) e->next->previous = e->previous;
        else chain.last = e->previous;
        --chain.count;
        e->store = {};
        engine_heap().release(e);
    }
    if (s->chains) {
        engine_heap().release(s->chains.get());
        s->chains = {};
    }
    s->chain_count = 0;
}

int add_to_store(uint32_t name, TextureStore* s, Texture* t) {
    if (texture_named(s, name)) return 0;
    auto* const e = static_cast<TextureEntry*>(engine_heap().allocate(16, sizeof(TextureEntry)));
    *e = {};
    e->texture = ptr_to(t);
    e->name = name;
    TextureChain& chain = chain_of(s, name);            // at its end
    e->previous = chain.last;
    chain.last = ptr_to(e);
    if (!chain.first) chain.first = ptr_to(e);
    if (e->previous) e->previous->next = ptr_to(e);
    ++chain.count;
    e->store = ptr_to(s);
    return 1;
}

Texture* texture_from_file(const char* path) {
    const port::Temporary<uint32_t> bytes;
    void* const data = load_file(path, &*bytes);
    if (!data) return nullptr;
    char extension[8] = {};
    extension_of(extension, path);
    enum : uint32_t { AnyFormat, Bmp, Tga, Zmp };
    const uint32_t format = !::strcasecmp(extension, "BMP") ? Bmp : !::strcasecmp(extension, "TGA") ? Tga : !::strcasecmp(extension, "ZMP") ? Zmp : AnyFormat;
    Image* const image = create_image();
    read_image(image, data, format);
    engine_heap().release(data);
    Texture* const t = create_texture(image);
    release_image(image);
    return t;
}

Texture* find_or_load_texture(const char* path, TextureStore* s) {
    const uint32_t name = name_hash(0, path);
    if (Texture* const known = texture_named(s, name)) return known;
    Texture* const t = texture_from_file(path);
    if (t) add_to_store(name, s, t);
    return t;
}

void release_texture_stores() {
    for (const guest::addr at : {original::kTextureStores + 4, original::kTextureStores, original::kTextureStores + 8}) {
        auto& slot = ref<port::Ptr<TextureStore>>(at);
        TextureStore* const s = slot.get();
        if (!s) continue;
        if (s->chains) operator_delete(s->chains.get());
        s->chains = {};
        s->chain_count = 0;
        if (s->other_list) engine_heap().release(guest::ptr(s->other_list));
        s->other_list = 0;
        s->unknown_0c = s->unknown_10 = s->unknown_14 = 0;
        operator_delete(s);
        slot = {};
    }
    for (uint32_t i = 0; i < 6; ++i) release(ref<guest::addr>(original::kRendererPictures + i * 4));
    // With the texture of the programs, its second picture is released here and once more below, as in the original.
    const guest::addr second = original::kProgramPictures + 4;
    if (ref<guest::addr>(original::kProgramPictures)) device::release(ref<guest::addr>(second));
    for (uint32_t i = 0; i < 3; ++i) release(ref<guest::addr>(second + i * 4));
}
} // namespace xmn::zge
