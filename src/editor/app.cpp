#include "editor/app.h"

#include "common/export.h"
#include "core/paths.h"
#include "editor/picture.h"
#include "version.h"

#include <SDL3/SDL.h>
#include <algorithm>

namespace xmn::editor {
namespace {
struct Filter { const char* name; std::vector<Kind> kinds; };
const Filter filters[] = {
    {"All files", {}},
    {"Levels and scenes", {Kind::Scene}},
    {"Models", {Kind::Geometry, Kind::Character}},
    {"Animations", {Kind::Animation, Kind::Blend}},
    {"Pictures", {Kind::Texture, Kind::Bitmap, Kind::Xpr, Kind::RawScreen, Kind::Tga}},
    {"Interface", {Kind::UiLibrary, Kind::UiPackage, Kind::Font}},
    {"Values and XML", {Kind::Xml, Kind::Xbf}},
    {"Sounds", {Kind::Sound}},
    {"Movies", {Kind::Movie}},
    {"Texts", {Kind::Strings, Kind::Text, Kind::Index}},
    {"Saved games", {Kind::Save}},
    {"Scene data", {Kind::SceneData, Kind::Instances, Kind::Navigation}},
};
bool is_shader(std::string_view path) { return normal_path(path).starts_with("shaders/"); }
const char* symbol_of(Kind k) {
    switch (k) {
    case Kind::Scene: return "SCN";
    case Kind::Geometry:
    case Kind::Character: return "3D ";
    case Kind::Animation: return "ANI";
    case Kind::Texture:
    case Kind::Bitmap:
    case Kind::Xpr:
    case Kind::RawScreen:
    case Kind::Tga: return "PIC";
    case Kind::UiLibrary:
    case Kind::UiPackage: return "UI ";
    case Kind::Xml:
    case Kind::Xbf: return "XML";
    case Kind::Sound: return "SND";
    case Kind::Movie: return "MOV";
    case Kind::Archive: return "ZAL";
    case Kind::Save: return "SAV";
    default: return "   ";
    }
}
void tooltip_disabled(const char* why) {
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", why);
}
} // namespace

App::App(Renderer& renderer, SDL_Window* window, const Options& options, fs::path game_dir)
    : renderer_(renderer), window_(window), options_(options), game_dir_(std::move(game_dir)), pending_open_(options.open) {
    if (!game_dir_.empty()) loading_ = std::async(std::launch::async, [dir = game_dir_] { return Library::open(dir); });
    else library_error_ = "No installation of the game was found.";
    if (!options.project.empty()) open_project(options.project);
    form_state_ = {};
    const char* home = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS);
    form_folder_ = (fs::path(home ? home : ".") / "X-Men mods" / "my-mod").string();
}

bool App::settled() const {
    return !loading_.valid() && pending_open_.empty() && std::ranges::all_of(tabs_, [](const auto& t) { return t->ready(); });
}

void App::say(std::string message, bool error) {
    message_ = std::move(message);
    message_is_error_ = error;
    message_until_ = ImGui::GetTime() + (error ? 12 : 6);
}

// ---- opening ---------------------------------------------------------------------------------------------------------
void App::add_tab(std::unique_ptr<Tab> tab) {
    wanted_ = tab.get();
    tabs_.push_back(std::move(tab));
}

void App::open(std::string_view what) {
    if (!library_) {
        pending_open_.emplace_back(what);
        return;
    }
    std::error_code ignored;
    if (fs::is_regular_file(fs::path(what) / "frame.json", ignored)) return add_tab(open_dump(*this, fs::path(what)));
    if (const auto* level = library_->find_level(what)) {
        for (const auto& t : tabs_)
            if (t->title == level->name) {
                wanted_ = t.get();
                return;
            }
        add_tab(open_level(*this, *level));
        if (project_ && project_->state().level != level->name) project_->change("Open " + level->name, [&](ProjectState& s) { s.level = level->name; });
        return;
    }
    if (const auto* item = library_->find(what)) return open_file(*item);
    say(std::string(what) + " is neither a level nor a file of the game.", true);
}

void App::open_file(const Library::Item& item) {
    for (const auto& t : tabs_)
        if (t->path == item.path && t->kind == item.kind) {
            wanted_ = t.get();
            return;
        }
    if (item.kind == Kind::Archive) {
        unfolded_.insert(normal_path(item.path));
        rows_stale_ = true;
        return;
    }
    std::unique_ptr<Tab> tab;
    if (is_shader(item.path)) tab = open_shader(*this, item);
    else switch (item.kind) {
        case Kind::Geometry:
        case Kind::Character:
        case Kind::Scene: tab = open_model(*this, item); break;
        case Kind::Texture:
        case Kind::Bitmap:
        case Kind::Xpr:
        case Kind::RawScreen:
        case Kind::Tga:
        case Kind::UiLibrary:
        case Kind::UiPackage: tab = open_pictures(*this, item); break;
        case Kind::Xml:
        case Kind::Xbf: tab = open_xml(*this, item); break;
        case Kind::Sound: tab = open_sounds(*this, item); break;
        default: tab = open_info(*this, item); break;
        }
    tab->kind = item.kind;
    add_tab(std::move(tab));
}

// ---- project ---------------------------------------------------------------------------------------------------------
void App::open_project(const fs::path& folder) {
    auto project = Project::open(folder);
    if (!project) return say(project.error(), true);
    ask_recovery_ = (*project)->recovered();
    set_project(std::move(*project));
}

void App::set_project(std::unique_ptr<Project> project) {
    project_ = std::move(project);
    revision_ = 0;
    problems_.clear();
    checked_ = 0;
    overlay_.reset();
    state_changed();
    if (project_ && !project_->state().level.empty() && tabs_.empty() && options_.open.empty()) open(project_->state().level);
}

void App::state_changed() {
    if (!library_) return;
    if (!overlay_) overlay_ = std::make_unique<Overlay>(*library_, project_ ? project_->folder() : fs::path());
    const std::uint64_t now = project_ ? project_->revision() : 1;
    if (now == revision_) return;
    revision_ = now;
    overlay_->set(project_ ? project_->state().edits : std::vector<Edit>{});
    for (const auto& t : tabs_) t->changed(*this);
}

void App::put(const std::string& what, Edit edit, int gesture) {
    if (!project_) {
        pending_edit_ = Pending{what, std::move(edit), gesture};
        ask_new_ = true;
        return;
    }
    // Something that the project added is changed where it was added.
    if (edit.kind == EditKind::Instance || edit.kind == EditKind::Light) {
        const Edit* made = nullptr;
        for (const auto& e : project_->state().edits) {
            const bool copy = (e.kind == EditKind::InstanceCopy && edit.kind == EditKind::Instance) || (e.kind == EditKind::LightCopy && edit.kind == EditKind::Light);
            if (copy && normal_path(e.file) == normal_path(edit.file) && formats::name_hash(e.name) == edit.target.id) made = &e;
            if (e.kind == EditKind::Model && edit.kind == EditKind::Instance && formats::name_hash(e.name) == edit.target.id && folder_part(normal_path(e.file)) == folder_part(normal_path(edit.file))) made = &e;
        }
        if (made) {
            Edit next = *made;
            if (edit.position) next.position = edit.position;
            if (edit.rotation) next.rotation = edit.rotation;
            if (edit.direction) next.direction = edit.direction;
            if (edit.inner_angle) next.inner_angle = edit.inner_angle;
            if (edit.outer_angle) next.outer_angle = edit.outer_angle;
            if (edit.range) next.range = edit.range;
            if (edit.strength) next.strength = edit.strength;
            if (edit.color) next.color = edit.color;
            project_->put(what, std::move(next), gesture);
            return;
        }
    }
    // What an earlier change of the same thing said stays, unless this one says it anew.
    if (const Edit* old = project_->find(edit); old && edit.kind != EditKind::XmlValue) {
        const auto keep = [](auto& now, const auto& before) {
            if (!now) now = before;
        };
        keep(edit.position, old->position), keep(edit.rotation, old->rotation), keep(edit.direction, old->direction), keep(edit.scale, old->scale);
        keep(edit.inner_angle, old->inner_angle), keep(edit.outer_angle, old->outer_angle), keep(edit.range, old->range), keep(edit.strength, old->strength), keep(edit.color, old->color), keep(edit.texture, old->texture);
    }
    project_->put(what, std::move(edit), gesture);
}

void App::take_back(const Edit& edit) {
    if (project_) project_->take(edit);
}

void App::ask_quit() {
    if (project_ && project_->modified()) ask_quit_ = true;
    else quit_ = true;
}

void App::run_check() {
    if (!project_ || !library_) return;
    problems_ = validate(*library_, *project_);
    checked_ = project_->revision();
}

void App::test_level(const std::string& level) {
    if (!project_ || !library_) return say("A test needs a project with at least one change.", true);
    run_check();
    if (std::ranges::any_of(problems_, &Problem::error)) return say("The mod has mistakes; see the list of changes.", true);
    if (const auto error = game_.start(*library_, *project_, level, options_); !error.empty()) return say(error, true);
    game_was_running_ = true;
    say("The game starts with this mod in " + level + ". Saves and settings are separate from yours.");
}

// ---- dialogs of the desktop ------------------------------------------------------------------------------------------
void App::choose(Choose kind, const char* filter_name, const char* filter, std::function<void(fs::path)> done, const std::string& name) {
    struct Call { App* app; std::function<void(fs::path)> done; std::string filter_name, filter, name; SDL_DialogFileFilter entry; };
    auto* call = new Call{this, std::move(done), filter_name ? filter_name : "", filter ? filter : "", name, {}};
    call->entry = {call->filter_name.c_str(), call->filter.c_str()};
    const auto answer = [](void* user, const char* const* files, int) { // on any thread
        const std::unique_ptr<Call> c(static_cast<Call*>(user));
        std::function<void()> f;
        if (!files) f = [app = c->app, error = std::string(SDL_GetError())] { app->say("The dialog did not open: " + error, true); };
        else if (*files) f = [done = c->done, path = fs::path(*files)] { done(path); };
        else return;
        const std::lock_guard lock(c->app->answers_mutex_);
        c->app->answers_.push_back(std::move(f));
    };
    const int filters_count = call->filter.empty() ? 0 : 1;
    if (kind == Choose::File) SDL_ShowOpenFileDialog(answer, call, window_, &call->entry, filters_count, nullptr, false);
    else if (kind == Choose::Save) SDL_ShowSaveFileDialog(answer, call, window_, &call->entry, filters_count, call->name.empty() ? nullptr : call->name.c_str());
    else SDL_ShowOpenFolderDialog(answer, call, window_, nullptr, false);
}

void App::export_picture(const Image& image, const std::string& name) {
    choose(Choose::Save, "PNG picture", "png", [this, image](fs::path to) {
        if (to.extension().empty()) to += ".png";
        std::error_code ignored;
        if (library_ && fs::weakly_canonical(to, ignored).string().starts_with(library_->root().string() + "/")) return say("The folder of the game is never written.", true);
        const auto error = save_png(image, to);
        say(error.empty() ? "Saved " + to.string() : error, !error.empty());
    }, tools::safe_name(name) + ".png");
}

// ---- shared pieces ---------------------------------------------------------------------------------------------------
bool App::thumbnail(gpu::Texture* t, float size, const char* id) {
    if (!t) return ImGui::Button(id, {size, size});
    const float w = float(t->desc().width), h = float(t->desc().height), k = size / std::max(w, h);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const bool pressed = ImGui::InvisibleButton(id, {size, size});
    ImDrawList* list = ImGui::GetWindowDrawList();
    list->AddRectFilled(at, {at.x + size, at.y + size}, ImGui::GetColorU32(ImGui::IsItemHovered() ? ImGuiCol_ButtonHovered : ImGuiCol_FrameBg), 3);
    const ImVec2 from{at.x + (size - w * k) / 2, at.y + (size - h * k) / 2};
    list->AddImage(image_of(t), from, {from.x + w * k, from.y + h * k});
    return pressed;
}

void App::show_picture(gpu::Texture* t, float width, float height) {
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImDrawList* list = ImGui::GetWindowDrawList();
    const float cell = unit() * 0.75f;
    list->PushClipRect(at, {at.x + width, at.y + height}, true);
    list->AddRectFilled(at, {at.x + width, at.y + height}, IM_COL32(70, 74, 80, 255));
    const ImVec2 low = list->GetClipRectMin(), high = list->GetClipRectMax();
    for (int y = int((low.y - at.y) / cell); at.y + float(y) * cell < high.y; ++y)
        for (int x = int((low.x - at.x) / cell); at.x + float(x) * cell < high.x; ++x)
            if ((x + y) % 2) list->AddRectFilled({at.x + float(x) * cell, at.y + float(y) * cell}, {at.x + float(x + 1) * cell, at.y + float(y + 1) * cell}, IM_COL32(100, 105, 112, 255));
    list->PopClipRect();
    ImGui::Image(image_of(t), {width, height});
}

// ---- one picture of the window ---------------------------------------------------------------------------------------
void App::frame() {
    moving_ = game_.running();
    if (loading_.valid() && loading_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        auto result = loading_.get();
        if (result) {
            library_ = std::move(*result);
            library_error_.clear();
            overlay_.reset();
            revision_ = 0;
            rows_stale_ = true;
        } else {
            library_error_ = result.error();
        }
    }
    {
        std::deque<std::function<void()>> answers;
        {
            const std::lock_guard lock(answers_mutex_);
            answers.swap(answers_);
        }
        for (const auto& f : answers) f();
    }
    state_changed();
    if (library_) {
        for (const auto& what : std::exchange(pending_open_, {})) open(what);
        if (project_ && tabs_.empty() && options_.open.empty() && ImGui::GetFrameCount() < 4 && !project_->state().level.empty()) open(project_->state().level);
    }
    if (project_ && ImGui::GetTime() - last_autosave_ > 5) {
        last_autosave_ = ImGui::GetTime();
        if (const auto error = project_->autosave(); !error.empty()) say(error, true);
    }
    if (project_ && checked_ != project_->revision() && !ImGui::IsAnyItemActive()) run_check();
    if (game_was_running_ && !game_.running()) {
        game_was_running_ = false;
        say(game_.result(), !game_.result().starts_with("The game was closed"));
    }
    shortcuts();
    layout();
    dialogs();
    std::erase_if(tabs_, [&](const auto& t) {
        if (t->open) return false;
        if (current_ == t.get()) current_ = nullptr;
        if (wanted_ == t.get()) wanted_ = nullptr;
        return true;
    });
}

void App::shortcuts() {
    if (!project_ || ImGui::GetIO().WantTextInput) return;
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Z, ImGuiInputFlags_RouteGlobal)) project_->undo();
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Y, ImGuiInputFlags_RouteGlobal) || ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z, ImGuiInputFlags_RouteGlobal)) project_->redo();
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_S, ImGuiInputFlags_RouteGlobal)) {
        const auto error = project_->save();
        say(error.empty() ? "Project saved." : error, !error.empty());
    }
}

void App::menu() {
    if (!ImGui::BeginMenuBar()) return;
    if (ImGui::BeginMenu("Project")) {
        if (ImGui::MenuItem("New project...")) ask_new_ = true;
        if (ImGui::MenuItem("Open project...")) choose(Choose::Folder, nullptr, nullptr, [this](const fs::path& p) { open_project(p); });
        if (ImGui::MenuItem("Save", "Ctrl+S", false, project_ != nullptr)) {
            const auto error = project_->save();
            say(error.empty() ? "Project saved." : error, !error.empty());
        }
        if (ImGui::MenuItem("Name and description...", nullptr, false, project_ != nullptr)) form_state_ = project_->state(), ask_settings_ = true;
        ImGui::Separator();
        const auto exported = [this](const fs::path& to) {
            const auto files = export_mod(*library_, *project_, to);
            say(files ? std::format("Wrote {} files to {}. They contain parts of your copy of the game: use the mod yourself, share the project instead.", files->size(), to.string()) : files.error(), !files);
        };
        const bool ready = project_ && library_ && !project_->state().edits.empty();
        if (ImGui::MenuItem("Export mod as .zip...", nullptr, false, ready)) choose(Choose::Save, "Mod", "zip", exported, project_->state().id + ".zip");
        if (ImGui::MenuItem("Export mod as folder...", nullptr, false, ready)) choose(Choose::Folder, nullptr, nullptr, [this, exported](const fs::path& p) { exported(p / project_->state().id); });
        ImGui::Separator();
        if (ImGui::MenuItem("Close project", nullptr, false, project_ && !project_->modified())) set_project(nullptr);
        if (ImGui::MenuItem("Quit")) ask_quit();
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Edit")) {
        if (ImGui::MenuItem(("Undo " + (project_ ? project_->undo_text() : "")).c_str(), "Ctrl+Z", false, project_ && project_->can_undo())) project_->undo();
        if (ImGui::MenuItem(("Redo " + (project_ ? project_->redo_text() : "")).c_str(), "Ctrl+Y", false, project_ && project_->can_redo())) project_->redo();
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Open")) {
        if (library_ && ImGui::BeginMenu("Campaign")) {
            for (const auto& l : library_->levels())
                if (l.mission >= 0 && ImGui::MenuItem(std::format("{:2}  {}", l.mission + 1, l.name).c_str())) open(l.name);
            ImGui::EndMenu();
        }
        if (library_ && ImGui::BeginMenu("Other levels")) {
            for (const auto& l : library_->levels())
                if (l.mission < 0 && ImGui::MenuItem(l.name.c_str())) open(l.name);
            ImGui::EndMenu();
        }
        if (ImGui::MenuItem("Tuning values", nullptr, false, library_ != nullptr)) open("assets/Tuning.xml");
        if (ImGui::MenuItem("Dumped frame...")) choose(Choose::Folder, nullptr, nullptr, [this](const fs::path& p) { open(p.string()); });
        if (ImGui::MenuItem("Folder of the game...")) choose(Choose::Folder, nullptr, nullptr, [this](const fs::path& p) {
            tabs_.clear(), current_ = wanted_ = nullptr;
            library_.reset(), overlay_.reset();
            loading_ = std::async(std::launch::async, [p] { return Library::open(p); });
        });
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Help")) {
        if (ImGui::MenuItem("About and keys")) ask_about_ = true;
        ImGui::EndMenu();
    }
    const std::string name = project_ ? project_->state().name + (project_->modified() ? " *" : "") : "no project";
    ImGui::SameLine(ImGui::GetWindowWidth() - ImGui::CalcTextSize(name.c_str()).x - unit());
    text_muted(name);
    ImGui::EndMenuBar();
}

void App::rebuild_rows() {
    rows_stale_ = false;
    rows_.clear();
    const std::string wanted = lower(search_);
    const auto& kinds = filters[kind_filter_].kinds;
    const auto& items = library_->items();
    const bool flat = !wanted.empty() || !kinds.empty();
    if (flat) {
        for (std::size_t i = 0; i < items.size(); ++i) {
            if (!kinds.empty() && !std::ranges::contains(kinds, items[i].kind)) continue;
            if (!wanted.empty() && normal_path(items[i].path).find(wanted) == std::string::npos) continue;
            rows_.push_back({items[i].path, std::int32_t(i), 0, false, {}});
        }
        return;
    }
    // Folders come before files; the items are sorted by path already.
    const auto add = [&](const auto& self, std::size_t from, std::size_t to, std::size_t prefix, int depth) -> void {
        for (const bool folders : {true, false})
            for (std::size_t i = from; i < to;) {
                const std::string& path = items[i].path;
                const auto slash = items[i].archive < 0 ? path.find('/', prefix) : path.npos;
                if (slash != path.npos) {
                    const std::string folder = normal_path(path.substr(0, slash + 1));
                    std::size_t end = i;
                    while (end < to && normal_path(items[end].path).starts_with(folder)) ++end;
                    if (folders) {
                        rows_.push_back({path.substr(prefix, slash - prefix), -1, depth, true, folder});
                        if (unfolded_.contains(folder)) self(self, i, end, slash + 1, depth + 1);
                    }
                    i = end;
                    continue;
                }
                std::size_t end = i + 1;
                while (end < to && items[end].archive == std::int32_t(i)) ++end;
                if (!folders) {
                    const bool archive = end > i + 1;
                    const std::string key = normal_path(path);
                    rows_.push_back({path.substr(prefix), std::int32_t(i), depth, archive, archive ? key : ""});
                    if (archive && unfolded_.contains(key))
                        for (std::size_t e = i + 1; e < end; ++e) rows_.push_back({leaf_part(items[e].path), std::int32_t(e), depth + 1, false, {}});
                }
                i = end;
            }
    };
    add(add, 0, items.size(), 0, 0);
}

void App::browser() {
    if (!library_) {
        text_wrapped(loading_.valid() ? "Reading the installation..." : library_error_);
        if (!loading_.valid() && ImGui::Button("Choose the folder of the game...")) choose(Choose::Folder, nullptr, nullptr, [this](const fs::path& p) { loading_ = std::async(std::launch::async, [p] { return Library::open(p); }); });
        return;
    }
    if (!ImGui::BeginTabBar("left")) return;
    if (ImGui::BeginTabItem("Levels")) {
        if (ImGui::BeginChild("levels")) {
            const auto group = [&](const char* title, int low, int high) {
                ImGui::SeparatorText(title);
                for (const auto& l : library_->levels()) {
                    if (l.mission < low || l.mission > high) continue;
                    const bool here = current_ && current_->title == l.name;
                    if (ImGui::Selectable(low == 0 ? std::format("{:2}  {}", l.mission + 1, l.name).c_str() : l.name.c_str(), here)) open(l.name);
                }
            };
            group("Campaign", 0, 27);
            group("Danger Room", 28, 30);
            group("Not reached by the menus", -1, -1);
        }
        ImGui::EndChild();
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Files")) {
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (input_text("##search", search_, 0, "Search names")) rows_stale_ = true;
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::BeginCombo("##kind", filters[kind_filter_].name, ImGuiComboFlags_HeightLargest)) {
            for (int i = 0; i < int(std::size(filters)); ++i)
                if (ImGui::Selectable(filters[i].name, i == kind_filter_)) kind_filter_ = i, rows_stale_ = true;
            ImGui::EndCombo();
        }
        if (rows_stale_) rebuild_rows();
        if (rows_.empty()) text_muted("Nothing has this name.");
        if (ImGui::BeginChild("files", {0, 0}, 0, ImGuiWindowFlags_HorizontalScrollbar)) {
            ImGuiListClipper clip;
            clip.Begin(int(rows_.size()));
            std::string toggled;
            const Library::Item* opened = nullptr;
            while (clip.Step())
                for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
                    const Row& r = rows_[std::size_t(i)];
                    const Library::Item* item = r.item < 0 ? nullptr : &library_->items()[std::size_t(r.item)];
                    ImGui::PushID(i);
                    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + float(r.depth) * unit() * 0.9f);
                    const bool changed = item && project_ && !project_->state().edits.empty() && overlay_ && overlay_->changes(item->path);
                    if (changed) ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(243, 191, 92, 255));
                    const std::string label = r.folder ? (unfolded_.contains(r.key) ? "- " : "+ ") + r.label : std::string(item ? symbol_of(item->kind) : "") + " " + r.label;
                    if (ImGui::Selectable(label.c_str(), item && current_ && current_->path == item->path)) {
                        if (r.folder) toggled = r.key;
                        else opened = item;
                    }
                    if (changed) ImGui::PopStyleColor();
                    if (item) tip(std::format("{}\n{}, {} bytes", item->path, tools::kind_name(item->kind), item->size).c_str());
                    ImGui::PopID();
                }
            if (!toggled.empty()) {
                if (!unfolded_.erase(toggled)) unfolded_.insert(toggled);
                rows_stale_ = true;
            }
            if (opened) open_file(*opened);
        }
        ImGui::EndChild();
        ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
}

void App::changes_panel() {
    if (!project_) {
        ImGui::SeparatorText("Changes");
        text_wrapped("You are only looking. The first change asks for a project folder of yours; the game itself is never changed.");
        if (ImGui::Button("New project...")) ask_new_ = true;
        ImGui::SameLine();
        if (ImGui::Button("Open project...")) choose(Choose::Folder, nullptr, nullptr, [this](const fs::path& p) { open_project(p); });
        return;
    }
    const auto& edits = project_->state().edits;
    ImGui::SeparatorText(std::format("Changes ({})", edits.size()).c_str());
    ImGui::BeginDisabled(!project_->can_undo());
    if (ImGui::Button("Undo")) project_->undo();
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!project_->can_redo());
    if (ImGui::Button("Redo")) project_->redo();
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (game_.running()) {
        if (ImGui::Button("Stop the game")) game_.stop();
    } else {
        const auto* level = library_ && current_ ? library_->find_level(current_->title) : nullptr;
        const std::string name = level ? level->name : project_->state().level;
        ImGui::BeginDisabled(name.empty() || edits.empty() || !library_);
        if (ImGui::Button("Test in game")) test_level(name);
        ImGui::EndDisabled();
        if (name.empty()) tooltip_disabled("Open a level first.");
        else if (edits.empty()) tooltip_disabled("The project changes nothing yet.");
        else tooltip_disabled(("Starts " + name + " with this mod.").c_str());
    }
    if (ImGui::BeginChild("edits")) {
        for (const auto& p : problems_) {
            ImGui::PushStyleColor(ImGuiCol_Text, p.error ? IM_COL32(255, 145, 125, 255) : IM_COL32(240, 189, 90, 255));
            text_wrapped((p.file.empty() ? "" : leaf_part(p.file) + ": ") + p.text);
            ImGui::PopStyleColor();
        }
        std::optional<Edit> back;
        std::string show;
        for (std::size_t i = 0; i < edits.size(); ++i) {
            const Edit& e = edits[i];
            ImGui::PushID(int(i));
            const std::string label = e.label.empty() ? (e.name.empty() ? leaf_part(e.file) : e.name) : e.label;
            if (ImGui::SmallButton("x")) back = e;
            tip("Take this change back");
            ImGui::SameLine();
            if (ImGui::Selectable(std::format("{}  {}{}", kind_name(e.kind), tools::utf8(label), e.kind == EditKind::XmlValue ? ": " + e.before + " -> " + e.value : "").c_str())) show = e.file;
            tip((e.file + (e.element.empty() ? "" : "\n" + e.element) + (e.value.empty() || e.kind == EditKind::XmlValue ? "" : "\n" + e.value)).c_str());
            ImGui::PopID();
        }
        if (back) project_->take(*back);
        if (!show.empty()) open(show);
    }
    ImGui::EndChild();
}

void App::layout() {
    const ImGuiViewport* view = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(view->WorkPos);
    ImGui::SetNextWindowSize(view->WorkSize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::Begin("editor", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_MenuBar | ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PopStyleVar(2);
    menu();
    const float width = ImGui::GetContentRegionAvail().x, status = ImGui::GetFrameHeight(), height = ImGui::GetContentRegionAvail().y - status - ImGui::GetStyle().ItemSpacing.y;
    if (left_ <= 0) left_ = std::min(unit() * 19, width * 0.25f), right_ = std::min(unit() * 24, width * 0.3f), changes_ = height * 0.35f;
    left_ = std::clamp(left_, unit() * 8, width * 0.4f), right_ = std::clamp(right_, unit() * 10, width * 0.5f), changes_ = std::clamp(changes_, unit() * 6, height * 0.8f);
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    const auto splitter = [&](const char* id, bool vertical, float& value, float sign, float length) {
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
        ImGui::InvisibleButton(id, vertical ? ImVec2(gap, length) : ImVec2(length, gap));
        ImGui::PopStyleVar();
        if (ImGui::IsItemHovered() || ImGui::IsItemActive()) ImGui::SetMouseCursor(vertical ? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_ResizeNS);
        if (ImGui::IsItemActive()) value += sign * (vertical ? ImGui::GetIO().MouseDelta.x : ImGui::GetIO().MouseDelta.y);
    };
    if (ImGui::BeginChild("left", {left_, height}, ImGuiChildFlags_Borders)) browser();
    ImGui::EndChild();
    ImGui::SameLine(0, 0);
    splitter("left split", true, left_, 1, height);
    ImGui::SameLine(0, 0);
    if (ImGui::BeginChild("middle", {width - left_ - right_ - 2 * gap, height}, ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        if (tabs_.empty()) {
            ImGui::Dummy({0, height * 0.35f});
            const auto line = [&](const char* s) {
                ImGui::SetCursorPosX(std::max(0.f, (ImGui::GetWindowWidth() - ImGui::CalcTextSize(s).x) / 2));
                text_muted(s);
            };
            line("Choose a level or a file on the left.");
            line("The installation of the game is only read; changes go into a project of yours.");
        } else if (ImGui::BeginTabBar("tabs", ImGuiTabBarFlags_Reorderable | ImGuiTabBarFlags_FittingPolicyScroll | ImGuiTabBarFlags_TabListPopupButton)) {
            Tab* now = nullptr;
            for (std::size_t i = 0; i < tabs_.size(); ++i) { // a tab may open another one while it draws
                Tab& t = *tabs_[i];
                const ImGuiTabItemFlags flags = wanted_ == &t ? ImGuiTabItemFlags_SetSelected : 0;
                if (ImGui::BeginTabItem(std::format("{}###{}{}", t.title, t.title, t.path).c_str(), &t.open, flags)) {
                    now = &t;
                    if (wanted_ == &t) wanted_ = nullptr;
                    ImGui::PushID(&t);
                    t.draw(*this);
                    ImGui::PopID();
                    ImGui::EndTabItem();
                }
            }
            if (now) current_ = now;
            ImGui::EndTabBar();
        }
    }
    ImGui::EndChild();
    ImGui::SameLine(0, 0);
    splitter("right split", true, right_, -1, height);
    ImGui::SameLine(0, 0);
    ImGui::BeginGroup();
    if (ImGui::BeginChild("details", {right_, height - changes_ - gap}, ImGuiChildFlags_Borders))
        if (current_) {
            ImGui::PushID(current_);
            current_->side(*this);
            ImGui::PopID();
        }
    ImGui::EndChild();
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
    splitter("changes split", false, changes_, -1, right_);
    if (ImGui::BeginChild("changes", {right_, changes_}, ImGuiChildFlags_Borders)) {
        ImGui::PopStyleVar();
        changes_panel();
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::EndGroup();

    ImGui::AlignTextToFramePadding();
    if (!message_.empty() && ImGui::GetTime() < message_until_) {
        ImGui::PushStyleColor(ImGuiCol_Text, message_is_error_ ? IM_COL32(255, 145, 125, 255) : IM_COL32(111, 211, 155, 255));
        text(message_);
        ImGui::PopStyleColor();
    } else if (library_) {
        text_muted(std::format("{}  |  {} files and entries, read only  |  {}", library_->root().string(), library_->items().size(), renderer_.device().info().name));
    }
    ImGui::End();
}

void App::dialogs() {
    const auto centre = [&](float width) {
        const ImVec2 c = ImGui::GetMainViewport()->GetCenter();
        ImGui::SetNextWindowPos(c, ImGuiCond_Appearing, {0.5f, 0.5f});
        ImGui::SetNextWindowSize({unit() * width, 0}, ImGuiCond_Appearing);
    };
    const auto request = [](bool& flag, const char* name) {
        if (std::exchange(flag, false)) ImGui::OpenPopup(name);
    };
    request(ask_new_, "New project"), request(ask_quit_, "Unsaved changes"), request(ask_settings_, "Name and description"), request(ask_recovery_, "Recovered changes"), request(ask_about_, "About");
    centre(34);
    if (ImGui::BeginPopupModal("New project", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        text_wrapped("A project keeps your changes, pictures and models in a folder of yours. Nothing of the game is copied into it.");
        if (begin_rows("form")) {
            row("Name");
            if (input_text("##name", form_name_)) {
                form_id_.clear(); // small letters, digits and hyphens
                for (const char c : lower(form_name_)) form_id_ += (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ? c : '-';
                form_folder_ = (fs::path(form_folder_).parent_path() / form_id_).string();
            }
            row("Id");
            input_text("##id", form_id_);
            row("Folder");
            input_text("##folder", form_folder_);
            ImGui::EndTable();
        }
        if (ImGui::Button("Choose folder...")) choose(Choose::Folder, nullptr, nullptr, [this](const fs::path& p) { form_folder_ = (p / form_id_).string(); });
        if (!form_error_.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(255, 145, 125, 255));
            text_wrapped(form_error_);
            ImGui::PopStyleColor();
        }
        ImGui::Separator();
        if (ImGui::Button("Create")) {
            ProjectState state;
            state.id = form_id_, state.name = form_name_;
            if (current_ && library_ && library_->find_level(current_->title)) state.level = current_->title;
            auto made = Project::create(form_folder_, state, library_.get());
            if (made) {
                form_error_.clear();
                set_project(std::move(*made));
                if (pending_edit_) project_->put(pending_edit_->text, pending_edit_->edit, pending_edit_->gesture);
                pending_edit_.reset();
                ImGui::CloseCurrentPopup();
            } else {
                form_error_ = made.error();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) {
            pending_edit_.reset();
            form_error_.clear();
            for (const auto& t : tabs_) t->changed(*this);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    centre(34);
    if (ImGui::BeginPopupModal("Name and description", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (begin_rows("form")) {
            row("Name"), input_text("##name", form_state_.name);
            row("Id"), input_text("##id", form_state_.id);
            row("Version"), input_text("##version", form_state_.version);
            row("Author"), input_text("##author", form_state_.author);
            row("Description"), input_multiline("##description", form_state_.description, {-FLT_MIN, unit() * 5});
            ImGui::EndTable();
        }
        if (ImGui::Button("Apply") && project_) {
            project_->change("Name and description", [&](ProjectState& s) {
                s.name = form_state_.name, s.id = form_state_.id, s.version = form_state_.version, s.author = form_state_.author, s.description = form_state_.description;
            });
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    centre(28);
    if (ImGui::BeginPopupModal("Unsaved changes", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        text_wrapped("The project has changes that are not saved.");
        if (ImGui::Button("Save and quit")) {
            if (const auto error = project_ ? project_->save() : ""; error.empty()) quit_ = true;
            else say(error, true);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Quit without saving")) {
            quit_ = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    centre(28);
    if (ImGui::BeginPopupModal("Recovered changes", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        text_wrapped("The editor ended without saving this project. The changes that were made since are here again.");
        if (ImGui::Button("Keep them")) ImGui::CloseCurrentPopup();
        ImGui::SameLine();
        if (ImGui::Button("Back to the saved project")) {
            if (project_) project_->discard_recovery();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    centre(34);
    if (ImGui::BeginPopupModal("About", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        text("xmen-editor " XMN_VERSION " (" XMN_REVISION "), GPL-3.0-or-later");
        text_wrapped("An independent tool for your own copy of X-Men: The Official Game. It is not connected with the makers or owners of the game.");
        ImGui::SeparatorText("In a level");
        if (begin_rows("keys")) {
            for (const auto& [key, meaning] : {std::pair("Right mouse", "look around; with W A S D Q E fly, Shift is faster"), {"Middle mouse", "move sideways"}, {"Alt + left", "turn around the selected thing"},
                                               {"Wheel", "nearer, farther; while flying: speed"}, {"Left click", "select; with Ctrl add to the selection"}, {"F", "show the selected thing"}, {"1, 2", "move, rotate"},
                                               {"Ctrl+D, Delete", "copy, remove"}})
                row(key, meaning);
            ImGui::EndTable();
        }
        if (ImGui::Button("Close")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}
} // namespace xmn::editor
