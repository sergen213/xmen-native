#include "launcher/import_wizard.h"
#include <QCoreApplication>
#include <QDragEnterEvent>
#include <QFileInfo>
#include <QLineEdit>
#include <QMimeData>
#include <QProgressBar>
#include <algorithm>
#include "launcher/media_picker.h"
#include "launcher/pages.h"
#include "launcher/texts.h"
#include "launcher/theme.h"

namespace fs = std::filesystem;
namespace xmn::launcher {
namespace {
// The nearest existing parent decides which disk receives the files.
std::optional<uint64_t> free_space(fs::path dir) {
    std::error_code ec;
    while (!dir.empty() && !fs::exists(dir, ec) && dir != dir.parent_path()) dir = dir.parent_path();
    const auto info = fs::space(dir, ec);
    return ec ? std::nullopt : std::optional<uint64_t>(info.available);
}
QStringList dropped_paths(const QMimeData* mime) {
    QStringList out;
    for (const auto& url : mime->urls()) if (url.isLocalFile()) out << url.toLocalFile();
    return out;
}
QString file_name(const fs::path& p) { return qs(p.filename().empty() ? p : p.filename()); }
} // namespace

ImportWizard::ImportWizard(Context& context, QWidget* parent) : QWidget(parent), context_(context), pages_(new QStackedWidget) {
    setObjectName("wizard");
    setAttribute(Qt::WA_StyledBackground);
    setAcceptDrops(true);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 8, 0, 0);
    layout->setSpacing(0);
    auto* strip = new QHBoxLayout;
    strip->setContentsMargins(8, 0, 8, 0);
    strip->setSpacing(8);
    strip->addStretch(1);
    const QStringList names{tr("Choose"), tr("Check"), tr("Import"), tr("Play")};
    for (int i = 0; i < names.size(); ++i) {
        if (i) { auto* dash = new QFrame; dash->setObjectName("line"); dash->setFixedWidth(16); strip->addWidget(dash); }
        auto* label = new QLabel(QString("%1  %2").arg(i + 1).arg(names[i]));
        label->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Preferred);
        steps_.push_back(label);
        strip->addWidget(label);
    }
    strip->addStretch(1);
    layout->addLayout(strip);
    layout->addWidget(pages_, 1);
    pages_->addWidget(build_source());
    pages_->addWidget(build_check());
    pages_->addWidget(build_working());
    pages_->addWidget(build_finished());
    poll_.setInterval(60);
    connect(&poll_, &QTimer::timeout, this, &ImportWizard::poll_progress);
    go(Source);
}
ImportWizard::~ImportWizard() { if (progress_) progress_->cancel = true; }

void ImportWizard::go(Step step) {
    pages_->setCurrentIndex(step);
    mark_step(step);
    emit step_changed(step);
}

void ImportWizard::mark_step(int step) {
    for (int i = 0; i < int(steps_.size()); ++i) {
        const auto& t = theme();
        steps_[size_t(i)]->setStyleSheet(QString("padding: 5px 12px; border-radius: 13px; font-weight: %1; color: %2; background: %3;")
            .arg(i == step ? 700 : 500).arg((i == step ? t.on_accent : i < step ? t.good : t.muted).name(), i == step ? t.accent.name() : "transparent"));
    }
}

// ---- Choose ----
QWidget* ImportWizard::build_source() {
    const bool returning = context_.state.installation.has_value();
    auto* page = new Page(returning ? tr("Import the game") : tr("Welcome! Let's bring in your game."),
                          tr("You need your own copy of X-Men: The Official Game. The files are copied once and stay on this computer; your original is only read."));
    source_banner_ = new Banner;
    page->body->addWidget(source_banner_);
    if (!context_.state.missing.empty())
        source_banner_->show_message(Tone::Warn, tr("The game folder is no longer there"), tr("%1\nConnect the drive it is on and start again, or import the game below.").arg(qs(context_.state.missing)));

    drop_zone_ = new QFrame;
    drop_zone_->setObjectName("drop");
    auto* drop = new QHBoxLayout(drop_zone_);
    drop->setContentsMargins(20, 14, 20, 14);
    drop->setSpacing(18);
    auto* picture = new QLabel;
    picture->setPixmap(svg_pixmap(":/icon/xmen-native.svg", {64, 64}, devicePixelRatioF()));
    drop->addWidget(picture);
    auto* words = new QVBoxLayout;
    words->setSpacing(2);
    words->addWidget(text_label(tr("Drop your disc image, archive or folder here"), "section"));
    words->addWidget(text_label(tr("Or choose below what you have. The launcher finds out by itself what is inside."), "muted"));
    drop->addLayout(words, 1);
    page->body->addWidget(drop_zone_);
    dragLeaveEvent(nullptr);

    const auto tile = [&](const char* name, const char* icon_name, const QString& title, const QString& text, auto run) {
        auto* t = new Tile(icon_name, title, text);
        t->setObjectName(name);
        connect(t, &QAbstractButton::clicked, this, run);
        source_buttons_.push_back(t);
        return t;
    };
    const auto media = [this](const fs::path& p) { open_media(p); };
    page->body->addWidget(new TileGrid({
        tile("choose_iso", "disc", tr("Disc image: ISO"), tr("One .iso file for each disc. Discs that are named alike are found together."), [this, media] { choose_image(this, media); }),
        tile("choose_cue", "disc", tr("Disc image: BIN/CUE"), tr("Choose the .cue file; its .bin file must lie beside it."), [this, media] { choose_image(this, media); }),
        tile("choose_disc", "disc", tr("Original discs"), tr("Four CDs or one DVD. Start with the first disc; the launcher asks for the others."), [this, media] { choose_disc(context_, this, media); }),
        tile("choose_archive", "archive", tr("Archive"), tr("A ZIP, 7z, RAR or CAB file with the game, its setup or disc images."), [this, media] { choose_archive(this, media); }),
        tile("choose_installer", "setup", tr("Installer"), tr("setup.exe of a disc or of GOG. It is read, not run."), [this, media] { choose_installer(this, media); }),
        tile("choose_installed", "installation", tr("Installed game"), tr("A folder in which the game was installed earlier."), [this, media] { choose_folder(this, tr("Choose the folder that contains Xmen.exe"), media); }),
        tile("choose_folder", "folder", tr("Extracted files"), tr("A folder with the contents of the disc or of an archive."), [this, media] { choose_folder(this, tr("Choose the folder with the extracted files"), media); }),
        tile("search", "search", tr("Search this computer"), tr("Earlier imports, and copies in Steam, Wine, Lutris, Bottles and Heroic."), [this] { search_computer(); }),
        tile("verify_folder", "check", tr("Verify an installation"), tr("Checks every file of a game folder and changes nothing."), [this] { choose_folder(this, tr("Choose the game folder to verify"), [this](const fs::path& p) { verify(p); }); }),
    }));
    auto* results = new QWidget;
    found_ = new QVBoxLayout(results);
    found_->setContentsMargins(0, 0, 0, 0);
    page->body->addWidget(results);

    auto* later = button(returning ? tr("Back to the launcher") : tr("Open the launcher without the game"));
    later->setObjectName("skip");
    auto* leave = button(tr("Exit"));
    leave->setObjectName("exit");
    page->body->addLayout(button_row({later, leave}));
    connect(later, &QPushButton::clicked, this, &ImportWizard::closed);
    connect(leave, &QPushButton::clicked, this, &ImportWizard::quit);
    return page;
}

void ImportWizard::check_source(const QString& text, const fs::path& path) {
    source_banner_->show_message(Tone::Info, text, qs(path));
    for (auto* w : source_buttons_) w->setEnabled(false);
}

void ImportWizard::open_media(const fs::path& path) {
    if (context_.busy()) return;
    check_source(tr("Looking at the original…"), path);
    run_async(context_, this, [inspect = context_.services.installer.inspect, path] { return inspect(path); }, [this](const installer::MediaInfo& info) {
        for (auto* w : source_buttons_) w->setEnabled(true);
        show_info(info);
    });
}

void ImportWizard::use_in_place(const fs::path& dir) {
    if (context_.busy()) return;
    check_source(tr("Checking the folder…"), dir);
    from_media_ = false;
    run_async(context_, this, [services = context_.services, dir] { return services.installer.register_directory(services.paths, dir); }, [this](const installer::Result& result) {
        for (auto* w : source_buttons_) w->setEnabled(true);
        if (result && result.installation) { source_banner_->clear(); return show_installation(*result.installation); }
        source_banner_->show_message(Tone::Bad, error_headline(result.error), QString::fromStdString(result.message));
        go(Source);
    });
}

void ImportWizard::verify(const fs::path& dir) {
    if (context_.busy()) return;
    check_source(tr("Reading every file…"), dir);
    run_async(context_, this, [validate = context_.services.installer.validate, dir] { return validate(dir, true, {}, nullptr); }, [this, dir](const installer::Validation& v) {
        for (auto* w : source_buttons_) w->setEnabled(true);
        if (v.version.exe_sha256.empty()) return source_banner_->show_message(Tone::Bad, tr("There is no installation in this folder"), qs(dir));
        QStringList lines{edition_label(v.version), qs(dir)};
        if (!v.version.supported) lines << program_text(v.version.program);
        for (const auto& m : v.missing) lines << resource_name(m.resource) + ": " + missing_text(m);
        const bool good = v.ok && v.complete && v.version.supported;
        if (!v.ok) lines << tr("%n files have a problem", nullptr, int(v.issues.size()));
        source_banner_->show_message(good ? Tone::Good : v.ok && v.version.supported ? Tone::Warn : Tone::Bad, good ? tr("All files are in order") : v.ok ? tr("The files are intact, but this installation has limits") : tr("The game files are incomplete or damaged"), lines.join('\n'));
    });
}

void ImportWizard::open_paths(const QStringList& paths) {
    // A CUE sheet names its BIN files, so it wins over them.
    static const QStringList kOrder{"cue", "iso", "zip", "7z", "rar", "exe", "cab", "bin"};
    const auto rank = [](const QString& path) {
        const auto i = kOrder.indexOf(QFileInfo(path).suffix().toLower());
        return i < 0 ? kOrder.size() : i;
    };
    const auto best = std::ranges::min_element(paths, {}, rank);
    if (best != paths.end()) open_media(fp(*best));
}

void ImportWizard::search_computer() {
    if (context_.busy()) return;
    while (auto* item = found_->takeAt(0)) { delete item->widget(); delete item; }
    found_->addWidget(text_label(tr("Searching…"), "muted"));
    for (auto* w : source_buttons_) w->setEnabled(false);
    run_async(context_, this, [services = context_.services] {
        auto all = services.installer.list_installations(services.paths);
        for (auto& e : services.installer.detect_external())
            if (!std::ranges::contains(all, e.game_dir, &installer::Installation::game_dir)) all.push_back(std::move(e));
        return all;
    }, [this](const std::vector<installer::Installation>& all) {
        for (auto* w : source_buttons_) w->setEnabled(true);
        while (auto* item = found_->takeAt(0)) { delete item->widget(); delete item; }
        if (all.empty()) return source_banner_->show_message(Tone::Info, tr("No copy of the game was found."));
        for (const auto& i : all) {
            auto* use = button(tr("Use"));
            use->setObjectName("found");
            auto* card = new Card;
            card->add_row(edition_label(i.version), qs(i.game_dir), use);
            found_->addWidget(card);
            connect(use, &QPushButton::clicked, this, [this, dir = i.game_dir] { use_in_place(dir); });
        }
    });
}

// ---- Check ----
QWidget* ImportWizard::build_check() {
    auto* page = new Page(tr("What was found"));
    check_banner_ = new Banner;
    page->body->addWidget(check_banner_);
    auto* facts = new Card(tr("Your original"));
    check_facts_ = text_label({}, "facts");
    check_facts_->setObjectName("media_facts");
    check_facts_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    facts->body->addWidget(check_facts_);
    check_resources_ = new ResourceList;
    check_resources_->setObjectName("media_resources");
    facts->body->addWidget(check_resources_);
    disc_text_ = text_label({}, "facts");
    disc_text_->setObjectName("discs");
    facts->body->addWidget(disc_text_);
    add_disc_ = button(tr("Add another disc…"), "disc");
    add_disc_->setObjectName("add_disc");
    add_disc_->setToolTip(tr("For sets of several discs. Without it the launcher asks when it needs one."));
    facts->body->addLayout(button_row({add_disc_}));
    page->body->addWidget(facts);

    auto* target = new Card(tr("Where to put the game"));
    auto* row = new QHBoxLayout;
    destination_ = new QLineEdit(qs(context_.services.paths.installs()));
    destination_->setObjectName("destination");
    destination_->setAccessibleName(tr("Destination folder"));
    auto* browse = button(tr("Change…"), "folder");
    row->addWidget(destination_, 1);
    row->addWidget(browse);
    target->body->addLayout(row);
    space_ = text_label({}, "status");
    space_->setObjectName("space");
    target->body->addWidget(space_);
    page->body->addWidget(target);

    import_ = button(tr("Import game"), nullptr, true);
    import_->setObjectName("import");
    in_place_ = button(tr("Use it where it is"));
    in_place_->setObjectName("in_place");
    in_place_->setToolTip(tr("Nothing is copied. The folder must stay there, and it cannot be repaired from here."));
    auto* back = button(tr("Choose something else"));
    back->setObjectName("back");
    page->body->addLayout(button_row({import_, in_place_, back}));
    connect(destination_, &QLineEdit::textChanged, this, &ImportWizard::refresh_space);
    connect(browse, &QPushButton::clicked, this, [this] { choose_folder(this, tr("Destination folder"), [this](const fs::path& p) { destination_->setText(qs(p)); }); });
    connect(add_disc_, &QPushButton::clicked, this, [this] { show_media_menu(context_, add_disc_, {}, [this](const fs::path& p) { add_disc(p); }); });
    connect(import_, &QPushButton::clicked, this, [this] { start_import(false); });
    connect(in_place_, &QPushButton::clicked, this, [this] { use_in_place(info_.path); });
    connect(back, &QPushButton::clicked, this, [this] { source_banner_->clear(); go(Source); });
    return page;
}

void ImportWizard::show_info(const installer::MediaInfo& info) {
    if (info.code != installer::Error::None) {
        source_banner_->show_message(Tone::Bad, error_headline(info.code), QString::fromStdString(info.error));
        return go(Source);
    }
    source_banner_->clear();
    info_ = info;
    discs_.clear();
    // Of disc images in an archive nothing is known before they are unpacked; claiming that everything is there would be a guess.
    const bool seen = !info.languages.empty() || !info.missing.empty();
    QStringList facts, languages, notes;
    facts << (info.label.empty() ? QString("X-Men: The Official Game") : QString::fromStdString(info.label));
    facts << tr("Kind: %1").arg(media_name(info));
    facts << (info.media_bytes ? tr("File: %1 (%2)").arg(file_name(info.path), human_size(info.media_bytes)) : tr("Place: %1").arg(qs(info.path)));
    for (const auto& l : info.languages) languages << QString::fromStdString(l);
    if (!languages.isEmpty()) facts << tr("Languages of the texts: %1").arg(languages.join(", "));
    if (!seen) facts << tr("What is inside is known after unpacking.");
    check_facts_->setText(facts.join('\n'));
    check_resources_->show_resources(info.missing, info.program, !seen);

    using enum installer::Program;
    if (info.program != Unknown) notes << program_text(info.program);
    if (info.program == Foreign) check_banner_->show_message(Tone::Warn, tr("This original can be imported, but not started"), notes.join('\n'));
    else if (std::ranges::any_of(info.missing, &installer::MissingResource::required)) check_banner_->show_message(Tone::Warn, tr("This original can be imported, but files the game needs are missing"), notes.join('\n'));
    else if (!info.missing.empty()) check_banner_->show_message(Tone::Warn, tr("This original can be imported, but parts are missing"), notes.join('\n'));
    else check_banner_->show_message(Tone::Good, tr("This original can be imported"), notes.join('\n'));
    in_place_->setVisible(info.kind == installer::MediaKind::GameFolder);
    refresh_discs();
    refresh_space();
    go(Check);
    import_->setFocus();
}

void ImportWizard::add_disc(const fs::path& path) {
    if (step() != Check || std::ranges::contains(info_.discs, path) || std::ranges::contains(discs_, path)) return;
    discs_.push_back(path);
    refresh_discs();
}

void ImportWizard::refresh_discs() {
    QStringList lines;
    if (info_.discs.size() + discs_.size() > 1)
        for (const auto* list : {&info_.discs, &discs_})
            for (const auto& d : *list) lines << tr("Disc %1: %2").arg(lines.size() + 1).arg(file_name(d));
    disc_text_->setText(lines.join('\n'));
    disc_text_->setVisible(!lines.isEmpty());
    using enum installer::MediaKind;
    add_disc_->setVisible(info_.kind == OpticalDrive || info_.kind == DiscImage || info_.kind == CueSheet || info_.kind == DiscFolder || info_.kind == Setup);
}

fs::path ImportWizard::destination() const { return fp(destination_->text().trimmed()); }

void ImportWizard::refresh_space() {
    const auto available = free_space(destination());
    const bool absolute = destination().is_absolute(), enough = available && *available >= info_.required_bytes;
    if (!absolute) space_->setText(tr("Enter a full path that starts with /."));
    else if (!available) space_->setText(tr("The free space of this folder cannot be read."));
    else space_->setText(tr("Needed: %1. Free: %2.").arg(human_size(info_.required_bytes), human_size(*available)) + (enough ? QString() : " " + tr("Choose a folder on a drive with more space.")));
    space_->setStyleSheet(absolute && enough ? QString() : QString("color: %1; font-weight: 600;").arg(theme().bad.name()));
    import_->setEnabled(absolute && enough);
}

// ---- Import ----
QWidget* ImportWizard::build_working() {
    auto* page = new Page({});
    auto* card = new Card;
    card->body->setSpacing(14);
    work_title_ = text_label({}, "big");
    bar_ = new QProgressBar;
    bar_->setRange(0, 1000);
    bar_->setTextVisible(false);
    bar_->setAccessibleName(tr("Import progress"));
    auto* row = new QHBoxLayout;
    work_file_ = new QLabel;
    work_file_->setObjectName("status");
    work_file_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    work_percent_ = new QLabel;
    row->addWidget(work_file_, 1);
    row->addWidget(work_percent_);
    card->body->addWidget(work_title_);
    card->body->addWidget(bar_);
    card->body->addLayout(row);
    cancel_ = button(tr("Cancel"));
    cancel_->setObjectName("cancel");
    card->body->addLayout(button_row({cancel_}));
    page->body->addWidget(card);
    disc_prompt_ = new DiscPrompt(context_);
    page->body->addWidget(disc_prompt_);
    connect(cancel_, &QPushButton::clicked, this, &ImportWizard::cancel);
    return page;
}

template <class Work, class Cancelled> void ImportWizard::run_job(Work work, Cancelled cancelled) {
    progress_ = std::make_shared<SharedProgress>();
    cancel_->setEnabled(true);
    cancel_->setText(tr("Cancel"));
    poll_progress();
    go(Working);
    cancel_->setFocus();
    poll_.start();
    disc_prompt_->follow_job(progress_, info_.path);
    run_async(context_, this, [work = std::move(work), progress = progress_]() mutable { return work(*progress); }, [this, cancelled](const installer::Result& result) {
        poll_.stop();
        progress_.reset();
        disc_prompt_->follow_job(nullptr, {});
        result.error == installer::Error::Cancelled ? cancelled() : show_result(result);
    });
}

void ImportWizard::start_import(bool replace) {
    if (context_.busy()) return;
    from_media_ = true;
    installer::ImportRequest request{.media = info_.path, .destination_root = destination() == context_.services.paths.installs() ? fs::path() : destination(), .discs = discs_, .next_disc = {}, .replace = replace};
    run_job([services = context_.services, request](SharedProgress& p) mutable {
        request.next_disc = [&p](const installer::DiscRequest& r) { return p.wait_for_disc(r); };
        return services.installer.import_media(services.paths, request, [&p](const installer::Progress& value) { p.set(value); }, p.cancel);
    }, [this] {
        check_banner_->show_message(Tone::Info, error_headline(installer::Error::Cancelled), tr("The game was not installed. Unfinished files were removed."));
        refresh_space();
        go(Check);
    });
}

void ImportWizard::cancel() {
    if (!progress_) return;
    progress_->cancel = true;
    cancel_->setEnabled(false);
    cancel_->setText(tr("Cancelling…"));
}

void ImportWizard::poll_progress() {
    if (!progress_) return;
    disc_prompt_->refresh();
    const auto p = progress_->get();
    work_title_->setText(stage_name(p.stage));
    bar_->setValue(int(p.fraction * 1000));
    work_percent_->setText(tr("%1%", "percent").arg(int(p.fraction * 100)));
    work_file_->setText(work_file_->fontMetrics().elidedText(QString::fromStdString(p.current_file), Qt::ElideMiddle, std::max(60, work_file_->width())));
}

// ---- Play ----
QWidget* ImportWizard::build_finished() {
    auto* page = new Page({});
    auto* card = new Card;
    card->body->setSpacing(12);
    result_icon_ = new QLabel;
    result_title_ = text_label({}, "big");
    result_title_->setObjectName("result_title");
    result_text_ = text_label({}, "muted");
    result_text_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    result_resources_ = new ResourceList;
    play_ = button(tr("Play"), "play", true);
    play_->setObjectName("play");
    open_launcher_ = button(tr("Open launcher"));
    again_ = button(tr("Import again"));
    again_->setObjectName("again");
    again_->setToolTip(tr("Replaces the imported game files. Files you added, saved games and settings stay."));
    retry_ = button(tr("Try again"), nullptr, true);
    retry_->setObjectName("retry");
    other_ = button(tr("Choose something else"));
    logs_ = button(tr("Open log folder"), "folder");
    for (auto* w : std::initializer_list<QWidget*>{result_icon_, result_title_, result_text_, result_resources_}) card->body->addWidget(w);
    card->body->addLayout(button_row({play_, retry_, open_launcher_, again_, other_, logs_}));
    page->body->addWidget(card);
    connect(play_, &QPushButton::clicked, this, &ImportWizard::play);
    connect(open_launcher_, &QPushButton::clicked, this, &ImportWizard::closed);
    connect(again_, &QPushButton::clicked, this, [this] { start_import(true); });
    connect(retry_, &QPushButton::clicked, this, [this] { from_media_ ? open_media(info_.path) : go(Source); });
    connect(other_, &QPushButton::clicked, this, [this] { source_banner_->clear(); go(Source); });
    connect(logs_, &QPushButton::clicked, this, [this] { launcher::open_folder(context_.services.paths.log_file().parent_path()); });
    return page;
}

void ImportWizard::show_result(const installer::Result& result) {
    const bool usable = (result || result.error == installer::Error::AlreadyImported) && result.installation;
    if (usable) {
        show_installation(*result.installation, result ? QString() : error_headline(result.error));
        again_->setVisible(!result && from_media_);
        return;
    }
    result_icon_->setPixmap(icon("warning", tone_color(Tone::Bad)).pixmap(QSize(52, 52), devicePixelRatioF()));
    result_title_->setText(error_headline(result.error));
    result_text_->setText(QString::fromStdString(result.message));
    for (auto* w : std::initializer_list<QWidget*>{play_, open_launcher_, again_, result_resources_}) w->hide();
    for (auto* w : {retry_, other_, logs_}) w->show();
    retry_->setFocus();
    go(Finished);
    mark_step(Working); // the import step is where it stopped
}

void ImportWizard::show_installation(const installer::Installation& installation, const QString& headline) {
    context_.use_installation(installation);
    const auto& v = context_.state.validation;
    const bool ok = context_.ready();
    const bool damaged = context_.state.condition() == Condition::Damaged;
    const Tone tone = damaged ? Tone::Bad : ok && v.missing.empty() ? Tone::Good : Tone::Warn; // an import that cannot be started is no failure
    result_icon_->setPixmap(icon(tone == Tone::Good ? "check" : "warning", tone_color(tone)).pixmap(QSize(52, 52), devicePixelRatioF()));
    QStringList lines{edition_label(v.version), qs(installation.game_dir)};
    if (ok) result_title_->setText(!headline.isEmpty() ? headline : v.missing.empty() ? tr("Your game is ready") : tr("Your game is ready, but parts are missing"));
    else if (damaged) {
        result_title_->setText(error_headline(installer::Error::InvalidData));
        if (installation.managed) lines << tr("Open the launcher and choose Repair to restore the files.");
    } else {
        result_title_->setText(tr("The files are here, but the game cannot be started yet"));
        lines << (context_.state.condition() == Condition::Incomplete ? tr("Files the game needs are missing. Import it again from an original that has them.") : program_text(v.version.program));
    }
    result_text_->setText(lines.join('\n'));
    result_resources_->show_resources(v.missing, v.version.program, true);
    play_->setVisible(ok);
    open_launcher_->show();
    again_->hide();
    retry_->hide();
    other_->setVisible(!ok);
    logs_->setVisible(damaged);
    go(Finished);
    if (damaged) mark_step(Working);
    (ok ? play_ : open_launcher_)->setFocus();
}

void ImportWizard::dragEnterEvent(QDragEnterEvent* e) {
    if (step() > Check || context_.busy() || dropped_paths(e->mimeData()).isEmpty()) return;
    e->acceptProposedAction();
    drop_zone_->setStyleSheet(QString("QFrame#drop { background: %1; border: 3px solid %2; border-radius: 12px; }").arg(theme().raised.name(), theme().accent.name()));
}
void ImportWizard::dragLeaveEvent(QDragLeaveEvent*) {
    drop_zone_->setStyleSheet(QString("QFrame#drop { background: %1; border: 3px dashed %2; border-radius: 12px; }").arg(theme().surface.name(), theme().control.name()));
}
void ImportWizard::dropEvent(QDropEvent* e) {
    dragLeaveEvent(nullptr);
    e->acceptProposedAction();
    open_paths(dropped_paths(e->mimeData()));
}
} // namespace xmn::launcher
