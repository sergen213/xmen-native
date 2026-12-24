#include "editor/app.h"
#include "editor/picture.h"
#include "formats/interface.h"

namespace xmn::editor {
using namespace formats;
namespace {
struct Named {
    std::string name;
    Target target;
    std::vector<Picture> levels;
    std::string error;
    bool replaceable = false;
};

class PictureTab final : public Tab {
public:
    PictureTab(App& app, const Library::Item& item) : Tab(leaf_part(item.path) + (app.library().find(item.path)->kind == Kind::Character ? " (textures)" : ""), item.path) { read(app); }
    void changed(App& app) override {
        if (app.overlay().fingerprint(path) != mark_) read(app);
    }

    void draw(App& app) override {
        if (!error_.empty()) return text_wrapped(error_);
        if (list_.empty()) return text_muted("There are no pictures in this file.");
        chosen_ = std::min(chosen_, list_.size() - 1);
        const float list_height = list_.size() > 1 ? std::min(ImGui::GetContentRegionAvail().y * 0.4f, app.unit() * 16) : 0;
        if (list_height > 0) {
            ImGui::SetNextItemWidth(app.unit() * 16);
            input_text("##filter", filter_, 0, "Search names");
            ImGui::SameLine();
            text_muted(std::format("{} pictures", list_.size()));
            if (ImGui::BeginChild("list", {0, list_height}, ImGuiChildFlags_Borders)) thumbnails(app);
            ImGui::EndChild();
        }
        const Named& p = list_[chosen_];
        if (p.levels.empty()) return text_wrapped(p.error.empty() ? "This entry has no pixels that can be shown." : p.error);
        level_ = std::min(level_, int(p.levels.size()) - 1);
        ImGui::SetNextItemWidth(app.unit() * 8);
        ImGui::Combo("##channels", &channels_, "RGB and alpha\0RGB\0red\0green\0blue\0alpha\0");
        ImGui::SameLine();
        if (p.levels.size() > 1) {
            ImGui::SetNextItemWidth(app.unit() * 8);
            ImGui::DragInt("##level", &level_, 0.05f, 0, int(p.levels.size()) - 1, "level %d", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SameLine();
        }
        ImGui::SetNextItemWidth(app.unit() * 8);
        ImGui::DragFloat("##zoom", &zoom_, 0.02f, 0.125f, 16, "zoom %.2f", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);
        ImGui::SameLine();
        if (ImGui::Button("Export PNG..."))
            if (const auto image = decode(p.levels[std::size_t(level_)])) app.export_picture(*image, p.name);
        if (p.replaceable) {
            ImGui::SameLine();
            if (ImGui::Button("Replace with a PNG or TGA...")) replace(app, p);
        }
        const auto wanted = std::tuple(chosen_, level_, channels_, version_);
        if (shown_ != wanted) {
            shown_ = wanted;
            picture_ = {};
            if (auto image = decode(p.levels[std::size_t(level_)])) picture_ = app.renderer().upload(only(*image));
        }
        if (ImGui::BeginChild("picture", {0, 0}, 0, ImGuiWindowFlags_HorizontalScrollbar) && picture_) {
            const auto& d = picture_->desc();
            const float k = zoom_ * float(1 << level_) * app.unit() / 13; // smaller levels appear in the size of the first one
            app.show_picture(picture_.get(), float(d.width) * k, float(d.height) * k);
            if (ImGui::IsItemHovered() && ImGui::GetIO().KeyCtrl && ImGui::GetIO().MouseWheel != 0) zoom_ = std::clamp(zoom_ * std::pow(1.25f, ImGui::GetIO().MouseWheel), 0.125f, 16.f);
        }
        ImGui::EndChild();
    }

    void side(App& app) override {
        if (list_.empty()) return;
        const Named& p = list_[chosen_];
        ImGui::SeparatorText(p.name.c_str());
        if (!begin_rows("picture")) return;
        if (!p.levels.empty()) {
            row("Size", std::format("{} x {}", p.levels[0].width, p.levels[0].height));
            row("Format", format_name(p.levels[0].format));
            row("Levels", std::to_string(p.levels.size()));
            std::size_t bytes = 0;
            for (const auto& l : p.levels) bytes += l.pixels.size();
            row("Bytes", std::to_string(bytes));
        }
        if (p.target.id) row("Id", std::format("{:08x}", p.target.id));
        const Edit* change = nullptr;
        if (app.project()) change = app.project()->find(edit_of(p));
        if (change) row("Replaced by", change->value);
        ImGui::EndTable();
        if (change && ImGui::Button("Back to the original")) app.take_back(Edit(*change));
        if (materials_.empty()) return;
        ImGui::SeparatorText("Used by materials");
        for (std::size_t i = 0; i < materials_.size(); ++i) {
            const auto& m = materials_[i];
            if (m.texture != p.target.id) continue;
            ImGui::PushID(int(i));
            ImVec4 c = color4(m.color);
            text(std::format("{:4}  {}", i, app.library().name_of(m.id, path)));
            ImGui::SameLine();
            ImGui::ColorButton("##color", c, ImGuiColorEditFlags_AlphaPreviewHalf);
            ImGui::PopID();
        }
    }

private:
    Edit edit_of(const Named& p) const {
        Edit e;
        e.kind = EditKind::Texture;
        e.file = path, e.target = p.target, e.label = p.name;
        return e;
    }
    void replace(App& app, const Named& p) {
        app.choose(App::Choose::File, "Pictures", "png;tga", [&app, e = edit_of(p)](const fs::path& from) mutable {
            const auto image = read_picture(from);
            if (!image) return app.say(image.error(), true);
            if (!app.project()) return app.say("Create a project first (menu Project): the picture is copied into it.", true);
            const auto file = app.project()->import_file(from);
            if (!file) return app.say(file.error(), true);
            e.value = *file;
            app.put("Picture for " + e.label, std::move(e));
        });
    }

    void read(App& app) {
        mark_ = app.overlay().fingerprint(path);
        ++version_;
        list_.clear(), materials_.clear(), small_.clear();
        error_.clear();
        const auto data = app.overlay().load(path);
        if (!data) {
            error_ = data.error();
            return;
        }
        const Kind kind = tools::identify(data->bytes, leaf_part(path));
        const auto textures = [&](const std::vector<formats::Texture>& all, bool replaceable, const std::string& prefix = {}) {
            for (const auto& t : all) {
                Named n{prefix + tools::utf8(t.name), {t.id, 0}, t.levels, {}, replaceable};
                for (const auto& other : list_) n.target.copy += other.target.id == t.id;
                list_.push_back(std::move(n));
            }
        };
        const auto single = [&](Result<Picture> p) {
            if (p) list_.push_back({leaf_part(path), {}, {std::move(*p)}, {}, false});
            else error_ = p.error();
        };
        switch (kind) {
        case Kind::Texture:
            if (auto f = read_texture_file(data->bytes)) textures(f->textures, true), materials_ = std::move(f->materials);
            else error_ = f.error();
            break;
        case Kind::Character:
            if (const auto c = read_character(data->bytes)) textures(c->textures, true);
            else error_ = c.error();
            break;
        case Kind::UiLibrary:
            if (const auto assets = read_ui_library(data->bytes)) {
                for (const auto& a : *assets) textures(a.textures, true, a.path.substr(a.path.find_last_of("\\/") + 1) + ": ");
            } else {
                error_ = assets.error();
            }
            break;
        case Kind::UiPackage:
            if (const auto p = read_ui_package(data->bytes)) {
                for (const auto& r : p->resources)
                    if (r.picture.width) list_.push_back({tools::utf8(r.name), {}, {r.picture}, {}, false});
            } else {
                error_ = p.error();
            }
            break;
        case Kind::Xpr:
            if (auto x = read_xpr(data->bytes)) {
                for (std::size_t i = 0; i < x->size(); ++i) list_.push_back({std::format("{} {}", leaf_part(path), i + 1), {}, std::move((*x)[i].levels), {}, false});
            } else {
                error_ = x.error();
            }
            break;
        case Kind::Bitmap: single(read_bmp(data->bytes, true)); break;
        case Kind::Tga: single(read_tga(data->bytes)); break;
        case Kind::RawScreen: single(read_raw_screen(data->bytes)); break;
        default: error_ = "This is no file with pictures."; break;
        }
        small_.resize(list_.size());
    }

    void thumbnails(App& app) {
        const float size = app.unit() * 5, step = size + ImGui::GetStyle().ItemSpacing.x;
        const int columns = std::max(1, int(ImGui::GetContentRegionAvail().x / step));
        const std::string wanted = lower(filter_);
        std::vector<std::size_t> shown;
        for (std::size_t i = 0; i < list_.size(); ++i)
            if (wanted.empty() || lower(list_[i].name).find(wanted) != std::string::npos) shown.push_back(i);
        int uploads = 0;
        ImGuiListClipper clip;
        clip.Begin((int(shown.size()) + columns - 1) / columns, size + ImGui::GetTextLineHeightWithSpacing());
        while (clip.Step())
            for (int r = clip.DisplayStart; r < clip.DisplayEnd; ++r)
                for (int c = 0; c < columns && std::size_t(r * columns + c) < shown.size(); ++c) {
                    const std::size_t i = shown[std::size_t(r * columns + c)];
                    if (!small_[i] && !list_[i].levels.empty() && uploads++ < 24) {
                        formats::Texture t; // a smaller level is enough
                        std::size_t from = 0;
                        while (from + 1 < list_[i].levels.size() && list_[i].levels[from + 1].width >= 128) ++from;
                        t.levels = {list_[i].levels[from]};
                        small_[i] = app.renderer().upload(t);
                    }
                    if (c) ImGui::SameLine();
                    ImGui::PushID(int(i));
                    ImGui::BeginGroup();
                    const ImVec2 at = ImGui::GetCursorScreenPos();
                    if (app.thumbnail(small_[i].get(), size, "picture")) chosen_ = i, level_ = 0;
                    if (i == chosen_) ImGui::GetWindowDrawList()->AddRect(at, {at.x + size, at.y + size}, IM_COL32(243, 191, 92, 255), 3, 2);
                    ImGui::PushClipRect(ImGui::GetCursorScreenPos(), {ImGui::GetCursorScreenPos().x + size, ImGui::GetCursorScreenPos().y + app.unit() * 2}, true);
                    const float x = ImGui::GetCursorPosX();
                    ImGui::GetWindowDrawList()->AddText(ImGui::GetCursorScreenPos(), ImGui::GetColorU32(ImGuiCol_Text), list_[i].name.c_str());
                    ImGui::PopClipRect();
                    ImGui::SetCursorPosX(x);
                    ImGui::Dummy({size, ImGui::GetTextLineHeight()});
                    ImGui::EndGroup();
                    tip(list_[i].name.c_str());
                    ImGui::PopID();
                }
    }

    Image only(Image image) const {
        if (channels_ == 0) return image;
        for (std::size_t i = 0; i < image.rgba.size(); i += 4) {
            if (channels_ > 1) image.rgba[i] = image.rgba[i + 1] = image.rgba[i + 2] = image.rgba[i + std::size_t(channels_ - 2)];
            image.rgba[i + 3] = 255;
        }
        return image;
    }

    std::vector<Named> list_;
    std::vector<Material> materials_;
    std::vector<gpu::Ref<gpu::Texture>> small_;
    std::string error_, mark_, filter_;
    std::size_t chosen_ = 0;
    int level_ = 0, channels_ = 0, version_ = 0;
    float zoom_ = 1;
    std::tuple<std::size_t, int, int, int> shown_{~std::size_t{0}, 0, 0, 0};
    gpu::Ref<gpu::Texture> picture_;
};
} // namespace

std::unique_ptr<Tab> open_pictures(App& app, const Library::Item& item) { return std::make_unique<PictureTab>(app, item); }
} // namespace xmn::editor
