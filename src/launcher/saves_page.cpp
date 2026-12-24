#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QListWidget>
#include <QMenu>
#include <QTimeZone>
#include "installer/prefixes.h"
#include "installer/saves.h"
#include "launcher/media_picker.h"
#include "launcher/pages.h"

namespace fs = std::filesystem;
namespace xmn::launcher {
namespace {
QString local_time(const std::string& iso) { return QLocale().toString(QDateTime::fromString(QString::fromStdString(iso), Qt::ISODate).toLocalTime(), QLocale::ShortFormat); }
QString names_of(const saves::SaveSet& s) {
    QStringList names;
    for (const auto& p : s.profiles) names << QString::fromStdString(p);
    return names.join(", ");
}

class SavesView : public Page {
    Q_DECLARE_TR_FUNCTIONS(SavesPage)
public:
    explicit SavesView(Context& context) : Page(tr("Saves")), context_(context) {
        banner_ = new Banner;
        body->addWidget(banner_);
        auto* card = new Card(tr("Your saves"));
        state_ = text_label({}, "facts");
        state_->setObjectName("save_state");
        card->body->addWidget(state_);
        import_ = button(tr("Import…"), "disc");
        import_->setObjectName("import_saves");
        export_ = button(tr("Export…"));
        export_->setObjectName("export_saves");
        auto* open = button(tr("Open folder"), "folder");
        card->body->addLayout(button_row({import_, export_, open}));
        card->body->addWidget(text_label(tr("The game keeps up to four profiles together in one file, so import replaces them all. What you have now becomes a backup first."), "muted"));
        body->addWidget(card);

        auto* backups = new Card(tr("Backups"));
        list_ = new QListWidget;
        list_->setObjectName("backups");
        list_->setAccessibleName(tr("Backups"));
        none_ = text_label(tr("No backups yet."), "muted");
        backups->body->addWidget(list_);
        backups->body->addWidget(none_);
        backup_ = button(tr("Back up now"));
        backup_->setObjectName("backup");
        restore_ = button(tr("Restore…"));
        restore_->setObjectName("restore");
        delete_ = button(tr("Delete…"));
        delete_->setObjectName("delete_backup");
        backups->body->addLayout(button_row({backup_, restore_, delete_}));
        body->addWidget(backups);

        auto* place = new Card(tr("Folder and original settings"));
        folder_ = text_label({}, "facts");
        folder_->setTextInteractionFlags(Qt::TextSelectableByMouse);
        place->body->addWidget(folder_);
        auto* change = button(tr("Change folder…"));
        standard_ = button(tr("Use the standard folder"));
        place->body->addLayout(button_row({change, standard_}));
        registry_ = button(tr("Import settings…"));
        registry_->setObjectName("import_registry");
        place->add_row(tr("Settings of the original"), tr("The game keeps key assignments and screen settings in the Windows registry. They can come from a Wine prefix or a file made with regedit."), registry_);
        body->addWidget(place);

        connect(import_, &QPushButton::clicked, this, [this] { import_menu(); });
        connect(export_, &QPushButton::clicked, this, [this] {
            QString file = QFileDialog::getSaveFileName(this, tr("Export the saves"), QDir::home().filePath("X-Men-saves-" + QDate::currentDate().toString(Qt::ISODate) + ".zip"), tr("ZIP archive (%1)").arg("*.zip"));
            if (file.isEmpty()) return;
            if (!file.endsWith(".zip", Qt::CaseInsensitive)) file += ".zip";
            report(saves::export_saves(context_.save_dir(), fp(file)));
        });
        connect(open, &QPushButton::clicked, this, [this] { open_folder(context_.save_dir()); });
        connect(list_, &QListWidget::currentRowChanged, this, [this] { refresh_buttons(); });
        connect(backup_, &QPushButton::clicked, this, [this] { report(saves::make_backup(context_.services.paths, context_.save_dir())); });
        connect(restore_, &QPushButton::clicked, this, [this] {
            const auto chosen = backups_[size_t(list_->currentRow())];
            ask(this, tr("Restore this backup?"), tr("Your saves go back to %1. The present saves become a backup first.").arg(local_time(chosen.changed)), tr("Restore"),
                [this, chosen] { report(saves::restore_backup(context_.services.paths, context_.save_dir(), chosen.folder)); });
        });
        connect(delete_, &QPushButton::clicked, this, [this] {
            const auto chosen = backups_[size_t(list_->currentRow())];
            ask(this, tr("Delete this backup?"), tr("This cannot be undone."), tr("Delete"), [this, chosen] { report(saves::remove_backup(context_.services.paths, chosen.folder)); });
        });
        connect(change, &QPushButton::clicked, this, [this] {
            choose_folder(this, tr("Choose the save folder"), [this](const fs::path& dir) {
                if (!context_.set_save_dir(dir)) banner_->show_message(Tone::Bad, tr("The save folder cannot be in the original game folder"), tr("That folder is never changed."));
            });
        });
        connect(standard_, &QPushButton::clicked, this, [this] { context_.settings.change([](Settings& s) { s.save_dir.clear(); }); });
        connect(registry_, &QPushButton::clicked, this, [this] { registry_menu(); });
        connect(&context_.settings, &SettingsStore::changed, this, [this] { if (context_.save_dir() != shown_dir_) refresh(); });
        refresh();
    }

protected:
    void showEvent(QShowEvent* e) override { refresh(); Page::showEvent(e); }

private:
    QMenu* menu_below(QPushButton* b) {
        auto* menu = new QMenu(b);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        return menu;
    }
    void import_menu() {
        auto* menu = menu_below(import_);
        const auto add = [&](const QString& name, auto run) { connect(menu->addAction(name), &QAction::triggered, this, run, Qt::QueuedConnection); };
        for (const auto& s : saves::detect_external()) add(tr("%1, from %2").arg(names_of(s).isEmpty() ? tr("no profiles") : names_of(s), qs(s.folder)), [this, s] { take(s.folder); });
        if (!menu->isEmpty()) menu->addSeparator();
        add(tr("Archive…"), [this] { choose_archive(this, [this](const fs::path& p) { take(p); }); });
        add(tr("Folder…"), [this] { choose_folder(this, tr("Choose the folder with the saves"), [this](const fs::path& p) { take(p); }); });
        menu->popup(import_->mapToGlobal(import_->rect().bottomLeft()));
    }
    void take(const fs::path& from) {
        const auto run = [this, from] { report(saves::import_saves(context_.services.paths, context_.save_dir(), from)); };
        if (saves::look(context_.save_dir()).folder.empty()) return run();
        ask(this, tr("Replace your saves?"), tr("All profiles are replaced by those in %1. The present ones become a backup first.").arg(qs(from)), tr("Import"), run);
    }
    void registry_menu() {
        auto* menu = menu_below(registry_);
        const auto run = [this](const fs::path& p) { report(saves::import_registry(context_.services.paths, p)); };
        std::error_code ec;
        for (const auto& prefix : installer::wine_prefixes())
            if (const auto file = prefix / "user.reg"; fs::exists(file, ec)) connect(menu->addAction(tr("From %1").arg(qs(prefix))), &QAction::triggered, this, [run, file] { run(file); }, Qt::QueuedConnection);
        if (!menu->isEmpty()) menu->addSeparator();
        connect(menu->addAction(tr("File…")), &QAction::triggered, this, [this, run] {
            const QString file = QFileDialog::getOpenFileName(this, tr("Choose the registry file"), QDir::homePath(), tr("Registry files (%1)").arg("*.reg"));
            if (!file.isEmpty()) run(fp(file));
        }, Qt::QueuedConnection);
        menu->popup(registry_->mapToGlobal(registry_->rect().bottomLeft()));
    }
    void report(const saves::Result& r) {
        refresh();
        if (r) banner_->show_message(Tone::Good, tr("Done"), QString::fromStdString(r.message));
        else banner_->show_message(Tone::Bad, tr("Nothing was changed"), QString::fromStdString(r.message));
    }

    void refresh() {
        shown_dir_ = context_.save_dir();
        const auto now = saves::look(shown_dir_);
        if (now.folder.empty()) state_->setText(tr("No saves yet. Play the game, or import saves from an earlier installation."));
        else if (!now.problem.empty()) state_->setText(tr("The saves cannot be read: %1").arg(QString::fromStdString(now.problem)));
        else state_->setText(tr("Profiles: %1").arg(names_of(now).isEmpty() ? tr("none") : names_of(now)) + "\n" + tr("Last change: %1").arg(local_time(now.changed)));
        export_->setEnabled(!now.folder.empty());
        backup_->setEnabled(!now.folder.empty());
        const int row = list_->currentRow();
        backups_ = saves::list_backups(context_.services.paths);
        list_->clear();
        for (const auto& b : backups_) {
            const QString name = qs(b.folder.parent_path().filename());
            auto made = QDateTime::fromString(name.left(15), "yyyyMMdd-HHmmss");
            made.setTimeZone(QTimeZone::UTC);
            list_->addItem(tr("%1: %2").arg(made.isValid() ? QLocale().toString(made.toLocalTime(), QLocale::ShortFormat) : name, names_of(b).isEmpty() ? tr("no profiles") : names_of(b)));
        }
        fit_height(list_, int(backups_.size()), std::max(34, list_->sizeHintForRow(0)), 0, 5);
        list_->setVisible(!backups_.empty());
        none_->setVisible(backups_.empty());
        list_->setCurrentRow(std::min(row, list_->count() - 1));
        folder_->setText(qs(shown_dir_));
        standard_->setEnabled(!context_.settings.get().save_dir.empty());
        refresh_buttons();
    }
    void refresh_buttons() { for (auto* b : {restore_, delete_}) b->setEnabled(list_->currentRow() >= 0); }

    Context& context_;
    Banner* banner_;
    QLabel *state_, *none_, *folder_;
    QListWidget* list_;
    QPushButton *import_, *export_, *backup_, *restore_, *delete_, *standard_, *registry_;
    fs::path shown_dir_;
    std::vector<saves::SaveSet> backups_;
};
} // namespace

QWidget* make_saves_page(Context& context) { return new SavesView(context); }
} // namespace xmn::launcher
