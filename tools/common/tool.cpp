#include "common/tool.h"

#include "version.h"

#include <algorithm>
#include <cstdio>
#include <fcntl.h>
#include <iostream>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace xmn::tools {
std::expected<Arguments, int> parse_arguments(const Program& program, int argc, char** argv) {
    Arguments result;
    const auto usage_error = [&](std::string_view text) {
        std::cerr << std::format("{}: {}\nTry {} --help\n", program.name, text, program.name);
        return std::unexpected(2);
    };
    bool only_files = false;
    for (int i = 1; i < argc; ++i) {
        const std::string_view argument = argv[i];
        if (only_files || !argument.starts_with("-") || argument == "-") {
            result.inputs.emplace_back(argument);
        } else if (argument == "--") {
            only_files = true;
        } else if (argument == "--help" || argument == "-h") {
            std::string text = std::format("Usage: {} [options] {}\n\n{}\nThe tool only reads the files of the game.\n\nOptions:\n", program.name,
                                           program.arguments, program.summary);
            const auto line = [&](std::string_view option, std::string_view help) { text += std::format("  {:<22}{}\n", option, help); };
            line("--json", "print JSON instead of text");
            if (!program.exports.empty()) line("--export FOLDER", program.exports);
            for (const auto& [name, value, help] : program.options) line(value.empty() ? name : name + " " + value, help);
            line("--help", "show this text");
            line("--version", "show the version");
            std::cout << text;
            return std::unexpected(0);
        } else if (argument == "--version") {
            std::cout << std::format("{} {}\n", program.name, XMN_VERSION);
            return std::unexpected(0);
        } else if (argument == "--json") {
            result.as_json = true;
        } else {
            const auto option = std::ranges::find(program.options, argument, &Program::Option::name);
            const bool is_export = argument == "--export" && !program.exports.empty();
            if (!is_export && option == program.options.end()) return usage_error(std::format("unknown option {}", argument));
            std::string value;
            if (is_export || !option->value.empty()) {
                if (++i == argc) return usage_error(std::format("{} needs a value", argument));
                value = argv[i];
            }
            if (is_export) result.export_folder = value;
            else result.options[std::string(argument)] = value;
        }
    }
    if (result.inputs.empty()) return usage_error("no input");
    // The export must never land in the installation it was made from.
    if (!result.export_folder.empty()) {
        std::error_code error;
        const auto target = fs::weakly_canonical(result.export_folder, error);
        for (const auto& input : result.inputs) {
            const auto source = fs::weakly_canonical(input, error);
            const auto folder = fs::is_directory(source, error) ? source : source.parent_path();
            if (std::ranges::mismatch(folder, target).in1 == folder.end())
                return usage_error("the export folder must not be inside the folder of the input");
        }
    }
    return result;
}

Result<MappedFile> MappedFile::open(const fs::path& path) {
    const int file = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (file < 0) return formats::fail("cannot open {}: {}", path.string(), std::strerror(errno));
    struct stat info{};
    if (fstat(file, &info) != 0 || !S_ISREG(info.st_mode)) {
        close(file);
        return formats::fail("{} is not a file", path.string());
    }
    const auto size = static_cast<std::size_t>(info.st_size);
    void* data = size ? mmap(nullptr, size, PROT_READ, MAP_PRIVATE, file, 0) : nullptr;
    const int error = errno;
    close(file);
    if (data == MAP_FAILED) return formats::fail("cannot read {}: {}", path.string(), std::strerror(error));
    return MappedFile(Bytes(static_cast<const std::uint8_t*>(data), size));
}

MappedFile::~MappedFile() {
    if (!data_.empty()) munmap(const_cast<std::uint8_t*>(data_.data()), data_.size());
}

Result<std::vector<fs::path>> collect_files(const std::vector<fs::path>& inputs) {
    std::vector<fs::path> files;
    for (const auto& input : inputs) {
        std::error_code error;
        if (!fs::is_directory(input, error)) {
            if (!fs::exists(input, error)) return formats::fail("{} does not exist", input.string());
            files.push_back(input);
            continue;
        }
        const auto first = static_cast<std::ptrdiff_t>(files.size());
        for (auto it = fs::recursive_directory_iterator(input, error); !error && it != fs::recursive_directory_iterator(); it.increment(error))
            if (it->is_regular_file(error)) files.push_back(it->path());
        if (error) return formats::fail("cannot list {}: {}", input.string(), error.message());
        std::sort(files.begin() + first, files.end());
    }
    return files;
}

std::string lower_extension(const fs::path& path) {
    auto extension = path.extension().string();
    for (auto& c : extension) c = c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
    return extension;
}

std::string utf8(std::string_view text) {
    // The characters of Windows-1252 that are not those of Latin-1, from 0x80.
    static constexpr char16_t special[32] = {0x20ac, 0x81,   0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021, 0x02c6, 0x2030, 0x0160,
                                             0x2039, 0x0152, 0x8d,   0x017d, 0x8f,   0x90,   0x2018, 0x2019, 0x201c, 0x201d, 0x2022,
                                             0x2013, 0x2014, 0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0x9d,   0x017e, 0x0178};
    std::string result;
    result.reserve(text.size());
    for (const char raw : text) {
        const auto byte = static_cast<unsigned char>(raw);
        const char16_t c = byte >= 0x80 && byte < 0xa0 ? special[byte - 0x80] : byte;
        if (c < 0x80) {
            result += static_cast<char>(c);
        } else if (c < 0x800) {
            result += static_cast<char>(0xc0 | c >> 6);
            result += static_cast<char>(0x80 | (c & 63));
        } else {
            result += static_cast<char>(0xe0 | c >> 12);
            result += static_cast<char>(0x80 | (c >> 6 & 63));
            result += static_cast<char>(0x80 | (c & 63));
        }
    }
    return result;
}

namespace {
// Numbers with at most four digits after the point; short arrays on one line.
std::string cell(const json& value) {
    if (value.is_string()) return value.get<std::string>();
    if (value.is_boolean()) return value.get<bool>() ? "yes" : "no";
    if (value.is_null()) return "-";
    if (value.is_number_float()) {
        auto text = std::format("{:.4f}", value.get<double>());
        text.erase(text.find_last_not_of('0') + 1);
        if (text.ends_with('.')) text.pop_back();
        return text;
    }
    if (value.is_array()) {
        std::string text;
        for (const auto& item : value) text += (text.empty() ? "" : " ") + cell(item);
        return text;
    }
    return value.dump();
}

bool is_flat(const json& value) {
    if (value.is_object()) return false;
    return !value.is_array() || std::ranges::none_of(value, [](const json& v) { return v.is_structured(); });
}

std::size_t display_width(std::string_view text) {
    return static_cast<std::size_t>(std::ranges::count_if(text, [](char c) { return (c & 0xc0) != 0x80; }));
}

void print_text(const json& value, std::size_t indent);

// Objects with only plain values become the rows of a table.
bool print_table(const json& list, std::size_t indent) {
    std::vector<std::string> columns;
    for (const auto& row : list) {
        if (!row.is_object()) return false;
        for (const auto& [key, value] : row.items()) {
            if (!is_flat(value)) return false;
            if (std::ranges::find(columns, key) == columns.end()) columns.push_back(key);
        }
    }
    std::vector<std::vector<std::string>> rows{columns};
    for (const auto& row : list) {
        auto& cells = rows.emplace_back();
        for (const auto& column : columns) cells.push_back(row.contains(column) ? cell(row[column]) : "");
    }
    std::vector<std::size_t> widths(columns.size());
    for (const auto& row : rows)
        for (std::size_t i = 0; i < row.size(); ++i) widths[i] = std::max(widths[i], display_width(row[i]));
    for (const auto& row : rows) {
        std::string line(indent, ' ');
        for (std::size_t i = 0; i < row.size(); ++i) line += row[i] + std::string(widths[i] - display_width(row[i]) + 2, ' ');
        line.erase(line.find_last_not_of(' ') + 1);
        std::cout << line << '\n';
    }
    return true;
}

void print_text(const json& value, std::size_t indent) {
    if (value.is_array()) {
        if (print_table(value, indent)) return;
        for (const auto& item : value) {
            if (item.is_structured()) print_text(item, indent);
            else std::cout << std::string(indent, ' ') << cell(item) << '\n';
            if (item.is_object()) std::cout << '\n';
        }
        return;
    }
    if (!value.is_object()) {
        std::cout << std::string(indent, ' ') << cell(value) << '\n';
        return;
    }
    for (const auto& [key, item] : value.items()) {
        std::cout << std::string(indent, ' ') << key << ':';
        if (is_flat(item)) {
            std::cout << ' ' << cell(item) << '\n';
        } else {
            std::cout << '\n';
            print_text(item, indent + 2);
        }
    }
}
} // namespace

void print(const json& value, bool as_json) {
    if (as_json) std::cout << value.dump(2, ' ', false, json::error_handler_t::replace) << '\n';
    else print_text(value, 0);
}

int for_each_file(const Arguments& arguments, const std::function<Result<json>(const fs::path&, Bytes)>& action) {
    const auto files = collect_files(arguments.inputs);
    if (!files) {
        std::cerr << files.error() << '\n';
        return 1;
    }
    json results = json::array();
    int failures = 0;
    for (const auto& path : *files) {
        json entry{{"file", path.string()}};
        const auto file = MappedFile::open(path);
        const auto result = file ? action(path, file->bytes()) : Result<json>(std::unexpected(file.error()));
        if (result) {
            entry.update(*result);
        } else {
            entry["error"] = result.error();
            ++failures;
        }
        results.push_back(std::move(entry));
    }
    print(results, arguments.as_json);
    return failures ? 1 : 0;
}
} // namespace xmn::tools
