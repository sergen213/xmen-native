#pragma once
#include <QString>
#include "installer/installer.h"

namespace xmn::launcher {
// The installer's enums in the launcher's language.
QString error_headline(installer::Error);
QString stage_name(installer::Stage);
QString media_name(const installer::MediaInfo&);          // "Archive (disc image, BIN/CUE)"
QString resource_name(installer::Resource);
QString missing_text(const installer::MissingResource&);  // what its absence means
QString program_text(installer::Program);                 // what is special about it
QString edition_label(const installer::GameVersion&);
} // namespace xmn::launcher
