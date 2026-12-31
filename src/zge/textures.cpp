#include "zge/textures.h"
#include "zge/texture_stores.h"
#include "zge/callback.h"
#include "zge/math.h"
#include "zge/device.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/text.h"
#include <bit>
#include <cstdio>
#include <cstring>

namespace xmn::zge {
namespace {
using guest::addr;
using guest::ref;
Pool* pool() { return guest::ptr<Pool>(ref<addr>(original::kTexturePool)); }

constexpr uint32_t four_letters(const char (&s)[5]) { return chunk_id(s); }
constexpr uint32_t kArgb = 0x15, kDxt1 = four_letters("DXT1"), kDxt2 = four_letters("DXT2"), kDxt3 = four_letters("DXT3"), kDxt4 = four_letters("DXT4"), kDxt5 = four_letters("DXT5");
constexpr uint32_t kPalettised = 0x29;                  // D3DFMT_P8

bool compressed_format(uint32_t format) { return format == kDxt1 || format == kDxt3 || format == kDxt5; }
// The next power of two; 0 and what is above the largest one stay.
uint32_t power_of_two_at_least(uint32_t v) { return v > 1 && v <= 0x80000000u ? std::bit_ceil(v) : v; }
// Red, green, blue, alpha in memory to A8R8G8B8.
uint32_t argb(uint32_t rgba) { return (rgba & 0xff00ff00u) | (rgba & 0xff) << 16 | (rgba >> 16 & 0xff); }
// The data of a file start with a word; if it or the low byte of the flags is set, the low byte becomes NeedsMaterial.
void take_material_flag(Texture* t, uint32_t word) { t->flags = uint16_t((t->flags & 0xff00) | (((t->flags & 0xffu) | word) != 0)); }
} // namespace

// ---- the pool ----------------------------------------------------------------------------------------------------------------------------
int start_textures() {
    if (!start_images()) return 0;
    ref<addr>(original::kTexturePool) = guest::to_guest(create_pool(sizeof(Texture), 196, 0, 0, original::kDropTexture));
    add_chunk_handler(chunk_id("TXRC"), original::kReadTextureChunk);
    add_chunk_handler(chunk_id("TXRH"), original::kReadTextureHeader);
    ref<uint32_t>(original::kTexturesStarted) = 1;
    return start_texture_files() != 0;
}

int start_texture_files() {
    ref<uint32_t>(original::kTextureFilesStarted) = 1;
    add_chunk_handler(chunk_id("TDDS"), original::kReadDdsTexture);
    add_chunk_handler(chunk_id("TXPR"), original::kReadXboxTexture);
    const addr state = ref<addr>(original::kDrawState);
    for (uint32_t n = 0; n < 4; ++n) ref<uint32_t>(state + 0xfc - n * 4) = 1;
    for (uint32_t n = 0; n < 4; ++n) ref<uint32_t>(original::kBoundTextures + n * 4) = ~0u;
    return 1;
}

int end_textures() {
    if (!ref<uint32_t>(original::kTexturesStarted)) return 1;
    if (ref<uint32_t>(original::kTextureFilesStarted)) {
        release_texture_stores();
        ref<uint32_t>(original::kTextureFilesStarted) = 0;
    }
    if (!end_images()) return 0;
    destroy(pool());
    ref<uint32_t>(original::kTexturesStarted) = 0;
    return 1;
}

Texture* new_texture() {
    auto* const t = static_cast<Texture*>(take(pool()));
    std::memset(static_cast<void*>(t), 0, sizeof(Texture));
    t->users = 1;
    t->type = Texture::kType;
    return t;
}

Texture* texture_of_programs() {
    constexpr uint32_t kSide = 256, kColours = 22, kManaged = 1; // D3DFMT_X8R8G8B8, D3DPOOL_MANAGED
    addr& made = ref<addr>(original::kProgramPictures);
    if (made) return guest::ptr<Texture>(made);
    const port::Temporary<addr> picture;
    *picture = 0;
    Texture* const t = new_texture();
    made = guest::to_guest(t);
    t->width = t->height = kSide;
    t->bits = 32;
    t->levels = 1;
    if (device::create_texture(kSide, kSide, 1, 0, kColours, kManaged, &*picture) < 0) original::print_for_debugger(original::kTextureFailedText);
    ++ref<uint32_t>(original::kTexturesMade);
    t->picture = *picture;
    t->keeps_edges = 1;
    t->scale_is_one = 1;
    t->unknown_4c = 0;
    return t;
}

void prepare_texture(Texture* t, uint32_t width, uint32_t height, uint32_t bits, uint32_t hash, uint32_t kind, const char* name, uint32_t unknown_17) {
    t->width = uint16_t(width);
    t->height = uint16_t(height);
    t->bits = uint8_t(bits);
    t->name = hash;
    t->kind = uint8_t(kind);
    t->unknown_17 = uint8_t(unknown_17 & 0xf);
    const size_t length = strnlen(name, sizeof t->text);   // a name of 32 letters or more has no end
    std::memcpy(t->text, name, length);
    std::memset(t->text + length, 0, sizeof t->text - length);
}

void fill_texture(Texture* t, Image* image) {
    if (!t->levels) t->bits = image->bits;
    if (!upload_image(t, image)) return;
    ++t->levels;
    if (image->flags & Image::NeedsMaterial) t->flags |= Image::NeedsMaterial;
    if (image->flags & Image::Unknown2) t->flags |= Image::Unknown2;
}

Texture* make_texture(const char* name, Image* image) {
    Texture* const t = new_texture();
    const uint32_t hash = name_hash(0, name);
    prepare_texture(t, image->width, image->height, image->bits, hash, Texture::Flat, name, 0);
    fill_texture(t, image);
    return t;
}

Texture* create_texture(Image* image) {
    char name[32];
    std::snprintf(name, sizeof name, "%s%x", "Procedural:", ref<uint32_t>(original::kProceduralTextures)++);
    return make_texture(name, image);
}

Texture* make_plain_texture(const uint32_t* points, uint32_t width, uint32_t height, uint32_t compressed, uint32_t) {
    Texture* const t = new_texture();
    Image* const image = create_image();
    const uint32_t count = width * height;
    image->width = width;
    image->height = height;
    image->row_bytes = width * 4;
    image->bytes = count * 4;
    image->pixels = guest::to_guest(allocate_pixels(image, count * 4));
    image->bits = 32;
    auto* const to = guest::ptr<uint32_t>(image->pixels);
    for (uint32_t i = 0; i < count; ++i) to[i] = argb(points[i]);
    t->width = uint16_t(image->width);
    t->height = uint16_t(image->height);
    t->bits = image->bits;
    std::snprintf(t->text, sizeof t->text, "%s%x", "XBOXProcedural:", ref<uint32_t>(original::kXboxProceduralTextures)++);
    t->kind = Texture::Flat;
    t->name = name_hash(0, t->text);
    if (!t->picture && !t->faces_loaded) t->picture = make_card_picture(image, compressed, t->kind);
    if (t->picture) {
        const addr surface = device::level_surface(t->picture, t->faces_loaded);
        t->scale_is_one = !compressed_format(device::describe_surface(surface).format);
        fill_surface(image, surface);
        device::release(surface);
    }
    release_image(image);
    return t;
}

int drop_texture(Texture* t) {
    if (--t->users) return 0;
    release_card_picture(t);
    t->type = 0;
    give_back(pool(), t);
    return 1;
}

// ---- the Direct3D object -----------------------------------------------------------------------------------------------------------------
void release_card_picture(Texture* t) {
    if (!t->picture) return;
    for (uint32_t stage = 0; stage < 4; ++stage) {
        const addr bound = device::bound_texture(stage);
        if (!bound) continue;
        if (bound == t->picture) {
            if (device::texture(stage) || ref<uint8_t>(original::kTexturesLost)) device::set_texture(stage, 0);
            forget_bound_texture(stage);
        }
        device::release(bound);
    }
    const uint32_t left = device::release(t->picture);
    --ref<uint32_t>(original::kTexturesMade);
    if (left) {                                         // somebody still holds it
        original::break_into_debugger();
        while (device::release(t->picture)) {}
    }
}

void forget_bound_texture(uint32_t stage) {
    const addr state = ref<addr>(original::kDrawState);
    for (uint32_t n = 0; n < 4; ++n) ref<uint32_t>(state + 0xfc - n * 4) = 1;
    if (uint8_t(stage) == kAllStages) {
        for (uint32_t n = 0; n < 4; ++n) ref<uint32_t>(original::kBoundTextures + n * 4) = ~0u;
    } else {
        ref<uint32_t>(original::kBoundTextures + uint8_t(stage) * 4) = ~0u;
    }
}

addr make_card_picture(const Image* image, uint32_t compressed, uint32_t kind) {
    const uint32_t width = power_of_two_at_least(image->width), height = power_of_two_at_least(image->height);
    uint32_t format = kind;                             // other depths than these five: the kind itself, which no file has
    switch (image->bits) {
    case 4: case 8: case 16: case 24: case 32: format = compressed ? kDxt3 : kArgb; break;
    }
    switch (kind) {
    case Texture::Cube: {
        addr made = kind;                               // what is answered if the card does not say
        if (device::create_cube_picture(width, format, &made) < 0) original::print_for_debugger(original::kCubeFailedText);
        return made;
    }
    case 4: return kind;                                // nothing is made and the number is taken for the object; no file has this kind
    default: {
        addr made = kind;
        if (device::create_picture(width, height, 1, format, &made) < 0) original::print_for_debugger(original::kTextureFailedText);
        ++ref<uint32_t>(original::kTexturesMade);
        return made;
    }
    }
}

int upload_image(Texture* t, Image* image) {
    if (!t) return 1;
    if (!t->picture && !t->faces_loaded) t->picture = make_card_picture(image, 0, t->kind);
    if (t->picture) {
        addr surface = 0;
        switch (t->kind) {
        case Texture::Cube: surface = device::face_surface(t->picture, t->faces_loaded); break;
        case 4: return 0;
        default:
            if (t->faces_loaded) return 0;              // a flat one is filled once
            surface = device::level_surface(t->picture, 0);
        }
        if (!surface) return 0;
        const auto description = device::describe_surface(surface);
        t->scale_is_one = !compressed_format(description.format);
        fill_surface(image, surface);
        device::release(surface);
        if (t->picture) {
            t->width = uint16_t(description.width);
            t->height = uint16_t(description.height);
            switch (description.format) {
            case 0x15: case 0x16: t->bits = 32; break;
            case 0x17: case 0x18: case 0x19: case 0x1a: t->bits = 16; break;
            case 0x1c: case kPalettised: {
                t->bits = 8;
                auto* const palette = guest::ptr<uint32_t>(original::kLastPalette);
                std::memset(palette, 0, 256 * 4);
                for (uint32_t i = 0; i < image->colours; ++i) palette[i] = image->palette.get()[i];
                break;
            }
            }
        }
    }
    ++t->faces_loaded;
    return 1;
}

void fill_surface(const Image* image, addr surface) {
    const uint32_t width = power_of_two_at_least(image->width), height = power_of_two_at_least(image->height);
    const auto description = device::describe_surface(surface);
    if (!description.format) return;
    device::Rows rows;
    if (!device::lock_surface(surface, &rows)) return;
    const auto row = [&](uint32_t y) { return guest::ptr<uint8_t>(rows.first + rows.distance * y); };
    const auto source = [&](uint32_t y) { return guest::ptr<const uint8_t>(image->pixels + image->row_bytes * y); };
    const uint32_t* const palette = image->palette.get();
    const bool palettised = description.format == kPalettised;
    switch (image->bits) {
    case 4:                                             // two points in a byte, the first one in the low half
        for (uint32_t y = 0; y < image->height; ++y) {
            for (uint32_t x = 0; x < image->width >> 1; ++x) {
                const uint8_t two = source(y)[x];
                if (palettised) {
                    row(y)[x * 2] = two & 0xf;
                    row(y)[x * 2 + 1] = two >> 4;
                } else {
                    reinterpret_cast<uint32_t*>(row(y))[x * 2] = argb(palette[two & 0xf]);
                    reinterpret_cast<uint32_t*>(row(y))[x * 2 + 1] = argb(palette[two >> 4]);
                }
            }
        }
        break;
    case 8:
        for (uint32_t y = 0; y < image->height; ++y) {
            for (uint32_t x = 0; x < image->width; ++x) {
                if (palettised) row(y)[x] = source(y)[x];
                else reinterpret_cast<uint32_t*>(row(y))[x] = argb(palette[source(y)[x]]);
            }
        }
        break;
    case 16:
        for (uint32_t y = 0; y < image->height; ++y) copy_bytes(row(y), source(y), image->width * 2);
        break;
    case 24:                                            // what the image does not cover becomes black
        for (uint32_t y = 0; y < image->height; ++y) {
            auto* const to = reinterpret_cast<uint32_t*>(row(y));
            for (uint32_t x = 0; x < image->width; ++x) {
                const uint8_t* const p = source(y) + x * 3;
                to[x] = 0xff000000u | uint32_t(p[0]) << 16 | uint32_t(p[1]) << 8 | p[2];
            }
            for (uint32_t x = image->width; x < width; ++x) to[x] = 0xff000000u;
        }
        for (uint32_t y = image->height; y < height; ++y) for (uint32_t x = 0; x < width; ++x) reinterpret_cast<uint32_t*>(row(y))[x] = 0xff000000u;
        break;
    case 32:
        for (uint32_t y = 0; y < image->height; ++y) copy_bytes(row(y), source(y), image->width * 4);
        break;
    }
    device::unlock_surface(surface);
}

// ---- chunks ------------------------------------------------------------------------------------------------------------------------------
int read_texture_chunk(ChunkReader* reader, void* context) {
    struct Made { addr context; uint32_t is_new; };
    const port::Temporary<Made> made;
    const port::Temporary<port::Ptr<Texture>> texture;
    *made = {guest::to_guest(context), 1};
    Texture* const t = new_texture();
    *texture = ptr_to(t);
    if (!enter_chunk(reader)) return 1;
    if (!read_chunks(reader, &*texture)) {
        drop_texture(t);
        made->is_new = 0;
    }
    leave_chunk(reader);
    if (const addr hook = ref<addr>(original::kTextureHook)) port::Original<void(Texture*, Made*)>::call(hook, port::Convention::Cdecl, texture->get(), &*made);
    return 1;
}

int read_texture_header(ChunkReader* reader, port::Ptr<Texture>* texture) {
    struct Header {
        uint32_t name;
        uint16_t width, height, bits, kind;
        uint8_t unknown_17, unknown_0d[3];
        uint32_t unknown_10;
        char text[32];
    };
    static_assert(sizeof(Header) == 0x34);
    Texture* const t = texture->get();
    const port::Temporary<Header> header;
    reader->read_all(&*header);
    Pool* const p = pool();
    for (Link* l = p ? p->used.first.get() : nullptr; l; l = l->next.get()) {
        auto* const other = reinterpret_cast<Texture*>(static_cast<PoolLink*>(l) + 1);
        if (other->name != header->name) continue;
        *texture = ptr_to(other);                 // it gets no user more
        return 0;
    }
    prepare_texture(t, header->width, header->height, header->bits, header->name, header->kind, header->text, header->unknown_17);
    ++ref<uint32_t>(original::kTexturesRead);
    return 1;
}

int read_xbox_texture(ChunkReader* reader, port::Ptr<Texture>* texture) {
    Texture* const t = texture->get();
    struct Start { uint32_t flags; uint32_t magic, total_bytes, header_bytes; };
    const port::Temporary<Start> start;
    reader->read(&start->flags, 4);
    reader->read(&start->magic, 12);
    if (start->magic != chunk_id("XPR0")) return 0;    // the original also writes a message that nobody reads
    const uint32_t header_bytes = start->header_bytes, data_bytes = start->total_bytes - header_bytes;
    struct XboxHeader { uint32_t common, data, lock, format, size; }; // D3DPixelContainer of the Xbox
    auto* const header = static_cast<XboxHeader*>(c_malloc(header_bytes));
    const addr data = original::allocate_for_library(data_bytes, ~0u, 0x80, 0x404);
    take_material_flag(t, start->flags);
    reader->read(header, header_bytes - 12);
    reader->read(guest::ptr(data), data_bytes);

    float width, height;
    if (header->size & 0xfff && header->size & 0xfff000) {
        width = float(header->size & 0xfff);
        height = float(header->size >> 12 & 0xfff);
    } else {
        width = float(int32_t(1u << (header->format >> 20 & 0xf)));
        height = float(int32_t(1u << (header->format >> 24 & 0xf)));
    }
    const uint32_t xbox_format = uint32_t(int32_t(int8_t(header->format >> 8)));
    const uint32_t format = xbox_format == 0xc ? kDxt1 : xbox_format == 0xe ? kDxt3 : xbox_format == 0xf ? kDxt5 : data; // unknown ones: the address
    const uint32_t levels = header->format >> 16 & 0xf;
    addr made = 0;
    device::create_picture(uint32_t(whole_towards_zero(width)), uint32_t(whole_towards_zero(height)), levels, format, &made);
    ++ref<uint32_t>(original::kTexturesMade);
    uint32_t bytes = 0;                                 // of a level
    if (format == kDxt1) bytes = uint32_t(int32_t(height * width * 0.5f));
    else if (format == kArgb) bytes = uint32_t(int32_t(height * width * 4.0f));
    else if (format == kDxt2 || format == kDxt3 || format == kDxt4 || format == kDxt5) bytes = uint32_t(int32_t(height * width));
    addr from = data;
    for (uint32_t level = 0; level < levels; ++level) {
        const device::Rows rows = device::lock_level(made, level);
        copy_bytes(guest::ptr(rows.first), guest::ptr(from), bytes);
        from += bytes;
        bytes = uint32_t(int32_t(bytes) / 4);
        device::unlock_level(made, level);
    }
    original::free_for_library(data);

    // For a cube (1) and kind 4 the original takes the header of the file for the Direct3D object, which cannot work; no file has these kinds.
    if (t->kind == Texture::Flat) {
        t->picture = made;
        const auto description = device::describe_level(made, 0);
        const uint32_t made_levels = device::level_count(made);
        t->scale_is_one = !compressed_format(description.format);
        t->height = uint16_t(description.height);
        t->width = uint16_t(description.width);
        t->bits = 0;
        t->levels = uint8_t(made_levels & 0xf);
    }
    c_free(header);
    return 1;
}

int read_picture_chunk(ChunkReader* reader, Texture* t, uint32_t format) {
    const uint32_t bytes = reader->level->child_bytes;
    Heap& heap = engine_heap();
    void* const data = bytes ? heap.allocate_high(16, bytes) : nullptr;
    reader->read_all(data);
    Image* const image = create_image();
    read_image(image, data, format);
    fill_texture(t, image);
    release_image(image);
    heap.release(data);
    return 1;
}
int read_bmp_chunk(ChunkReader* reader, port::Ptr<Texture>* texture) { return read_picture_chunk(reader, texture->get(), 1); }
int read_zmp_chunk(ChunkReader* reader, port::Ptr<Texture>* texture) { return read_picture_chunk(reader, texture->get(), 3); }
int read_tga_chunk(ChunkReader* reader, port::Ptr<Texture>* texture) { return read_picture_chunk(reader, texture->get(), 2); }
} // namespace xmn::zge
