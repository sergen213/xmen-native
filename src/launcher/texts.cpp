#include "launcher/texts.h"
#include <QCoreApplication>

namespace xmn::launcher {
namespace {
struct T { Q_DECLARE_TR_FUNCTIONS(Texts) };

QString kind_name(installer::MediaKind kind) {
    using enum installer::MediaKind;
    switch (kind) {
    case Unknown: break;
    case OpticalDrive: return T::tr("Disc in a drive");
    case DiscImage: return T::tr("Disc image (ISO)");
    case CueSheet: return T::tr("Disc image (BIN/CUE)");
    case Archive: return T::tr("Archive");
    case DiscFolder: return T::tr("Disc contents in a folder");
    case Setup: return T::tr("Setup files");
    case InnoSetup: return T::tr("Setup program");
    case GameFolder: return T::tr("Game folder");
    }
    return T::tr("Unknown");
}
} // namespace

QString error_headline(installer::Error error) {
    using enum installer::Error;
    switch (error) {
    case None: return {};
    case NotFound: return T::tr("The file or folder was not found");
    case UnknownMedia: return T::tr("This kind of file cannot be read");
    case NotTheGame: return T::tr("This is not X-Men: The Official Game");
    case MissingCompanion: return T::tr("Part of the disc image is missing");
    case MissingDisc: return T::tr("A disc of the set is missing");
    case MissingTool: return T::tr("A helper program is missing");
    case NoSpace: return T::tr("There is not enough free space");
    case Cancelled: return T::tr("Import cancelled");
    case InvalidData: return T::tr("The game files are incomplete or damaged");
    case AlreadyImported: return T::tr("This game is already imported");
    case Io: return T::tr("The files could not be read or written");
    }
    return {};
}

QString stage_name(installer::Stage stage) {
    using enum installer::Stage;
    switch (stage) {
    case Inspect: return T::tr("Checking the original");
    case CheckSpace: return T::tr("Checking free space");
    case Unpack: return T::tr("Unpacking");
    case Extract: return T::tr("Copying the game files");
    case Verify: return T::tr("Verifying every file");
    case Commit: return T::tr("Finishing");
    case Done: return T::tr("Done");
    }
    return {};
}

QString media_name(const installer::MediaInfo& m) {
    return m.kind == installer::MediaKind::Archive && m.inside != installer::MediaKind::Unknown ? T::tr("%1 with: %2").arg(kind_name(m.kind), kind_name(m.inside)) : kind_name(m.kind);
}

QString resource_name(installer::Resource r) {
    using enum installer::Resource;
    switch (r) {
    case Program: return T::tr("Game program");
    case GameData: return T::tr("Game data");
    case Levels: return T::tr("Levels");
    case Audio: return T::tr("Music and voices");
    case Movies: return T::tr("Films");
    case Manual: return T::tr("Manual");
    case Leftover: break;
    }
    return {};
}

QString missing_text(const installer::MissingResource& m) {
    const QString files = T::tr("%n files are missing", nullptr, int(m.files.size()));
    return m.required ? files + ". " + T::tr("The game cannot be played without them.") : files;
}

QString program_text(installer::Program p) {
    using enum installer::Program;
    switch (p) {
    case Modified: return T::tr("The program in this copy was changed by third parties. It is used as you supplied it.");
    case Unverified: return T::tr("This version of the program was never tried here. It is built like the known one, so it may work.");
    case Foreign: return T::tr("The program in this copy is built differently from the known one, for example because of copy protection, so it cannot be started here.");
    case Unknown: break;
    }
    return T::tr("The game program is missing.");
}

QString edition_label(const installer::GameVersion& v) { return v.label.empty() ? T::tr("Unknown version") : QString::fromStdString(v.label); }
} // namespace xmn::launcher
