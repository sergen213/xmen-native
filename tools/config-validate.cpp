#include "common/describe.h"
#include "formats/interface.h"
#include "formats/xbf.h"

#include <algorithm>
#include <iostream>
#include <set>

using namespace xmn;
using namespace xmn::tools;
using namespace xmn::formats;

namespace {
struct Report {
    json problems = json::array();
    std::size_t xbf = 0, xml = 0, pairs = 0, string_tables = 0, dictionaries = 0;

    void add(const std::string& file, std::string_view severity, const std::string& text) { problems.push_back({{"severity", severity}, {"file", file}, {"problem", text}}); }
};

std::string_view as_text(Bytes data) { return {reinterpret_cast<const char*>(data.data()), data.size()}; }

// The game reads the .xbf. A pair that differs means that somebody changed only one of the two.
void check_xbf(const fs::path& path, Bytes data, Report& report) {
    ++report.xbf;
    const auto compiled = read_xbf(data);
    if (!compiled) return report.add(path.string(), "error", compiled.error());
    for (const auto* extension : {".xml", ".XML", ".Xml"}) {
        auto source = path;
        source.replace_extension(extension);
        const auto file = MappedFile::open(source);
        if (!file) continue;
        const auto text = read_xml(as_text(file->bytes()));
        if (!text) return; // reported with the .xml itself
        ++report.pairs;
        if (const auto difference = compare_xml(*compiled, *text); !difference.empty()) report.add(path.string(), "warning", "differs from its .xml: " + difference);
        return;
    }
}

using Keys = std::set<std::string>;

// Every language must have the same texts as the others.
void compare_languages(const std::map<std::string, Keys>& languages, Report& report) {
    Keys all;
    for (const auto& [file, keys] : languages) all.insert(keys.begin(), keys.end());
    for (const auto& [file, keys] : languages)
        for (const auto& key : all)
            if (!keys.contains(key)) report.add(file, "warning", std::format("text {} is missing", key));
}

void check_dictionary(const fs::path& path, Bytes data, std::map<std::string, Keys>& languages, Report& report) {
    ++report.dictionaries;
    Keys keys;
    std::string_view text = as_text(data);
    if (text.starts_with("\xef\xbb\xbf")) text.remove_prefix(3);
    for (std::size_t number = 1; !text.empty(); ++number) {
        const auto end = std::min(text.find('\n'), text.size());
        auto line = text.substr(0, end);
        text.remove_prefix(std::min(end + 1, text.size()));
        if (line.ends_with('\r')) line.remove_suffix(1);
        if (line.find_first_not_of(" \t") == line.npos || line.starts_with("//")) continue;
        const auto equals = line.find('=');
        if (equals == line.npos) report.add(path.string(), "error", std::format("line {} has no =", number));
        else if (!keys.emplace(line.substr(0, equals)).second) report.add(path.string(), "warning", std::format("line {}: {} for the second time", number, line.substr(0, equals)));
    }
    languages[path.string()] = std::move(keys);
}
} // namespace

int main(int argc, char** argv) {
    const Program program{"xmen-config-validate",
                          "Checks the configuration of the game or of a modification: .xbf and .xml files alone and against each other,\n"
                          "string tables (.zst) and dictionaries (dict_*.txt).",
                          "FILE|FOLDER...",
                          "",
                          {{"--strict", "", "warnings make the exit code 1 as well"}}};
    const auto arguments = parse_arguments(program, argc, argv);
    if (!arguments) return arguments.error();
    const auto files = collect_files(arguments->inputs);
    if (!files) {
        std::cerr << files.error() << '\n';
        return 1;
    }
    Report report;
    std::map<std::string, Keys> tables, dictionaries;
    for (const auto& path : *files) {
        const auto extension = lower_extension(path);
        const bool dictionary = extension == ".txt" && path.filename().string().starts_with("dict_");
        if (!dictionary && extension != ".xbf" && extension != ".xml" && extension != ".zst") continue;
        const auto file = MappedFile::open(path);
        if (!file) {
            report.add(path.string(), "error", file.error());
        } else if (extension == ".xbf") {
            check_xbf(path, file->bytes(), report);
        } else if (extension == ".xml") {
            ++report.xml;
            if (const auto xml = read_xml(as_text(file->bytes())); !xml) report.add(path.string(), "warning", xml.error());
        } else if (extension == ".zst") {
            ++report.string_tables;
            const auto table = read_string_table(file->bytes());
            if (!table) {
                report.add(path.string(), "error", table.error());
                continue;
            }
            for (const auto& [id, text] : table->texts) tables[path.string()].insert(std::format("0x{:08x}", id));
        } else {
            check_dictionary(path, file->bytes(), dictionaries, report);
        }
    }
    compare_languages(tables, report);
    compare_languages(dictionaries, report);
    const auto errors = std::ranges::count_if(report.problems, [](const json& p) { return p["severity"] == "error"; });
    const auto warnings = static_cast<std::ptrdiff_t>(report.problems.size()) - errors;
    print({{"xbf_files", report.xbf}, {"xml_files", report.xml}, {"compared_pairs", report.pairs}, {"string_tables", report.string_tables}, {"dictionaries", report.dictionaries},
           {"errors", errors}, {"warnings", warnings}, {"problems", report.problems}},
          arguments->as_json);
    return errors || (warnings && arguments->options.contains("--strict")) ? 1 : 0;
}
