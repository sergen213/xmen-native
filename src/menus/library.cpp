#include "menus/library.h"
#include "menus/actions.h"
#include "menus/components.h"
#include "menus/original.h"
#include "menus/pictures.h"
#include "zge/animation.h"
#include "zge/memory.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <strings.h>
#include <utility>

namespace xmn::menus {
namespace {
void* work_memory(uint32_t bytes) { return bytes ? zge::engine_heap().allocate_high(16, bytes) : nullptr; }
void* allocated(uint32_t bytes, uint32_t unit) { return bytes ? zge::engine_heap().allocate(unit, bytes) : nullptr; }
using zge::ptr_to;
constexpr uint32_t kUsualPower = 5;                         // in packs: 1 + the power of two at which a file begins in memory
constexpr uint32_t rounded(uint32_t bytes, uint32_t unit) { return (bytes + unit - 1) / unit * unit; }
uint32_t unit_of(uint32_t power) { return 1u << ((power - 1) & 31); }
struct Header { char file[128]; char name[32]; uint32_t states; }; // of libraries and assets
Ptr<AssetItem>& loading() { return original::loading_asset(); }
}

// ---- what is in a library --------------------------------------------------------------------------------------------------------
AssetItem* AssetItem::construct(const char* own_name) {
    Slot::construct(own_name, AsChild);
    table = original::kAssetItemTable;
    kind = Empty;
    object = 0;
    return this;
}
void AssetItem::destruct() {
    table = original::kAssetItemTable;
    if (kind == Material) original::release_material(object);
    else if (kind == Font) release_font(guest::ptr<struct menus::Font>(object));
    else if (kind == Animation) zge::destroy(guest::ptr<zge::Animation>(object));
    Slot::destruct();
}
AssetItem* AssetItem::destroy(uint32_t with_memory) {
    destruct();
    if (with_memory & 1) release(this);
    return this;
}
void AssetItem::set_states(const uint32_t* wanted) {
    states = *wanted;
    if (kind == Material) apply_states(&states, object);
    else if (kind == Font) for (uint32_t i = 0; i < original::page_count(object); ++i) apply_states(&states, original::material_of_page(object, i));
}
addr font_of(Slot* library, const char* path) {
    const auto* const item = static_cast<const AssetItem*>(find(library, path));
    return item ? item->object_of(AssetItem::Font) : 0;
}
void apply_states(const uint32_t* states, addr material) {
    const uint32_t s = *states;
    const auto set = [material](uint32_t state, uint32_t value) { original::set_state_of_material(value, state, material, 0); };
    set(12, 1);
    if (const uint32_t filter = s & 15; filter <= 1) set(13, filter == 0), set(14, filter == 0);
    if (const uint32_t mode = s >> 8 & 3; mode <= 2) set(11, mode);
    constexpr uint32_t kBlending[] = {0, 4, 2, 3};
    if (const uint32_t mode = s >> 4 & 15; mode < std::size(kBlending)) {
        set(0, mode != 0);
        if (mode) set(6, kBlending[mode]);
    }
    set(4, s >> 11 & 1);
    set(5, s >> 10 & 1);
    set(17, s >> 12 & 1);
    set(16, 1);
}
addr make_white_material() {
    constexpr uint32_t kSide = 8, kBytes = kSide * kSide;
    struct Pixels { std::array<uint32_t, 8> pixels; std::array<char, 32> name; std::array<uint8_t, kBytes> white; };
    const port::Temporary<Pixels> made;
    const addr material = original::create_material();
    const addr image = original::create_image();
    auto& i = guest::ref<original::ImageHeader>(image);
    i.width = i.height = kSide;
    i.row_bytes = 4;
    i.bytes = 32;
    i.pixels = guest::to_guest(&made->pixels);
    i.bits = 4;
    i.colours = 16;
    i.palette = guest::to_guest(&made->white);
    made->white.fill(0xff);
    original::print_name_and_number(made->name.data(), original::kNameAndNumber, original::kProcedural, original::white_materials()++);
    const addr texture = original::make_texture(guest::to_guest(made->name.data()), image);
    i.pixels = i.palette = 0;
    zge::give_back(original::pool_of_images(), guest::ptr(image));
    original::add_texture(material, texture);
    original::release_texture(texture);
    return material;
}

// ---- libraries --------------------------------------------------------------------------------------------------------------------
Library* Library::construct(uint32_t own_name) {
    Slot::construct(nullptr, AsChild);
    table = original::kLibraryTable;
    is_unwanted = 0;
    open_file = {};
    bytes = 0;
    data = {};
    extension[0] = 0;
    is_loading = 0;
    caller = {};
    when_done = {};
    states = 0;
    file[0] = 0;
    set_name(own_name);
    return this;
}
Library* Library::destroy(uint32_t with_memory) {
    table = original::kLibraryTable;
    end_loading();
    Slot::destruct();
    if (with_memory & 1) release(this);
    return this;
}
void Library::end_loading() {
    if (data) zge::engine_heap().release(data.get()), data = {};
    if (open_file) zge::close(open_file.get()), open_file = {};
    is_loading = 0;
}
LibrarySystem* LibrarySystem::construct() {
    Slot::construct(name::zguiLibrarySystem, AsProperty);
    table = original::kLibrarySystemTable;
    for (const auto& h : original::kLibraryChunks) zge::add_chunk_handler(zge::chunk_id(h.id), h.read);
    return this;
}
PackedSize size_of_selected(const zge::Pack* p) {
    const uint32_t entry = p->sizes.get()[p->current], power = entry >> 28;
    const uint32_t bytes = rounded(entry & 0xfffffff, unit_of(power));
    return {bytes, rounded(bytes, unit_of(power ? power : kUsualPower))};
}
void load_library_file(Slot* in, uint32_t name, const char* path, Action* when_done, addr read) {
    for (Slot* s = in->first.get(); s; s = s->next.get()) if (s->name == name) {
        if (when_done) play(when_done, nullptr);
        return;
    }
    const auto make = [&] {
        auto* l = static_cast<Library*>(take(sizeof(Library)));
        if (l) l->construct(name);
        l->attach_to(in);
        l->is_loading = 1;
        return l;
    };
    const zge::Callback<void(const Ptr<Library>*)> done{read};
    if (strncasecmp(path, "UILIB:", 6) != 0) {
        const port::Temporary<uint32_t> bytes;
        void* const all = zge::load_file(path, &*bytes);
        if (!all) return;
        Library* const l = make();
        l->bytes = *bytes;
        l->data = {guest::to_guest(allocated(l->bytes, 16))};
        std::memcpy(l->data.get(), all, *bytes);
        zge::engine_heap().release(all);
        l->caller = original::running_object();
        const port::Temporary<Ptr<Library>> given;
        *given = ptr_to(l);
        done(&*given);
        return;
    }
    zge::Pack* const pack = application()->pack.get();
    if (!pack || !zge::select(pack, zge::name_hash(0, std::strchr(path, ':') + 1))) return;
    Library* const l = make();
    const PackedSize size = size_of_selected(pack);
    l->bytes = size.bytes;
    zge::extension_of(l->extension, path);
    const uint32_t power = pack->sizes.get()[pack->current] >> 28;
    l->data = {guest::to_guest(allocated(size.room, unit_of(power ? power : kUsualPower)))};
    l->caller = original::running_object();
    l->when_done = ptr_to(when_done);
    struct Done { addr read; Ptr<Library> library; };
    const port::Temporary<Done> later;
    *later = {read, ptr_to(l)};
    if (when_done) zge::read_selected(pack, l->data.get(), guest::to_guest(&*later));
    else {
        zge::read_selected(pack, l->data.get(), 0);
        done(&later->library);
    }
}
void read_library(const Ptr<Library>* of) {
    Library* const l = of->get();
    if (l->is_unwanted) return l->remove();
    // What stays in memory would otherwise lie behind this, which goes away.
    void* const moved = work_memory(l->bytes);
    std::memcpy(moved, l->data.get(), l->bytes);
    zge::engine_heap().release(l->data.get());
    l->data = {guest::to_guest(moved)};
    zge::File* const file = zge::open_memory(moved, l->bytes);
    if (zge::ChunkReader* const r = zge::open_chunks(file, zge::chunk_id("ULIB"), 0)) {
        zge::read_chunks(r, l);
        zge::close(r);
    }
    zge::close(file);
    if (Action* const a = l->when_done.get()) play(a, l->caller.get());
    l->end_loading();
}
void read_library_image(const Ptr<Library>* of) {
    Library* const l = of->get();
    if (l->is_unwanted) return l->remove();
    auto* const item = static_cast<AssetItem*>(take(sizeof(AssetItem)));
    if (item) item->construct(nullptr);
    item->set_name(l->name);
    item->attach_to(l);
    item->object = original::create_material();
    item->kind = AssetItem::Material;
    uint32_t format = 0;
    if (compare_texts("zmp", l->extension) == 0) format = 3;
    if (compare_texts("bmp", l->extension) == 0) format = 1;
    if (compare_texts("tga", l->extension) == 0) format = 2;
    const addr image = original::create_image();
    original::read_image(image, l->data.get(), format);
    const addr texture = original::create_texture(image);
    original::add_texture(item->object, texture);
    original::release_texture(texture);
    original::release_image(image);
    const uint32_t states = 0x111;
    item->set_states(&states);
    if (Action* const a = l->when_done.get()) play(a, l->caller.get());
    l->end_loading();
}

// ---- chunks of a library --------------------------------------------------------------------------------------------------------
namespace {
// Goes on to the next chunk of the same level: false at the end.
bool next_chunk(zge::ChunkReader* r) {
    const zge::ChunkLevel& l = *r->level;
    if (zge::seek_chunk(r, l.child_start - l.start + int32_t(l.child_bytes), 0) == -1 || r->level->position == -1) return false;
    zge::read_header(r);
    return r->level->position != -1;
}
class TextureHook {                                         // what the engine calls for every texture that it reads
    addr kept_ = std::exchange(original::texture_hook(), original::kTextureLoaded);
public:
    TextureHook() = default;
    ~TextureHook() { original::texture_hook() = kept_; }
    TextureHook(const TextureHook&) = delete;
};
} // namespace
int texture_loaded(addr texture, const uint32_t* material) {
    original::add_texture(material[0], texture);
    if (material[1]) original::release_texture(texture);
    return 1;
}
int read_library_header(zge::ChunkReader* r, Library* l) {  // and all chunks behind it
    const port::Temporary<Header> h;
    r->read_all(&*h);
    if (!*l->text_of_name) l->set_name(h->name);
    std::strcpy(l->file, h->file);
    l->states = h->states;
    while (next_chunk(r)) original::read_chunk(r, l);
    return 1;
}
int read_asset_header(zge::ChunkReader* r, Slot* in) {
    const port::Temporary<Header> h;
    r->read_all(&*h);
    auto* const item = static_cast<AssetItem*>(take(sizeof(AssetItem)));
    if (item) item->construct(h->name);
    loading() = ptr_to(item);
    std::strcpy(item->file, h->file);
    item->attach_to(in);
    return 1;
}
int read_asset(zge::ChunkReader* r, void* context) {
    if (!zge::enter_chunk(r)) return 1;
    zge::read_chunks(r, context);
    zge::leave_chunk(r);
    return 1;
}
int read_material(zge::ChunkReader* r, void*) {
    constexpr uint32_t kKnownStates = 0x1fff;
    const port::Temporary<uint32_t> states;
    r->read_all(&*states);
    *states &= kKnownStates;
    {
        const TextureHook hook;
        if (next_chunk(r)) {
            if (loading()->kind == AssetItem::Empty) {
                loading()->object = original::create_material();
                loading()->kind = AssetItem::Material;
            }
            original::read_chunk(r, guest::ptr(loading()->object_of(AssetItem::Material)));
        }
        AssetItem* const item = loading().get();
        if (item->kind != AssetItem::Empty && !texture_of(item->object_of(AssetItem::Material))) {
            original::release_material(item->object_of(AssetItem::Material));
            item->kind = AssetItem::Empty;
        }
        if (item->kind == AssetItem::Empty) {
            item->object = make_white_material();
            item->kind = AssetItem::Material;
        }
        item->set_states(&*states);
        port::garbage(&item->states, 4);                    // in the original the upper bits come from an address
    }
    return 1;
}
int read_font(zge::ChunkReader* r, void* context) {         // the letters, then a picture for each page
    void* const data = work_memory(r->level->child_bytes);
    r->read_all(data);
    AssetItem* const font = loading().get();
    font->object = guest::to_guest(make_font(data));
    font->kind = AssetItem::Font;
    zge::engine_heap().release(data);
    const TextureHook hook;
    for (uint32_t page = 0; next_chunk(r); ++page) {
        auto* const item = static_cast<AssetItem*>(take(sizeof(AssetItem)));
        if (item) item->construct(name::Tmp);
        loading() = ptr_to(item);
        original::read_chunk(r, context);
        AssetItem* const picture = loading().get();
        const addr material = picture->object_of(AssetItem::Material);
        original::material_of_page(font->object_of(AssetItem::Font), page) = material;
        ++original::users_of_material(material);
        picture->remove();
    }
    loading() = ptr_to(font);
    return 1;
}
int keep_animation(zge::Animation* a) {
    loading()->kind = AssetItem::Animation;
    loading()->object = guest::to_guest(a);
    return 1;
}
int read_animation(zge::ChunkReader* r, void*) {
    if (!zge::enter_chunk(r)) return 1;
    const port::Temporary<zge::LoadHook> hook;
    *hook = {{original::kKeepAnimation}, {}, {}};
    zge::add(&*hook);
    zge::read_chunks(r, nullptr);
    zge::leave_chunk(r);
    zge::remove(&*hook);
    return 1;
}

// ---- palette ------------------------------------------------------------------------------------------------------------------------
namespace {
PaletteEntry* entry_of(uint32_t name) {
    PaletteEntry* e = application()->first_colour.get();
    while (e && e->name != name) e = e->next.get();
    return e;
}
}
const Colour* colour_of_palette(uint32_t name) {
    const PaletteEntry* const e = entry_of(name);
    return e ? &e->colour : nullptr;
}
int set_colour_of_palette(uint32_t name, Colour c) {
    if (PaletteEntry* const e = entry_of(name)) {
        e->colour = c;
        return 1;
    }
    Application& a = *application();
    auto* const e = static_cast<PaletteEntry*>(allocated(sizeof(PaletteEntry), 16));
    *e = {{}, a.last_colour, name, c};
    a.last_colour = ptr_to(e);
    if (!a.first_colour) a.first_colour = ptr_to(e);
    if (e->previous) e->previous->next = ptr_to(e);
    ++a.colours;
    return 1;
}
void clear_palette() {
    Application& a = *application();
    while (PaletteEntry* const e = a.first_colour.get()) {
        (e->previous ? e->previous->next : a.first_colour) = e->next;
        (e->next ? e->next->previous : a.last_colour) = e->previous;
        --a.colours;
        zge::operator_delete(e);
    }
}
} // namespace xmn::menus
