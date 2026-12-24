#include "launcher/settings_store.h"

namespace xmn::launcher {
SettingsStore::SettingsStore(std::filesystem::path file, QObject* parent) : QObject(parent), file_(std::move(file)), settings_(Settings::load(file_)) {
    timer_.setSingleShot(true);
    timer_.setInterval(250);
    connect(&timer_, &QTimer::timeout, this, &SettingsStore::flush);
}
SettingsStore::~SettingsStore() { flush(); }

bool SettingsStore::flush() {
    timer_.stop();
    if (!dirty_) return true;
    dirty_ = !settings_.save(file_);
    if (dirty_) emit save_failed(QString::fromStdString(file_.native()));
    return !dirty_;
}

void SettingsStore::reload() {
    if (!flush()) return;
    settings_ = Settings::load(file_);
    emit changed();
}
} // namespace xmn::launcher
