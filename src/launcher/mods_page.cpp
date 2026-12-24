#include <QCoreApplication>
#include <QInputDialog>
#include <QListWidget>
#include "installer/mods.h"
#include "launcher/media_picker.h"
#include "launcher/pages.h"
#include "launcher/theme.h"

namespace fs = std::filesystem;
namespace xmn::launcher {
namespace {
class ModsView : public Page {
    Q_DECLARE_TR_FUNCTIONS(ModsPage)
public:
    explicit ModsView(Context& context) : Page(tr("Mods"), tr("Mods lay their files over those of the game. The game itself is never changed, so switching a mod off brings the original back.")), context_(context) {
        banner_ = new Banner;
        body->addWidget(banner_);
        auto* general = new Card;
        auto* on = bind_toggle(context, &Settings::mods_enabled);
        on->setObjectName("mods_enabled");
        general->add_row(tr("Use mods"), tr("Off is the safe mode: the game starts with its original files only."), on);
        auto* profiles = new QWidget;
        auto* row = new QHBoxLayout(profiles);
        row->setContentsMargins(0, 0, 0, 0);
        profile_ = new Choice;
        profile_->setObjectName("mod_profile");
        new_ = button(tr("New…"));
        new_->setObjectName("new_profile");
        drop_ = button(tr("Delete"));
        drop_->setObjectName("delete_profile");
        for (auto* w : std::initializer_list<QWidget*>{profile_, new_, drop_}) row->addWidget(w);
        profiles->setFocusProxy(profile_);
        general->add_row(tr("Profile"), tr("Each profile has its own choice and order of mods."), profiles);
        body->addWidget(general);

        auto* card = new Card(tr("Load order"));
        list_ = new QListWidget;
        list_->setObjectName("mods");
        list_->setAccessibleName(tr("Mods in their load order"));
        card->body->addWidget(list_);
        hint_ = text_label(tr("When two mods have the same file, the lower one in the list wins."), "muted");
        card->body->addWidget(hint_);
        up_ = button(tr("Up"));
        up_->setObjectName("mod_up");
        down_ = button(tr("Down"));
        down_->setObjectName("mod_down");
        sort_ = button(tr("Sort by requirements"));
        sort_->setObjectName("mod_sort");
        add_ = button(tr("Add archive…"), "archive");
        add_folder_ = button(tr("Add folder…"), "folder");
        remove_ = button(tr("Delete mod…"));
        remove_->setObjectName("mod_remove");
        auto* open = button(tr("Open folder"), "folder");
        card->body->addLayout(button_row({up_, down_, sort_, remove_, add_, add_folder_, open}));
        body->addWidget(card);

        about_card_ = new Card(tr("Selected mod"));
        about_ = text_label({}, "facts");
        about_->setObjectName("mod_about");
        about_->setTextInteractionFlags(Qt::TextSelectableByMouse);
        about_card_->body->addWidget(about_);
        body->addWidget(about_card_);

        connect(list_, &QListWidget::itemChanged, this, [this](QListWidgetItem* item) {
            state_.profile()[size_t(list_->row(item))].enabled = item->checkState() == Qt::Checked;
            // Not from inside the event of the item: refresh() replaces it.
            QMetaObject::invokeMethod(this, [this] { store(); }, Qt::QueuedConnection);
        });
        connect(list_, &QListWidget::currentRowChanged, this, [this] { show_selected(); });
        connect(profile_, &QComboBox::activated, this, [this] { state_.active = profile_->currentText().toStdString(); store(); });
        connect(new_, &QPushButton::clicked, this, [this] {
            auto* dialog = new QInputDialog(this);
            dialog->setObjectName("profile_name");
            dialog->setAttribute(Qt::WA_DeleteOnClose);
            dialog->setWindowTitle(tr("New profile"));
            dialog->setLabelText(tr("Name of the new profile. It starts as a copy of the present one."));
            connect(dialog, &QInputDialog::textValueSelected, this, [this](const QString& text) {
                const std::string name = text.trimmed().left(60).toStdString();
                if (name.empty()) return;
                if (state_.profiles.contains(name)) return banner_->show_message(Tone::Warn, tr("There is a profile with this name already"));
                const auto copy = state_.profile();
                state_.profiles[name] = copy;
                state_.active = name;
                store();
            });
            dialog->open();
        });
        connect(drop_, &QPushButton::clicked, this, [this] {
            ask(this, tr("Delete the profile “%1”?").arg(QString::fromStdString(state_.active)), tr("The mods stay on the disk."), tr("Delete"), [this] {
                state_.profiles.erase(state_.active);
                state_.active = state_.profiles.begin()->first;
                store();
            });
        });
        connect(up_, &QPushButton::clicked, this, [this] { move(-1); });
        connect(down_, &QPushButton::clicked, this, [this] { move(1); });
        connect(sort_, &QPushButton::clicked, this, [this] { mods::sort_by_needs(mods_, state_.profile()); store(); });
        connect(add_, &QPushButton::clicked, this, [this] { choose_archive(this, [this](const fs::path& p) { add(p); }); });
        connect(add_folder_, &QPushButton::clicked, this, [this] { choose_folder(this, tr("Choose the folder of the mod"), [this](const fs::path& p) { add(p); }); });
        connect(remove_, &QPushButton::clicked, this, [this] {
            const auto* m = selected();
            if (!m) return;
            ask(this, tr("Delete the mod “%1”?").arg(QString::fromStdString(m->name)), tr("Its folder is deleted: %1").arg(qs(m->folder)), tr("Delete"), [this, id = m->id] { report(mods::remove(context_.services.paths, id)); });
        });
        connect(open, &QPushButton::clicked, this, [this] { open_folder(context_.services.paths.data / "mods"); });
        refresh();
    }

protected:
    void showEvent(QShowEvent* e) override { refresh(); Page::showEvent(e); }

private:
    const mods::Mod* find(const std::string& id) const { const auto it = std::ranges::find(mods_, id, &mods::Mod::id); return it == mods_.end() ? nullptr : &*it; }
    const mods::Mod* selected() { const int row = list_->currentRow(); return row < 0 ? nullptr : find(state_.profile()[size_t(row)].id); }
    QString name_of_mod(const std::string& id) const { const auto* m = find(id); return QString::fromStdString(m ? m->name : id); }

    void add(const fs::path& from) {
        if (context_.busy()) return;
        run_async(context_, this, [paths = context_.services.paths, from] { return mods::install(paths, from); }, [this](const mods::Result& r) { report(r); });
    }
    void report(const mods::Result& r) {
        refresh();
        if (r) banner_->show_message(Tone::Good, tr("Done"), QString::fromStdString(r.message));
        else banner_->show_message(Tone::Bad, tr("Nothing was changed"), QString::fromStdString(r.message));
    }
    void move(int by) {
        const int row = list_->currentRow(), to = row + by;
        if (row < 0 || to < 0 || to >= list_->count()) return;
        std::swap(state_.profile()[size_t(row)], state_.profile()[size_t(to)]);
        list_->setCurrentRow(to);
        store();
    }
    void store() {
        if (!mods::save_state(context_.services.paths, state_)) banner_->show_message(Tone::Bad, tr("The choice of mods could not be saved"), qs(context_.services.paths.config));
        refresh();
    }

    QString issue_text(const mods::Issue& i) const {
        const QString other = name_of_mod(i.other);
        using enum mods::Issue::Kind;
        switch (i.kind) {
        case Unusable: return tr("Left out: %1").arg(QString::fromStdString(find(i.id)->problem));
        case NeedsMissing: return tr("Left out: it needs “%1”, which is not there").arg(other);
        case NeedsDisabled: return tr("Left out: it needs “%1”, which is off").arg(other);
        case NeedsNewer: return tr("Left out: it needs a newer version of “%1”").arg(other);
        case NeedsNative: return tr("Left out: it needs version %1 of this program").arg(other);
        case Conflict: return tr("Left out: it does not go together with “%1”").arg(other);
        case WrongOrder: return tr("It should be below “%1”").arg(other);
        }
        return {};
    }

    void refresh() {
        const QSignalBlocker block(list_);
        const int row = list_->currentRow();
        mods_ = mods::list(context_.services.paths);
        state_ = mods::load_state(context_.services.paths, mods_);
        issues_ = mods::check(mods_, state_.profile());
        list_->clear();
        for (const auto& e : state_.profile()) {
            const auto* m = find(e.id);
            QString text = QString::fromStdString(m->name) + (m->version.empty() ? QString() : " " + QString::fromStdString(m->version));
            for (const auto& i : issues_) if (i.id == e.id) text += "\n" + issue_text(i);
            auto* item = new QListWidgetItem(text);
            item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
            item->setCheckState(e.enabled ? Qt::Checked : Qt::Unchecked);
            if (text.contains('\n')) item->setIcon(icon("warning", theme().warn));
            list_->addItem(item);
        }
        int height = 10;
        for (int i = 0; i < std::min(9, list_->count()); ++i) height += list_->sizeHintForRow(i);
        list_->setFixedHeight(height);
        list_->setVisible(list_->count() > 0);
        hint_->setText(list_->count() ? tr("When two mods have the same file, the lower one in the list wins.") : tr("No mods yet. A mod for this program is a folder or archive with a file mod.json; docs/launcher.md describes it."));
        list_->setCurrentRow(std::clamp(row, -1, list_->count() - 1));
        const QSignalBlocker block_profile(profile_);
        profile_->clear();
        for (const auto& [name, p] : state_.profiles) profile_->addItem(QString::fromStdString(name));
        profile_->setCurrentText(QString::fromStdString(state_.active));
        profile_->update();
        drop_->setEnabled(state_.profiles.size() > 1);
        sort_->setEnabled(std::ranges::contains(issues_, mods::Issue::Kind::WrongOrder, &mods::Issue::kind));
        show_selected();
    }

    void show_selected() {
        const auto* m = selected();
        const int row = list_->currentRow();
        up_->setEnabled(row > 0);
        down_->setEnabled(row >= 0 && row + 1 < list_->count());
        remove_->setEnabled(m);
        about_card_->setVisible(m);
        if (!m) return;
        QStringList lines{QString::fromStdString(m->name)};
        if (!m->author.empty()) lines << tr("By %1").arg(QString::fromStdString(m->author));
        if (!m->description.empty()) lines << QString::fromStdString(m->description);
        lines << tr("%n files", nullptr, int(m->files.size())) + ", " + human_size(m->bytes);
        QStringList needs;
        for (const auto& n : m->needs) needs << name_of_mod(n.id) + (n.version.empty() ? QString() : " " + QString::fromStdString(n.version));
        if (!needs.isEmpty()) lines << tr("Needs: %1").arg(needs.join(", "));
        int shown = 0;
        for (const auto& o : mods::overlaps(mods_, state_.profile())) {
            if (!std::ranges::contains(o.ids, m->id)) continue;
            if (++shown > 6) { lines << tr("and more"); break; }
            lines << tr("%1: also in another mod, “%2” wins").arg(QString::fromStdString(o.file), name_of_mod(o.ids.back()));
        }
        about_->setText(lines.join('\n'));
    }

    Context& context_;
    Banner* banner_;
    Choice* profile_;
    QListWidget* list_;
    QLabel *hint_, *about_;
    Card* about_card_;
    QPushButton *new_, *drop_, *up_, *down_, *sort_, *add_, *add_folder_, *remove_;
    std::vector<mods::Mod> mods_;
    std::vector<mods::Issue> issues_;
    mods::State state_;
};
} // namespace

QWidget* make_mods_page(Context& context) { return new ModsView(context); }
} // namespace xmn::launcher
