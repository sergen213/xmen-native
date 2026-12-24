#pragma once
#include "common/describe.h"
#include "formats/audio.h"
#include "formats/image.h"
#include "formats/mesh.h"

#include <set>

namespace xmn::tools {
// Creates files below one folder. Names from the game's files become safe file names, a second file of the same name gets a number.
class Exporter {
public:
    explicit Exporter(fs::path folder) : folder_(std::move(folder)) {}

    // All return an empty text or the error.
    std::string write(std::string_view name, std::string_view extension, Bytes data);
    std::string write_text(std::string_view name, std::string_view extension, std::string_view text);
    std::string write_png(std::string_view name, const formats::Picture&);
    std::string write_wav(std::string_view name, const formats::Sound&, Bytes bank);

    std::size_t count() const { return used_.size(); }

private:
    fs::path folder_;
    std::set<std::string> used_;
};

std::vector<std::uint8_t> encode_png(const formats::Image&);

// Wavefront OBJ text with the y axis up. Models can share one file; the placement moves them into the world.
class ObjWriter {
public:
    void add(std::string_view name, const formats::Mesh&, const std::function<std::string(std::size_t slot)>& material, const formats::Instance* placement = nullptr);
    const std::string& text() const { return text_; }

private:
    std::string text_ = "# X-Men: The Official Game, exported with xmen-native. Not for redistribution.\n";
    std::size_t positions_ = 0, uvs_ = 0, normals_ = 0;
};
formats::Vec3 rotate(const formats::Quat&, const formats::Vec3&);

// The file name that Exporter gives to a name.
std::string safe_name(std::string_view name);

// Writes the pictures, models, sounds or raw parts that the resource holds.
std::string export_resource(Kind, Bytes, const Names&, std::string_view name, Exporter&);

// The whole work of an inspector for certain kinds of files: describe each input and export it when asked to. With one input the
// files land in the export folder, with several each input gets a folder below it.
int run_inspector(const Arguments&, std::initializer_list<Kind> accepted);
} // namespace xmn::tools
