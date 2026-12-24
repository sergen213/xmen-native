#pragma once
#include "formats/reader.h"

#include <filesystem>
#include <functional>
#include <map>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

// What the inspectors share: command line, files, output.
namespace xmn::tools {
namespace fs = std::filesystem;
using json = nlohmann::ordered_json;
using formats::Bytes;
using formats::Result;

struct Program {
    std::string name;
    std::string summary;   // one sentence for --help
    std::string arguments; // for example "FILE..."
    std::string exports;   // what --export writes; empty: no such option
    // Further options: name, name of the value (empty: a switch), help
    struct Option {
        std::string name, value, help;
    };
    std::vector<Option> options;
};

struct Arguments {
    std::vector<fs::path> inputs;
    bool as_json = false;
    fs::path export_folder;
    std::map<std::string, std::string> options;
};
// Handles --help and --version and wrong usage itself; then the program ends with the returned exit code.
std::expected<Arguments, int> parse_arguments(const Program&, int argc, char** argv);

// A read-only view of a file.
class MappedFile {
public:
    static Result<MappedFile> open(const fs::path&);
    MappedFile(MappedFile&& other) noexcept : data_(std::exchange(other.data_, {})) {}
    MappedFile& operator=(MappedFile&& other) noexcept {
        std::swap(data_, other.data_);
        return *this;
    }
    ~MappedFile();
    Bytes bytes() const { return data_; }

private:
    explicit MappedFile(Bytes data) : data_(data) {}
    Bytes data_;
};

// Files as given; folders with everything below them, sorted.
Result<std::vector<fs::path>> collect_files(const std::vector<fs::path>& inputs);
std::string lower_extension(const fs::path&); // ".geo"

// The game's texts and names are Windows-1252; JSON and terminals want UTF-8.
std::string utf8(std::string_view windows_1252);

// Prints the results: JSON, or the same data as indented text and tables.
void print(const json&, bool as_json);

// Runs the action for each input file and prints the results. The exit code is 1 when one of them failed.
int for_each_file(const Arguments&, const std::function<Result<json>(const fs::path&, Bytes)>&);
} // namespace xmn::tools
