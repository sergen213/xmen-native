#include "editor/cli.h"

int main(int argc, char** argv) { return xmn::editor::run_task(xmn::editor::parse_options({argv + 1, argv + argc})); }
