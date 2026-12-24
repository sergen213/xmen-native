#pragma once
#include <QObject>
#include <QTimer>
#include "core/config.h"

namespace xmn::launcher {
// The one xmn::Settings instance the launcher edits. Changes reach the config file shortly after the last
// one; flush() writes them at once (before starting the game, on close).
class SettingsStore : public QObject {
    Q_OBJECT
public:
    explicit SettingsStore(std::filesystem::path file, QObject* parent = nullptr);
    ~SettingsStore() override;

    const Settings& get() const { return settings_; }
    template <class F> void change(F&& edit) {
        edit(settings_);
        dirty_ = true;
        timer_.start();
        emit changed();
    }
    bool flush();
    void reload(); // the game may have changed the file while it ran

signals:
    void changed();
    void save_failed(const QString& path);

private:
    std::filesystem::path file_;
    Settings settings_;
    QTimer timer_;
    bool dirty_ = false;
};
} // namespace xmn::launcher
