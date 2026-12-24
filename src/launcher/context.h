#pragma once
#include <QtConcurrent/QtConcurrentRun>
#include <QObject>
#include <QPointer>
#include <condition_variable>
#include <mutex>
#include "launcher/gamepad.h"
#include "launcher/settings_store.h"
#include "launcher/startup.h"

namespace xmn::launcher {
inline QString qs(const std::filesystem::path& p) { return QString::fromStdString(p.native()); }
inline std::filesystem::path fp(const QString& s) { return s.toStdString(); }

// State every page shares.
class Context : public QObject {
    Q_OBJECT
public:
    explicit Context(Services, QObject* parent = nullptr);

    const Services services;
    SettingsStore settings;
    Startup state;
    Gamepad gamepad;

    bool ready() const { return state.route == Route::Play; }
    // Stands for the "Documents/Activision/X-Men The Official Game" of the original.
    std::filesystem::path save_dir() const { return settings.get().save_dir.empty() ? services.paths.saves() : settings.get().save_dir; }
    QStringList game_arguments(QStringList) const; // with the launcher's own --config-dir and --data-dir
    // False, and nothing stored, for the original game folder or a folder in it; the game refuses to start with that.
    bool set_save_dir(const std::filesystem::path&);
    void use_installation(const installer::Installation&); // validates (sizes only), selects and stores it
    void forget_installation(); // it was removed: takes the next one, if there is any
    void set_validation(installer::Validation);

    // Work that must not be interrupted by a rebuild of the window (language, theme).
    bool busy() const { return jobs_ > 0; }
    void begin_job() { if (jobs_++ == 0) emit busy_changed(true); }
    void end_job() { if (--jobs_ == 0) emit busy_changed(false); }

signals:
    void installation_changed();
    void busy_changed(bool);
    void play_requested();
    void wizard_requested(const QString& media);
    void page_requested(int page);
    void failed(const QString& headline, const QString& detail);

private:
    int jobs_ = 0;
};

// Runs work on the thread pool and hands the result to done in the owner's thread. done is skipped when the
// owner has been destroyed, so work must own everything it uses.
template <class Work, class Done> void run_async(Context& context, QObject* owner, Work work, Done done) {
    context.begin_job();
    QtConcurrent::run(std::move(work)).then(&context, [&context, owner = QPointer<QObject>(owner), done = std::move(done)](std::invoke_result_t<Work> result) mutable {
        context.end_job();
        if (owner) done(std::move(result));
    });
}

// Progress written by a worker and polled by the window: no queued event per file. The worker also waits here for a disc.
struct SharedProgress {
    std::atomic<bool> cancel = false;
    void set(const installer::Progress& p) { const std::lock_guard lock(mutex_); value_ = p; }
    installer::Progress get() { const std::lock_guard lock(mutex_); return value_; }

    std::optional<std::filesystem::path> wait_for_disc(const installer::DiscRequest& r) { // on the worker
        std::unique_lock lock(mutex_);
        request_ = r;
        answer_.reset();
        while (!answer_ && !cancel) changed_.wait_for(lock, std::chrono::milliseconds(100));
        request_.reset();
        return cancel ? std::nullopt : answer_;
    }
    std::optional<installer::DiscRequest> request() { const std::lock_guard lock(mutex_); return answer_ ? std::nullopt : request_; }
    void answer(std::filesystem::path disc) {
        { const std::lock_guard lock(mutex_); answer_ = std::move(disc); }
        changed_.notify_all();
    }
private:
    std::mutex mutex_;
    std::condition_variable changed_;
    installer::Progress value_{};
    std::optional<installer::DiscRequest> request_;
    std::optional<std::filesystem::path> answer_;
};
} // namespace xmn::launcher
