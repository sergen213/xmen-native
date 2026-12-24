#include "common/export.h"

using namespace xmn::tools;

int main(int argc, char** argv) {
    const Program program{"xmen-archive-inspect", "Lists the entries of .zal archives, interface libraries and Sidecar packages.", "FILE|FOLDER...", "write every entry (archives) or picture (interface files) to FOLDER", {{"--summary", "", "only counts, no lists"}}};
    const auto arguments = parse_arguments(program, argc, argv);
    if (!arguments) return arguments.error();
    return run_inspector(*arguments, {Kind::Archive, Kind::UiLibrary, Kind::UiPackage});
}
