// A frame that xmen-native wrote with --dump-frame: its passes, draws with their state, textures and shaders.
#include "editor/app.h"
#include "editor/picture.h"

#include <fstream>
#include <iterator>

namespace xmn::editor {
namespace {
std::string read_all(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
template <std::size_t N> std::string named(const json& v, const char* const (&names)[N]) {
    const int i = v.is_number_integer() ? v.get<int>() : -1;
    return i >= 0 && std::size_t(i) < N ? names[i] : v.dump();
}

class DumpTab final : public Tab {
public:
    DumpTab(App&, const fs::path& folder) : Tab("Frame " + folder.filename().string(), folder.string()), folder_(folder) {
        frame_ = json::parse(read_all(folder / "frame.json"), nullptr, false);
        if (!frame_.is_object() || !frame_.contains("commands")) {
            error_ = "frame.json is damaged.";
            return;
        }
        for (const auto& c : frame_["commands"]) {
            if (c.value("type", "") == "Draw") draws_.push_back(&c);
            passes_ = std::max(passes_, c.value("pass", -1) + 1);
        }
    }

    void draw(App& app) override {
        if (!error_.empty()) return text_wrapped(error_);
        text(std::format("Frame {}, step {}: {} draws in {} passes", frame_.value("number", 0), frame_.value("step", 0), draws_.size(), passes_));
        if (!ImGui::BeginTabBar("views")) return;
        if (ImGui::BeginTabItem("Draws")) {
            list();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Passes")) {
            for (int p = 0; p < passes_; ++p)
                for (const char* target : {"color0", "color1", "depth"}) {
                    const std::string name = std::format("pass_{:02}_{}.png", p, target);
                    if (!exists(name)) continue;
                    if (ImGui::RadioButton(name.substr(0, name.size() - 4).c_str(), shown_ == name)) shown_ = name;
                    ImGui::SameLine();
                }
            ImGui::NewLine();
            if (shown_.empty() || !exists(shown_)) shown_ = "pass_00_color0.png";
            if (gpu::Texture* t = image(app, shown_)) {
                const ImVec2 room = ImGui::GetContentRegionAvail();
                const float k = std::min(room.x / float(t->desc().width), room.y / float(t->desc().height));
                app.show_picture(t, float(t->desc().width) * k, float(t->desc().height) * k);
            }
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Textures")) {
            if (ImGui::BeginChild("textures")) {
                const float size = app.unit() * 7;
                const int columns = std::max(1, int(ImGui::GetContentRegionAvail().x / (size + ImGui::GetStyle().ItemSpacing.x)));
                int i = 0;
                for (const auto& [id, t] : frame_["textures"].items()) {
                    if (i++ % columns) ImGui::SameLine();
                    const std::string name = "textures/" + id + ".png";
                    app.thumbnail(ImGui::IsRectVisible({size, size}) && exists(name) ? image(app, name) : nullptr, size, id.c_str());
                    tip(std::format("texture {}\n{}", id, t.dump(1)).c_str());
                }
            }
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }

    void side(App& app) override {
        if (chosen_ >= draws_.size()) return text_muted("Choose a draw to see its state.");
        const json& d = *draws_[chosen_];
        static constexpr const char* compare[] = {"never", "<", "=", "<=", ">", "!=", ">=", "always"};
        static constexpr const char* blend[] = {"0", "1", "src", "1-src", "src.a", "1-src.a", "dst.a", "1-dst.a", "dst", "1-dst", "src.a sat", "const", "1-const"};
        static constexpr const char* op[] = {"+", "-", "rev -", "min", "max"};
        static constexpr const char* cull[] = {"none", "clockwise", "counter-clockwise"};
        static constexpr const char* topology[] = {"points", "lines", "line strip", "triangles", "triangle strip"};
        ImGui::SeparatorText(std::format("Draw {}", chosen_).c_str());
        if (begin_rows("state")) {
            row("Called from", d.value("caller", ""));
            row("Triangles", std::format("{}, {} {} from {}", named(d["topology"], topology), d.value("count", 0), d.value("indexed", false) ? "indices" : "vertices", d.value("first", 0)));
            row("Depth", std::format("{} {}, write {}", d.value("depth_test", false) ? "test" : "no test", named(d["depth_compare"], compare), d.value("depth_write", false) ? "on" : "off"));
            row("Blending", d.value("blend", false) ? std::format("{} * src {} {} * dst", named(d["blend_src"], blend), named(d["blend_op"], op), named(d["blend_dst"], blend)) : "off");
            row("Left out", named(d["cull"], cull));
            row("Viewport", d["viewport"].dump());
            for (const char* key : {"alpha", "fog", "texture_factor", "stencil", "depth_bias", "slope_bias", "stencil_reference", "write_mask", "streams"})
                if (d.contains(key)) row(key, d[key].dump());
            ImGui::EndTable();
        }
        if (d.contains("textures"))
            for (const auto& t : d["textures"]) {
                if (!t.is_number()) continue;
                const std::string id = t.dump(), name = "textures/" + id + ".png";
                app.thumbnail(exists(name) ? image(app, name) : nullptr, app.unit() * 6, ("t" + id).c_str());
                tip(("texture " + id).c_str());
                ImGui::SameLine();
            }
        ImGui::NewLine();
        for (const char* key : {"vs_float", "ps_float", "world_view", "projection", "attributes"})
            if (d.contains(key) && ImGui::TreeNode(key)) {
                const auto& list = d[key];
                if (list.is_array() && !list.empty() && list[0].is_number())
                    for (std::size_t i = 0; i + 3 < list.size(); i += 4) text(std::format("{:10.4g} {:10.4g} {:10.4g} {:10.4g}", number(list[i]), number(list[i + 1]), number(list[i + 2]), number(list[i + 3])));
                else
                    for (std::size_t i = 0; i < list.size(); ++i) text(std::format("{:3}  {}", i, list[i].dump()));
                ImGui::TreePop();
            }
        const std::string program = d.value("program", "");
        for (const auto& [suffix, label] : {std::pair(".txt", "GLSL"), std::pair(".asm.txt", "Instructions of the game")}) {
            if (!ImGui::TreeNode(label)) continue;
            auto& s = texts_[program + suffix];
            if (s.empty()) s = read_all(folder_ / "shaders" / (program + suffix)) + " ";
            input_multiline("##shader", s, {-FLT_MIN, app.unit() * 24}, ImGuiInputTextFlags_ReadOnly);
            ImGui::TreePop();
        }
    }

private:
    static double number(const json& v) { return v.is_number() ? v.get<double>() : 0; }
    bool exists(const std::string& name) {
        const auto [it, fresh] = known_.try_emplace(name, false);
        std::error_code ignored;
        if (fresh) it->second = fs::is_regular_file(folder_ / name, ignored);
        return it->second;
    }
    gpu::Texture* image(App& app, const std::string& name) {
        const auto [it, fresh] = images_.try_emplace(name);
        if (fresh)
            if (const auto picture = read_picture(folder_ / name)) it->second = app.renderer().upload(*picture, true);
        return it->second.get();
    }
    void list() {
        if (!ImGui::BeginTable("draws", 7, ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable)) return;
        ImGui::TableSetupScrollFreeze(0, 1);
        for (const char* c : {"Draw", "Pass", "Caller", "Count", "Kind", "Texture", "Program"}) ImGui::TableSetupColumn(c);
        ImGui::TableHeadersRow();
        ImGuiListClipper clip;
        clip.Begin(int(draws_.size()));
        while (clip.Step())
            for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
                const json& d = *draws_[std::size_t(i)];
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                if (ImGui::Selectable(std::to_string(i).c_str(), std::size_t(i) == chosen_, ImGuiSelectableFlags_SpanAllColumns)) chosen_ = std::size_t(i);
                ImGui::TableNextColumn(), text(std::to_string(d.value("pass", 0)));
                ImGui::TableNextColumn(), text(d.value("caller", ""));
                ImGui::TableNextColumn(), text(std::to_string(d.value("count", 0)));
                ImGui::TableNextColumn(), text(d.value("flat", false) ? "2D" : d.value("blend", false) ? "blended" : "3D");
                ImGui::TableNextColumn();
                if (d.contains("textures") && !d["textures"].empty()) text(d["textures"][0].dump());
                ImGui::TableNextColumn(), text(d.value("program", ""));
            }
        ImGui::EndTable();
        if (ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows)) {
            if (ImGui::IsKeyPressed(ImGuiKey_DownArrow) && chosen_ + 1 < draws_.size()) ++chosen_;
            if (ImGui::IsKeyPressed(ImGuiKey_UpArrow) && chosen_ > 0) --chosen_;
        }
    }

    fs::path folder_;
    json frame_;
    std::vector<const json*> draws_;
    int passes_ = 0;
    std::size_t chosen_ = 0;
    std::string error_, shown_;
    std::map<std::string, bool> known_;
    std::map<std::string, gpu::Ref<gpu::Texture>> images_;
    std::map<std::string, std::string> texts_;
};
} // namespace

std::unique_ptr<Tab> open_dump(App& app, const fs::path& folder) { return std::make_unique<DumpTab>(app, folder); }
} // namespace xmn::editor
