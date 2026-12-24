#pragma once
#include <QStackedWidget>
#include <QTimer>
#include "launcher/context.h"
#include "launcher/widgets.h"

class QLineEdit;
class QProgressBar;
namespace xmn::launcher {
class DiscPrompt;
// First-run setup and later imports: choose an original, check it, copy with progress, result.
class ImportWizard : public QWidget {
    Q_OBJECT
public:
    enum Step { Source, Check, Working, Finished };
    explicit ImportWizard(Context&, QWidget* parent = nullptr);
    ~ImportWizard() override;

    Step step() const { return Step(pages_->currentIndex()); }
    void open_media(const std::filesystem::path&);     // inspects the original and moves to Check
    void add_disc(const std::filesystem::path&);       // on Check: a further disc of the set
    void use_in_place(const std::filesystem::path& game_dir);
    void verify(const std::filesystem::path& game_dir);
    void open_paths(const QStringList&);               // dropped files and folders
    void cancel();

signals:
    void step_changed(int step);
    void play();
    void closed();
    void quit();

protected:
    void dragEnterEvent(QDragEnterEvent*) override;
    void dragLeaveEvent(QDragLeaveEvent*) override;
    void dropEvent(QDropEvent*) override;

private:
    QWidget* build_source();
    QWidget* build_check();
    QWidget* build_working();
    QWidget* build_finished();
    void go(Step);
    void mark_step(int index);
    void check_source(const QString& text, const std::filesystem::path&);
    void show_info(const installer::MediaInfo&);
    void refresh_discs();
    void refresh_space();
    void start_import(bool replace);
    template <class Work, class Cancelled> void run_job(Work, Cancelled);
    void poll_progress();
    void search_computer();
    void show_result(const installer::Result&);
    void show_installation(const installer::Installation&, const QString& headline = {});
    std::filesystem::path destination() const;

    Context& context_;
    QStackedWidget* pages_;
    std::vector<QLabel*> steps_;
    QTimer poll_;
    std::shared_ptr<SharedProgress> progress_;
    installer::MediaInfo info_;
    std::vector<std::filesystem::path> discs_;        // added by hand
    bool from_media_ = false;                         // the last result came from info_, so "Try again" returns to Check

    // Source
    QFrame* drop_zone_;
    Banner* source_banner_;
    QVBoxLayout* found_;
    std::vector<QWidget*> source_buttons_;
    // Check
    QLabel *check_facts_, *space_, *disc_text_;
    ResourceList* check_resources_;
    Banner* check_banner_;
    QLineEdit* destination_;
    QPushButton *import_, *in_place_, *add_disc_;
    // Working
    QLabel *work_title_, *work_file_, *work_percent_;
    QProgressBar* bar_;
    QPushButton* cancel_;
    DiscPrompt* disc_prompt_;
    // Finished
    QLabel *result_icon_, *result_title_, *result_text_;
    ResourceList* result_resources_;
    QPushButton *play_, *open_launcher_, *retry_, *other_, *logs_, *again_;
};
} // namespace xmn::launcher
