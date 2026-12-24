#include "common/export.h"

using namespace xmn::tools;

int main(int argc, char** argv) {
    const Program program{"xmen-texture-inspect", "Shows the textures and materials of .txr, .xpr, .zmp, .bmp, .tga and .raw files, characters and interface files.", "FILE|FOLDER...", "write the pictures as PNG to FOLDER", {{"--summary", "", "only counts, no lists"}}};
    const auto arguments = parse_arguments(program, argc, argv);
    if (!arguments) return arguments.error();
    return run_inspector(*arguments, {Kind::Texture, Kind::Bitmap, Kind::Xpr, Kind::RawScreen, Kind::Tga, Kind::UiLibrary, Kind::UiPackage, Kind::Character});
}
