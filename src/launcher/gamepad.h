#pragma once
// Controllers in the launcher: moving through the pages, trying the motors, and catching new button assignments.
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <array>
#include <functional>
#include <optional>
#include "launcher/keys.h"

struct SDL_Gamepad;

namespace xmn::launcher {
class Gamepad : public QObject {
    Q_OBJECT
public:
    explicit Gamepad(QObject* parent = nullptr);
    ~Gamepad() override;

    void set_active(bool); // off while the game runs: no device is open and no timer runs
    bool connected() const { return pad_ != nullptr; }
    QString name() const;
    Glyphs family() const;                    // decides the names of its buttons; never Auto
    bool rumble(int percent); // half a second; false when the controller has no motors
    // The next button, trigger or stick direction goes to `caught` by the name the settings use, for example "a",
    // "leftx-" or "righttrigger", and does not move the focus. The owner's end cancels this.
    void capture(QObject* owner, std::function<void(const QString&)> caught);

    enum Command { Up, Down, Left, Right, Accept, Back, PreviousPage, NextPage, Menu, CommandCount };

signals:
    void command(int);           // also repeated while a direction is held
    void scroll(double);         // right stick, -1 to 1, for every step of the timer
    void connection_changed();

private:
    void poll();
    void open_first();
    void look_for_capture();
    std::array<bool, 64> pressed_controls() const;

    QTimer timer_;
    SDL_Gamepad* pad_ = nullptr;
    bool active_ = false;
    std::array<bool, CommandCount> held_{};
    int repeat_in_ = 0;                  // milliseconds until a held direction counts again
    int repeating_ = -1;
    QPointer<QObject> capture_owner_;
    std::function<void(const QString&)> caught_;
    std::array<bool, 64> capture_before_{};
};

// Moves the keyboard focus in the direction of the stick and presses what has it. Works in windows, lists, menus and dialogs.
class FocusMover {
public:
    static void move(Gamepad::Command direction); // Up to Right
    static void accept();
    static void back();
    static void scroll(double amount);
    static QWidget* scope(); // open popup, dialog or window that gets the commands
};
} // namespace xmn::launcher
