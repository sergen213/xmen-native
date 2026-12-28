#include "films/screen.h"
#include "core/log.h"
#include "zge/textures.h"
#include "formats/mpeg_video.h"

namespace xmn::films {
using namespace original;
namespace {
struct FilmTexture {                               // zge::Texture, as the film code of the original fills it
    uint8_t type, unknown_01[3], flags, unknown_05;
    uint16_t users;
    uint32_t name;
    uint8_t unknown_0c[6];
    uint16_t width, height;                        // 12
    uint8_t unknown_16[2];
    char text[0x28];
    addr picture;                                  // 40: IDirect3DTexture9
    uint32_t keeps_edges, scale_is_one, unknown_4c;
    static constexpr uint8_t kType = 6, kIsPicture = 4;
};
static_assert(sizeof(FilmTexture) == 0x50 && offsetof(FilmTexture, width) == 0x12 && offsetof(FilmTexture, picture) == 0x40);
// Places in the tables of Direct3D 9.
enum DeviceMethod : uint32_t { CreateTexture = 23 };
enum TextureMethod : uint32_t { LockRect = 19, UnlockRect = 20 };
template <class... A> int com_call(addr object, uint32_t method, A... args) {
    return port::Original<int(addr, A...)>::call(at<addr>(at<addr>(object) + method * 4), port::Convention::Stdcall, object, args...);
}
} // namespace

Screen::Screen(uint32_t width, uint32_t height) {
    constexpr uint32_t kFormatArgb = 21, kManaged = 1, kClamps = 8;
    constexpr char kName[] = "_ZGL_MOVIE_";
    for (Side& side : sides_) {
        side.material = create_material();
        set_material_state(1, kClamps, side.material, 0);
        auto* const t = static_cast<FilmTexture*>(take(texture_pool()));
        std::memset(t, 0, sizeof *t);
        t->users = 1;
        t->type = FilmTexture::kType;
        t->flags |= FilmTexture::kIsPicture;
        std::memcpy(t->text, kName, sizeof kName);
        t->name = hash_of(0, t->text);
        const port::Temporary<addr> picture;
        if (com_call(device(), CreateTexture, width, height, 1u, 0u, kFormatArgb, kManaged, &*picture, 0u) < 0) log::error(log::Cat::Compat, "films: no texture of {}x{}", width, height);
        ++textures_made();
        t->keeps_edges = t->scale_is_one = 1;
        zge::release_card_picture(reinterpret_cast<zge::Texture*>(t));
        t->picture = *picture;
        if (*picture) t->width = uint16_t(width), t->height = uint16_t(height);
        side.texture = guest::to_guest(t);
        add_texture(side.material, side.texture);
    }
}
Screen::~Screen() {
    for (const Side& side : sides_) {
        uint16_t& material_users = guest::ptr<zge::Material>(side.material)->users;
        if (!--material_users) *static_cast<Thrown*>(take(thrown_things())) = {side.material, Thrown::kMaterial};
        auto* const t = guest::ptr<FilmTexture>(side.texture);
        if (--t->users) continue;
        zge::release_card_picture(reinterpret_cast<zge::Texture*>(t));
        t->type = 0;
        give_back(texture_pool(), t);
    }
}
void Screen::show(const formats::VideoPicture& p) {
    const addr picture = guest::ptr<FilmTexture>(sides_[now_ ^ 1].texture)->picture;
    struct Locked { uint32_t row; addr points; };
    const port::Temporary<Locked> locked;
    if (!picture || com_call(picture, LockRect, 0u, &*locked, 0u, 0u) < 0) return;
    formats::paint(p, guest::ptr<uint8_t>(locked->points), locked->row);
    com_call(picture, UnlockRect, 0u);
    now_ ^= 1;
}
} // namespace xmn::films
