#include <QCoreApplication>
#include <QKeyEvent>
#include "launcher/pages.h"
#include "launcher/texts.h"
#include "launcher/theme.h"

namespace xmn::launcher {
struct Play { Q_DECLARE_TR_FUNCTIONS(PlayPage) };

namespace {
// The picture takes the height the settings below it leave free.
class PlayView : public Page {
public:
    PlayView() : Page({}), hero(new Hero) { hero->setFixedHeight(268); body->addWidget(hero); }
    Hero* hero;
protected:
    void resizeEvent(QResizeEvent* e) override {
        Page::resizeEvent(e);
        const int others = widget()->layout()->heightForWidth(e->size().width()) - hero->height();
        hero->setFixedHeight(std::clamp(e->size().height() - others, std::max(230, hero->minimumSizeHint().height()), 480));
    }
};
} // namespace

QWidget* make_play_page(Context& context) {
    auto* page = new PlayView;
    auto* hero = page->hero;
    auto* inside = new QVBoxLayout(hero);
    inside->setContentsMargins(30, 22, 30, 24);
    inside->setSpacing(8);
    auto* name = new QLabel("X-Men");
    name->setStyleSheet("color: #ffffff; font-size: 44px; font-weight: 900;");
    auto* subtitle = new QLabel("The Official Game");
    subtitle->setStyleSheet("color: #ffd48a; font-size: 20px; font-weight: 700;");
    auto* state = new QLabel;
    state->setObjectName("play_state");
    state->setWordWrap(true);
    state->setTextFormat(Qt::PlainText);
    state->setMaximumWidth(330);
    state->setStyleSheet("color: #dbe6ee; font-size: 15px;");
    auto* play = button({}, "play", true);
    play->setObjectName("play");
    play->setIconSize({24, 24});
    inside->addStretch(1);
    inside->addWidget(name);
    inside->addWidget(subtitle);
    inside->addWidget(state);
    inside->addSpacing(8);
    inside->addWidget(play, 0, Qt::AlignLeft);
    inside->addStretch(1);

    auto* start = new Card;
    std::vector<Option<Preset>> presets;
    for (const auto& p : preset_infos()) presets.push_back({p.name, p.preset});
    auto* preset = bind_choice<Preset>(context, &Settings::preset, presets);
    preset->setObjectName("preset");
    start->add_row(Play::tr("Graphics"), Play::tr("Classic shows the original picture. The other presets improve it step by step."), preset);
    start->add_row(Play::tr("Skip the intro films"), {}, bind_toggle(context, &Settings::skip_intro));
    auto* skip = bind_toggle(context, &Settings::skip_launcher);
    skip->setObjectName("skip_launcher");
    start->add_row(Play::tr("Start the game directly"), Play::tr("Skips this launcher. To see it again, start xmen-launcher with --launcher.").replace("--launcher", QString(u"-\u2060-\u2060launcher") /* no line break inside */), skip);
    page->body->addWidget(start);

    const auto refresh = [&context, state, play] {
        const auto& s = context.state;
        switch (s.route) {
        case Route::Play: {
            play->setText(Play::tr("Play"));
            QStringList lines{edition_label(s.validation.version)}, missing;
            for (const auto& m : s.validation.missing) missing << resource_name(m.resource);
            if (!missing.isEmpty()) lines << Play::tr("Missing: %1. See Installation.").arg(missing.join(", "));
            else if (s.condition() == Condition::Playable) lines << Play::tr("Some extra files have a problem; see Installation.");
            state->setText(lines.join('\n'));
            break;
        }
        case Route::Repair:
            play->setText(s.condition() == Condition::Damaged ? Play::tr("Repair the game") : Play::tr("See what is missing"));
            state->setText(s.condition() == Condition::Damaged ? Play::tr("Some game files are missing or damaged.") : s.condition() == Condition::Incomplete ? Play::tr("Files the game needs are missing.") : Play::tr("This version of the program cannot be started."));
            break;
        case Route::Import:
            play->setText(Play::tr("Import the game"));
            state->setText(Play::tr("No game files yet."));
            break;
        }
        play->setIcon(s.route == Route::Play ? icon("play", theme().on_accent) : QIcon());
    };
    QObject::connect(&context, &Context::installation_changed, play, refresh);
    refresh();
    QObject::connect(play, &QPushButton::clicked, play, [&context] {
        switch (context.state.route) {
        case Route::Play: emit context.play_requested(); break;
        case Route::Repair: emit context.page_requested(InstallationPage); break;
        case Route::Import: emit context.wizard_requested({}); break;
        }
    });
    page->setFocusProxy(play);
    return page;
}
} // namespace xmn::launcher
