#include <QCoreApplication>
#include <QDialog>
#include <QGridLayout>
#include <QKeyEvent>
#include "launcher/keys.h"
#include "launcher/pages.h"
#include "launcher/theme.h"

namespace xmn::launcher {
namespace {
struct P { Q_DECLARE_TR_FUNCTIONS(ControlsPage) };
constexpr int kPatience = 8; // seconds the dialog waits for the controller

struct Slots { std::string Binding::*first, Binding::*second; };
constexpr Slots kKeyboard{&Binding::key, &Binding::key2}, kController{&Binding::pad, &Binding::pad2};
Glyphs glyphs(const Context& c) { return c.settings.get().glyphs == Glyphs::Auto ? c.gamepad.family() : c.settings.get().glyphs; }
QString label_of(const Context& c, const std::string& name, bool pad) { return pad ? button_label(name, glyphs(c)) : key_label(name); }

// Reads a mouse button or the wheel, where a click does not mean "press this button of the dialog".
class MouseField : public QLabel {
public:
    explicit MouseField(std::function<void(const char*)> caught) : QLabel(P::tr("or a mouse button or the wheel here")), caught_(std::move(caught)) {
        setObjectName("mouse_field");
        setAlignment(Qt::AlignCenter);
        setMinimumHeight(64);
        setStyleSheet(QString("QLabel { border: 2px dashed %1; border-radius: 8px; color: %2; }").arg(theme().control.name(), theme().muted.name()));
    }
protected:
    void mousePressEvent(QMouseEvent* e) override {
        switch (e->button()) {
        case Qt::LeftButton: return caught_("Mouse 1");
        case Qt::MiddleButton: return caught_("Mouse 2");
        case Qt::RightButton: return caught_("Mouse 3");
        case Qt::BackButton: return caught_("Mouse 4");
        case Qt::ForwardButton: return caught_("Mouse 5");
        default: break;
        }
    }
    void wheelEvent(QWheelEvent* e) override { if (const int y = e->angleDelta().y()) caught_(y > 0 ? "Wheel Up" : "Wheel Down"); }
private:
    std::function<void(const char*)> caught_;
};

// A button that shows as much of its text as fits.
class KeyField : public QPushButton {
public:
    KeyField() { setAutoDefault(true); setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed); }
    void show_text(const QString& text) { full_ = text; fit(); }
    QSize sizeHint() const override { return {210, QPushButton::sizeHint().height()}; }
    QSize minimumSizeHint() const override { return {96, QPushButton::sizeHint().height()}; }
protected:
    void resizeEvent(QResizeEvent* e) override { QPushButton::resizeEvent(e); fit(); }
private:
    void fit() {
        ensurePolished(); // the font that measures the text comes from the style sheet
        setText(fontMetrics().elidedText(full_, Qt::ElideRight, width() - 36));
        setToolTip(text() != full_ ? full_ : QString());
    }
    QString full_;
};

// Waits for one key or controller button.
class BindDialog : public QDialog {
public:
    BindDialog(QWidget* parent, Context& context, Action action, bool pad) : QDialog(parent), context_(context), action_(action), pad_(pad), slots_(pad ? kController : kKeyboard) {
        setObjectName("bind_dialog");
        setAttribute(Qt::WA_DeleteOnClose);
        setWindowTitle(action_label(action));
        setMinimumWidth(460);
        auto* all = new QVBoxLayout(this);
        all->setContentsMargins(24, 20, 24, 20);
        all->setSpacing(14);
        all->addWidget(text_label(action_label(action), "big"));
        prompt_ = text_label({}, nullptr);
        all->addWidget(prompt_);
        keep_ = new Toggle;
        keep_->setObjectName("keep");
        keep_->setFocusPolicy(Qt::NoFocus); // the space bar must reach the action, not the switch
        keep_->setAccessibleName(P::tr("Keep the present choice as well"));
        auto* row = new QHBoxLayout;
        row->addWidget(keep_);
        row->addWidget(text_label(P::tr("Keep the present choice as well")), 1);
        all->addLayout(row);
        const auto add = [&](const QString& text, const char* name, auto run) {
            auto* b = button(text);
            b->setObjectName(name);
            b->setFocusPolicy(Qt::NoFocus);
            connect(b, &QPushButton::clicked, this, run);
            return b;
        };
        const Binding original = default_bindings()[size_t(action)];
        auto* standard = add(P::tr("Original"), "original", [this, original] { store(original.*slots_.first, original.*slots_.second); });
        auto* none = add(P::tr("Nothing"), "nothing", [this] { store({}, {}); });
        auto* cancel = add(P::tr("Cancel"), "cancel_bind", [this] { reject(); });
        all->addLayout(button_row({standard, none, cancel}));
        if (!pad) {
            all->insertWidget(2, new MouseField([this](const char* name) { take(name); }));
            prompt_->setText(P::tr("Press the new key. To stop, choose Cancel."));
            return;
        }
        if (!context.gamepad.connected()) {
            prompt_->setText(P::tr("Connect a controller to choose a button."));
            keep_->setEnabled(false);
            return;
        }
        context.gamepad.capture(this, [this](const QString& name) { take(name.toStdString()); });
        const auto tick = [this] {
            if (left_-- == 0) return reject(); // the way out for somebody without a keyboard
            prompt_->setText(P::tr("Press the new button or move a stick. Cancels in %1.").arg(left_ + 1));
        };
        connect(&timer_, &QTimer::timeout, this, tick);
        timer_.start(1000);
        tick();
    }

protected:
    void keyPressEvent(QKeyEvent* e) override {
        if (pad_) { if (e->key() == Qt::Key_Escape) reject(); return; }
        if (const QString name = sdl_key_name(*e); !e->isAutoRepeat() && !name.isEmpty()) take(name.toStdString());
    }
    bool focusNextPrevChild(bool) override { return false; } // Tab is a key like any other here

private:
    void take(const std::string& name) {
        const Binding& now = context_.settings.get().bindings[size_t(action_)];
        const std::string kept = now.*slots_.first == name ? now.*slots_.second : now.*slots_.first;
        keep_->isChecked() && !kept.empty() ? store(kept, name) : store(name, {});
    }
    void store(const std::string& first, const std::string& second) {
        context_.settings.change([&](Settings& s) { s.bindings[size_t(action_)].*slots_.first = first; s.bindings[size_t(action_)].*slots_.second = second; });
        accept();
    }
    Context& context_;
    const Action action_;
    const bool pad_;
    const Slots slots_;
    QLabel* prompt_;
    Toggle* keep_;
    QTimer timer_;
    int left_ = kPatience;
};

QWidget* make_binding_table(Context& context) {
    auto* card = new Card(P::tr("Keys and buttons"));
    card->body->addWidget(text_label(P::tr("Choose a field to change it. The place of a key counts; it is named as on a US keyboard."), "muted"));
    auto* table = new QWidget;
    auto* grid = new QGridLayout(table);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(8);
    grid->setColumnStretch(0, 1);
    grid->addWidget(text_label(P::tr("Wolverine"), "muted"), 0, 0);
    grid->addWidget(text_label(P::tr("Keyboard and mouse"), "muted"), 0, 1);
    grid->addWidget(text_label(P::tr("Controller"), "muted"), 0, 2);
    struct Row { QLabel* shared; KeyField *keys, *buttons; };
    std::vector<Row> rows;
    for (size_t i = 0; i < kActionCount; ++i) {
        const auto action = Action(i);
        auto* words = new QVBoxLayout;
        words->setSpacing(0);
        words->addWidget(text_label(action_label(action), "rowtitle"));
        if (const QString note = action_note(action); !note.isEmpty()) words->addWidget(text_label(note, "muted"));
        Row row{text_label({}, "hint"), nullptr, nullptr};
        words->addWidget(row.shared);
        grid->addLayout(words, int(i) + 1, 0);
        const auto field = [&](bool pad) {
            auto* b = new KeyField;
            b->setObjectName((pad ? "button_" : "key_") + QString::fromStdString(std::string(kActions[i].name)));
            grid->addWidget(b, int(i) + 1, pad ? 2 : 1);
            QObject::connect(b, &QPushButton::clicked, b, [&context, b, action, pad] { (new BindDialog(b->window(), context, action, pad))->open(); });
            return b;
        };
        row.keys = field(false);
        row.buttons = field(true);
        rows.push_back(row);
    }
    const auto refresh = [&context, rows] {
        const auto& all = context.settings.get().bindings;
        for (size_t i = 0; i < kActionCount; ++i) {
            QStringList shared;
            for (const bool pad : {false, true}) {
                const Slots s = pad ? kController : kKeyboard;
                QStringList labels;
                for (const auto slot : {s.first, s.second}) {
                    const std::string& name = all[i].*slot;
                    if (name.empty()) continue;
                    labels << label_of(context, name, pad);
                    for (size_t o = 0; o < kActionCount; ++o)
                        if (o != i && (all[o].*s.first == name || all[o].*s.second == name)) shared << P::tr("%1 is also used for: %2").arg(label_of(context, name, pad), action_label(Action(o)));
                }
                auto* field = pad ? rows[i].buttons : rows[i].keys;
                const QString text = labels.isEmpty() ? QString("–") : labels.join(", ");
                field->show_text(text);
                field->setAccessibleName(QString("%1, %2: %3").arg(action_label(Action(i)), pad ? P::tr("Controller") : P::tr("Keyboard and mouse"), text));
            }
            rows[i].shared->setText(shared.join('\n'));
            rows[i].shared->setVisible(!shared.isEmpty());
        }
    };
    follow(context, table, refresh);
    QObject::connect(&context.gamepad, &Gamepad::connection_changed, table, refresh); // other buttons, other names
    card->body->addWidget(table);
    auto* reset = button(P::tr("All as in the original"));
    reset->setObjectName("reset_bindings");
    enable_when(context, reset, [](const Settings& s) { return s.bindings != default_bindings(); });
    QObject::connect(reset, &QPushButton::clicked, reset, [&context] { context.settings.change([](Settings& s) { s.bindings = default_bindings(); }); });
    card->body->addLayout(button_row({reset}));
    return card;
}
} // namespace

QWidget* make_controls_page(Context& context) {
    auto* page = new Page(P::tr("Controls"));
    page->body->addWidget(make_binding_table(context));

    auto* camera = new Card(P::tr("Camera and mouse"));
    camera->add_row(P::tr("Look around with the mouse"), P::tr("Wolverine and Nightcrawler, as in the original."), bind_toggle(context, &Settings::mouse_look));
    auto* mouse = bind_slider(context, percent(&Settings::mouse_sensitivity), 10, 400, 10);
    enable_when(context, mouse, [](const Settings& s) { return s.mouse_look; });
    camera->add_row(P::tr("Mouse speed"), P::tr("On top of the setting in the game."), mouse);
    camera->add_row(P::tr("Swap left and right"), {}, bind_toggle(context, &Settings::invert_x));
    camera->add_row(P::tr("Swap up and down"), {}, bind_toggle(context, &Settings::invert_y));
    page->body->addWidget(camera);

    auto* pad = new Card(P::tr("Controller"));
    auto* status = text_label({}, "muted");
    status->setObjectName("controller_name");
    const auto show_name = [&context, status] { status->setText(context.gamepad.connected() ? P::tr("Connected: %1").arg(context.gamepad.name()) : P::tr("No controller is connected.")); };
    QObject::connect(&context.gamepad, &Gamepad::connection_changed, status, show_name);
    show_name();
    pad->body->addWidget(status);
    pad->add_row(P::tr("Button names"), P::tr("Automatic follows the connected controller."), bind_choice<Glyphs>(context, &Settings::glyphs, {{P::tr("Automatic"), Glyphs::Auto}, {"Xbox", Glyphs::Xbox}, {"PlayStation", Glyphs::PlayStation}, {"Steam Deck", Glyphs::Deck}}));
    pad->add_row(P::tr("Camera speed"), {}, bind_slider(context, percent(&Settings::stick_sensitivity), 10, 400, 10));
    pad->add_row(P::tr("Dead zone of the left stick"), P::tr("How far a stick moves before it counts. Raise it if the hero walks by himself."), bind_slider(context, &Settings::left_dead_zone, 0, 90, 5));
    pad->add_row(P::tr("Dead zone of the right stick"), {}, bind_slider(context, &Settings::right_dead_zone, 0, 90, 5));
    pad->add_row(P::tr("Dead zone of the triggers"), {}, bind_slider(context, &Settings::trigger_dead_zone, 0, 90, 5));
    pad->add_row(P::tr("Vibration"), P::tr("0% switches it off."), bind_slider(context, &Settings::vibration, 0, 100, 10));
    auto* test = button(P::tr("Test vibration"));
    test->setObjectName("test_rumble");
    const auto can_test = [&context, test] { test->setEnabled(context.gamepad.connected() && context.settings.get().vibration > 0); };
    follow(context, test, can_test);
    QObject::connect(&context.gamepad, &Gamepad::connection_changed, test, can_test);
    auto* answer = text_label(P::tr("This controller cannot vibrate."), "muted");
    answer->hide();
    QObject::connect(test, &QPushButton::clicked, test, [&context, answer] { answer->setVisible(!context.gamepad.rumble(context.settings.get().vibration)); });
    pad->body->addLayout(button_row({test}));
    pad->body->addWidget(answer);
    page->body->addWidget(pad);

    auto* keys = new Card(P::tr("Keys of this program"));
    const auto key = [&](const char* name, const QString& what) { auto* label = new QLabel(name); label->setObjectName("rowtitle"); keys->add_row(what, {}, label); };
    key("F10", P::tr("Performance display on or off"));
    key("F11", P::tr("Full screen or window"));
    key("F12 / Print", P::tr("Save a screenshot"));
    page->body->addWidget(keys);
    return page;
}
} // namespace xmn::launcher
