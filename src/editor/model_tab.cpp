#include "editor/viewport.h"

#include <numbers>

namespace xmn::editor {
using namespace formats;
namespace {
// An animation with its own time.
struct Player {
    std::string file;
    std::vector<Animation> list;
    std::size_t index = 0;
    std::string error;
    const Animation* get() const { return index < list.size() ? &list[index] : nullptr; }
};

class ModelTab final : public Tab {
public:
    ModelTab(App& app, const Library::Item& item) : Tab(leaf_part(item.path), item.path), view_(app.renderer()), port_(new_view_slot()) { read(app, true); }
    void changed(App& app) override {
        if (app.overlay().fingerprint(path) != mark_) read(app, false);
    }

    void draw(App& app) override {
        if (!error_.empty()) return text_wrapped(error_);
        if (model_.geometry.empty()) return text_muted("There are no models in this file.");
        if (std::exchange(upload_, false)) view_.set(model_);
        if (ImGui::Checkbox("All side by side", &options_.all)) frame();
        ImGui::SameLine();
        ImGui::Checkbox("Skeleton", &options_.skeleton);
        ImGui::SameLine();
        ImGui::Checkbox("Normals", &options_.normals);
        ImGui::SameLine();
        ImGui::Checkbox("Collision", &options_.collision);
        ImGui::SameLine();
        ImGui::Checkbox("Shadow mesh", &options_.shadow);
        ImGui::SameLine();
        ImGui::Checkbox("Wire frame", &look_.wireframe);
        ImGui::SameLine();
        ImGui::Checkbox("Textures", &look_.textures);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(app.unit() * 6);
        ImGui::DragFloat("##brightness", &look_.brightness, 0.01f, 0.5f, 6, "light %.1f", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);
        const Skeleton* skeleton = current_skeleton();
        if (skeleton) timeline(app, *skeleton);
        std::optional<Pose> pose;
        if (skeleton && first_.get()) {
            pose = pose_at(*first_.get(), *skeleton, time_);
            if (second_.get() && blend_ > 0) {
                // Both run through their length in the same time, as when one walk changes into another.
                const float a = std::max(first_.get()->duration(), 1e-3f), b = second_.get()->duration();
                pose = mix(*pose, pose_at(*second_.get(), *skeleton, time_ / a * b), blend_);
            }
        }
        options_.pose = pose ? &*pose : nullptr;
        if (std::exchange(place_camera_, false)) frame();
        port_.show(app, [&](Picture3D& p) {
            p.options = look_;
            view_.fill(p, model_, options_);
        }, center(ModelView::bounds(model_, options_)), true);
        options_.pose = nullptr;
    }

    void side(App& app) override {
        if (model_.geometry.empty()) return;
        ImGui::SeparatorText(std::format("Models ({})", model_.geometry.size()).c_str());
        if (ImGui::BeginChild("models", {0, std::min(float(model_.geometry.size()) + 0.5f, 9.f) * ImGui::GetTextLineHeightWithSpacing()})) {
            ImGuiListClipper clip;
            clip.Begin(int(model_.geometry.size()));
            while (clip.Step())
                for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
                    ImGui::PushID(i);
                    if (ImGui::Selectable(tools::utf8(model_.geometry[std::size_t(i)].name).c_str(), std::size_t(i) == options_.geometry)) options_.geometry = std::size_t(i), options_.level = 0, options_.all = false, options_.bone = options_.weights_of = -1, frame();
                    ImGui::PopID();
                }
        }
        ImGui::EndChild();
        const auto& g = model_.geometry[options_.geometry];
        const auto hash = [&](std::uint32_t id) { return app.library().name_of(id, path); };
        if (begin_rows("mesh")) {
            row("Kind", hash(g.type));
            row("Size", std::format("{:.2f} x {:.2f} x {:.2f} m", g.bounds.max.x - g.bounds.min.x, g.bounds.max.y - g.bounds.min.y, g.bounds.max.z - g.bounds.min.z));
            if (g.levels.size() > 1) {
                row("Detail");
                int level = int(options_.level);
                if (ImGui::SliderInt("##level", &level, 0, int(g.levels.size()) - 1)) options_.level = std::size_t(level);
            }
            if (options_.level < g.levels.size()) {
                const auto& m = g.levels[options_.level];
                row("Vertices", std::to_string(m.positions.size()));
                row("Triangles", std::format("{} in {} strips", m.faces.size(), m.strips.size()));
                row("Has", std::string(m.normals.empty() ? "" : "normals ") + (m.colors.empty() ? "" : "colours ") + (m.uvs.empty() ? "" : "texture coordinates ") + (m.weights.empty() ? "" : "weights ") + (m.shadow.empty() ? "" : "shadow mesh"));
                row("Shown up to", std::format("{:g} m", m.distance));
                row("Flags", std::format("0x{:04x}", m.flags));
            }
            if (options_.geometry < model_.bodies.size()) row("Collision", std::format("{} shapes", model_.bodies[options_.geometry].size()));
            ImGui::EndTable();
        }
        if (options_.level < g.levels.size()) materials(app, g.levels[options_.level]);
        if (const Skeleton* s = current_skeleton()) bones(*s);
    }

private:
    void read(App& app, bool first) {
        mark_ = app.overlay().fingerprint(path);
        auto result = load_model(app.library(), app.overlay(), path);
        if (!result) {
            error_ = result.error();
            return;
        }
        error_.clear();
        model_ = std::move(*result);
        upload_ = true;
        options_.geometry = std::min(options_.geometry, model_.geometry.empty() ? 0 : model_.geometry.size() - 1);
        if (!first) return;
        // The first model with a skeleton is usually the body.
        for (std::size_t i = 0; i < model_.geometry.size(); ++i)
            if (model_.skeleton(i, 0) && !model_.geometry[i].levels[0].weights.empty()) {
                options_.geometry = i;
                break;
            }
        place_camera_ = true;
        port_.camera.yaw = std::numbers::pi_v<float> * 0.85f, port_.camera.pitch = -0.2f;
        find_animations(app);
    }
    void frame() { port_.camera.frame(ModelView::bounds(model_, options_), port_.aspect); }
    const Skeleton* current_skeleton() const { return options_.all ? nullptr : model_.skeleton(options_.geometry, options_.level); }

    // Files whose names or folders fit come first in the list.
    void find_animations(App& app) {
        const std::string stem = lower(title.substr(0, title.find('.'))).substr(0, 5), folder = normal_path(folder_part(path));
        std::vector<std::string> near, others;
        for (const auto& item : app.library().items()) {
            if (item.kind != Kind::Animation) continue;
            const std::string p = normal_path(item.path);
            (folder_part(p) == folder || p.find(stem) != p.npos ? near : others).push_back(item.path);
        }
        animations_ = std::move(near);
        near_ = animations_.size();
        animations_.insert(animations_.end(), others.begin(), others.end());
    }

    void choose(App& app, const char* id, Player& player, const Skeleton& skeleton) {
        ImGui::PushID(id);
        ImGui::SetNextItemWidth(app.unit() * 14);
        const std::string now = player.get() ? (player.get()->name.empty() ? leaf_part(player.file) : leaf_part(player.file) + ": " + tools::utf8(player.get()->name)) : "no animation";
        if (ImGui::BeginCombo("##animation", now.c_str(), ImGuiComboFlags_HeightLarge)) {
            if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
            input_text("##filter", animation_filter_, 0, "Search");
            const std::string wanted = lower(animation_filter_);
            if (ImGui::Selectable("no animation")) player = {};
            if (player.list.size() > 1)
                for (std::size_t i = 0; i < player.list.size(); ++i)
                    if (ImGui::Selectable(std::format("  {}##{}", tools::utf8(player.list[i].name), i).c_str(), i == player.index)) player.index = i;
            int shown = 0;
            for (std::size_t i = 0; i < animations_.size() && shown < 400; ++i) {
                if (!wanted.empty() ? normal_path(animations_[i]).find(wanted) == std::string::npos : i >= near_ && near_ > 0) continue;
                ++shown;
                if (!ImGui::Selectable(animations_[i].substr(animations_[i].find('/') + 1).c_str(), animations_[i] == player.file)) continue;
                player = {animations_[i], {}, 0, {}};
                const auto data = app.overlay().load(player.file);
                auto list = data ? read_animation_file(data->bytes) : fail("{}", data.error());
                if (list) player.list = std::move(*list);
                else app.say(player.file + ": " + list.error(), true);
                time_ = 0, place_camera_ = true;
            }
            ImGui::EndCombo();
        }
        if (player.get()) tip(std::format("{}\nmoves {} of {} bones, {:.2f} seconds, {} events", player.file, driven_bones(*player.get(), skeleton), skeleton.bones.size(), player.get()->duration(), player.get()->events.size()).c_str());
        ImGui::PopID();
    }

    void timeline(App& app, const Skeleton& skeleton) {
        choose(app, "first", first_, skeleton);
        const Animation* a = first_.get();
        if (!a) return;
        ImGui::SameLine();
        if (ImGui::Button(playing_ ? "Pause" : "Play ")) playing_ = !playing_;
        ImGui::SameLine();
        ImGui::SetNextItemWidth(app.unit() * 5);
        ImGui::DragFloat("##rate", &rate_, 0.01f, 0.05f, 2, "x %.2f");
        tip("Speed");
        ImGui::SameLine();
        choose(app, "second", second_, skeleton);
        if (second_.get()) {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(app.unit() * 6);
            ImGui::DragFloat("##blend", &blend_, 0.01f, 0, 1, "blend %.2f");
            tip("0: only the first animation, 1: only the second");
        }
        const float duration = std::max(a->duration(), 1e-3f);
        if (playing_) app.keep_moving(), time_ = std::fmod(time_ + ImGui::GetIO().DeltaTime * rate_, duration);
        // The line of time with the events of the animation.
        const float width = ImGui::GetContentRegionAvail().x, height = ImGui::GetFrameHeight();
        const ImVec2 at = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("time", {std::max(10.f, width), height});
        if (ImGui::IsItemActive()) time_ = std::clamp((ImGui::GetMousePos().x - at.x) / width, 0.f, 1.f) * duration, playing_ = false;
        ImDrawList* list = ImGui::GetWindowDrawList();
        list->AddRectFilled(at, {at.x + width, at.y + height}, ImGui::GetColorU32(ImGuiCol_FrameBg), 3);
        const float mark = 1 / 30.f * std::max(1.f, std::ceil(duration * 30 / (width / 6)));
        for (int i = 0; float(i) * mark < duration; ++i) {
            const float x = at.x + float(i) * mark / duration * width;
            list->AddLine({x, at.y + height * 0.8f}, {x, at.y + height}, ImGui::GetColorU32(ImGuiCol_TextDisabled));
        }
        for (const auto& e : a->events) {
            const float x = at.x + std::clamp(e.time / duration, 0.f, 1.f) * width;
            list->AddTriangleFilled({x - 4, at.y}, {x + 4, at.y}, {x, at.y + height * 0.4f}, IM_COL32(243, 191, 92, 255));
            if (ImGui::IsItemHovered() && std::abs(ImGui::GetMousePos().x - x) < 5) ImGui::SetTooltip("%s", std::format("{:.3f} s: {}", e.time, app.library().name_of(e.kind)).c_str());
        }
        const float x = at.x + time_ / duration * width;
        list->AddLine({x, at.y}, {x, at.y + height}, IM_COL32(255, 255, 255, 255), 2);
        list->AddText({at.x + app.unit() * 0.4f, at.y + 2}, ImGui::GetColorU32(ImGuiCol_Text), std::format("{:.2f} / {:.2f} s", time_, duration).c_str());
    }

    void materials(App& app, const Mesh& mesh) {
        const std::size_t count = std::max(mesh.materials.size(), mesh.material_slots.size());
        if (!count) return;
        ImGui::SeparatorText(std::format("Materials ({})", count).c_str());
        for (std::size_t slot = 0; slot < count; ++slot) {
            const Material* m = slot < mesh.materials.size() ? &mesh.materials[slot] : mesh.material_slots[slot] < model_.materials.size() ? &model_.materials[mesh.material_slots[slot]] : nullptr;
            if (!m) continue;
            const formats::Texture* t = model_.texture(m->texture);
            ImGui::PushID(int(slot));
            gpu::Texture* image = t && std::size_t(t - model_.textures.data()) < view_.images().size() ? view_.images()[std::size_t(t - model_.textures.data())].get() : nullptr;
            const bool pressed = app.thumbnail(image, app.unit() * 3, "texture");
            ImGui::SameLine();
            ImGui::BeginGroup();
            text(t ? tools::utf8(t->name) : m->texture ? "texture " + app.library().name_of(m->texture, path) : "no texture");
            const Look look = look_of(*m);
            constexpr const char* blendings[] = {"solid", "translucent", "faint", "glowing", "darkening"};
            text_muted(std::format("{}{}{}, shader {}, #{:08x}", blendings[std::size_t(look.blending)], look.two_sided ? ", two sides" : "", look.decal ? ", decal" : "", m->shader.empty() ? -1 : int(m->shader[0]), std::byteswap(m->color)));
            ImGui::EndGroup();
            if (pressed) {
                const auto* item = app.library().find(path);
                const std::string stem = path.substr(0, path.rfind('.'));
                if (item && item->kind == Kind::Character) app.open_file(Library::Item{path, Kind::Texture, item->size, item->archive, item->entry});
                else if (const auto* other = app.library().find(stem + ".txr")) app.open_file(*other);
            }
            ImGui::PopID();
        }
    }

    void bones(const Skeleton& s) {
        ImGui::SeparatorText(std::format("Bones ({})", s.bones.size()).c_str());
        bool weights = options_.weights_of >= 0;
        if (ImGui::Checkbox("Show the weights of the chosen bone", &weights)) options_.weights_of = weights ? std::max(options_.bone, 0) : -1;
        const auto branch = [&](const auto& self, std::int32_t parent) -> void {
            for (std::size_t i = 0; i < s.bones.size(); ++i) {
                if (s.bones[i].parent != parent) continue;
                const bool leaf = std::ranges::none_of(s.bones, [&](const Bone& b) { return b.parent == std::int32_t(i); });
                const bool open = ImGui::TreeNodeEx((void*)(i + 1), ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_OpenOnArrow | (leaf ? ImGuiTreeNodeFlags_Leaf : 0) | (options_.bone == std::int32_t(i) ? ImGuiTreeNodeFlags_Selected : 0), "%s",
                                                    tools::utf8(s.bones[i].name).c_str());
                if (ImGui::IsItemClicked()) {
                    options_.bone = std::int32_t(i);
                    if (weights) options_.weights_of = options_.bone;
                }
                if (open) {
                    self(self, std::int32_t(i));
                    ImGui::TreePop();
                }
            }
        };
        branch(branch, -1);
    }

    Model model_;
    std::string error_, mark_, animation_filter_;
    ModelView view_;
    Viewport port_;
    ModelOptions options_;
    ViewOptions look_;
    bool upload_ = false, place_camera_ = false, playing_ = true;
    std::vector<std::string> animations_;
    std::size_t near_ = 0;
    Player first_, second_;
    float time_ = 0, rate_ = 1, blend_ = 0.5f;
};
} // namespace

std::unique_ptr<Tab> open_model(App& app, const Library::Item& item) { return std::make_unique<ModelTab>(app, item); }
} // namespace xmn::editor
