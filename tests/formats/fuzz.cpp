#include "read_all.h"
#include "samples.h"

#include <cstdlib>
#include <fstream>

// The first byte selects the parser. Without a corpus the samples are the start: XMN_FUZZ_SEEDS=folder writes them
// there.
extern "C" int LLVMFuzzerInitialize(int*, char***) {
    if (const char* folder = std::getenv("XMN_FUZZ_SEEDS")) {
        std::size_t number = 0;
        for (const auto& sample : xmn::test::samples()) {
            std::ofstream file(std::filesystem::path(folder) / std::to_string(number++), std::ios::binary);
            file.put(static_cast<char>(sample.kind));
            file.write(reinterpret_cast<const char*>(sample.data.data()), static_cast<std::streamsize>(sample.data.size()));
        }
    }
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    if (size == 0 || !xmn::tools::has_parser(static_cast<xmn::tools::Kind>(data[0]))) return 0;
    xmn::test::read_all(static_cast<xmn::tools::Kind>(data[0]), {data + 1, size - 1});
    return 0;
}
