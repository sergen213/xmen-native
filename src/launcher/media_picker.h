#pragma once
#include <QWidget>
#include "launcher/context.h"
#include "launcher/widgets.h"

namespace xmn::launcher {
// Appears while an import or repair waits for another disc of a set, and hands the answer over.
class DiscPrompt : public QFrame {
public:
    DiscPrompt(Context&, QWidget* parent = nullptr);
    void follow_job(const std::shared_ptr<SharedProgress>&, const std::filesystem::path& first_disc); // nullptr hides it
    void refresh(); // called with every look at the progress
private:
    void answer(const std::filesystem::path&);
    std::shared_ptr<SharedProgress> job_;
    std::filesystem::path first_;
    QLabel *title_, *detail_;
    QPushButton *same_, *choose_;
};

using MediaChosen = std::function<void(const std::filesystem::path&)>;
// Each asks for one kind of original and calls back with the path the user picked, or not at all.
void choose_image(QWidget* parent, const MediaChosen&);     // ISO, BIN/CUE and others
void choose_archive(QWidget* parent, const MediaChosen&);
void choose_installer(QWidget* parent, const MediaChosen&);
void choose_folder(QWidget* parent, const QString& title, const MediaChosen&);
void choose_disc(Context&, QWidget* parent, const MediaChosen&); // drives and mounted discs that hold the game
// All of them as a menu below a button. known: where the installation came from, offered first while it is there.
void show_media_menu(Context&, QWidget* button, const std::filesystem::path& known, const MediaChosen&);
} // namespace xmn::launcher
