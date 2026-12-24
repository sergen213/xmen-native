#include "editor/viewport.h"

#include "editor/model_import.h"

#include <numbers>

namespace xmn::editor {
using namespace formats;
namespace {
const std::array<Pick::Kind, 7> kinds{Pick::Kind::Instance, Pick::Kind::Light, Pick::Kind::Point, Pick::Kind::Particle, Pick::Kind::Spline, Pick::Kind::Volume, Pick::Kind::Node};

class LevelTab final : public Tab {
public:
    LevelTab(App& app, const LevelInfo& info) : Tab(info.name, info.folder), info_(info), view_(app.renderer()), port_(new_view_slot()) {
        loading_ = std::async(std::launch::async, [library = app.shared_library(), folder = app.project() ? app.project()->folder() : fs::path(), edits = app.project() ? app.project()->state().edits : std::vector<Edit>{}, info] {
            Overlay overlay(*library, folder);
            overlay.set(edits);
            return load_level(*library, overlay, info);
        });
    }
    bool ready() const override { return !loading_.valid() && drawn_ > 1; }
    void changed(App&) override { stale_ = true; }

    void draw(App& app) override {
        if (loading_.valid() && loading_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            auto result = loading_.get();
            if (result) {
                level_ = std::make_unique<Level>(std::move(*result));
                port_.camera.pitch = -0.7f, port_.camera.yaw = 0.6f;
                port_.camera.frame(level_->bounds);
                stale_ = true; // the project may have changed meanwhile
            } else {
                error_ = result.error();
            }
        }
        if (!level_) {
            if (error_.empty()) text_muted("Reading " + title + "...");
            else text_wrapped(error_);
            return;
        }
        if (std::exchange(stale_, false)) refresh(app);
        toolbar(app);
        view_.update(*level_);

        // The place of the selected thing, with the change that is being made.
        const bool movable = selected_.size() == 1 && can_move(selected_[0]);
        std::optional<Vec3> pivot;
        if (!selected_.empty()) pivot = center(bounds_of(*level_, selected_[0]));
        port_.show(app, [&](Picture3D& p) {
            p.options = look_;
            view_.fill(p, *level_, overlays_, selected_, moved_ ? &*moved_ : nullptr);
        }, pivot);
        ++drawn_;
        if (movable) {
            Vec3 position = moved_ ? moved_->position : position_of(*level_, selected_[0]);
            Quat rotation = moved_ ? moved_->rotation : rotation_of(selected_[0]);
            bool released = false;
            gizmo_.snap = snap_ ? 0.25f : 0, gizmo_.snap_angle = snap_ ? std::numbers::pi_v<float> / 12 : 0;
            if (gizmo_.update(port_, position, rotation, selected_[0].kind != Pick::Kind::Light, released)) {
                moved_ = Moved{selected_[0], position, rotation};
                if (released) commit(app);
            }
        }
        if (port_.clicked() && !gizmo_.busy()) {
            const Pick p = view_.pick(*level_, overlays_, port_.mouse_ray());
            if (!ImGui::GetIO().KeyCtrl) selected_.clear();
            if (p && !std::erase(selected_, p)) selected_.push_back(p);
            reveal_ = true;
        }
        if (port_.hovered && !ImGui::GetIO().WantTextInput && !port_.flying) keys(app);
        labels(app);
    }

    void side(App& app) override {
        if (!level_) return;
        if (selected_.empty()) text_muted("Click on something, or choose it in the list.");
        else if (selected_.size() > 1) several(app);
        else details(app, selected_[0]);
        ImGui::SeparatorText("Scenes");
        hierarchy(app);
    }

private:
    const Scene& scene(const Pick& p) const { return level_->scenes[p.scene]; }
    static bool can_move(const Pick& p) { return p.kind == Pick::Kind::Instance || p.kind == Pick::Kind::Light || p.kind == Pick::Kind::Point || p.kind == Pick::Kind::Particle; }
    Quat rotation_of(const Pick& p) const {
        const auto& s = scene(p);
        if (p.kind == Pick::Kind::Instance) return normalized(s.instances.instances[p.index].rotation);
        if (p.kind == Pick::Kind::Point) return normalized(s.data.points[p.index].rotation);
        if (p.kind == Pick::Kind::Particle) return normalized(s.data.particle_instances[p.index].rotation);
        return {0, 0, 0, 1};
    }
    std::uint32_t id_of(const Pick& p) const {
        const auto& s = scene(p);
        switch (p.kind) {
        case Pick::Kind::Instance: return s.instances.instances[p.index].id;
        case Pick::Kind::Light: return s.data.lights[p.index].id;
        case Pick::Kind::Point: return s.data.points[p.index].id;
        case Pick::Kind::Particle: return s.data.particle_instances[p.index].id;
        default: return 0;
        }
    }
    std::size_t count(const Scene& s, Pick::Kind kind) const {
        switch (kind) {
        case Pick::Kind::Instance: return s.instances.instances.size();
        case Pick::Kind::Light: return s.data.lights.size();
        case Pick::Kind::Point: return s.data.points.size();
        case Pick::Kind::Particle: return s.data.particle_instances.size();
        case Pick::Kind::Spline: return s.data.splines.size();
        case Pick::Kind::Volume: return s.data.volumes.size();
        case Pick::Kind::Node: return s.data.graphs.empty() ? 0 : s.data.graphs[0].nodes.size();
        default: return 0;
        }
    }
    bool exists(const Pick& p) const { return p.scene < level_->scenes.size() && p.index < count(scene(p), p.kind); }

    // An edit that names this thing.
    Edit edit_of(App& app, const Pick& p) const {
        const auto& s = scene(p);
        Edit e;
        e.label = name_of(app.library(), *level_, p);
        switch (p.kind) {
        case Pick::Kind::Instance: e.kind = EditKind::Instance, e.file = s.files[Scene::Instances], e.target = s.target_of_instance(p.index); break;
        case Pick::Kind::Light: e.kind = EditKind::Light, e.file = s.files[Scene::Values], e.target = s.target_of_light(p.index); break;
        case Pick::Kind::Point: e.kind = EditKind::Point, e.file = s.files[Scene::Values], e.target = s.target_of_point(p.index); break;
        default: e.kind = EditKind::Particle, e.file = s.files[Scene::Values], e.target = s.target_of_particle(p.index); break;
        }
        return e;
    }

    // The selection stays with the things themselves: their place in the list can differ afterwards.
    void refresh(App& app) {
        std::vector<std::pair<Pick, Target>> kept;
        for (const auto& p : selected_)
            if (exists(p)) kept.emplace_back(p, can_move(p) ? edit_of(app, p).target : Target{});
        level_->problems.clear();
        refresh_level(*level_, app.overlay());
        moved_.reset();
        selected_.clear();
        for (const auto& [p, target] : kept) {
            if (!can_move(p)) {
                if (exists(p)) selected_.push_back(p);
                continue;
            }
            for (std::size_t i = 0; i < count(scene(p), p.kind); ++i)
                if (const Pick q{p.kind, p.scene, i}; id_of(q) == target.id && edit_of(app, q).target == target) selected_.push_back(q);
        }
        if (wanted_id_) {
            for (std::size_t s = 0; s < level_->scenes.size(); ++s)
                for (const auto kind : {Pick::Kind::Instance, Pick::Kind::Light})
                    for (std::size_t i = 0; i < count(level_->scenes[s], kind); ++i)
                        if (const Pick p{kind, s, i}; id_of(p) == wanted_id_) selected_ = {p}, wanted_id_ = 0, reveal_ = true;
            wanted_id_ = 0;
        }
        for (const auto& problem : level_->problems) app.say(problem, true);
    }

    void commit(App& app) {
        if (!moved_ || !exists(moved_->what)) return;
        Edit e = edit_of(app, moved_->what);
        const Vec3 old = position_of(*level_, moved_->what);
        const Quat turned = rotation_of(moved_->what);
        if (length(moved_->position - old) > 1e-6f) e.position = moved_->position;
        const Quat& q = moved_->rotation;
        if (moved_->what.kind != Pick::Kind::Light && std::abs(q.x * turned.x + q.y * turned.y + q.z * turned.z + q.w * turned.w) < 1 - 1e-7f) e.rotation = q;
        if (e.position || e.rotation) app.put("Move " + e.label, std::move(e));
        moved_.reset();
    }

    void copy(App& app) {
        if (selected_.size() != 1 || (selected_[0].kind != Pick::Kind::Instance && selected_[0].kind != Pick::Kind::Light)) return;
        const Pick p = selected_[0];
        Edit e = edit_of(app, p);
        const bool light = p.kind == Pick::Kind::Light;
        std::string base = (light ? "Light" : e.label).substr(0, 24);
        for (int n = 1;; ++n) { // a name that nothing in the level has
            e.name = std::format("{}_c{}", base, n);
            bool taken = false;
            for (std::size_t s = 0; s < level_->scenes.size() && !taken; ++s)
                for (std::size_t i = 0; i < count(level_->scenes[s], p.kind) && !taken; ++i) taken = id_of({p.kind, s, i}) == name_hash(e.name);
            if (!taken) break;
        }
        // What was added by the project cannot be the pattern; its own pattern is.
        if (app.project())
            for (const auto& other : app.project()->state().edits)
                if ((other.kind == EditKind::InstanceCopy || other.kind == EditKind::LightCopy) && name_hash(other.name) == e.target.id) e.target = other.target;
        e.kind = light ? EditKind::LightCopy : EditKind::InstanceCopy;
        e.label = e.name;
        e.position = position_of(*level_, p) + Vec3{0.5f, 0, 0.5f};
        if (!light) e.rotation = rotation_of(p);
        wanted_id_ = name_hash(e.name);
        app.put("Copy " + e.label, std::move(e));
    }
    void remove(App& app) {
        for (const auto& p : std::vector(selected_)) {
            if (p.kind != Pick::Kind::Instance && p.kind != Pick::Kind::Light) continue;
            Edit e = edit_of(app, p);
            bool added = false;
            if (app.project())
                for (const auto& other : std::vector(app.project()->state().edits))
                    if ((other.kind == EditKind::InstanceCopy || other.kind == EditKind::LightCopy || other.kind == EditKind::Model) && name_hash(other.name) == e.target.id) app.take_back(other), added = true;
            if (added) continue;
            e.kind = p.kind == Pick::Kind::Light ? EditKind::LightRemove : EditKind::InstanceRemove;
            app.put("Remove " + e.label, std::move(e));
        }
        selected_.clear();
    }

    void keys(App& app) {
        if (ImGui::IsKeyPressed(ImGuiKey_1, false)) gizmo_.rotate = false;
        if (ImGui::IsKeyPressed(ImGuiKey_2, false)) gizmo_.rotate = true;
        if (ImGui::IsKeyPressed(ImGuiKey_F, false)) focus();
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) selected_.clear(), moved_.reset(), gizmo_.cancel();
        if (ImGui::IsKeyPressed(ImGuiKey_Delete, false)) remove(app);
        if (ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_D, false)) copy(app);
    }
    void focus() {
        if (selected_.empty()) port_.camera.frame(level_->bounds, port_.aspect);
        else port_.camera.frame(bounds_of(*level_, selected_[0]), port_.aspect);
    }

    void toolbar(App& app) {
        if (ImGui::Button("Show")) ImGui::OpenPopup("show");
        if (ImGui::BeginPopup("show")) {
            ImGui::SeparatorText("Things that the game does not draw");
            ImGui::Checkbox("Triggers, spawn points, zones", &overlays_.helpers);
            ImGui::Checkbox("Objects that are switched off", &overlays_.hidden);
            ImGui::Checkbox("Collision shapes", &overlays_.collision);
            ImGui::Checkbox("Shadow meshes", &overlays_.shadows);
            ImGui::Checkbox("Lights", &overlays_.lights);
            ImGui::Checkbox("Places and cameras", &overlays_.points);
            ImGui::Checkbox("Particle systems", &overlays_.particles);
            ImGui::Checkbox("Paths", &overlays_.splines);
            ImGui::Checkbox("Walk grids", &overlays_.grids);
            ImGui::Checkbox("Navigation graph", &overlays_.graphs);
            ImGui::Checkbox("Visibility volumes", &overlays_.volumes);
            ImGui::Checkbox("Normals", &overlays_.normals);
            ImGui::SeparatorText("Surfaces");
            ImGui::Checkbox("Textures", &look_.textures);
            ImGui::Checkbox("Baked light", &look_.vertex_colors);
            ImGui::Checkbox("Light from the camera", &look_.shade);
            ImGui::Checkbox("Wire frame", &look_.wireframe);
            ImGui::Checkbox("Leave out back sides", &look_.cull);
            ImGui::EndPopup();
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(app.unit() * 6);
        ImGui::DragFloat("##brightness", &look_.brightness, 0.01f, 0.5f, 6, "light %.1f", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);
        tip("Brightness of this view only. Many levels are dark.");
        ImGui::SameLine();
        if (ImGui::RadioButton("Move", !gizmo_.rotate)) gizmo_.rotate = false;
        ImGui::SameLine();
        if (ImGui::RadioButton("Rotate", gizmo_.rotate)) gizmo_.rotate = true;
        ImGui::SameLine();
        ImGui::Checkbox("Snap", &snap_);
        tip("Steps of 0.25 metres and 15 degrees");
        ImGui::SameLine();
        if (ImGui::Button("Frame")) focus();
        tip("Shows the selected thing, or the whole level (F)");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(app.unit() * 6);
        ImGui::DragFloat("##speed", &port_.speed, 0.1f, 0.5f, 100, "speed %.1f", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);
        tip("Metres a second: hold the right mouse button and press W, A, S, D, Q or E");
        ImGui::SameLine();
        if (ImGui::Button("Add model...")) ImGui::OpenPopup("Add a model"), model_error_.clear();
        add_model(app);
    }

    void add_model(App& app) {
        if (!ImGui::BeginPopup("Add a model")) return;
        text_muted("Your own model from Blender or another program: .glb, .gltf or .obj, at most 16,383 vertices.");
        if (begin_rows("model")) {
            row("File");
            input_text("##file", model_file_);
            row("Name");
            input_text("##name", model_name_);
            row("Scale");
            ImGui::DragFloat("##scale", &model_scale_, 0.01f, 0.001f, 1000, "%.3f", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);
            row("Collision");
            ImGui::Combo("##collision", &model_collision_, "none\0box around it\0its own shape (convex models)\0");
            row("Scene");
            if (ImGui::BeginCombo("##scene", level_->scenes[model_scene_].name.c_str())) {
                for (std::size_t s = 0; s < level_->scenes.size(); ++s)
                    if (!level_->scenes[s].support && ImGui::Selectable(level_->scenes[s].name.c_str(), s == model_scene_)) model_scene_ = s;
                ImGui::EndCombo();
            }
            ImGui::EndTable();
        }
        if (ImGui::Button("Choose file...")) app.choose(App::Choose::File, "Models", "glb;gltf;obj", [this](const fs::path& p) {
            model_file_ = p.string();
            model_name_ = tools::utf8(p.stem().string()).substr(0, 24);
        });
        ImGui::SameLine();
        if (ImGui::Button("Add in front of the camera")) {
            const auto model = import_model(model_file_, model_scale_);
            if (!model) model_error_ = model.error();
            else if (!app.project()) model_error_ = "Create a project first (menu Project): the model is copied into it.";
            else if (model_name_.empty()) model_error_ = "The model needs a name.";
            else if (const auto file = app.project()->import_file(model_file_); !file) model_error_ = file.error();
            else {
                Edit e;
                e.kind = EditKind::Model;
                e.file = level_->scenes[model_scene_].path;
                e.name = e.label = model_name_;
                e.value = *file;
                e.scale = model_scale_;
                e.collision = model_collision_ == 1 ? "box" : model_collision_ == 2 ? "hull" : "";
                float size = 1;
                for (const auto& p : model->positions) size = std::max(size, length(p));
                e.position = port_.camera.position + port_.camera.forward() * (size * 2.5f);
                e.rotation = Quat{0, 0, 0, 1};
                wanted_id_ = name_hash(e.name);
                app.put("Add " + e.name, std::move(e));
                ImGui::CloseCurrentPopup();
            }
        }
        if (!model_error_.empty()) text_wrapped(model_error_);
        ImGui::EndPopup();
    }

    void labels(App& app) {
        ImDrawList* list = ImGui::GetWindowDrawList();
        const auto write = [&](const Vec3& p, const std::string& s, ImU32 color) {
            ImVec2 at;
            if (!port_.project(p, at)) return;
            at.x += app.unit() * 0.6f, at.y -= app.unit() * 1.4f;
            list->AddText({at.x + 1, at.y + 1}, IM_COL32(0, 0, 0, 220), s.c_str());
            list->AddText(at, color, s.c_str());
        };
        list->PushClipRect(port_.origin(), {port_.origin().x + port_.size().x, port_.origin().y + port_.size().y}, true);
        for (const auto& p : selected_)
            if (exists(p)) write(moved_ && moved_->what == p ? moved_->position : position_of(*level_, p), name_of(app.library(), *level_, p), IM_COL32(255, 200, 110, 255));
        list->AddText({port_.origin().x + app.unit() * 0.5f, port_.origin().y + port_.size().y - app.unit() * 1.5f}, IM_COL32(200, 205, 215, 200),
                      std::format("{} objects, {} triangles    camera {:.1f} {:.1f} {:.1f}", view_.objects(), view_.faces(), port_.camera.position.x, port_.camera.position.y, port_.camera.position.z).c_str());
        list->PopClipRect();
    }

    // ---- details -----------------------------------------------------------------------------------------------------
    void several(App& app) {
        text(std::format("{} things selected", selected_.size()));
        if (ImGui::Button("Remove")) remove(app);
    }

    void place_fields(App& app, const Pick& p, bool turnable) {
        Vec3 position = moved_ ? moved_->position : position_of(*level_, p);
        const Quat now = moved_ ? moved_->rotation : rotation_of(p);
        bool done = false, changed = false;
        row("Position");
        changed |= ImGui::DragFloat3("##position", &position.x, 0.02f, 0, 0, "%.3f");
        done |= ImGui::IsItemDeactivatedAfterEdit();
        Quat rotation = now;
        if (turnable) {
            row("Rotation");
            if (!editing_angles_) angles_ = to_degrees(now);
            if (ImGui::DragFloat3("##rotation", &angles_.x, 0.5f, 0, 0, "%.2f")) rotation = from_degrees(angles_), changed = true;
            editing_angles_ = ImGui::IsItemActive();
            done |= ImGui::IsItemDeactivatedAfterEdit();
        }
        if (changed) moved_ = Moved{p, position, rotation};
        if (done) commit(app);
    }

    void details(App& app, const Pick& p) {
        if (!exists(p)) return;
        const std::string name = name_of(app.library(), *level_, p);
        ImGui::SeparatorText(std::format("{}: {}", kind_name(p.kind), name).c_str());
        const auto& s = scene(p);
        const auto hash = [&](std::uint32_t id) { return app.library().name_of(id, s.path); };
        if (can_move(p) && app.project()) {
            const Edit self = edit_of(app, p);
            const Edit* change = app.project()->find(self);
            if (change && ImGui::SmallButton("Back to the original")) app.take_back(Edit(*change));
        }
        if (!begin_rows("details")) return;
        row("Scene", s.name);
        switch (p.kind) {
        case Pick::Kind::Instance: {
            const auto& i = s.instances.instances[p.index];
            row("Kind", hash(i.type));
            place_fields(app, p, true);
            row("Model", hash(i.geometry));
            if (i.parent) row("Belongs to", hash(i.parent));
            row("Flags", std::format("0x{:08x}{}{}", i.flags, is_visible(i) ? ", visible" : ", not drawn", does_collide(i) ? ", solid" : ""));
            if (!i.parameters.empty()) parameters(i.parameters);
            ImGui::EndTable();
            if (ImGui::Button("Copy")) copy(app);
            ImGui::SameLine();
            if (ImGui::Button("Remove")) return remove(app);
            const auto found = level_->geometry(p.scene, i.geometry);
            if (found.scene < 0) {
                text_muted("No scene of this level has its model.");
                return;
            }
            const auto& owner = level_->scenes[std::size_t(found.scene)];
            ImGui::SameLine();
            if (ImGui::Button("Open model file")) app.open(owner.files[Scene::Geometry]);
            surfaces(app, owner, owner.geometry.geometry[found.index]);
            return;
        }
        case Pick::Kind::Light: light_fields(app, p, s.data.lights[p.index], s.light_reach[p.index]); break;
        case Pick::Kind::Point: {
            const auto& point = s.data.points[p.index];
            row("Kind", hash(point.type));
            place_fields(app, p, true);
            if (!point.parameters.empty()) parameters(point.parameters);
            break;
        }
        case Pick::Kind::Particle: {
            const auto& i = s.data.particle_instances[p.index];
            place_fields(app, p, true);
            row("System", hash(i.system));
            for (const auto& other : level_->scenes)
                for (const auto& system : other.data.particles) {
                    if (system.id != i.system) continue;
                    if (system.geometry) row("Sent out by", hash(system.geometry));
                    if (system.force) row("Force", hash(system.force));
                    for (const auto& m : system.materials) row("Texture", hash(m.texture));
                    parameters(system.definition);
                }
            break;
        }
        case Pick::Kind::Spline: {
            const auto& spline = s.data.splines[p.index];
            row("Points", std::to_string(spline.points.size()));
            for (std::size_t i = 0; i < std::min<std::size_t>(spline.points.size(), 64); ++i) row(std::to_string(i + 1).c_str(), vector(spline.points[i].position));
            break;
        }
        case Pick::Kind::Volume: {
            const auto& v = s.data.volumes[p.index];
            row("From", vector(v.bounds.min)), row("To", vector(v.bounds.max));
            row("Sees", std::format("{} volumes", v.visible.size()));
            break;
        }
        case Pick::Kind::Node: {
            const auto& n = s.data.graphs[0].nodes[p.index];
            row("Position", vector(n.position));
            row("Kind", hash(n.type));
            std::string links;
            for (const auto l : n.links) links += std::format("{} ", l);
            row("Leads to", links);
            break;
        }
        default: break;
        }
        ImGui::EndTable();
        if (p.kind == Pick::Kind::Light) {
            if (ImGui::Button("Copy")) copy(app);
            ImGui::SameLine();
            if (ImGui::Button("Remove")) remove(app);
        }
    }

    static std::string vector(const Vec3& v) { return std::format("{:.3f}  {:.3f}  {:.3f}", v.x, v.y, v.z); }
    // Values whose meaning is not known: as they are, and as numbers where they look like some.
    void parameters(const std::vector<std::uint8_t>& data) {
        row("Values");
        if (!ImGui::TreeNode("values", "%zu bytes", data.size())) return;
        for (std::size_t at = 0; at + 4 <= data.size(); at += 4) {
            const std::uint32_t raw = Reader(data, at).u32();
            const float f = std::bit_cast<float>(raw);
            const bool number = raw && std::abs(f) > 1e-6f && std::abs(f) < 1e7f;
            text(std::format("{:3x}  {:08x}  {}", at, raw, number ? std::format("{:g}", f) : raw < 0x10000 ? std::to_string(raw) : ""));
        }
        ImGui::TreePop();
    }

    void light_fields(App& app, const Pick& p, const Light& light, const LightReach& reach) {
        place_fields(app, p, false);
        // A copy that follows the sliders; the project gets it when the mouse is released.
        if (!light_edit_ || light_pick_ != p) light_edit_ = light, reach_edit_ = reach, light_pick_ = p;
        Light& l = *light_edit_;
        bool done = false, active = false;
        const auto after = [&] { done |= ImGui::IsItemDeactivatedAfterEdit(), active |= ImGui::IsItemActive(); };
        row("Colour");
        ImVec4 c = color4(l.color);
        if (ImGui::ColorEdit3("##color", &c.x)) l.color = (from_color4(&c.x) & 0xffffff) | (l.color & 0xff000000);
        after();
        row("Strength"), ImGui::DragFloat("##strength", &reach_edit_.strength, 0.01f, 0, 1000, "%.3f"), after();
        row("Range"), ImGui::DragFloat("##range", &reach_edit_.range, 0.05f, 0, 10000, "%.2f m"), after();
        row("Direction"), ImGui::DragFloat3("##direction", &l.direction.x, 0.01f, -1, 1, "%.3f"), after();
        row("Inner angle"), ImGui::DragFloat("##inner", &l.inner_angle, 0.5f, 0, 180, "%.1f"), after();
        row("Outer angle"), ImGui::DragFloat("##outer", &l.outer_angle, 0.5f, 0, 180, "%.1f"), after();
        row("Flags", std::format("0x{:08x}", l.flags));
        if (done) {
            Edit e = edit_of(app, p);
            if (l.color != light.color) e.color = l.color;
            if (reach_edit_.strength != reach.strength) e.strength = reach_edit_.strength;
            if (reach_edit_.range != reach.range) e.range = reach_edit_.range;
            if (l.inner_angle != light.inner_angle) e.inner_angle = l.inner_angle;
            if (l.outer_angle != light.outer_angle) e.outer_angle = l.outer_angle;
            if (length(l.direction - light.direction) > 0 && length(l.direction) > 0) e.direction = unit(l.direction);
            app.put("Light " + e.label, std::move(e));
            light_edit_.reset();
        } else if (!active && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId)) {
            light_edit_.reset();
        }
    }

    void surfaces(App& app, const Scene& owner, const Geometry& g) {
        if (g.levels.empty()) return;
        const auto& mesh = g.levels[0];
        ImGui::SeparatorText(std::format("{} level{} of detail, {} vertices, {} triangles", g.levels.size(), g.levels.size() == 1 ? "" : "s", mesh.positions.size(), mesh.faces.size()).c_str());
        if (!mesh.shadow.empty()) text_muted(std::format("Shadow mesh with {} triangles", mesh.shadow[0].faces.size()));
        for (std::size_t slot = 0; slot < mesh.material_slots.size(); ++slot) {
            const auto number = mesh.material_slots[slot];
            if (number >= owner.textures.materials.size()) continue;
            const auto& m = owner.textures.materials[number];
            ImGui::PushID(int(slot));
            const Look look = look_of(m);
            constexpr const char* blendings[] = {"solid", "translucent", "faint", "glowing", "darkening"};
            ImVec4 c = color4(m.color);
            if (ImGui::ColorEdit4("##color", &c.x, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaPreviewHalf)) material_color_ = from_color4(&c.x), material_slot_ = number;
            if (ImGui::IsItemDeactivatedAfterEdit() && material_slot_ == number) {
                Edit e;
                e.kind = EditKind::Material;
                e.file = owner.files[Scene::Textures];
                e.target = owner.target_of_material(number);
                e.label = app.library().name_of(m.id, owner.path);
                e.color = material_color_;
                app.put("Colour of " + e.label, std::move(e));
            }
            tip("Colour of the material. Surfaces with baked light take the colours of their vertices instead.");
            ImGui::SameLine();
            if (ImGui::Selectable(std::format("{}  ({}{}{})", m.texture ? app.library().name_of(m.texture, owner.path) : "no texture", blendings[std::size_t(look.blending)], look.two_sided ? ", two sides" : "", look.decal ? ", decal" : "").c_str())) {
                const auto t = level_->texture(std::size_t(&owner - level_->scenes.data()), m.texture);
                if (t.scene >= 0) app.open(level_->scenes[std::size_t(t.scene)].files[Scene::Textures]);
            }
            tip("Opens the file with this texture");
            ImGui::PopID();
        }
    }

    void hierarchy(App& app) {
        ImGui::SetNextItemWidth(-FLT_MIN);
        input_text("##filter", filter_, 0, "Search names in the level");
        const std::string wanted = lower(filter_);
        if (!ImGui::BeginChild("hierarchy")) return ImGui::EndChild();
        for (std::size_t s = 0; s < level_->scenes.size(); ++s) {
            const auto& scene = level_->scenes[s];
            if (scene.support) continue;
            ImGui::PushID(int(s));
            const bool force = reveal_ && !selected_.empty() && selected_[0].scene == s;
            if (force) ImGui::SetNextItemOpen(true);
            if (ImGui::TreeNodeEx(scene.name.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
                for (const auto kind : kinds) {
                    const std::size_t n = count(scene, kind);
                    if (!n) continue;
                    auto& names = names_[{s, kind}];
                    if (names.second.size() != n || names.first != scene.versions[Scene::Instances] + scene.versions[Scene::Values]) {
                        names.first = scene.versions[Scene::Instances] + scene.versions[Scene::Values];
                        names.second.clear();
                        for (std::size_t i = 0; i < n; ++i) names.second.push_back(name_of(app.library(), *level_, {kind, s, i}));
                    }
                    std::vector<std::size_t> shown;
                    for (std::size_t i = 0; i < n; ++i)
                        if (wanted.empty() || lower(names.second[i]).find(wanted) != std::string::npos) shown.push_back(i);
                    if (shown.empty()) continue;
                    if (!wanted.empty() || (force && selected_[0].kind == kind)) ImGui::SetNextItemOpen(true);
                    if (!ImGui::TreeNode(std::format("{0} ({1})###{0}", kind_name(kind), shown.size()).c_str())) continue;
                    ImGuiListClipper clip;
                    clip.Begin(int(shown.size()));
                    if (force && selected_[0].kind == kind)
                        if (const auto it = std::ranges::find(shown, selected_[0].index); it != shown.end()) clip.IncludeItemByIndex(int(it - shown.begin()));
                    while (clip.Step())
                        for (int k = clip.DisplayStart; k < clip.DisplayEnd; ++k) {
                            const Pick p{kind, s, shown[std::size_t(k)]};
                            const bool mine = std::ranges::contains(selected_, p);
                            ImGui::PushID(k);
                            if (ImGui::Selectable(names.second[p.index].c_str(), mine, ImGuiSelectableFlags_AllowDoubleClick)) {
                                if (!ImGui::GetIO().KeyCtrl) selected_.clear();
                                if (!std::erase(selected_, p)) selected_.push_back(p);
                                moved_.reset();
                                if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) selected_ = {p}, focus();
                            }
                            if (mine && force) ImGui::SetScrollHereY(), reveal_ = false;
                            ImGui::PopID();
                        }
                    ImGui::TreePop();
                }
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
        reveal_ = false;
        ImGui::EndChild();
    }

    LevelInfo info_;
    std::future<Result<Level>> loading_;
    std::unique_ptr<Level> level_;
    std::string error_;
    LevelView view_;
    Viewport port_;
    Gizmo gizmo_;
    Overlays overlays_;
    ViewOptions look_;
    std::vector<Pick> selected_;
    std::optional<Moved> moved_;
    bool stale_ = false, snap_ = false, reveal_ = false, editing_angles_ = false;
    int drawn_ = 0;
    std::uint32_t wanted_id_ = 0;
    Vec3 angles_;
    std::optional<Light> light_edit_;
    LightReach reach_edit_;
    Pick light_pick_;
    std::uint32_t material_color_ = 0;
    std::size_t material_slot_ = 0;
    std::string filter_, model_file_, model_name_, model_error_;
    float model_scale_ = 1;
    int model_collision_ = 1;
    std::size_t model_scene_ = 0;
    std::map<std::pair<std::size_t, Pick::Kind>, std::pair<std::uint32_t, std::vector<std::string>>> names_;
};
} // namespace

std::unique_ptr<Tab> open_level(App& app, const LevelInfo& info) { return std::make_unique<LevelTab>(app, info); }
} // namespace xmn::editor
