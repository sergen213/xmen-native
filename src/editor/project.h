#pragma once
// A mod in the making: a folder of the user with project.json, the user's own pictures and models, and nothing of the game.
// The changes are a list; the files of the mod are made from it and the user's installation.
#include "editor/library.h"
#include "editor/write.h"

#include <functional>
#include <nlohmann/json.hpp>
#include <set>

namespace xmn::editor {
using json = nlohmann::ordered_json;

enum class EditKind {
    XmlValue,        // one attribute of an element
    XmlText,         // a whole .xml, kept in the project
    Texture,         // other pixels
    Material,        // colour or texture of a material
    Instance, InstanceCopy, InstanceRemove,
    Light, LightCopy, LightRemove,
    Point,           // cameras, spawn points and other places
    Particle,        // place of a particle system
    Model,           // a new model in a scene
    File,            // the user's file in place of one of the game
};
std::string_view kind_name(EditKind);

struct Edit {
    EditKind kind = EditKind::XmlValue;
    std::string file;    // path in the installation; Model: the .zit of the scene
    Target target;       // object, light, texture, ...
    std::string label;   // its name, to show
    std::string element; // XmlValue: see selectors()
    std::string name;    // XmlValue: the attribute; copies and models: the new name
    std::string value;   // XmlValue: the new text; Texture, Model, File, XmlText: the file below the project folder
    std::string before;  // XmlValue: the text of the game, to show
    std::string collision; // Model: empty, "box" or "hull"
    std::optional<Vec3> position, direction;
    std::optional<Quat> rotation;
    std::optional<float> scale, inner_angle, outer_angle, range, strength;
    std::optional<std::uint32_t> color, texture;

    bool same_place(const Edit&) const; // the later one replaces the earlier one
    bool operator==(const Edit&) const;
};
json to_json(const Edit&);
Result<Edit> edit_from_json(const json&);

struct ProjectState {
    std::string id = "my-mod", name = "My mod", version = "1.0", author, description;
    std::string level; // last opened, "Alk.AlkWOB"
    std::vector<Edit> edits;
    bool operator==(const ProjectState&) const = default;
};

class Project {
public:
    // The folder must not lie in the installation. An existing project is not overwritten.
    static Result<std::unique_ptr<Project>> create(const fs::path& folder, const ProjectState&, const Library*);
    // Takes the autosaved state when it is newer than the saved one; recovered() tells.
    static Result<std::unique_ptr<Project>> open(const fs::path& folder);

    const fs::path& folder() const { return folder_; }
    const ProjectState& state() const { return state_; }
    bool recovered() const { return recovered_; }
    void discard_recovery();                           // back to the saved state

    // One step. Steps with the same gesture (not 0), such as those of one drag, become one.
    void change(std::string text, const std::function<void(ProjectState&)>&, int gesture = 0);
    static int new_gesture();
    void put(std::string text, Edit, int gesture = 0); // adds, or replaces the edit of the same place
    void take(const Edit&);                            // removes it
    const Edit* find(const Edit& same_place) const;
    bool undo();
    bool redo();
    bool can_undo() const { return !past_.empty(); }
    bool can_redo() const { return !future_.empty(); }
    std::string undo_text() const { return past_.empty() ? "" : past_.back().text; }
    std::string redo_text() const { return future_.empty() ? "" : future_.back().text; }
    std::uint64_t revision() const { return revision_; } // changes with every change of the state

    // The level to start when the mod is tested; no change of the mod, so it is neither undone nor asked about.
    void note_level(const std::string& name) { state_.level = saved_.level = name; }
    bool modified() const { return !(state_ == saved_); }
    std::string save();                                // empty, or the error; like the next two
    std::string autosave();                            // only when something has changed since the last one
    // Copies a file of the user into the project and returns its path below the folder.
    Result<std::string> import_file(const fs::path& from);
    Result<std::string> write_file(std::string_view name, std::string_view content);

private:
    struct Step { std::string text; ProjectState state; int gesture = 0; }; // the state before the step, or after it in future_
    fs::path folder_;
    ProjectState state_, saved_;
    std::vector<Step> past_, future_;
    std::uint64_t revision_ = 1, autosaved_ = 1;
    bool recovered_ = false;
};
constexpr std::size_t max_undo = 500;

// ---- from changes to files -----------------------------------------------------------------------------------------
// Names the elements of a document: Menu[Name=Scoring] > Variable[Name=Class1]. Equal ones get #2, #3.
std::vector<std::string> selectors(const std::vector<formats::XmlNode>&);
// The same for people, without the kinds of the elements: "Wolverine > GroundState > RunSpeedMax".
std::string readable_selector(std::string_view selector);
inline std::string_view last_part(std::string_view selector) {
    const auto at = selector.rfind(" > ");
    return at == selector.npos ? selector : selector.substr(at + 3);
}
std::string to_text(const std::vector<formats::XmlNode>&); // as an XML document

// Files of the installation with the changes of a project. Results are kept until the changes that concern them differ.
class Overlay {
public:
    Overlay(const Library& library, fs::path project_folder) : library_(library), folder_(std::move(project_folder)) {}
    void set(const std::vector<Edit>& edits) { edits_ = edits; }
    // Never null: the original where nothing is changed. Errors are those of the first change that cannot be made.
    Result<Data> load(std::string_view path);
    bool changes(std::string_view path) const;
    std::set<std::string> changed_files() const; // archives count as a whole; .xbf with their .xml
    std::string fingerprint(std::string_view path) const; // equal while nothing concerns the file differently

private:
    std::vector<const Edit*> edits_of(std::string_view path) const;
    Result<Data> build(std::string_view path, const std::vector<const Edit*>&);
    Result<std::vector<formats::Picture>> picture(const std::string& file, formats::PixelFormat, bool keep_format);
    std::string add_models(std::string_view path, const std::vector<const Edit*>&, Blob& file);

    const Library& library_;
    fs::path folder_;
    std::vector<Edit> edits_;
    struct Cached { std::string fingerprint; Data data; };
    std::map<std::string, Cached> cache_;
    std::map<std::string, std::pair<fs::file_time_type, std::vector<formats::Picture>>> pictures_;
};
// The three files of a scene that a new model goes into: textures, geometry, instances.
Result<std::array<std::string, 3>> scene_files(const Library&, std::string_view zit);

struct Problem {
    bool error = false; // the mod cannot be built or would not work
    std::string file, text;
};
std::vector<Problem> validate(const Library&, const Project&);
// A finished mod: its description and every file in it. The library may be null; then files are only read by themselves.
std::vector<Problem> validate_mod(const fs::path& folder, const Library*);

// Writes mod.json and files/... into an empty or new folder, or a .zip. Returns the paths of the files in the mod.
Result<std::vector<std::string>> export_mod(const Library&, const Project&, const fs::path& to);
std::string write_zip(const fs::path& to, const std::vector<std::pair<std::string, Blob>>& files);
} // namespace xmn::editor
