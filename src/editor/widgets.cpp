#include "editor/app.h"

#include <cmath>
#include <numbers>

namespace xmn::editor {
namespace {
int grow(ImGuiInputTextCallbackData* d) {
    if (d->EventFlag != ImGuiInputTextFlags_CallbackResize) return 0;
    auto& s = *static_cast<std::string*>(d->UserData);
    s.resize(std::size_t(d->BufTextLen));
    d->Buf = s.data();
    return 0;
}
std::string plain(const json& v) {
    if (v.is_string()) return v.get<std::string>();
    if (v.is_number_float()) return std::format("{:g}", v.get<double>());
    if (v.is_array()) {
        std::string out;
        for (const auto& e : v) out += (out.empty() ? "" : ", ") + plain(e);
        return out;
    }
    return v.dump(-1, ' ', false, json::error_handler_t::replace);
}
bool is_simple(const json& v) {
    return !v.is_object() && (!v.is_array() || (v.size() <= 16 && std::ranges::none_of(v, [](const json& e) { return e.is_structured(); })));
}
} // namespace

bool input_text(const char* label, std::string& value, ImGuiInputTextFlags flags, const char* hint) {
    return ImGui::InputTextWithHint(label, hint ? hint : "", value.data(), value.capacity() + 1, flags | ImGuiInputTextFlags_CallbackResize, grow, &value);
}
bool input_multiline(const char* label, std::string& value, ImVec2 size, ImGuiInputTextFlags flags) {
    return ImGui::InputTextMultiline(label, value.data(), value.capacity() + 1, size, flags | ImGuiInputTextFlags_CallbackResize, grow, &value);
}
void text(std::string_view s) { ImGui::TextUnformatted(s.data(), s.data() + s.size()); }
void text_muted(std::string_view s) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    text(s);
    ImGui::PopStyleColor();
}
void text_wrapped(std::string_view s) {
    ImGui::PushTextWrapPos(0);
    text(s);
    ImGui::PopTextWrapPos();
}
void tip(const char* s) {
    if (ImGui::BeginItemTooltip()) {
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 25);
        ImGui::TextUnformatted(s);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

bool begin_rows(const char* id) {
    if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_SizingStretchProp)) return false;
    ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 6.5f);
    ImGui::TableSetupColumn("value");
    return true;
}
bool row(const char* name) {
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    text_muted(name);
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-FLT_MIN);
    return true;
}
void row(const char* name, std::string_view value) {
    row(name);
    ImGui::AlignTextToFramePadding();
    text_wrapped(value);
}

void json_view(const json& value, const char* name, int depth) {
    ImGui::PushID(name);
    if (value.is_object()) {
        const bool open = !depth || ImGui::TreeNodeEx(name, ImGuiTreeNodeFlags_DefaultOpen);
        if (open) {
            if (begin_rows("simple")) {
                for (const auto& [key, v] : value.items())
                    if (is_simple(v)) row(key.c_str(), plain(v));
                ImGui::EndTable();
            }
            for (const auto& [key, v] : value.items())
                if (!is_simple(v)) json_view(v, key.c_str(), depth + 1);
            if (depth) ImGui::TreePop();
        }
    } else if (value.is_array() && !value.empty() && value[0].is_object()) {
        const std::string title = std::format("{} ({})###{}", name, value.size(), name);
        if (ImGui::TreeNodeEx(title.c_str(), depth < 2 ? ImGuiTreeNodeFlags_DefaultOpen : 0)) {
            // One line for each element; the simple members of the first one are the columns.
            std::vector<std::string> columns, deep;
            for (const auto& [key, v] : value[0].items()) (is_simple(v) ? columns : deep).push_back(key);
            if (!deep.empty()) {
                for (std::size_t i = 0; i < value.size(); ++i) {
                    const auto label = value[i].begin()->is_string() ? value[i].begin()->get<std::string>() : std::to_string(i + 1);
                    ImGui::PushID(int(i));
                    if (ImGui::TreeNode(label.c_str())) {
                        json_view(value[i], label.c_str(), 0);
                        ImGui::TreePop();
                    }
                    ImGui::PopID();
                }
            } else if (columns.size() <= 32 && !columns.empty()) {
                const float height = std::min(float(value.size()) + 1.8f, 24.f) * ImGui::GetTextLineHeightWithSpacing();
                if (ImGui::BeginTable("list", int(columns.size()), ImGuiTableFlags_ScrollY | ImGuiTableFlags_ScrollX | ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_Resizable | ImGuiTableFlags_SizingFixedFit, {0, height})) {
                    ImGui::TableSetupScrollFreeze(1, 1);
                    for (const auto& c : columns) ImGui::TableSetupColumn(c.c_str());
                    ImGui::TableHeadersRow();
                    ImGuiListClipper clip;
                    clip.Begin(int(value.size()));
                    while (clip.Step())
                        for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
                            ImGui::TableNextRow();
                            for (const auto& c : columns) {
                                ImGui::TableNextColumn();
                                if (const auto it = value[std::size_t(i)].find(c); it != value[std::size_t(i)].end()) text(plain(*it));
                            }
                        }
                    ImGui::EndTable();
                }
            }
            ImGui::TreePop();
        }
    } else if (value.is_array()) {
        const std::string title = std::format("{} ({})###{}", name, value.size(), name);
        if (ImGui::TreeNode(title.c_str())) {
            for (const auto& v : value) text(plain(v));
            ImGui::TreePop();
        }
    }
    ImGui::PopID();
}

Vec3 to_degrees(const Quat& in) {
    // The turn z * y * x, so x comes first.
    const Quat q = normalized(in);
    constexpr float k = 180 / std::numbers::pi_v<float>;
    const float s = std::clamp(2 * (q.w * q.y - q.z * q.x), -1.f, 1.f);
    if (std::abs(s) > 0.99999f) return {0, std::copysign(90.f, s), 2 * std::atan2(q.z, q.w) * k * 1.f};
    Vec3 d{std::atan2(2 * (q.w * q.x + q.y * q.z), 1 - 2 * (q.x * q.x + q.y * q.y)) * k, std::asin(s) * k, std::atan2(2 * (q.w * q.z + q.x * q.y), 1 - 2 * (q.y * q.y + q.z * q.z)) * k};
    // The same turn has two descriptions; "0 150 0" reads better than "180 30 180".
    if (std::abs(d.x) > 90 && std::abs(d.z) > 90) d = {d.x - std::copysign(180.f, d.x), std::copysign(180.f, d.y) - d.y, d.z - std::copysign(180.f, d.z)};
    return d;
}
Quat from_degrees(const Vec3& d) {
    constexpr float k = std::numbers::pi_v<float> / 180;
    return normalized(multiply(turn({0, 0, 1}, d.z * k), multiply(turn({0, 1, 0}, d.y * k), turn({1, 0, 0}, d.x * k))));
}
ImVec4 color4(std::uint32_t c) { return {float(c & 255) / 255, float(c >> 8 & 255) / 255, float(c >> 16 & 255) / 255, float(c >> 24) / 255}; }
std::uint32_t from_color4(const float* c) {
    std::uint32_t out = 0;
    for (int i = 0; i < 4; ++i) out |= std::uint32_t(std::clamp(c[i], 0.f, 1.f) * 255 + 0.5f) << 8 * i;
    return out;
}
} // namespace xmn::editor
