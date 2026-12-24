#pragma once
// The window of the editor: files on the left, what is open in the middle, details and changes on the right.
#include "editor/cli.h"
#include "editor/project.h"
#include "editor/renderer.h"

#include <deque>
#include <future>
#include <imgui.h>
#include <memory>
#include <mutex>

struct SDL_Window;

namespace xmn::editor {
class App;

// Something that is open. All drawing happens between begin_frame and end_frame of the device.
class Tab {
public:
    Tab(std::string title, std::string path) : title(std::move(title)), path(std::move(path)) {}
    virtual ~Tab() = default;
    virtual void draw(App&) = 0;   // the middle
    virtual void side(App&) {}     // the details on the right
    virtual void changed(App&) {}  // the changes of the project differ, or another project is open
    virtual bool ready() const { return true; }
    const std::string title, path;
    Kind kind = Kind::Unknown;     // as what the file was opened
    bool open = true;
};
std::unique_ptr<Tab> open_level(App&, const LevelInfo&);
std::unique_ptr<Tab> open_model(App&, const Library::Item&);
std::unique_ptr<Tab> open_pictures(App&, const Library::Item&);
std::unique_ptr<Tab> open_xml(App&, const Library::Item&);
std::unique_ptr<Tab> open_sounds(App&, const Library::Item&);
std::unique_ptr<Tab> open_shader(App&, const Library::Item&);
std::unique_ptr<Tab> open_info(App&, const Library::Item&);
std::unique_ptr<Tab> open_dump(App&, const fs::path& folder);

// The game, started with the mod in folders of its own, so that saves and settings of the player stay as they are.
class GameTest {
public:
    ~GameTest() { stop(); }
    std::string start(const Library&, const Project&, const std::string& level, const Options&); // empty, or the error
    bool running();
    void stop();
    const std::string& result() const { return result_; } // of the last run that has ended

private:
    int pid_ = 0;
    std::string result_;
};

class App {
public:
    App(Renderer&, SDL_Window*, const Options&, fs::path game_dir);
    void frame();                   // between ImGui::NewFrame() and ImGui::Render()
    bool settled() const;           // nothing is being loaded; for pictures of the window
    bool wants_quit() const { return quit_; }
    void ask_quit();                // asks first when something is not saved

    Renderer& renderer() { return renderer_; }
    const Library& library() const { return *library_; }
    std::shared_ptr<const Library> shared_library() const { return library_; }
    Overlay& overlay() { return *overlay_; }
    Project* project() { return project_.get(); }
    const Options& options() const { return options_; }
    void keep_moving() { moving_ = true; } // draw the next picture at once
    bool moving() const { return moving_; }
    float unit() const { return ImGui::GetFontSize(); }

    void open(std::string_view what); // a level, a file, or a folder with a dumped frame
    void open_file(const Library::Item&);
    // Makes a change in the project. Without a project it asks for one and makes the change afterwards.
    void put(const std::string& text, Edit, int gesture = 0);
    void take_back(const Edit&);
    void test_level(const std::string& level);
    void say(std::string text, bool error = false);

    // Dialogs of the desktop; `done` runs later on this thread, and not at all when the user gives up.
    enum class Choose { File, Save, Folder };
    void choose(Choose, const char* filter_name, const char* filter, std::function<void(fs::path)> done, const std::string& name = {});

    // Shared pieces of the windows.
    bool thumbnail(gpu::Texture*, float size, const char* id);  // a button with a picture
    void show_picture(gpu::Texture*, float width, float height); // on a chequered ground
    void export_picture(const Image&, const std::string& name);

private:
    void layout();
    void menu();
    void browser();
    void changes_panel();
    void dialogs();
    void open_project(const fs::path&);
    void set_project(std::unique_ptr<Project>);
    void state_changed();
    void shortcuts();
    void add_tab(std::unique_ptr<Tab>);
    void run_check();
    void rebuild_rows();

    Renderer& renderer_;
    SDL_Window* window_;
    Options options_;
    fs::path game_dir_;
    std::future<Result<std::shared_ptr<const Library>>> loading_;
    std::shared_ptr<const Library> library_;
    std::string library_error_;
    std::unique_ptr<Overlay> overlay_;
    std::unique_ptr<Project> project_;
    std::uint64_t revision_ = 0;
    std::vector<std::unique_ptr<Tab>> tabs_;
    Tab* current_ = nullptr;
    Tab* wanted_ = nullptr;         // to be brought to the front
    std::vector<std::string> pending_open_;
    GameTest game_;
    bool game_was_running_ = false;

    // Browser
    std::string search_;
    int kind_filter_ = 0;
    struct Row { std::string label; std::int32_t item = -1; int depth = 0; bool folder = false; std::string key; };
    std::vector<Row> rows_;
    std::set<std::string> unfolded_;
    bool rows_stale_ = true;

    // Changes
    std::vector<Problem> problems_;
    std::uint64_t checked_ = 0;     // revision
    double last_autosave_ = 0;

    // Dialogs
    struct Pending { std::string text; Edit edit; int gesture; };
    std::optional<Pending> pending_edit_;
    bool ask_new_ = false, ask_quit_ = false, quit_ = false, ask_settings_ = false, ask_recovery_ = false, ask_about_ = false, ask_place_ = false;
    std::string form_folder_, form_id_ = "my-mod", form_name_ = "My mod", form_error_, form_place_;
    ProjectState form_state_;
    std::mutex answers_mutex_;
    std::deque<std::function<void()>> answers_;

    std::string message_;
    bool message_is_error_ = false;
    double message_until_ = 0;
    bool moving_ = false;
    float left_ = 0, right_ = 0, changes_ = 0;
};

// ---- small helpers for ImGui -----------------------------------------------------------------------------------------
bool input_text(const char* label, std::string&, ImGuiInputTextFlags = 0, const char* hint = nullptr);
bool input_multiline(const char* label, std::string&, ImVec2 size, ImGuiInputTextFlags = 0);
void text(std::string_view);
void text_muted(std::string_view);
void text_wrapped(std::string_view);
void tip(const char*);                          // for the item before
bool row(const char* name);                     // begins a line of a two-column table
void row(const char* name, std::string_view value);
bool begin_rows(const char* id);
void json_view(const json&, const char* name, int depth = 0); // tables for lists, trees for the rest
Vec3 to_degrees(const Quat&);                   // turns around x, then y, then z
Quat from_degrees(const Vec3&);
ImVec4 color4(std::uint32_t rgba);
std::uint32_t from_color4(const float*);
inline ImTextureRef image_of(gpu::Texture* t) { return ImTextureRef(ImTextureID(reinterpret_cast<std::uintptr_t>(t))); }
} // namespace xmn::editor
