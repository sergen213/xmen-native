#pragma once
#include "common/tool.h"

namespace xmn::tools {
enum class Kind {
    Unknown, Archive, Texture, Bitmap, Xpr, RawScreen, Tga, Geometry, Instances, Character, Animation, Blend, Navigation, SceneData, Scene,
    Index, Xbf, Xml, Strings, Sound, Movie, UiLibrary, UiPackage, Font, Save, EmptyForm,
    // Known, but no parser reads them:
    Sqlite, Havok, ShaderCache, Text, Foreign
};
std::string_view kind_name(Kind);
bool has_parser(Kind);

// By content first; the extension decides only where the content cannot.
Kind identify(Bytes, const fs::path& name);

// Names for the hashes that the files use instead of names.
class Names {
public:
    Names(); // the type names of the engine
    void add(std::string_view name);
    // Takes the names of the .zix files in the same folder.
    void add_folder_of(const fs::path& file);
    std::string operator()(std::uint32_t id) const; // the name, or 0x...

private:
    std::map<std::uint32_t, std::string> names_;
    std::vector<fs::path> folders_;
};

// What a resource contains. Detail adds the list of its parts. An error means that the parser refused the data.
Result<json> describe(Kind, Bytes, const Names&, bool detail);
// The main action of the inspectors: identify, check that the tool is responsible for the kind, describe.
Result<json> inspect(const fs::path& path, Bytes data, std::initializer_list<Kind> accepted, bool detail);

json to_json(const formats::Vec3&);
json to_json(const formats::Quat&);
} // namespace xmn::tools
