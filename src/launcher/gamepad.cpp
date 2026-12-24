#include "launcher/gamepad.h"
#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QKeyEvent>
#include <QMenu>
#include <QScrollArea>
#include <QScrollBar>
#include <QSlider>
#include <QToolButton>
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>

namespace xmn::launcher {
namespace {
constexpr int kStep = 16, kFirstRepeat = 380, kNextRepeat = 110; // milliseconds
constexpr int kSearch = 1500;                                    // between looks for a new controller
double axis(SDL_Gamepad* pad, SDL_GamepadAxis a) { return std::clamp(SDL_GetGamepadAxis(pad, a) / 32767.0, -1.0, 1.0); }
QString control_name(size_t index) {
    if (index < SDL_GAMEPAD_BUTTON_COUNT) return QString::fromLatin1(SDL_GetGamepadStringForButton(SDL_GamepadButton(index)));
    index -= SDL_GAMEPAD_BUTTON_COUNT;
    const auto axis = SDL_GamepadAxis(index / 2);
    const QString name = QLatin1String(SDL_GetGamepadStringForAxis(axis));
    return axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER ? name : name + (index % 2 ? "-" : "+");
}
static_assert(SDL_GAMEPAD_BUTTON_COUNT + 2 * SDL_GAMEPAD_AXIS_COUNT <= 64);
} // namespace

Gamepad::Gamepad(QObject* parent) : QObject(parent) {
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1"); // the window belongs to Qt, SDL never sees its focus
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
    connect(&timer_, &QTimer::timeout, this, &Gamepad::poll);
}
Gamepad::~Gamepad() { set_active(false); }

void Gamepad::set_active(bool on) {
    if (on == active_) return;
    if (on) {
        active_ = SDL_InitSubSystem(SDL_INIT_GAMEPAD);
        if (!active_) return;
        open_first();
        timer_.start(pad_ ? kStep : kSearch);
        return;
    }
    active_ = false;
    timer_.stop();
    const bool had = pad_;
    if (pad_) SDL_CloseGamepad(pad_);
    pad_ = nullptr;
    held_ = {};
    SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
    if (had) emit connection_changed();
}

QString Gamepad::name() const { return pad_ ? QString::fromUtf8(SDL_GetGamepadName(pad_)) : QString(); }

Glyphs Gamepad::family() const {
    if (!pad_) return Glyphs::Xbox;
    if (SDL_GetGamepadVendor(pad_) == 0x28de && SDL_GetGamepadProduct(pad_) == 0x1205) return Glyphs::Deck;
    switch (SDL_GetGamepadType(pad_)) {
    case SDL_GAMEPAD_TYPE_PS3: case SDL_GAMEPAD_TYPE_PS4: case SDL_GAMEPAD_TYPE_PS5: return Glyphs::PlayStation;
    default: return Glyphs::Xbox;
    }
}

void Gamepad::open_first() {
    int count = 0;
    if (auto* ids = SDL_GetGamepads(&count)) {
        for (int i = 0; i < count && !pad_; ++i) pad_ = SDL_OpenGamepad(ids[i]);
        SDL_free(ids);
    }
    if (!pad_) return;
    held_.fill(true); // a button that is down while the controller is opened does nothing
    emit connection_changed();
}

bool Gamepad::rumble(int percent) {
    const auto strength = Uint16(std::clamp(percent, 0, 100) * 65535 / 100);
    return pad_ && SDL_RumbleGamepad(pad_, strength, strength, 500);
}

std::array<bool, 64> Gamepad::pressed_controls() const {
    std::array<bool, 64> out{};
    for (size_t i = 0; i < SDL_GAMEPAD_BUTTON_COUNT; ++i) out[i] = SDL_GetGamepadButton(pad_, SDL_GamepadButton(i));
    for (size_t i = 0; i < SDL_GAMEPAD_AXIS_COUNT; ++i) {
        const double v = axis(pad_, SDL_GamepadAxis(i));
        out[SDL_GAMEPAD_BUTTON_COUNT + 2 * i] = v > 0.6;
        out[SDL_GAMEPAD_BUTTON_COUNT + 2 * i + 1] = v < -0.6;
    }
    return out;
}
void Gamepad::capture(QObject* owner, std::function<void(const QString&)> caught) {
    capture_owner_ = owner;
    caught_ = std::move(caught);
    capture_before_.fill(true); // what is down now has to be released first
}
void Gamepad::look_for_capture() {
    const auto now = pressed_controls();
    for (size_t i = 0; i < now.size(); ++i) {
        if (now[i] && !capture_before_[i]) {
            const auto caught = std::exchange(caught_, {});
            capture_owner_ = nullptr;
            held_.fill(true);
            return caught(control_name(i));
        }
    }
    capture_before_ = now;
}

void Gamepad::poll() {
    SDL_UpdateGamepads();
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    if (pad_ && !SDL_GamepadConnected(pad_)) {
        SDL_CloseGamepad(pad_);
        pad_ = nullptr;
            timer_.setInterval(kSearch);
        emit connection_changed();
    }
    if (!pad_) {
        open_first();
        if (!pad_) return;
        timer_.setInterval(kStep);
    }
    const double x = axis(pad_, SDL_GAMEPAD_AXIS_LEFTX), y = axis(pad_, SDL_GAMEPAD_AXIS_LEFTY);
    if (caught_ && capture_owner_) return look_for_capture();
    if (!FocusMover::scope()) { held_.fill(true); return; } // another program is in front

    const auto down = [&](SDL_GamepadButton b) { return SDL_GetGamepadButton(pad_, b); };
    std::array<bool, CommandCount> now{};
    now[Up] = down(SDL_GAMEPAD_BUTTON_DPAD_UP);
    now[Down] = down(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    now[Left] = down(SDL_GAMEPAD_BUTTON_DPAD_LEFT);
    now[Right] = down(SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
    const double limit = held_[Up] || held_[Down] || held_[Left] || held_[Right] ? 0.4 : 0.55;
    if (std::abs(y) >= std::abs(x)) { now[Up] |= y < -limit; now[Down] |= y > limit; }
    else { now[Left] |= x < -limit; now[Right] |= x > limit; }
    now[Accept] = down(SDL_GAMEPAD_BUTTON_SOUTH);
    now[Back] = down(SDL_GAMEPAD_BUTTON_EAST);
    now[PreviousPage] = down(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
    now[NextPage] = down(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
    now[Menu] = down(SDL_GAMEPAD_BUTTON_START);

    const auto before = std::exchange(held_, now);
    int direction = -1;
    for (int c = 0; c < CommandCount; ++c) {
        if (now[size_t(c)] && !before[size_t(c)]) {
            if (c <= Right) { repeating_ = c; repeat_in_ = kFirstRepeat; }
            emit command(c);
        } else if (c <= Right && now[size_t(c)] && c == repeating_) direction = c;
    }
    if (direction >= 0) {
        if ((repeat_in_ -= kStep) <= 0) { repeat_in_ = kNextRepeat; emit command(direction); }
    } else if (repeating_ >= 0 && !now[size_t(repeating_)]) repeating_ = -1;
    if (const double amount = axis(pad_, SDL_GAMEPAD_AXIS_RIGHTY); std::abs(amount) > 0.2) emit scroll(amount);
}

// ---- focus ----
namespace {
void send_key(QWidget* target, int key) {
    QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier);
    const QPointer<QWidget> alive(target);
    QApplication::sendEvent(target, &press);
    if (!alive) return;
    QKeyEvent release(QEvent::KeyRelease, key, Qt::NoModifier);
    QApplication::sendEvent(target, &release);
}
QWidget* popup_target() {
    auto* popup = QApplication::activePopupWidget();
    if (!popup) return nullptr;
    return popup->focusWidget() ? popup->focusWidget() : popup;
}
QRect rect_in(QWidget* w, QWidget* scope) { return {w->mapTo(scope, QPoint(0, 0)), w->size()}; }
// The sidebar and the page are regions of their own: moving up and down stays inside.
QWidget* region_of(QWidget* w) {
    while (w && !w->property("region").isValid()) w = w->parentWidget();
    return w;
}
std::vector<QWidget*> focusable(QWidget* scope) {
    std::vector<QWidget*> out;
    for (auto* w : scope->findChildren<QWidget*>())
        if (w->isVisible() && w->isEnabled() && (w->focusPolicy() & Qt::TabFocus) && w->window() == scope->window() && !w->focusProxy()) out.push_back(w);
    return out;
}
void focus(QWidget* w, bool first_row = false) {
    w->setFocus(Qt::TabFocusReason);
    if (auto* view = qobject_cast<QAbstractItemView*>(w); view && view->model() && !view->currentIndex().isValid() && view->model()->rowCount() > 0)
        view->setCurrentIndex(view->model()->index(0, 0));
    for (auto* p = w->parentWidget(); p; p = p->parentWidget())
        if (auto* area = qobject_cast<QScrollArea*>(p)) {
            if (first_row) area->verticalScrollBar()->setValue(0); // titles above it come into view
            else area->ensureWidgetVisible(w, 0, 70);
        }
}
int gap(int a1, int a2, int b1, int b2) { return std::max({0, b1 - a2, a1 - b2}); }
} // namespace

QWidget* FocusMover::scope() {
    if (auto* popup = QApplication::activePopupWidget()) return popup;
    if (auto* modal = QApplication::activeModalWidget()) return modal;
    return QApplication::activeWindow();
}

void FocusMover::move(Gamepad::Command direction) {
    static constexpr int kKeys[] = {Qt::Key_Up, Qt::Key_Down, Qt::Key_Left, Qt::Key_Right};
    const int key = kKeys[direction];
    const bool vertical = direction <= Gamepad::Down, forward = direction == Gamepad::Down || direction == Gamepad::Right;
    if (auto* popup = popup_target()) return send_key(popup, key);
    auto* top = scope();
    if (!top) return;
    auto* from = QApplication::focusWidget();
    const auto all = focusable(top);
    if (!from || !top->isAncestorOf(from) || !from->isVisible()) {
        if (!all.empty()) focus(all.front());
        return;
    }
    if (!vertical && qobject_cast<QSlider*>(from)) return send_key(from, key);
    if (auto* view = qobject_cast<QAbstractItemView*>(from); view && vertical && view->model()) {
        const int row = view->currentIndex().row(), next = row + (forward ? 1 : -1);
        if (row < 0 || (next >= 0 && next < view->model()->rowCount())) return send_key(from, key);
    }

    const QRect here = rect_in(from, top);
    auto* region = region_of(from);
    QWidget* best = nullptr;
    int best_far = 0, best_side = 0;
    int first_top = INT_MAX;
    for (auto* w : all) {
        if (region_of(w) != region) continue;
        const QRect r = rect_in(w, top);
        first_top = std::min(first_top, r.top());
        if (w == from) continue;
        const int far = !vertical ? (forward ? r.left() - here.center().x() : here.center().x() - r.right())
                                  : forward ? r.center().y() - here.bottom() : here.top() - r.center().y();
        if (far <= 0) continue;
        const int side = vertical ? gap(here.left(), here.right(), r.left(), r.right()) : gap(here.top(), here.bottom(), r.top(), r.bottom());
        if (!vertical && side > 0) continue; // only what is in the same line
        // Things in one line count as equally far; the one with the smaller sideways distance wins.
        const bool same_line = best && std::abs(far - best_far) < 24;
        if (!best || (same_line ? side < best_side : far < best_far)) { best = w; best_far = far; best_side = side; }
    }
    if (best) return focus(best, vertical && !forward && rect_in(best, top).top() <= first_top + 8);
    if (vertical) return scroll(forward ? 3 : -3);
    if (!region) return;
    // Sideways into the other region: to the open page's button, or to the first control that can be seen.
    QWidget* entry = nullptr;
    for (auto* w : all) {
        if (region_of(w) == region || (rect_in(w, top).center().x() > here.center().x()) != forward) continue;
        const auto* b = qobject_cast<QAbstractButton*>(w);
        if (region_of(w)->property("region").toString() == "menu" ? b && b->isCheckable() && b->isChecked() : !w->visibleRegion().isEmpty()) { entry = w; break; }
    }
    if (entry) focus(entry);
}

void FocusMover::accept() {
    if (auto* popup = popup_target()) return send_key(popup, Qt::Key_Return);
    auto* top = scope();
    auto* w = QApplication::focusWidget();
    if (!top || !w || !top->isAncestorOf(w)) return;
    if (auto* box = qobject_cast<QComboBox*>(w)) return box->showPopup();
    if (auto* tool = qobject_cast<QToolButton*>(w); tool && tool->menu()) return tool->showMenu();
    if (auto* b = qobject_cast<QAbstractButton*>(w)) return b->click();
    if (qobject_cast<QAbstractItemView*>(w)) send_key(w, Qt::Key_Return);
}

void FocusMover::back() {
    if (auto* popup = popup_target()) return send_key(popup, Qt::Key_Escape);
    if (auto* modal = QApplication::activeModalWidget()) send_key(modal, Qt::Key_Escape);
}

void FocusMover::scroll(double amount) {
    auto* top = scope();
    if (!top) return;
    QAbstractScrollArea* area = nullptr;
    for (auto* w = QApplication::focusWidget(); w && !area; w = w->parentWidget())
        if (auto* a = qobject_cast<QAbstractScrollArea*>(w); a && a->verticalScrollBar()->maximum() > 0) area = a;
    if (!area) // the focus is in the menu: scroll the page
        for (auto* a : top->findChildren<QScrollArea*>())
            if (a->isVisible() && a->verticalScrollBar()->maximum() > 0) { area = a; break; }
    if (area) area->verticalScrollBar()->setValue(area->verticalScrollBar()->value() + int(std::lround(amount * 24)));
}
} // namespace xmn::launcher
