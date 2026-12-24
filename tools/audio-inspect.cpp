#include "common/export.h"

using namespace xmn::tools;

int main(int argc, char** argv) {
    const Program program{"xmen-audio-inspect", "Lists the sounds of .zss and .zsd banks and the streams of .sfd movies.", "FILE|FOLDER...", "write the sounds of banks as WAV to FOLDER", {{"--summary", "", "only counts, no lists"}}};
    const auto arguments = parse_arguments(program, argc, argv);
    if (!arguments) return arguments.error();
    return run_inspector(*arguments, {Kind::Sound, Kind::Movie});
}
