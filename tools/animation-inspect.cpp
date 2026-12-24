#include "common/export.h"

using namespace xmn::tools;

int main(int argc, char** argv) {
    const Program program{"xmen-animation-inspect", "Shows the tracks and events of .nad and .zan animations and the blend times of .mad files.", "FILE|FOLDER...", "write all keys as JSON to FOLDER", {{"--summary", "", "only counts, no lists"}}};
    const auto arguments = parse_arguments(program, argc, argv);
    if (!arguments) return arguments.error();
    return run_inspector(*arguments, {Kind::Animation, Kind::Blend});
}
