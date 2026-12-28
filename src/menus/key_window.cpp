#include "menus/library.h"
#include "zge/picture_textures.h"
#include "menus/original_key_page.h"
#include "menus/sidecar_draw.h"
#include "menus/start.h"
#include "zge/device.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace xmn::menus::keys {
namespace device = zge::device;
using original::call_windows;
namespace {
constexpr uint32_t kWhite = ~0u, kFormat = 0x144;           // x, y, z, w, colour and one place in the picture
constexpr uint32_t kStrip = 5;
constexpr float kNear = 0.1f, kFar = 0.2f;
int16_t low(uint32_t v) { return int16_t(v); }
int16_t high(uint32_t v) { return int16_t(v >> 16); }
x87 seconds_now() { return x87(call_windows<uint32_t>(original::kTicks)) * 0.001f; }

// The four corners of a picture: left above, left below, right above, right below.
struct Corners {
    addr buffer;
    Vertex* v;
    explicit Corners(addr b) : buffer(b), v(static_cast<Vertex*>(device::lock(b, 0, 4 * sizeof(Vertex)))) {}
    Corners(const Corners&) = delete;
    ~Corners() { device::unlock(buffer); }
    void put(float left, float top, float right, float bottom) const {
        const float xs[] = {left, left, right, right}, ys[] = {top, bottom, top, bottom};
        for (uint32_t i = 0; i < 4; ++i) v[i].x = xs[i], v[i].y = ys[i], place_on_screen(v[i]);
    }
    void put_turned(float left, float top, float right, float bottom) const {
        const float xs[] = {right, left, right, left}, ys[] = {top, top, bottom, bottom};
        for (uint32_t i = 0; i < 4; ++i) v[i].x = xs[i], v[i].y = ys[i], place_on_screen(v[i]);
    }
    void put(const Area& a) const { put(float(a.left), float(a.top), float(a.right), float(a.bottom)); }
    void show_part(float left, float top, float right, float bottom) const {
        const float us[] = {left, left, right, right};
        for (uint32_t i = 0; i < 4; ++i) v[i].u = us[i];
        show_rows(top, bottom);
    }
    void show_rows(float top, float bottom) const {
        for (uint32_t i = 0; i < 4; ++i) v[i].v = i % 2 ? bottom : top;
    }
    void start(float depth, float left, float top, float right, float bottom) const {
        for (uint32_t i = 0; i < 4; ++i) v[i] = {0, 0, depth, 1, kWhite, 0, 0};
        show_part(left, top, right, bottom);
    }
};
Area on_screen(const Window& w, int32_t x, int32_t y, int32_t width, int32_t height) {
    const auto across = [&w](int32_t v) { return int32_t(x87(v) * w.scale_x + w.x); };
    const auto down = [&w](int32_t v) { return int32_t(x87(v) * w.scale_y + w.y); };
    return {across(x), down(y), across(x + width - 1), down(y + height - 1)};
}
void release(addr& object) {
    if (object) device::release(object);
    object = 0;
}
template <class R = void, class... A> R tell(Item* i, Item::Method m, A... args) { return port::virtual_call<R>(i, m, args...); }
bool contains(const Area& a, int32_t x, int32_t y) { return x >= a.left && x < a.right && y >= a.top && y < a.bottom; } // as Windows does it
} // namespace

// In a wide window the page stands in the middle like the rest of the front end.
void place_on_screen(Vertex& v) {
    const auto [x, y, width, height] = sidecar::placement();
    if (width == float(original::window_width()) && height == float(original::window_height())) return;
    constexpr float kHalf = 0.5f;                           // Direct3D 9 has the middle of a pixel at a whole number: its edges are scaled
    v.x = x + (v.x + kHalf) * (width / float(original::window_width())) - kHalf;
    v.y = y + (v.y + kHalf) * (height / float(original::window_height())) - kHalf;
}
void use_picture(addr picture, bool is_smooth, bool ends_stages) {
    enum Stage : uint32_t { ColourOperation = 1, ColourFirst = 2, AlphaOperation = 4, AlphaFirst = 5 };
    enum Sampler : uint32_t { AcrossMode = 1, DownMode = 2, Magnifier = 5, Minifier = 6 };
    constexpr uint32_t kOff = 1, kPicture = 2, kFirstOnly = 2, kClamp = 3;
    device::put_texture(0, picture);
    device::set_stage(0, ColourOperation, kFirstOnly);
    device::set_stage(0, ColourFirst, kPicture);
    device::set_stage(0, AlphaOperation, kFirstOnly);
    device::set_stage(0, AlphaFirst, kPicture);
    device::set_sampler(0, Magnifier, is_smooth ? 2 : 1);
    device::set_sampler(0, Minifier, is_smooth ? 2 : 1);
    device::set_sampler(0, AcrossMode, kClamp);
    device::set_sampler(0, DownMode, kClamp);
    if (ends_stages) {
        device::set_stage(1, ColourOperation, kOff);
        device::set_stage(1, AlphaOperation, kOff);
    }
    device::set_vertex_format(kFormat);
}
void draw_corners(addr corners) {
    device::use_vertices(corners, sizeof(Vertex));
    device::draw_vertices(kStrip, 0, 2);
}

// ---- what all parts share ---------------------------------------------------------------------------------------------------------------
Item* Item::construct(Window* w, uint32_t kind_) {
    table = original::kItemTable;
    kind = kind_;
    text = {}, corners = 0, picture = 0, callback = {}, context = {};
    colour = kWhite, size = 1, is_enabled = 1, alignment = 0;
    window = zge::ptr_to(w);
    w->add(this);
    area = {};
    scale.x = scale.y = float(x87(original::window_height()) * 0.00135937496f);
    return this;
}
void Item::destruct() {
    table = original::kItemTable;
    release(corners);
    release(picture);
    if (text) zge::original::c_free(text.get());
}
Item* Item::destroy(uint32_t with_memory) {
    destruct();
    if (with_memory & 1) zge::original::c_free(this);
    return this;
}
void Item::tell(uint32_t event) {
    if (callback) callback(this, event, context.get());     // the original tells developers about the others
}
void Item::place(int32_t x, int32_t y, int32_t width, int32_t height) {
    area = on_screen(*window, x, y, width, height);
    keys::tell(this, Build);
}
void Item::place_again() {
    if (!original::moves_on_update()) return;
    keys::tell(this, Place, area.left, area.top, area.right - area.left + 1, area.bottom - area.top + 1);
    original::moves_on_update() = 0;
}
void Item::set_text(const char* t) {
    if (text) zge::original::c_free(text.get());
    text = {};
    if (t && *t) text = zge::ptr_to(std::strcpy(static_cast<char*>(zge::original::c_malloc(uint32_t(std::strlen(t) + 1))), t));
}
void Item::draw_text_in(const char* t, const Area& a, uint32_t colour_, uint32_t alignment_, TextScale s) const {
    port::virtual_call<void>(window.get(), 0, t, a.left, a.top, a.right, a.bottom, colour_, alignment_, s.x, s.y);
}

// ---- button -----------------------------------------------------------------------------------------------------------------------------
Button* Button::construct(Window* w, uint32_t kind_, const char* picture_) { // the rows of its picture: usual, under the mouse, pressed, off, lit
    Item::construct(w, kind_);
    table = original::kButtonTable;
    colour = kWhite, alignment = 4;
    zge::make_picture_texture_from_file(w->device, picture_, zge::PictureUse::AsStored, &picture);
    is_under_mouse = is_pressed = stays_pressed = 0;
    device::create_vertex_buffer(4 * sizeof(Vertex), kFormat, &corners);
    device::create_vertex_buffer(4 * sizeof(Vertex), kFormat, &corners_of_light);
    if (!corners || !corners_of_light) return this;
    Corners(corners).start(kFar, 0, 0, 1, 0.2f);
    Corners(corners_of_light).start(kNear, 0, 0.2f, 1, 0.4f);
    return this;
}
void Button::destruct() {
    if (corners_of_light) device::release(corners_of_light);
    Item::destruct();
}
void Button::build() {
    if (!corners || !corners_of_light) return;
    Corners(corners).put(area);
    Corners(corners_of_light).put(area);
}
void Button::light() {
    is_lit = 1;
    if (corners) Corners(corners).show_rows(0.8f, 1);
}
void Button::unlight() {
    is_lit = 0;
    release();
}
void Button::press() {
    is_pressed = 1;
    if (corners) Corners(corners).show_rows(0.4f, 0.6f);
}
void Button::release() {
    if (stays_pressed) press();
    else if (corners) Corners(corners).show_rows(0, 0.2f);
    is_pressed = 0;
}
void Button::enable(uint8_t v) {
    is_enabled = v;
    if (v) release();
    else if (corners) Corners(corners).show_rows(0.6f, 0.8f);
}
void Button::draw() {
    constexpr uint32_t kGrey = 0x80ffffff;
    constexpr float kLarger = 1.3f;
    use_picture(picture, true, true);
    draw_corners(corners);
    if (is_under_mouse) draw_corners(corners_of_light);
    if (is_enabled) draw_text_in(text.get(), area, colour, alignment, {float(x87(scale.x) * size * kLarger), float(x87(scale.y) * size * kLarger)});
    else draw_text_in(text.get(), area, kGrey, alignment, scale);
}
bool Button::hear(uint32_t message, uint32_t, uint32_t place) {
    const bool is_inside = contains({0, 0, area.right - area.left, area.bottom - area.top}, low(place), high(place));
    switch (message) {
    case LeftDown:
        window->captured = zge::ptr_to(static_cast<Item*>(this));
        press();
        return true;
    case LeftUp:
        if (is_inside) keys::tell(this, Tell, uint32_t(Clicked));
        window->captured = {};
        release();
        return true;
    case MouseMove:
        if (is_inside) {
            window->captured = zge::ptr_to(static_cast<Item*>(this));
            if (is_under_mouse) return true;
            is_under_mouse = 1;
            keys::tell(this, Tell, uint32_t(Entered));
        } else {
            if (!is_pressed) window->captured = {};
            is_under_mouse = 0;
            keys::tell(this, Tell, uint32_t(Left));
        }
        return true;
    default: return false;
    }
}

// ---- scroll bar -------------------------------------------------------------------------------------------------------------------------
namespace {
constexpr float kThird = 1 / 3.0f, kTwoThirds = 2 / 3.0f;
}
ScrollBar* ScrollBar::construct(Window* w, uint32_t kind_, const char* picture_) {
    Item::construct(w, kind_);
    table = original::kScrollBarTable;
    const port::Temporary<zge::PictureInfo> info;
    zge::make_picture_texture_from_file(w->device, picture_, zge::PictureUse::AsStored, &picture, &*info);
    picture_height = info->height / 3, picture_width = info->width / 4;
    arrow = int32_t(picture_height);
    position = 0, part = 0.1f, step = 0.1f, page = 0.3f, held_at = 0;
    up_is_held = down_is_held = 0;
    for (addr* const buffer : {&corners, &corners_of_thumb, &corners_of_up, &corners_of_down}) device::create_vertex_buffer(4 * sizeof(Vertex), kFormat, buffer);
    if (!corners || !corners_of_thumb || !corners_of_up || !corners_of_down) return this;
    Corners(corners).start(kFar, 0, 0, 1, kThird);
    Corners(corners_of_thumb).start(kNear, 0, kThird, 1, kTwoThirds);
    Corners(corners_of_up).start(kNear, 0, kTwoThirds, 0.25f, 1);
    Corners(corners_of_down).start(kNear, 0.5f, kTwoThirds, 0.75f, 1);
    return this;
}
void ScrollBar::destruct() {
    for (const addr buffer : {corners_of_thumb, corners_of_up, corners_of_down})
        if (buffer) device::release(buffer);
    Item::destruct();
}
void ScrollBar::build() {
    if (!corners || !corners_of_thumb || !corners_of_up || !corners_of_down) return;
    const int32_t across = int32_t(picture_width);
    arrow = int32_t(picture_height) * std::min(across, area.right - area.left + 1) / across;
    const auto left = float(area.left), right = float(area.right), top = float(area.top), bottom = float(area.bottom);
    const auto below_up = float(area.top + arrow), above_down = float(area.bottom - arrow);
    Corners(corners).put_turned(left, below_up, right, above_down);
    const auto length = float(way());
    const auto start = float(x87(length) * position + arrow + area.top);
    Corners(corners_of_thumb).put(left, float(x87(length) * part + start), right, start); // its picture stands on its head
    Corners(corners_of_up).put(left, top, right, below_up);
    Corners(corners_of_down).put(left, above_down, right, bottom);
}
void ScrollBar::draw() {
    use_picture(picture, false, true);
    for (const addr buffer : {corners, corners_of_thumb, corners_of_up, corners_of_down}) draw_corners(buffer);
}
void ScrollBar::set_position(float p) {
    if (const x87 last = x87(1.0f) - part; p > last) p = float(last);
    if (p < 0) p = 0;
    if (p == position) return;
    position = p;
    keys::tell(this, Build);
    keys::tell(this, Tell, uint32_t(Changed));
}
void ScrollBar::set_part(float v) {
    part = v;
    keys::tell(this, Build);
}
void ScrollBar::hold(uint8_t up, uint8_t down) {
    down_is_held = down;
    up_is_held = up;
    Corners(corners_of_up).show_part(up ? 0.25f : 0, kTwoThirds, up ? 0.5f : 0.25f, 1);
    Corners(corners_of_down).show_part(down ? 0.75f : 0.5f, kTwoThirds, down ? 1 : 0.75f, 1);
}
void ScrollBar::update(float seconds) {
    const x87 waited = x87(seconds) + time;
    time = float(waited);
    if (waited < 0.2f) return;
    if (up_is_held) set_position(float(x87(position) - step));
    if (down_is_held) set_position(float(x87(step) + position));
    time = 0;
}
bool ScrollBar::hear(uint32_t message, uint32_t keys, uint32_t place) {
    const int32_t y = high(place);
    switch (message) {
    case LeftDown: {
        window->captured = zge::ptr_to(static_cast<Item*>(this));
        const int32_t length = way(), start = int32_t(x87(length) * position + arrow);
        held_at = -1;
        if (y >= start && y <= int32_t(x87(length) * part) + start) held_at = y - start;
        else if (y <= arrow) {
            hold(1, 0);
            const auto to = float(x87(position) - step);
            time = 0;
            set_position(to);
        } else if (y >= arrow + length) {
            hold(0, 1);
            time = 0;
            set_position(float(x87(step) + position));
        } else set_position(float(pages(y < start ? -1 : 1)));
        return true;
    }
    case LeftUp:
        window->captured = {};
        hold(0, 0);
        return true;
    case MouseWheel:
        if (const int32_t turned = high(keys)) set_position(float(pages(-turned)));
        return true;
    case MouseMove:
        if (keys & kLeftButton && held_at != -1) set_position(float((x87(y) - held_at - arrow) / way()));
        return true;
    default: return false;
    }
}

// ---- pointer ----------------------------------------------------------------------------------------------------------------------------
Pointer* Pointer::construct(Window* w, addr picture_) {
    table = original::kPointerTable;
    window = zge::ptr_to(w);
    make_corners();
    picture = picture_;
    return this;
}
Pointer* Pointer::destroy(uint32_t with_memory) {
    table = original::kPointerTable;
    keys::release(corners);
    if (with_memory & 1) zge::original::c_free(this);
    return this;
}
void Pointer::make_corners() {
    device::create_vertex_buffer(4 * sizeof(Vertex), kFormat, &corners);
    if (corners) Corners(corners).start(0, 0, 0, 1, 1);
    window->set_pointer(this);
}
void Pointer::place(int32_t x, int32_t y, int32_t width, int32_t height) {
    area = on_screen(*window, x, y, width, height);
    if (corners) Corners(corners).put(area);
}
void Pointer::draw() {
    use_picture(picture, true, false);
    const auto [x, y, width, height] = sidecar::placement();
    if (width == float(original::window_width()) && height == float(original::window_height())) return draw_corners(corners);
    const device::Viewport whole = device::viewport();      // the bars beside the picture cut it off like the edge of the screen
    device::set_viewport({uint32_t(x), uint32_t(y), uint32_t(width), uint32_t(height), whole.near, whole.far});
    draw_corners(corners);
    device::set_viewport(whole);
}

// ---- window -----------------------------------------------------------------------------------------------------------------------------
void Window::construct_base(addr window_, addr device_) {
    table = original::kWindowBaseTable;
    is_closed = 0, count = 0, room = kRoom;
    items = zge::ptr_to(static_cast<Ptr<Item>*>(zge::original::c_malloc(kRoom * 4)));
    pointer = {}, focused = {}, captured = {};
    window = window_, device = device_;
    time = float(seconds_now());
    scale_x = scale_y = 1;
    x = y = repeated = 0;
}
Window* Window::construct(addr window_, addr device_) {
    construct_base(window_, device_);
    table = original::kWindowTable;
    original::construct_font(font);
    original::prepare_font(font, original::device(), original::kFontPicture, original::kFontPictureBytes, original::kFontLetters);
    return this;
}
void Window::destruct() {
    table = original::kWindowBaseTable;
    for (int32_t i = 0; i < count; ++i)
        if (Item* const item = items.get()[i].get()) tell(item, Item::Destroy, 1u);
    zge::original::c_free(items.get());
}
void Window::add(Item* item) {
    if (count == room) {
        room += kRoom;
        Ptr<Item>* const old = items.get();
        items = zge::ptr_to(static_cast<Ptr<Item>*>(zge::original::c_malloc(uint32_t(room) * 4)));
        std::copy_n(old, count, items.get());
        zge::original::c_free(old);
    }
    items.get()[count++] = zge::ptr_to(item);
}
bool Window::show() {
    if (is_closed) return false;
    const x87 now = seconds_now();
    const auto passed = float(now - time);
    for (int32_t i = 0; i < count; ++i) tell(items.get()[i].get(), Item::Update, passed);
    time = float(now);
    device::begin_scene();
    draw();
    device::end_scene();
    return true;
}
void Window::draw() {
    enum State : uint32_t { AlphaTest = 0xf, Blending = 0x1b, SourceBlend = 0x13, TargetBlend = 0x14 };
    device::set_state(AlphaTest, 1);
    device::set_state(device::ZEnable, 0);
    device::set_state(Blending, 1);
    device::set_state(SourceBlend, 5);
    device::set_state(TargetBlend, 6);
    device::set_pixel_shader(0);
    for (int32_t i = 0; i < count; ++i) tell(items.get()[i].get(), Item::Draw);
    if (pointer) pointer->draw();
}
void Window::draw_picture(addr picture, Area a, float depth) {
    use_picture(picture, true, false);
    const port::Temporary<std::array<Vertex, 4>> v;
    for (uint32_t i = 0; i < 4; ++i) {
        (*v)[i] = {float(i < 2 ? a.left : a.right), float(i % 2 ? a.bottom : a.top), depth, 1, kWhite, i < 2 ? 0.f : 1.f, i % 2 ? 1.f : 0.f};
        place_on_screen((*v)[i]);
    }
    device::draw(kStrip, 2, v->data(), sizeof(Vertex));
}
void Window::draw_text(const char* text, Area a, uint32_t colour, uint32_t alignment, float scale_x_, float scale_y_) {
    if (!text) return;
    input::use_heap_of_c(uint32_t(std::strlen(text) + 1) * 2); // the original makes a wide text of it and does not use it
    constexpr struct { uint32_t state, value; } kStates[] = {{0x1b, 1}, {0xab, 1}, {0x13, 5}, {0x14, 6}, {0xf, 1}, {0x18, 8}, {0x19, 7}, {8, 3}, {7, 1}, {0xe, 0}, {0x1c, 0}, {0x23, 3}, {0x34, 0}},
        kStages[] = {{0x18, 0}, {1, 4}, {2, 2}, {3, 0}, {4, 4}, {5, 2}, {6, 0}}, kSampler[] = {{5, 2}, {7, 0}, {1, 1}, {2, 1}};
    for (const auto& s : kStates) device::set_state(s.state, s.value);
    for (const auto& s : kStages) device::set_stage(0, s.state, s.value);
    for (const auto& s : kSampler) device::set_sampler(0, s.state, s.value);
    port::virtual_call<void>(original::renderer_state(), 8, 0u, 0u, 0u);

    enum Column : uint32_t { AtLeft, AtCentre, AtRight };   // alignment: three rows of these
    enum Flag : uint32_t { Centred = 1, FromRight = 2, Unknown10 = 0x10 };
    constexpr float kSmaller = 0.65f;
    const port::Temporary<TextStyle> style;
    style->x = float(a.left), style->y = float(a.top), style->w = 1;
    style->scale[0] = float(x87(scale_x_) * kSmaller), style->scale[1] = float(x87(scale_y_) * kSmaller), style->scale[2] = 1;
    style->scale_w = std::bit_cast<uint32_t>(406.0f);
    style->colour = {uint8_t(colour >> 16), uint8_t(colour >> 8), uint8_t(colour), uint8_t(colour >> 24)};
    style->spacing = 1.15f, style->tracking = 10;
    if (alignment <= 8) switch (Column(alignment % 3)) {
        case AtLeft: style->x = float(x87(a.right - a.left) * 0.1f + a.left); break;
        case AtCentre: style->alignment |= Centred, style->x = float(x87(a.right - a.left) * 0.5f + a.left); break;
        case AtRight: style->alignment |= FromRight, style->x = float(a.right); break;
        }
    const x87 half = x87(a.top - a.bottom) * 0.5f;
    if (alignment <= 2) style->y = float(half + a.top);
    else if (alignment == 3 || alignment == 4) style->alignment |= Unknown10, style->y = float(half + a.bottom);
    else if (alignment >= 6 && alignment <= 8) style->y = float(a.bottom);
    const auto [place_x, place_y, width, height] = sidecar::placement();
    style->x = place_x + style->x * width / float(original::window_width()); // letters bring their half pixel along
    style->y = place_y + style->y * height / float(original::window_height());

    open_library();
    load_library_file(original::menu_library(), original::kFontLibrary, original::kPromptLibraryPath, nullptr, original::kReadLibrary);
    const auto* const font_ = static_cast<const AssetItem*>(find(original::menu_library(), original::kFont));
    original::prompt_is_drawn() = 1;
    menus::draw_text(guest::ptr<Font>(font_->object_of(AssetItem::Font)), &*style, text, nullptr);
    original::prompt_is_drawn() = 0;
    close_library();
}
namespace {
struct PointerSize { int32_t width, height; };
PointerSize pointer_size() {                                // 32 pixels in a picture of 640x480
    return {int32_t(x87(original::window_width()) * (1 / 640.0f) * 32.0f), int32_t(x87(original::window_height()) * (1 / 480.0f) * 32.0f)};
}
struct Place { int32_t x, y; };
// The pointer does not leave the picture to the right or below.
Place keep_inside(int32_t x, int32_t y) {
    if (const int32_t most = original::window_width(); x > most) call_windows<int32_t>(original::kSetPointer, x = most, y);
    if (const int32_t most = original::window_height(); y > most) call_windows<int32_t>(original::kSetPointer, x, y = most);
    return {x, y};
}
Place in_window(addr window, Place on_screen) {
    const port::Temporary<Place> p;
    *p = on_screen;
    call_windows<int32_t>(original::kToClient, window, &*p);
    return *p;
}
uint32_t together(int32_t x, int32_t y) { return (uint32_t(y) << 16) + uint32_t(x); }
} // namespace
void Window::move_pointer(int32_t x_, int32_t y_) {
    if (!pointer) return;
    const PointerSize size = pointer_size();
    pointer->place(x_, y_, size.width, size.height);
}
void Window::hear_devices(uint32_t message, uint32_t keys, uint32_t place) {
    switch (message) {
    case KeyDown: case KeyUp: case Character:
        if (focused && focused->is_enabled) tell<bool>(focused.get(), Item::Hear, message, keys, place);
        return;
    case MouseWheel: {
        const Place p = in_window(window, {low(place), high(place)});
        place = uint32_t(p.y) << 16 | uint16_t(p.x);
        break;
    }
    case MouseMove: case LeftDown: case LeftUp: case RightDown: case RightUp: break;
    default: return;
    }
    const Place at = keep_inside(low(place), high(place));
    move_pointer(at.x, at.y);
    const auto down = int32_t(x87(at.y) * scale_y + y), across = int32_t(x87(at.x) * scale_x + x);
    const auto tell_item = [&](Item* i) { return tell<bool>(i, Item::Hear, message, keys, together(across - i->area.left, down - i->area.top)); };
    if (captured && captured->is_enabled) {
        tell_item(captured.get());
        return;
    }
    original::is_over_key_page() = 0;
    for (int32_t i = 0; i < count; ++i) {
        Item* const item = items.get()[i].get();
        if (!contains(item->area, across, down) || !item->is_enabled) continue;
        original::is_over_key_page() = 1;
        if (tell_item(item)) return;
    }
}
bool Window::hear(uint32_t message, uint32_t keys, uint32_t place) {
    constexpr uint32_t kF4 = 0x73;
    switch (message) {
    case Paint:
        call_windows<int32_t>(original::kValidate, window, 0u);
        return true;
    case SystemKeyDown:
        if (keys == kF4) {
            close(1);
            call_windows<void>(original::kPostQuit, 0);
        }
        return false;
    case KeyDown: case MouseMove: case LeftDown: case LeftUp: case RightDown: case RightUp: case MouseWheel:
        hear_devices(message, keys, place);
        return true;
    default: return false;
    }
}
bool Window::hear_menus(uint32_t message, uint32_t, uint32_t place) {
    enum Picture : uint32_t { Arrow, OverSomething, Pressed };
    uint32_t& kind = original::pointer_kind();
    int32_t& line_under_mouse = menus::original::page_of_mouse().line_under_mouse;
    line_under_mouse = 0;
    if (original::mode_of_main_program()) kind = Arrow;
    int32_t x_ = low(place), y_ = high(place);
    forget_buttons();
    look_for_buttons(x_, y_);
    const auto follow = [&] {
        const Place p = keep_inside(x_, y_);
        move_pointer(p.x, p.y);
        turn_lines();
        const uint8_t* const over = original::over_buttons();
        if (line_under_mouse > 0 || std::any_of(over, over + 7, [](uint8_t v) { return v != 0; }) || original::is_over_key_page()) kind = OverSomething;
    };
    if (message == LeftDown) {
        kind = Pressed;
        click_buttons();
        click_places(x_, y_);
    }
    if (message == LeftDown || message == LeftUp) look_for_buttons(x_, y_);
    if (message == LeftDown || message == LeftUp || message == MouseMove) follow();
    Pointer* const p = original::pointer();
    p->set_picture(original::pointer_pictures()[kind]);
    return false;
}
namespace { constexpr Area kNowhere{9999, 9999, 0, 0}; }
void forget_areas() {
    original::options_areas().all[0] = original::options_areas().all[7] = original::options_areas().all[8] = kNowhere;
    for (original::CountedAreas4* const a : {&original::pause_areas(), &original::more_pause_areas()}) a->all[4] = a->all[5] = kNowhere;
    original::areas_11().all[9] = original::areas_11().all[10] = kNowhere;
    original::areas_8().all[6] = original::areas_8().all[7] = kNowhere;
    original::areas_after_11() = original::areas_after_8() = {kNowhere, kNowhere};
    const float sx = float(original::window_width()) * (1 / 640.0f), sy = float(original::window_height()) * (1 / 480.0f);
    const auto area = [&](float left, float right) { return Area{int32_t(sx * left), int32_t(sy * 274.0f), int32_t(sx * right), int32_t(sy * 288.0f)}; };
    original::areas_of_answers() = {area(275, 346), area(357, 422)};
}
void Window::set_pointer(Pointer* p) {
    if (Pointer* const old = pointer.get()) port::virtual_call<void>(old, 0, 1u);
    pointer = zge::ptr_to(p);
    const auto sx = float(x87(original::window_width()) * (1 / 640.0f)), sy = float(x87(original::window_height()) * (1 / 480.0f));
    if (p) {
        const port::Temporary<Place> at;
        call_windows<int32_t>(original::kPointerPlace, &*at);
        const Place inside = in_window(window, *at);
        p->place(inside.x, inside.y, int32_t(x87(sx) * 32.0f), int32_t(x87(sy) * 32.0f));
    }
    // Where the menus of the game take the mouse.
    constexpr int32_t kTops[] = {34, 68, 102, 136}, kBottoms[] = {67, 101, 135, 169}, kLeft = 53, kRight = 582;
    const auto line = [&](int32_t left, int32_t row, int32_t right) { return Area{left, kTops[row], right, kBottoms[row]}; };
    original::options_areas() = {{kNowhere, line(kLeft, 0, kRight), line(kLeft, 1, kRight), line(kLeft, 2, kRight), line(345, 0, 523), line(345, 1, 523), line(345, 2, 523), kNowhere, kNowhere}, 3, 3};
    const original::CountedAreas4 four{{line(kLeft, 0, 328), line(kLeft, 1, 328), line(kLeft, 2, 328), line(kLeft, 3, 328), kNowhere, kNowhere}, 4};
    original::pause_areas() = original::more_pause_areas() = four;
    const auto left_half = [&](int32_t row) { return line(331, row, 435); };
    const auto right_half = [&](int32_t row) { return line(441, row, 545); };
    original::areas_11() = {{line(kLeft, 0, kRight), line(kLeft, 1, kRight), line(kLeft, 2, kRight), left_half(0), right_half(0), left_half(1), right_half(1), left_half(2), right_half(2), kNowhere, kNowhere}, 3, 6};
    original::areas_8() = {{line(kLeft, 0, kRight), line(kLeft, 1, kRight), left_half(0), right_half(0), left_half(1), right_half(1), kNowhere, kNowhere}, 2, 4};
    original::areas_after_11() = original::areas_after_8() = {kNowhere, kNowhere};
    const auto across = [sx](float v) { return int32_t(x87(sx) * v); };
    const auto down = [sy](float v) { return int32_t(x87(sy) * v); };
    original::areas_of_answers() = {Area{across(275), down(274), across(346), down(288)}, Area{across(357), down(274), across(422), down(288)}};
}
void Window::close(uint8_t v) {
    is_closed = v;
    original::focus_is_new() = 1;
    original::pad_has_focus() = 0;
    original::key_menu().close();
    input::store_settings();
    leave_page();
}
// The pad moves over the page as well; held directions repeat.
void Window::use_pad() {
    using input::Packet;
    const x87 now = seconds_now();
    const auto now_ = float(now);
    const bool repeats = now - repeated > 0.2f;
    ControlList* const list = original::key_menu().list.get();
    int32_t row = list->pad_row, column = list->pad_column;
    const Packet &p = original::last_packet(), &before = original::last_packet_of_page();
    const auto is = [&](Packet::Button b) { return p.buttons & b && (!(before.buttons & b) || repeats); };
    uint8_t &has_focus = original::pad_has_focus(), &is_new = original::focus_is_new();
    const auto go = [&] {
        repeated = now_;
        list->go_to(row, column, 0);
    };
    if (!has_focus) {
        if (is(Packet::Down)) {
            has_focus = is_new = 1;
            go();
        }
    } else if (list->row_that_waits()) list->listen();
    else {
        bool moved = false;
        if (is(Packet::Up)) {
            moved = true;
            if (--row < 0 && !original::mode_of_main_program()) is_new = 1, has_focus = 0;
        }
        if (is(Packet::Down)) moved = true, ++row;
        if (is(Packet::Left)) moved = true, --column;
        if (is(Packet::Right)) moved = true, ++column;
        if (p.triggers[0] && !before.triggers[0]) {
            list->choose(row, column);
            wait(300);
            moved = true;
        }
        if (p.buttons & Packet::Back && !(before.buttons & Packet::Back)) original::leaves_page() = 1;
        if (moved) go();
    }
    original::last_packet_of_page() = p;
}
} // namespace xmn::menus::keys
