#include "launcher/media_picker.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QMenu>
#include <QStandardPaths>
#include <QTimer>

namespace xmn::launcher {
namespace {
struct T { Q_DECLARE_TR_FUNCTIONS(MediaPicker) };

void choose_file(QWidget* parent, const QString& title, const QString& filter, const MediaChosen& chosen) {
    const QString file = QFileDialog::getOpenFileName(parent, title, QStandardPaths::writableLocation(QStandardPaths::DownloadLocation), filter + ";;" + T::tr("All files (*)"));
    if (!file.isEmpty()) chosen(fp(file));
}
} // namespace

DiscPrompt::DiscPrompt(Context& context, QWidget* parent) : QFrame(parent) {
    setObjectName("card");
    auto* all = new QVBoxLayout(this);
    all->setContentsMargins(18, 14, 18, 14);
    all->setSpacing(10);
    title_ = text_label({}, "section");
    detail_ = text_label({}, "muted");
    same_ = button(T::tr("The disc is in"), "disc", true);
    same_->setObjectName("disc_ready");
    choose_ = button(T::tr("Choose where it is…"));
    choose_->setObjectName("disc_choose");
    all->addWidget(title_);
    all->addWidget(detail_);
    all->addLayout(button_row({same_, choose_}));
    connect(same_, &QPushButton::clicked, this, [this] { answer(first_); });
    connect(choose_, &QPushButton::clicked, this, [this, &context] { show_media_menu(context, choose_, {}, [this](const std::filesystem::path& p) { answer(p); }); });
    hide();
}
void DiscPrompt::follow_job(const std::shared_ptr<SharedProgress>& job, const std::filesystem::path& first_disc) {
    job_ = job;
    first_ = first_disc;
    hide();
}
void DiscPrompt::answer(const std::filesystem::path& p) {
    if (job_) job_->answer(p);
    hide();
}
void DiscPrompt::refresh() {
    const auto r = job_ ? job_->request() : std::nullopt;
    if (!r) return hide();
    title_->setText(T::tr("Disc %1 is needed").arg(r->number));
    detail_->setText((r->problem.empty() ? QString() : QString::fromStdString(r->problem) + "\n") + T::tr("It has the file %1. Put it into the drive, or choose its image or folder.").arg(QString::fromStdString(r->wanted)));
    // The same place can only hold another disc when it is a drive or a mounted disc.
    std::error_code ec;
    same_->setVisible(!std::filesystem::is_regular_file(first_, ec));
    if (isVisible()) return;
    show();
    (same_->isVisibleTo(this) ? same_ : choose_)->setFocus();
    QTimer::singleShot(0, this, [this] { // it may lie below the edge of a small window; the layout comes first
        for (auto* p = parentWidget(); p; p = p->parentWidget())
            if (auto* area = qobject_cast<QScrollArea*>(p)) { area->ensureWidgetVisible(this, 0, 20); break; }
    });
}

void choose_image(QWidget* parent, const MediaChosen& chosen) {
    choose_file(parent, T::tr("Choose the disc image"), T::tr("Disc images (%1)").arg("*.cue *.CUE *.iso *.ISO *.bin *.BIN *.img *.IMG *.mdf *.MDF *.nrg *.NRG"), chosen);
}
void choose_archive(QWidget* parent, const MediaChosen& chosen) {
    choose_file(parent, T::tr("Choose the archive"), T::tr("Archives (%1)").arg("*.zip *.ZIP *.7z *.7Z *.rar *.RAR *.001 *.cab *.CAB"), chosen);
}
void choose_installer(QWidget* parent, const MediaChosen& chosen) {
    choose_file(parent, T::tr("Choose the installer"), T::tr("Installers (%1)").arg("*.exe *.EXE data1.cab Data1.cab DATA1.CAB data1.hdr Data1.hdr DATA1.HDR"), chosen);
}
void choose_folder(QWidget* parent, const QString& title, const MediaChosen& chosen) {
    const QString dir = QFileDialog::getExistingDirectory(parent, title, QDir::homePath());
    if (!dir.isEmpty()) chosen(fp(dir));
}
void choose_disc(Context& context, QWidget* parent, const MediaChosen& chosen) {
    if (context.busy()) return;
    run_async(context, parent, context.services.installer.detect_media, [parent, chosen](const std::vector<installer::MediaInfo>& discs) {
        if (discs.empty()) return show_problem(parent, T::tr("No disc with the game was found"), T::tr("Put the first disc into the drive, wait a moment and try again."));
        if (discs.size() == 1) return chosen(discs[0].path);
        auto* menu = new QMenu(parent);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        for (const auto& disc : discs) QObject::connect(menu->addAction(QString("%1: %2").arg(qs(disc.path), QString::fromStdString(disc.label))), &QAction::triggered, parent, [chosen, path = disc.path] { chosen(path); });
        menu->popup(parent->mapToGlobal(parent->rect().bottomLeft()));
    });
}

void show_media_menu(Context& context, QWidget* button, const std::filesystem::path& known, const MediaChosen& chosen) {
    auto* menu = new QMenu(button);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    // Queued: a file dialog must not run inside the menu's own mouse event.
    const auto add = [&](const QString& name, std::function<void()> run) { QObject::connect(menu->addAction(name), &QAction::triggered, button, std::move(run), Qt::QueuedConnection); };
    std::error_code ec;
    if (!known.empty() && std::filesystem::exists(known, ec)) {
        add(T::tr("From %1").arg(qs(known.filename().empty() ? known : known.filename())), [chosen, known] { chosen(known); });
        menu->addSeparator();
    }
    add(T::tr("Disc image (ISO, BIN/CUE)…"), [button, chosen] { choose_image(button->window(), chosen); });
    add(T::tr("Disc in a drive"), [&context, button, chosen] { choose_disc(context, button, chosen); });
    add(T::tr("Archive (ZIP, 7z, RAR)…"), [button, chosen] { choose_archive(button->window(), chosen); });
    add(T::tr("Installer…"), [button, chosen] { choose_installer(button->window(), chosen); });
    add(T::tr("Folder…"), [button, chosen] { choose_folder(button->window(), T::tr("Choose a folder with original game files"), chosen); });
    menu->popup(button->mapToGlobal(button->rect().bottomLeft()));
}
} // namespace xmn::launcher
