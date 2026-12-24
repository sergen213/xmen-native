// One real window, per-thread message queues, and the messages the game's window procedure reacts to.
#include "win32/internal.h"
#include <array>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <utility>

namespace xmn::win32 {
namespace {
enum : uint32_t {
    WM_CREATE = 1, WM_DESTROY = 2, WM_MOVE = 3, WM_SIZE = 5, WM_ACTIVATE = 6, WM_SETFOCUS = 7, WM_KILLFOCUS = 8, WM_SETTEXT = 0xc, WM_PAINT = 0xf, WM_CLOSE = 0x10,
    WM_QUIT = 0x12, WM_ERASEBKGND = 0x14, WM_SHOWWINDOW = 0x18, WM_ACTIVATEAPP = 0x1c, WM_SETCURSOR = 0x20, WM_NCCREATE = 0x81, WM_NCDESTROY = 0x82, WM_NCACTIVATE = 0x86,
    WM_KEYDOWN = 0x100, WM_KEYUP = 0x101, WM_CHAR = 0x102, WM_SYSKEYDOWN = 0x104, WM_SYSKEYUP = 0x105,
    WM_MOUSEMOVE = 0x200, WM_LBUTTONDOWN = 0x201, WM_RBUTTONDOWN = 0x204, WM_MBUTTONDOWN = 0x207, WM_MOUSEWHEEL = 0x20a,
};
struct Msg { uint32_t hwnd, message, wparam, lparam, time; int32_t x, y; };
static_assert(sizeof(Msg) == 28);
struct Sent { uint32_t hwnd, message, wparam, lparam, result = 0; bool done = false; };
struct Queue { std::deque<Msg> posted; std::deque<Sent*> sent; bool fresh = false, quit = false; uint32_t quit_code = 0; };

struct WndClassEx { uint32_t size, style; addr proc; int32_t cls_extra, wnd_extra; uint32_t instance, icon, cursor, brush; addr menu, name; uint32_t small_icon; };
struct Class { WndClassEx c; std::string name; };
struct WinRect { int32_t left, top, right, bottom; };
struct Point { int32_t x, y; };
struct Window { uint32_t hwnd = 0, thread = 0; Class* cls = nullptr; int32_t x = 0, y = 0, w = 0, h = 0; uint32_t style = 0, ex_style = 0, user_data = 0; bool visible = false; };

std::mutex g_mutex;                    // guards everything below
std::condition_variable g_cv;
std::map<uint32_t, Queue> g_queues;    // by guest thread id
std::map<std::string, std::unique_ptr<Class>> g_classes;
Window g_window;
std::atomic<uint32_t> g_hwnd{0};
std::atomic<bool> g_focused{true};
uint32_t g_update = 0;                 // the window needs WM_PAINT
uint32_t g_buttons = 0;
int32_t g_mouse_x = 0, g_mouse_y = 0;
std::atomic<uint32_t> g_cursor{0x7f00};
std::array<std::atomic<bool>, 256> g_keys{}, g_toggles{};
// The engine learns of Shift and Ctrl only from the flags of a mouse message (MK_SHIFT, MK_CONTROL).
uint32_t mouse_flags(uint32_t buttons) { return buttons | (g_keys[0x10] ? 4u : 0u) | (g_keys[0x11] ? 8u : 0u); }
constexpr uint32_t kDesktop = 0x10014, kWindow = kMainWindow;

uint32_t make_lparam(int32_t x, int32_t y) { return uint32_t(uint16_t(x)) | uint32_t(uint16_t(y)) << 16; }

uint32_t call_proc(uint32_t hwnd, uint32_t m, uint32_t w, uint32_t l) {
    addr proc = 0;
    { std::lock_guard k(g_mutex); if (hwnd == g_window.hwnd && g_window.cls) proc = g_window.cls->c.proc; }
    return proc ? call(proc, {hwnd, m, w, l}) : 0;
}
void post(const Msg& m) { // to the window's thread
    {
        std::lock_guard k(g_mutex);
        if (!g_window.hwnd) return;
        Queue& q = g_queues[g_window.thread];
        // Windows creates one WM_MOUSEMOVE per retrieval however fast the mouse reports.
        if (m.message == WM_MOUSEMOVE && !q.posted.empty() && q.posted.back().message == WM_MOUSEMOVE) q.posted.back() = m;
        else q.posted.push_back(m);
        q.fresh = true;
    }
    g_cv.notify_all();
}
void run_sent(std::unique_lock<std::mutex>& k, Queue& q) {
    while (!q.sent.empty()) {
        Sent* s = q.sent.front();
        q.sent.pop_front();
        k.unlock();
        const uint32_t r = call_proc(s->hwnd, s->message, s->wparam, s->lparam);
        k.lock();
        s->result = r; s->done = true;
        g_cv.notify_all();
    }
}
// Fetches the next message in the filter; with the lock held.
bool next(Queue& q, Msg* out, uint32_t lo, uint32_t hi, bool remove) {
    const auto in = [&](uint32_t m) { return (!lo && !hi) || (m >= lo && m <= hi); };
    for (auto it = q.posted.begin(); it != q.posted.end(); ++it)
        if (in(it->message)) { *out = *it; if (remove) q.posted.erase(it); return true; }
    if (q.quit) { *out = {0, WM_QUIT, q.quit_code, 0, now_ms(), 0, 0}; if (remove) q.quit = false; return true; }
    if (g_update && g_window.thread == current_thread_id() && in(WM_PAINT)) { *out = {g_window.hwnd, WM_PAINT, 0, 0, now_ms(), g_mouse_x, g_mouse_y}; return true; }
    return false;
}

uint32_t PeekMessageA(Msg* out, uint32_t, uint32_t lo, uint32_t hi, uint32_t flags) {
    std::unique_lock k(g_mutex);
    Queue& q = g_queues[current_thread_id()];
    // Without the focus the main loop 0x449ab0 only empties this queue, as fast as it can.
    if (!g_focused && g_window.thread == current_thread_id() && q.posted.empty() && q.sent.empty()) g_cv.wait_for(k, std::chrono::milliseconds(10));
    run_sent(k, q);
    q.fresh = false;
    return next(q, out, lo, hi, flags & 1);
}
uint32_t TranslateMessage(const Msg* m) { return m->message == WM_KEYDOWN || m->message == WM_SYSKEYDOWN; } // characters come from post_text
uint32_t DispatchMessageA(const Msg* m) {
    const uint32_t r = m->hwnd ? call_proc(m->hwnd, m->message, m->wparam, m->lparam) : 0;
    return r;
}
uint32_t PostMessageA(uint32_t hwnd, uint32_t m, uint32_t w, uint32_t l) {
    if (!hwnd || hwnd != g_hwnd) return 0;
    post({hwnd, m, w, l, now_ms(), g_mouse_x, g_mouse_y});
    return 1;
}
void PostQuitMessage(uint32_t code) {
    { std::lock_guard k(g_mutex); Queue& q = g_queues[current_thread_id()]; q.quit = q.fresh = true; q.quit_code = code; }
    g_cv.notify_all();
}

template <class C> std::string text(const C* s) { std::string r; for (; s && *s; ++s) r += char(*s); return r; }
template <class C> uint32_t register_class(const WndClassEx* c) {
    std::lock_guard k(g_mutex);
    auto cls = std::make_unique<Class>(Class{*c, text(ptr<C>(c->name))});
    g_classes[cls->name] = std::move(cls);
    return 0xc001;
}
uint32_t RegisterClassExA(const WndClassEx* c) { return register_class<char>(c); }
uint32_t RegisterClassExW(const WndClassEx* c) { return register_class<uint16_t>(c); }
uint32_t UnregisterClassA(const char*, uint32_t) { return 1; }
uint32_t create_window(uint32_t ex, const std::string& cls_name, addr cls, addr title, uint32_t style, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t instance, uint32_t param) {
    {
        std::lock_guard k(g_mutex);
        const auto it = g_classes.find(cls_name);
        if (it == g_classes.end() || g_window.hwnd) { log::error(Cat::Compat, "unsupported window of class {}", cls_name); set_last_error(1407); return 0; }
        if (w < 0) w = g_options.screen_width;                // CW_USEDEFAULT
        if (h < 0) h = g_options.screen_height;
        x = y = 0;                                            // the guest's screen is the host's window
        g_window = {kWindow, current_thread_id(), it->second.get(), x, y, w, h, style, ex};
        g_queues[g_window.thread];
        g_hwnd = kWindow;
        log::debug(Cat::Compat, "window {}x{} style {:#x}", w, h, style);
    }
    const uint32_t cs[12] = {param, instance, 0, 0, uint32_t(h), uint32_t(w), uint32_t(y), uint32_t(x), style, title, cls, ex};
    const addr block = alloc(sizeof cs);
    std::memcpy(ptr(block), cs, sizeof cs);
    const bool ok = call_proc(kWindow, WM_NCCREATE, 0, block) && int32_t(call_proc(kWindow, WM_CREATE, 0, block)) != -1;
    guest::free(block);
    if (!ok) { std::lock_guard k(g_mutex); g_window = {}; g_hwnd = 0; return 0; }
    call_proc(kWindow, WM_SIZE, 0, make_lparam(w, h));
    call_proc(kWindow, WM_MOVE, 0, make_lparam(x, y));
    return kWindow;
}
uint32_t CreateWindowExA(uint32_t ex, const char* cls, const char* title, uint32_t style, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t, uint32_t, uint32_t instance, uint32_t param) {
    return create_window(ex, to_guest(cls) < 0x10000 ? "" : text(cls), to_guest(cls), to_guest(title), style, x, y, w, h, instance, param);
}
uint32_t CreateWindowExW(uint32_t ex, const uint16_t* cls, const uint16_t* title, uint32_t style, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t, uint32_t, uint32_t instance, uint32_t param) {
    return create_window(ex, to_guest(cls) < 0x10000 ? "" : text(cls), to_guest(cls), to_guest(title), style, x, y, w, h, instance, param);
}
void activate(bool on) {
    call_proc(kWindow, WM_ACTIVATEAPP, on, 0);
    call_proc(kWindow, WM_NCACTIVATE, on, 0);
    call_proc(kWindow, WM_ACTIVATE, on, 0);
    call_proc(kWindow, on ? WM_SETFOCUS : WM_KILLFOCUS, 0, 0);
}
uint32_t ShowWindow(uint32_t hwnd, uint32_t how) {
    if (hwnd != g_hwnd || !hwnd) return 0;
    bool was, now = how != 0;
    { std::lock_guard k(g_mutex); was = std::exchange(g_window.visible, now); if (now && !was) g_update = 1; }
    if (now && !was) { call_proc(hwnd, WM_SHOWWINDOW, 1, 0); activate(true); }
    return was;
}
uint32_t DestroyWindow(uint32_t hwnd) {
    if (hwnd != g_hwnd || !hwnd) return 0;
    call_proc(hwnd, WM_DESTROY, 0, 0);
    call_proc(hwnd, WM_NCDESTROY, 0, 0);
    std::lock_guard k(g_mutex);
    g_window = {}; g_hwnd = 0; g_update = 0;
    return 1;
}
uint32_t DefWindowProcW(uint32_t hwnd, uint32_t m, uint32_t w, uint32_t) {
    switch (m) {
    case WM_NCCREATE: case WM_ERASEBKGND: case WM_NCACTIVATE: return 1;
    case WM_CLOSE: DestroyWindow(hwnd); return 0;
    case WM_PAINT: { std::lock_guard k(g_mutex); g_update = 0; return 0; }
    case WM_SYSKEYDOWN: if (w == 0x73) PostMessageA(hwnd, WM_CLOSE, 0, 0); return 0;
    default: return 0;
    }
}
uint32_t ValidateRect(uint32_t, const WinRect*) { std::lock_guard k(g_mutex); g_update = 0; return 1; }
uint32_t GetWindowRect(uint32_t hwnd, WinRect* r) {
    std::lock_guard k(g_mutex);
    *r = hwnd == g_window.hwnd && hwnd ? WinRect{g_window.x, g_window.y, g_window.x + g_window.w, g_window.y + g_window.h} : WinRect{0, 0, g_options.screen_width, g_options.screen_height};
    return 1;
}
uint32_t GetClientRect(uint32_t hwnd, WinRect* r) { GetWindowRect(hwnd, r); r->right -= r->left; r->bottom -= r->top; r->left = r->top = 0; return 1; }
uint32_t ClientToScreen(uint32_t, Point*) { return 1; } // the window covers the whole guest screen
uint32_t ScreenToClient(uint32_t, Point*) { return 1; }
uint32_t SetWindowPos(uint32_t hwnd, uint32_t, int32_t, int32_t, int32_t w, int32_t h, uint32_t flags) {
    std::lock_guard k(g_mutex);
    if (hwnd != g_window.hwnd) return 0;
    if (!(flags & 1)) { g_window.w = w; g_window.h = h; }
    return 1;
}
uint32_t AdjustWindowRectEx(WinRect*, uint32_t, uint32_t, uint32_t) { return 1; } // the guest's window has no frame
struct DevMode { char device[32]; uint16_t spec, driver, size, extra; uint32_t fields; uint8_t rest[60]; uint32_t bpp, width, height, flags, frequency; };
static_assert(offsetof(DevMode, bpp) == 104);
int32_t ChangeDisplaySettingsA(const DevMode* m, uint32_t flags) {
    if (m) log::debug(Cat::Compat, "display mode {}x{} {} bit asked for", m->width, m->height, m->bpp);
    if (m && !(flags & 2) && m->fields & 0x180000) { g_options.screen_width = int(m->width); g_options.screen_height = int(m->height); }
    return 0;
}
uint32_t PtInRect(const WinRect* r, int32_t x, int32_t y) { return x >= r->left && x < r->right && y >= r->top && y < r->bottom; }
uint32_t GetSystemMetrics(uint32_t i) {
    switch (i) {
    case 0: case 16: return uint32_t(g_options.screen_width);
    case 1: case 17: return uint32_t(g_options.screen_height);
    case 19: case 75: return 1;                             // mouse, wheel
    case 43: return 3;                                       // mouse buttons
    case 80: return 1;                                       // monitors
    default: return 0;
    }
}
uint32_t LoadCursorA(uint32_t, uint32_t id) { return id; }
uint32_t SetCursor(uint32_t c) { const uint32_t old = g_cursor.exchange(c); if (old != c) g_host->set_cursor(c); return old; }
int32_t ShowCursor(uint32_t show) { static std::atomic<int32_t> n{0}; return show ? ++n : --n; }
uint32_t SetCursorPos(int32_t x, int32_t y) {
    uint32_t b;
    { std::lock_guard k(g_mutex); g_mouse_x = x; g_mouse_y = y; b = mouse_flags(g_buttons); }
    g_host->warp_mouse(x, y);
    post({g_hwnd, WM_MOUSEMOVE, b, make_lparam(x, y), now_ms(), x, y}); // Windows reports programmatic moves too
    return 1;
}
uint32_t GetAsyncKeyState(uint32_t vk) { return vk < 256 && g_keys[vk] ? 0x8000 : 0; }
uint32_t GetKeyState(uint32_t vk) { return vk < 256 ? (g_keys[vk] ? 0xff80u : 0u) | (g_toggles[vk] ? 1u : 0u) : 0; }
uint32_t GetCursorPos(Point* p) { std::lock_guard k(g_mutex); *p = {g_mouse_x, g_mouse_y}; return 1; }
uint32_t LoadIconA(uint32_t, uint32_t id) { return id < 0x10000 ? id : 0x7f00; }
uint32_t SystemParametersInfoA(uint32_t, uint32_t, uint32_t, uint32_t) { return 1; }
uint32_t MessageBoxA(uint32_t, const char* text, const char* caption, uint32_t flags) { return uint32_t(g_host->message_box(to_utf8(text), caption ? to_utf8(caption) : "X-Men: The Official Game", flags)); }
uint32_t GetActiveWindow() { return g_hwnd; }
uint32_t GetForegroundWindow() { return g_hwnd; }
uint32_t GetKeyboardState(uint8_t* out) { for (int i = 0; i < 256; ++i) out[i] = uint8_t((g_keys[size_t(i)] ? 0x80 : 0) | (g_toggles[size_t(i)] ? 1 : 0)); return 1; }

// Virtual key by scan code of the US layout, the one the game's own key names follow.
constexpr uint8_t kScanToVk[0x59] = {0, 27, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', 0xbd, 0xbb, 8, 9, 'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', 0xdb, 0xdd, 13, 0x11,
    'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', 0xba, 0xde, 0xc0, 0x10, 0xdc, 'Z', 'X', 'C', 'V', 'B', 'N', 'M', 0xbc, 0xbe, 0xbf, 0x10, 0x6a, 0x12, 0x20, 0x14, 0x70, 0x71, 0x72, 0x73,
    0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x90, 0x91, 0x24, 0x26, 0x21, 0x6d, 0x25, 0x0c, 0x27, 0x6b, 0x23, 0x28, 0x22, 0x2d, 0x2e, 0, 0, 0xe2, 0x7a, 0x7b};
char vk_char(uint32_t vk, bool shift) {
    if (vk >= 'A' && vk <= 'Z') return char(shift ? vk : vk + 32);
    if (vk >= '0' && vk <= '9') return shift ? ")!@#$%^&*("[vk - '0'] : char(vk);
    if (vk >= 0x60 && vk <= 0x69) return char('0' + vk - 0x60);
    constexpr std::pair<uint8_t, const char*> others[] = {{0xba, ";:"}, {0xbb, "=+"}, {0xbc, ",<"}, {0xbd, "-_"}, {0xbe, ".>"}, {0xbf, "/?"}, {0xc0, "`~"}, {0xdb, "[{"}, {0xdc, "\\|"}, {0xdd, "]}"}, {0xde, "'\""},
        {0x20, "  "}, {0x6a, "**"}, {0x6b, "++"}, {0x6d, "--"}, {0x6e, ".."}, {0x6f, "//"}, {13, "\r\r"}, {9, "\t\t"}, {8, "\b\b"}, {27, "\x1b\x1b"}};
    for (auto [v, c] : others) if (v == vk) return c[shift];
    return 0;
}
uint32_t MapVirtualKeyA(uint32_t code, uint32_t type) {
    if (type == 0) { for (uint32_t i = 1; i < sizeof kScanToVk; ++i) if (kScanToVk[i] == code) return i; return 0; }
    if (type == 1 || type == 3) return code < sizeof kScanToVk ? kScanToVk[code] : 0;
    if (type == 2) return uint8_t(vk_char(code, true));
    return 0;
}
int32_t ToUnicode(uint32_t vk, uint32_t, const uint8_t* state, uint16_t* out, int32_t room, uint32_t) {
    const bool shift = state && state[0x10] & 0x80, caps = state && state[0x14] & 1 && vk >= 'A' && vk <= 'Z';
    const char c = vk_char(vk, shift != caps);
    if (!c || room < 1) return 0;
    out[0] = uint8_t(c);
    if (room > 1) out[1] = 0;
    return 1;
}
// int wsprintfA(char* out, const char* format, ...)
void wsprintfA(Call& c) {
    std::string out;
    const uint32_t* arg = c.args + 2;
    for (const char* f = ptr<char>(c.args[1]); *f; ++f) {
        if (*f != '%') { out += *f; continue; }
        std::string spec = "%";
        while (*++f && std::strchr("-#0123456789.", *f)) spec += *f;
        while (*f == 'l' || *f == 'h') ++f;
        char piece[64] = "";
        switch (*f) {
        case 's': case 'S': { spec += 's'; const char* s = ptr<char>(*arg++); std::string t(size_t(std::snprintf(nullptr, 0, spec.c_str(), s ? s : "(null)")) + 1, 0); std::snprintf(t.data(), t.size(), spec.c_str(), s ? s : "(null)"); t.pop_back(); out += t; continue; }
        case 'c': case 'C': out += char(*arg++); continue;
        case '%': out += '%'; continue;
        case 0: --f; continue;
        case 'p': std::snprintf(piece, sizeof piece, "%08X", *arg++); break;
        default: spec += *f; std::snprintf(piece, sizeof piece, spec.c_str(), *arg++);
        }
        out += piece;
    }
    out.resize(std::min<size_t>(out.size(), 1024));
    std::memcpy(ptr(c.args[0]), out.c_str(), out.size() + 1);
    c.r.eax = uint32_t(out.size());
}
} // namespace

void post_message(uint32_t hwnd, uint32_t m, uint32_t w, uint32_t l) { post({hwnd, m, w, l, now_ms(), 0, 0}); }
bool window_ready() { std::lock_guard k(g_mutex); return g_window.hwnd && g_window.visible; }

void post_mouse_move(int x, int y) {
    uint32_t b;
    { std::lock_guard k(g_mutex); if (x == g_mouse_x && y == g_mouse_y) return; g_mouse_x = x; g_mouse_y = y; b = mouse_flags(g_buttons); }
    post({g_hwnd, WM_MOUSEMOVE, b, make_lparam(x, y), now_ms(), x, y});
}
void post_mouse_button(Button b, bool down, int x, int y) {
    constexpr uint32_t masks[] = {1, 2, 0x10}, first[] = {WM_LBUTTONDOWN, WM_RBUTTONDOWN, WM_MBUTTONDOWN}, vks[] = {1, 2, 4};
    const int i = int(b);
    uint32_t state;
    { std::lock_guard k(g_mutex); g_buttons = down ? g_buttons | masks[i] : g_buttons & ~masks[i]; state = mouse_flags(g_buttons); g_mouse_x = x; g_mouse_y = y; }
    g_keys[vks[i]] = down;
    post({g_hwnd, first[i] + (down ? 0 : 1), state, make_lparam(x, y), now_ms(), x, y});
}
void post_mouse_wheel(int delta, int x, int y) {
    uint32_t b; { std::lock_guard k(g_mutex); b = mouse_flags(g_buttons); }
    post({g_hwnd, WM_MOUSEWHEEL, uint32_t(uint16_t(int16_t(delta))) << 16 | b, make_lparam(x, y), now_ms(), x, y});
}
void post_key(uint32_t vk, uint32_t scan, bool extended, bool down, bool repeat) {
    if (vk >= 256) return;
    const bool alt = g_keys[0x12] && !g_keys[0x11];
    g_keys[vk] = down;
    if (down && !repeat) g_toggles[vk] = !g_toggles[vk];
    const bool sys = alt || vk == 0x12;
    const uint32_t l = 1 | (scan & 0xff) << 16 | uint32_t(extended) << 24 | uint32_t(alt) << 29 | uint32_t(repeat || !down) << 30 | uint32_t(!down) << 31;
    post({g_hwnd, (sys ? WM_SYSKEYDOWN : WM_KEYDOWN) + (down ? 0u : 1u), vk, l, now_ms(), g_mouse_x, g_mouse_y});
    // Control characters are not text input, but TranslateMessage would have produced them.
    if (down && !sys && (vk == 8 || vk == 9 || vk == 13 || vk == 27)) post({g_hwnd, WM_CHAR, vk, l, now_ms(), g_mouse_x, g_mouse_y});
}
void post_text(std::string_view utf8) {
    for (const char c : to_cp1252(utf8)) if (uint8_t(c) >= 32) post({g_hwnd, WM_CHAR, uint8_t(c), 1, now_ms(), g_mouse_x, g_mouse_y});
}
void post_control_char(uint32_t c) { post({g_hwnd, WM_CHAR, c, 1, now_ms(), g_mouse_x, g_mouse_y}); }
void post_focus(bool focused) {
    g_focused = focused;
    if (!focused) for (auto& k : g_keys) k = false;
    post({g_hwnd, WM_ACTIVATEAPP, focused, 0, now_ms(), 0, 0});
    post({g_hwnd, WM_ACTIVATE, focused, 0, now_ms(), 0, 0});
    post({g_hwnd, focused ? WM_SETFOCUS : WM_KILLFOCUS, 0, 0, now_ms(), 0, 0}); // the game looks for controllers at WM_SETFOCUS (0x623ddd)
}
void post_close() { post({g_hwnd, WM_CLOSE, 0, 0, now_ms(), 0, 0}); }
bool key_down(uint32_t vk) { return vk < 256 && g_keys[vk]; }

void set_screen_size(int width, int height) { std::lock_guard k(g_mutex); g_options.screen_width = width; g_options.screen_height = height; }
void guest_screen(int& width, int& height) { std::lock_guard k(g_mutex); width = g_options.screen_width; height = g_options.screen_height; }
void set_guest_window(int width, int height) {
    { std::lock_guard k(g_mutex); g_options.screen_width = width; g_options.screen_height = height; if (!g_window.hwnd) return; g_window.w = width; g_window.h = height; }
    post({g_hwnd, WM_SIZE, 0, make_lparam(width, height), now_ms(), 0, 0});
}

void register_user32() {
    constexpr const char* u = "user32";
    XMN_EXPORT(u, PeekMessageA); XMN_EXPORT(u, TranslateMessage); XMN_EXPORT(u, DispatchMessageA); XMN_EXPORT(u, PostMessageA); XMN_EXPORT(u, PostQuitMessage); XMN_EXPORT(u, RegisterClassExA); XMN_EXPORT(u, RegisterClassExW);
    XMN_EXPORT(u, UnregisterClassA); XMN_EXPORT(u, CreateWindowExA); XMN_EXPORT(u, CreateWindowExW); XMN_EXPORT(u, ShowWindow); XMN_EXPORT(u, DestroyWindow); XMN_EXPORT(u, DefWindowProcW); XMN_EXPORT(u, ValidateRect);
    XMN_EXPORT(u, GetWindowRect); XMN_EXPORT(u, GetClientRect); XMN_EXPORT(u, ClientToScreen); XMN_EXPORT(u, ScreenToClient); XMN_EXPORT(u, SetWindowPos); XMN_EXPORT(u, AdjustWindowRectEx); XMN_EXPORT(u, ChangeDisplaySettingsA);
    XMN_EXPORT(u, PtInRect); XMN_EXPORT(u, GetSystemMetrics); XMN_EXPORT(u, LoadCursorA); XMN_EXPORT(u, SetCursor); XMN_EXPORT(u, ShowCursor); XMN_EXPORT(u, SetCursorPos); XMN_EXPORT(u, GetCursorPos);
    XMN_EXPORT(u, GetAsyncKeyState); XMN_EXPORT(u, GetKeyState); XMN_EXPORT(u, GetKeyboardState); XMN_EXPORT(u, MapVirtualKeyA); XMN_EXPORT(u, ToUnicode); XMN_EXPORT(u, LoadIconA); XMN_EXPORT(u, SystemParametersInfoA);
    XMN_EXPORT(u, MessageBoxA); XMN_EXPORT(u, GetActiveWindow); XMN_EXPORT(u, GetForegroundWindow);
    export_symbol(u, "wsprintfA", make_thunk("wsprintfA", &wsprintfA, 0));
}
} // namespace xmn::win32
