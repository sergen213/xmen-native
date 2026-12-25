// XML with its values, shaders, and whatever only has a description.
#include "editor/app.h"
#include "editor/shader_text.h"
#include "shader/shader.h"

#include <charconv>

namespace xmn::editor {
using namespace formats;
namespace {
std::string text_of(Bytes data) { return {reinterpret_cast<const char*>(data.data()), data.size()}; }

// ---- XML -------------------------------------------------------------------------------------------------------------
class XmlTab final : public Tab {
public:
    XmlTab(App& app, const Library::Item& item) : Tab(leaf_part(item.path), item.path) {
        // The .xbf is the compiled form of the .xml; only the .xml has the names.
        xml_ = item.path.substr(0, item.path.rfind('.')) + ".xml";
        if (const auto* x = app.library().find(xml_)) xml_ = x->path;
        else xml_.clear();
        read(app);
    }
    void changed(App& app) override {
        if (app.overlay().fingerprint(xml_.empty() ? path : xml_) != mark_) read(app);
    }

    void draw(App& app) override {
        if (!error_.empty()) text_wrapped(error_);
        if (ImGui::BeginTabBar("views")) {
            if (!nodes_.empty() && ImGui::BeginTabItem("Values")) {
                values(app);
                ImGui::EndTabItem();
            }
            if (!xml_.empty() && ImGui::BeginTabItem("Text")) {
                source(app);
                ImGui::EndTabItem();
            }
            if (!compiled_.empty() && ImGui::BeginTabItem("Compiled")) {
                text_muted("The compiled .xbf. Names are only numbers there; known ones are written out.");
                if (ImGui::BeginChild("compiled", {0, 0}, 0, ImGuiWindowFlags_HorizontalScrollbar)) {
                    ImGuiListClipper clip;
                    clip.Begin(int(compiled_.size()));
                    while (clip.Step())
                        for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) text(compiled_[std::size_t(i)]);
                }
                ImGui::EndChild();
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    }

    void side(App& app) override {
        if (chosen_ >= nodes_.size()) return text_muted("Choose an element to see all its values.");
        const auto& node = nodes_[chosen_];
        ImGui::SeparatorText(node.name.c_str());
        text_wrapped(names_[chosen_]);
        if (!begin_rows("attributes")) return;
        for (std::size_t a = 0; a < node.attributes.size(); ++a) {
            row(node.attributes[a].first.c_str());
            field(app, chosen_, a);
        }
        ImGui::EndTable();
    }

private:
    void read(App& app) {
        mark_ = app.overlay().fingerprint(xml_.empty() ? path : xml_);
        nodes_.clear(), names_.clear(), compiled_.clear(), rows_.clear();
        error_.clear();
        if (!xml_.empty()) {
            const auto data = app.overlay().load(xml_);
            if (!data) {
                error_ = data.error();
                return;
            }
            text_ = text_of(data->bytes);
            typed_ = false;
            if (auto nodes = read_xml(text_)) nodes_ = std::move(*nodes), names_ = selectors(nodes_);
            else error_ = xml_ + ": " + nodes.error();
            if (const auto original = app.library().load(xml_))
                if (auto nodes = read_xml(text_of(original->bytes))) {
                    originals_.clear();
                    const auto names = selectors(*nodes);
                    for (std::size_t i = 0; i < names.size(); ++i) originals_.emplace(names[i], std::move((*nodes)[i]));
                }
        }
        const std::string xbf = (xml_.empty() ? path : xml_).substr(0, (xml_.empty() ? path : xml_).rfind('.')) + ".xbf";
        if (const auto data = app.overlay().load(xbf))
            if (const auto nodes = read_xbf(data->bytes))
                for (const auto& n : *nodes) {
                    std::string line = std::string(std::size_t{2} * n.depth, ' ') + "<" + app.library().name_of(n.name);
                    for (const auto& a : n.attributes) line += std::format(" {}=\"{}\"", app.library().name_of(a.name), tools::utf8(a.value));
                    compiled_.push_back(line + ">");
                }
    }

    // One value. It goes into the project when the field is left or Enter is pressed.
    void field(App& app, std::size_t n, std::size_t a) {
        auto& [key, value] = nodes_[n].attributes[a];
        ImGui::PushID(int(n));
        ImGui::PushID(int(a));
        const auto original = originals_.find(names_[n]);
        std::string before = value;
        bool differs = false;
        if (original != originals_.end())
            for (const auto& [k, v] : original->second.attributes)
                if (k == key) before = v, differs = v != value;
        if (differs) ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(243, 191, 92, 255));
        ImGui::SetNextItemWidth(-FLT_MIN);
        std::string typed = value;
        if (input_text("##value", editing_ == std::pair(n, a) ? edited_ : typed)) editing_ = {n, a};
        if (ImGui::IsItemActivated()) editing_ = {n, a}, edited_ = value;
        if (differs) ImGui::PopStyleColor(), tip(("In the game: " + before).c_str());
        if (ImGui::IsItemDeactivated() && editing_ == std::pair(n, a)) {
            if (edited_ != value && !ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                Edit e;
                e.kind = EditKind::XmlValue;
                e.file = xml_, e.element = names_[n], e.name = key, e.value = edited_, e.before = before;
                e.label = readable_selector(last_part(names_[n]));
                if (edited_ == before) app.take_back(e);
                else pending_ = std::move(e);
            }
            editing_ = {~std::size_t{0}, 0};
        }
        ImGui::PopID();
        ImGui::PopID();
    }

    void values(App& app) {
        ImGui::SetNextItemWidth(app.unit() * 20);
        if (input_text("##filter", filter_, 0, "Search names and values")) rows_.clear();
        const std::string wanted = lower(filter_);
        if (rows_.empty())
            for (std::size_t i = 0; i < nodes_.size(); ++i) {
                bool shown = wanted.empty() || lower(names_[i]).find(wanted) != std::string::npos;
                for (const auto& [k, v] : nodes_[i].attributes) shown |= lower(v).find(wanted) != std::string::npos;
                if (shown) rows_.push_back(i);
            }
        ImGui::SameLine();
        text_muted(std::format("{} of {} elements", rows_.size(), nodes_.size()));
        // Tuning.xml and its relatives keep one value in each element; there the value gets a column of its own.
        if (!ImGui::BeginTable("values", 3, ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable)) return;
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Element", ImGuiTableColumnFlags_WidthStretch, 0.5f), ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.2f), ImGui::TableSetupColumn("Others", ImGuiTableColumnFlags_WidthStretch, 0.3f);
        ImGui::TableHeadersRow();
        ImGuiListClipper clip;
        clip.Begin(int(rows_.size()), ImGui::GetFrameHeightWithSpacing());
        while (clip.Step())
            for (int r = clip.DisplayStart; r < clip.DisplayEnd; ++r) {
                const std::size_t n = rows_[std::size_t(r)];
                const auto& node = nodes_[n];
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::PushID(int(n));
                std::string label = std::string(std::size_t{3} * node.depth, ' ') + node.name;
                std::string others;
                std::size_t main = node.attributes.size();
                for (std::size_t a = 0; a < node.attributes.size(); ++a) {
                    const auto& [k, v] = node.attributes[a];
                    const std::string key = lower(k);
                    if (key == "name" || key == "id") label += "  " + v;
                    else if (key == "value" && main == node.attributes.size()) main = a;
                    else others += std::format("{}={}  ", k, v);
                }
                if (!wanted.empty()) label = readable_selector(names_[n]); // the elements around it are not in the list
                ImGui::AlignTextToFramePadding();
                if (ImGui::Selectable(label.c_str(), n == chosen_, ImGuiSelectableFlags_AllowOverlap)) chosen_ = n;
                ImGui::PopID();
                ImGui::TableNextColumn();
                if (main < node.attributes.size()) field(app, n, main);
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                text_muted(others);
            }
        ImGui::EndTable();
        if (pending_) {
            Edit e = std::move(*pending_);
            pending_.reset();
            app.put("Value of " + e.label, std::move(e));
        }
    }

    void source(App& app) {
        const float button = ImGui::GetFrameHeightWithSpacing();
        if (input_multiline("##text", text_, {-FLT_MIN, ImGui::GetContentRegionAvail().y - 2 * button}, ImGuiInputTextFlags_AllowTabInput)) typed_ = true;
        const auto check = typed_ ? read_xml(text_) : Result<std::vector<XmlNode>>(std::vector<XmlNode>{});
        if (!check) {
            ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(255, 145, 125, 255));
            text(check.error());
            ImGui::PopStyleColor();
        } else {
            text_muted(typed_ ? "Changed; not in the project yet." : "The whole file can be changed here; then the project keeps its text.");
        }
        ImGui::BeginDisabled(!typed_ || !check);
        if (ImGui::Button("Keep this text in the project")) {
            if (!app.project()) app.say("Create a project first (menu Project).", true);
            else {
                const auto file = app.project()->write_file("xml/" + lower(folder_part(xml_)) + "/" + lower(leaf_part(xml_)), text_);
                Edit e;
                e.kind = EditKind::XmlText;
                e.file = xml_, e.label = leaf_part(xml_), e.value = file ? *file : "";
                if (file) app.put("Text of " + e.label, std::move(e)), read(app);
                else app.say(file.error(), true);
            }
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Read again")) read(app);
    }

    std::string xml_, text_, error_, mark_, filter_, edited_;
    std::vector<XmlNode> nodes_;
    std::vector<std::string> names_, compiled_;
    std::map<std::string, XmlNode> originals_;
    std::vector<std::size_t> rows_;
    std::size_t chosen_ = ~std::size_t{0};
    std::pair<std::size_t, std::size_t> editing_{~std::size_t{0}, 0};
    std::optional<Edit> pending_;
    bool typed_ = false;
};

// ---- shaders ---------------------------------------------------------------------------------------------------------
class ShaderTab final : public Tab {
public:
    ShaderTab(App& app, const Library::Item& item) : Tab(leaf_part(item.path), item.path) {
        const auto data = app.library().load(item);
        if (!data) {
            error_ = data.error();
            return;
        }
        source_ = text_of(data->bytes);
        std::erase(source_, '\r');
        const auto code = assemble(source_);
        if (!code) {
            error_ = code.error();
            return;
        }
        listing_ = shader::disassemble(*code);
        const bool vertex = ((*code)[0] >> 16) == 0xfffe;
        const auto result = vertex ? shader::translate_vertex(*code, {}) : shader::translate_pixel(*code, {});
        if (result.ok) glsl_ = result.text;
        else error_ = result.error;
        info_ = {{"stage", vertex ? "vertex" : "pixel"}, {"version", std::format("{}.{}", result.info.major, result.info.minor)}, {"words", code->size()}, {"constants", result.info.float_constants}, {"samplers", std::format("{:04b}", result.info.samplers)}};
    }
    void draw(App&) override {
        if (!error_.empty()) text_wrapped("Not translated: " + error_);
        const float width = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2, height = ImGui::GetContentRegionAvail().y;
        const auto pane = [&](const char* title, std::string& s, float h) {
            text_muted(title);
            input_multiline((std::string("##") + title).c_str(), s, {width, h - ImGui::GetTextLineHeightWithSpacing() - ImGui::GetStyle().ItemSpacing.y}, ImGuiInputTextFlags_ReadOnly);
        };
        ImGui::BeginGroup();
        pane("Text of the game", source_, height);
        ImGui::EndGroup();
        ImGui::SameLine();
        ImGui::BeginGroup();
        pane("Instructions without names", listing_, height * 0.4f);
        pane("GLSL that xmen-native uses", glsl_, height * 0.6f);
        ImGui::EndGroup();
    }
    void side(App&) override { json_view(info_, "Shader"); }

private:
    std::string source_, listing_, glsl_, error_;
    json info_;
};

// ---- the rest --------------------------------------------------------------------------------------------------------
class InfoTab final : public Tab {
public:
    InfoTab(App& app, const Library::Item& item) : Tab(leaf_part(item.path), item.path), size_(item.size) {
        const auto data = app.overlay().load(item.path);
        if (!data) {
            error_ = data.error();
            return;
        }
        const Kind kind = tools::identify(data->bytes, leaf_part(path));
        what_ = tools::kind_name(kind);
        static tools::Names names;
        names.add_folder_of(app.library().root() / file_part(path));
        if (kind == Kind::Text) plain_ = tools::utf8(text_of(data->bytes));
        else if (auto result = tools::describe(kind, data->bytes, names, true)) info_ = std::move(*result);
        else error_ = result.error();
        const std::size_t shown = std::min<std::size_t>(data->bytes.size(), 64 * 1024);
        for (std::size_t at = 0; at < shown; at += 16) {
            std::string line = std::format("{:06x}  ", at), letters;
            for (std::size_t i = at; i < at + 16; ++i) {
                line += i < shown ? std::format("{:02x} ", data->bytes[i]) : "   ";
                if (i < shown) letters += data->bytes[i] >= 32 && data->bytes[i] < 127 ? char(data->bytes[i]) : '.';
            }
            hex_.push_back(line + " " + letters);
        }
    }
    void draw(App&) override {
        if (!error_.empty()) text_wrapped(error_);
        if (!ImGui::BeginTabBar("views")) return;
        if (!plain_.empty() && ImGui::BeginTabItem("Text")) {
            input_multiline("##text", plain_, {-FLT_MIN, -FLT_MIN}, ImGuiInputTextFlags_ReadOnly);
            ImGui::EndTabItem();
        }
        if (!info_.empty() && ImGui::BeginTabItem("Content")) {
            if (ImGui::BeginChild("content")) json_view(info_, title.c_str());
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Bytes")) {
            if (ImGui::BeginChild("bytes")) {
                ImGuiListClipper clip;
                clip.Begin(int(hex_.size()));
                while (clip.Step())
                    for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) text(hex_[std::size_t(i)]);
            }
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    void side(App&) override {
        if (!begin_rows("file")) return;
        row("File", path), row("Kind", what_), row("Bytes", std::to_string(size_));
        ImGui::EndTable();
    }

private:
    std::uint64_t size_;
    std::string error_, what_, plain_;
    json info_;
    std::vector<std::string> hex_;
};
} // namespace

std::unique_ptr<Tab> open_xml(App& app, const Library::Item& item) { return std::make_unique<XmlTab>(app, item); }
std::unique_ptr<Tab> open_shader(App& app, const Library::Item& item) { return std::make_unique<ShaderTab>(app, item); }
std::unique_ptr<Tab> open_info(App& app, const Library::Item& item) { return std::make_unique<InfoTab>(app, item); }
} // namespace xmn::editor
