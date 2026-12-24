#include "common/export.h"

using namespace xmn::tools;

int main(int argc, char** argv) {
    const Program program{"xmen-save-inspect", "Shows the profiles of a saved game (Save/Data.Dat). It never changes the file.", "FILE...", "", {{"--summary", "", "only counts, no lists"}}};
    const auto arguments = parse_arguments(program, argc, argv);
    if (!arguments) return arguments.error();
    return run_inspector(*arguments, {Kind::Save});
}
