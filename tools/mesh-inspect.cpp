#include "common/export.h"

using namespace xmn::tools;

int main(int argc, char** argv) {
    const Program program{"xmen-mesh-inspect", "Shows models, levels of detail, skeletons and collision shapes of .geo files and characters, and the placements in .ins files.", "FILE|FOLDER...", "write the most detailed level of each model as OBJ to FOLDER", {{"--summary", "", "only counts, no lists"}}};
    const auto arguments = parse_arguments(program, argc, argv);
    if (!arguments) return arguments.error();
    return run_inspector(*arguments, {Kind::Geometry, Kind::Instances, Kind::Character});
}
