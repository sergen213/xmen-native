#include "common/describe.h"
#include "formats/archive.h"

#include <iostream>

using namespace xmn;
using namespace xmn::tools;

namespace {
struct Tally {
    std::size_t files = 0, entries = 0, bytes = 0, failed = 0;
};

struct Survey {
    std::map<Kind, Tally> kinds;
    json failures = json::array();
    json files = json::array();
    Names names;

    void look_at(const std::string& name, Bytes data, bool in_archive, bool keep) {
        const Kind kind = identify(data, name);
        Tally& tally = kinds[kind];
        ++(in_archive ? tally.entries : tally.files);
        tally.bytes += data.size();
        std::string error;
        json content = json::object();
        if (has_parser(kind)) {
            auto result = describe(kind, data, names, false);
            if (result) content = std::move(*result);
            else error = result.error();
        }
        if (keep) {
            json entry{{"file", name}, {"kind", kind_name(kind)}, {"bytes", data.size()}};
            entry["content"] = std::move(content);
            if (!error.empty()) entry["error"] = error;
            files.push_back(std::move(entry));
        }
        if (kind == Kind::Archive && error.empty()) {
            const auto archive = formats::read_archive(data);
            for (const auto& entry : archive->entries) {
                const auto entry_name = entry.name.empty() ? names(entry.id) : utf8(entry.name);
                const auto inner = formats::read_entry(data, *archive, entry);
                if (inner) {
                    look_at(name + "//" + entry_name, *inner, true, keep);
                } else {
                    ++tally.failed;
                    failures.push_back({{"file", name + "//" + entry_name}, {"error", inner.error()}});
                }
            }
        }
        if (!error.empty()) {
            ++tally.failed;
            failures.push_back({{"file", name}, {"error", error}});
        }
    }
};
} // namespace

int main(int argc, char** argv) {
    const Program program{"xmen-asset-info",
                          "Identifies the files of the game, reads each one completely and counts what could be read.",
                          "FILE|FOLDER...",
                          "",
                          {{"--list", "", "also show every file and archive entry"}}};
    const auto arguments = parse_arguments(program, argc, argv);
    if (!arguments) return arguments.error();
    const auto files = collect_files(arguments->inputs);
    if (!files) {
        std::cerr << files.error() << '\n';
        return 1;
    }
    Survey survey;
    for (const auto& path : *files) {
        const auto file = MappedFile::open(path);
        if (file) survey.look_at(path.string(), file->bytes(), false, arguments->options.contains("--list"));
        else survey.failures.push_back({{"file", path.string()}, {"error", file.error()}});
    }
    json result{{"kinds", json::array()}};
    for (const auto& [kind, tally] : survey.kinds) {
        const auto all = tally.files + tally.entries;
        result["kinds"].push_back({{"kind", kind_name(kind)}, {"files", tally.files}, {"in_archives", tally.entries}, {"bytes", tally.bytes},
                                   {"read", has_parser(kind) ? json(all - tally.failed) : json()}, {"failed", has_parser(kind) ? json(tally.failed) : json()}});
    }
    if (!survey.files.empty()) result["files"] = std::move(survey.files);
    result["failures"] = survey.failures;
    print(result, arguments->as_json);
    return survey.failures.empty() ? 0 : 1;
}
