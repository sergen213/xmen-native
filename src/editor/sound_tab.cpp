#include "editor/app.h"

#include "audio/mixer.h"
#include "common/export.h"
#include "formats/audio.h"

#include <fstream>

namespace xmn::editor {
using namespace formats;
namespace {
// One device for all tabs, opened with the first sound.
audio::Mixer* mixer(std::string& error) {
    static std::unique_ptr<audio::Mixer> shared;
    static std::string problem;
    if (!shared) {
        shared = std::make_unique<audio::Mixer>();
        if (!shared->open("", problem)) shared->open_silent();
    }
    error = problem;
    return shared.get();
}

class SoundTab final : public Tab {
public:
    SoundTab(App& app, const Library::Item& item) : Tab(leaf_part(item.path), item.path) {
        auto data = app.overlay().load(item.path);
        if (data) data_ = std::move(*data);
        else error_ = data.error();
        auto bank = read_sound_bank(data_.bytes);
        if (bank) bank_ = std::move(*bank);
        else if (error_.empty()) error_ = bank.error();
        if (!bank_.sounds.empty()) choose(0);
    }
    ~SoundTab() override { drop(); }

    void draw(App& app) override {
        if (!error_.empty()) return text_wrapped(error_);
        if (bank_.sounds.empty()) return text_muted("There are no sounds in this file.");
        const Sound& s = bank_.sounds[chosen_];
        const float seconds = s.rate ? float(s.frames()) / float(s.rate) : 0;
        audio::Cursor cursor;
        if (voice_) cursor = mixer(device_error_)->cursor(*voice_);
        if (cursor.playing) app.keep_moving();
        if (ImGui::Button(cursor.playing ? "Stop" : "Play")) cursor.playing ? stop() : play();
        ImGui::SameLine();
        if (ImGui::Checkbox("Loop", &loop_) && voice_ && cursor.playing) play();
        ImGui::SameLine();
        ImGui::SetNextItemWidth(app.unit() * 7);
        if (ImGui::DragInt("##volume", &volume_, 0.5f, 0, 100, "volume %d", ImGuiSliderFlags_AlwaysClamp)) mixer(device_error_)->set_volumes({.master = volume_});
        ImGui::SameLine();
        if (ImGui::Button("Export WAV...")) app.choose(App::Choose::Folder, nullptr, nullptr, [&app, s, data = data_](const fs::path& folder) {
            std::error_code ignored;
            if (fs::weakly_canonical(folder, ignored).string().starts_with(app.library().root().string())) return app.say("The folder of the game is never written.", true);
            tools::Exporter out(folder);
            const auto error = out.write_wav(s.file.ends_with(".wav") ? s.file.substr(0, s.file.size() - 4) : s.file, s, data.bytes);
            app.say(error.empty() ? "Saved in " + folder.string() : error, !error.empty());
        });
        ImGui::SameLine();
        text_muted(std::format("{:.2f} of {:.2f} s{}", s.rate ? float(cursor.play) / float(s.rate) : 0, seconds, device_error_.empty() ? "" : "   no sound device: " + device_error_));
        wave(app, s, cursor);

        ImGui::SetNextItemWidth(app.unit() * 16);
        input_text("##filter", filter_, 0, "Search names");
        const std::string wanted = lower(filter_);
        if (!ImGui::BeginTable("sounds", 5, ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable)) return;
        ImGui::TableSetupScrollFreeze(0, 1);
        for (const char* c : {"Name", "Seconds", "Rate", "Channels", "Loop"}) ImGui::TableSetupColumn(c, ImGuiTableColumnFlags_WidthStretch, c[0] == 'N' ? 4.f : 1.f);
        ImGui::TableHeadersRow();
        std::vector<std::size_t> shown;
        for (std::size_t i = 0; i < bank_.sounds.size(); ++i)
            if (wanted.empty() || lower(bank_.sounds[i].file).find(wanted) != std::string::npos) shown.push_back(i);
        ImGuiListClipper clip;
        clip.Begin(int(shown.size()));
        while (clip.Step())
            for (int r = clip.DisplayStart; r < clip.DisplayEnd; ++r) {
                const std::size_t i = shown[std::size_t(r)];
                const Sound& x = bank_.sounds[i];
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::PushID(int(i));
                if (ImGui::Selectable(tools::utf8(x.file).c_str(), i == chosen_, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick)) {
                    choose(i);
                    if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) play();
                }
                ImGui::PopID();
                ImGui::TableNextColumn(), text(std::format("{:.2f}", x.rate ? float(x.frames()) / float(x.rate) : 0));
                ImGui::TableNextColumn(), text(std::to_string(x.rate));
                ImGui::TableNextColumn(), text(std::to_string(x.channels));
                ImGui::TableNextColumn(), text(x.loop ? "yes" : "");
            }
        ImGui::EndTable();
    }

    void side(App& app) override {
        if (bank_.sounds.empty()) return;
        const Sound& s = bank_.sounds[chosen_];
        ImGui::SeparatorText(tools::utf8(s.file).c_str());
        if (!begin_rows("sound")) return;
        row("Id", app.library().name_of(s.id));
        row("Rate", std::format("{} Hz, {}", s.rate, s.channels == 2 ? "stereo" : "mono"));
        row("Frames", std::to_string(s.frames()));
        row("Loop", s.loop ? std::format("from 0 to {}", s.loop_end ? s.loop_end : s.frames()) : "no");
        row("Codec", "IMA ADPCM, 4 bit");
        row("In the file", std::format("{} bytes at {}", s.size, s.offset));
        row("Loudest", peak_ > 0 ? std::format("{:.1f} dB", 20 * std::log10(float(peak_) / 32768) + 0.f) : "silent");
        ImGui::EndTable();
        ImGui::SeparatorText("Bank");
        text(std::format("{} sounds, {} cues", bank_.sounds.size(), bank_.cues.size()));
    }

private:
    void drop() {
        if (!voice_) return;
        mixer(device_error_)->remove(*voice_);
        voice_.reset();
    }
    void choose(std::size_t i) {
        drop();
        chosen_ = i;
        const Sound& s = bank_.sounds[i];
        samples_.clear();
        if (s.offset + s.size <= data_.bytes.size()) samples_ = decode_adpcm(data_.bytes.subspan(s.offset, s.size), s.channels);
        peak_ = 0;
        for (const int v : samples_) peak_ = std::max(peak_, std::abs(v));
        loop_ = s.loop;
        zoom_ = 1, from_ = 0;
    }
    void play() {
        if (samples_.empty()) return;
        const Sound& s = bank_.sounds[chosen_];
        auto* m = mixer(device_error_);
        if (!voice_) {
            const std::size_t frames = s.loop_end && s.loop ? std::min<std::size_t>(s.loop_end, samples_.size() / s.channels) : samples_.size() / s.channels;
            voice_ = std::make_unique<audio::Voice>(samples_.data(), std::uint32_t(frames * s.channels * 2), audio::Format{int(s.rate), int(s.channels), 16, false, 0});
            m->add(*voice_);
            m->set_rate(*voice_, s.rate);
            m->set_volumes({.master = volume_});
        }
        m->play(*voice_, loop_);
    }
    void stop() {
        if (!voice_) return;
        mixer(device_error_)->stop(*voice_);
        mixer(device_error_)->seek(*voice_, 0);
    }

    void wave(App& app, const Sound& s, const audio::Cursor& cursor) {
        const float width = std::max(32.f, ImGui::GetContentRegionAvail().x), height = app.unit() * 5 * float(s.channels);
        const ImVec2 at = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("wave", {width, height});
        const std::size_t frames = samples_.size() / std::max(1u, s.channels);
        if (!frames) return;
        ImGuiIO& io = ImGui::GetIO();
        const float span = float(frames) / zoom_;
        if (ImGui::IsItemHovered() && io.MouseWheel != 0) { // the place under the mouse stays
            const float part = (io.MousePos.x - at.x) / width, place = from_ + part * span;
            zoom_ = std::clamp(zoom_ * std::pow(1.3f, io.MouseWheel), 1.f, std::max(1.f, float(frames) / 64));
            from_ = place - part * float(frames) / zoom_;
        }
        if (ImGui::IsItemActive() && voice_) mixer(device_error_)->seek(*voice_, std::uint32_t(std::clamp(from_ + (io.MousePos.x - at.x) / width * span, 0.f, float(voice_->frames - 1))));
        from_ = std::clamp(from_, 0.f, float(frames) - float(frames) / zoom_);
        ImDrawList* list = ImGui::GetWindowDrawList();
        list->AddRectFilled(at, {at.x + width, at.y + height}, IM_COL32(18, 26, 35, 255), 3);
        const float each = height / float(s.channels), step = float(frames) / zoom_ / width;
        for (std::uint32_t c = 0; c < s.channels; ++c) {
            const float middle = at.y + each * (float(c) + 0.5f);
            list->AddLine({at.x, middle}, {at.x + width, middle}, IM_COL32(60, 76, 95, 255));
            for (int x = 0; x < int(width); ++x) {
                const auto a = std::size_t(from_ + float(x) * step), b = std::min(frames, std::max(a + 1, std::size_t(from_ + float(x + 1) * step)));
                int low = 32767, high = -32768;
                for (std::size_t f = a; f < b; f += std::max<std::size_t>(1, (b - a) / 256)) low = std::min<int>(low, samples_[f * s.channels + c]), high = std::max<int>(high, samples_[f * s.channels + c]);
                if (low <= high) list->AddLine({at.x + float(x), middle - float(high) / 32768 * each * 0.48f}, {at.x + float(x), middle - float(low) / 32768 * each * 0.48f + 1}, IM_COL32(90, 170, 255, 255));
            }
        }
        const auto mark = [&](float frame, ImU32 color, const char* label) {
            const float x = at.x + (frame - from_) / (float(frames) / zoom_) * width;
            if (x < at.x || x > at.x + width) return;
            list->AddLine({x, at.y}, {x, at.y + height}, color, 2);
            if (label) list->AddText({std::min(x + 4, at.x + width - app.unit() * 4), at.y + 2}, color, label);
        };
        if (s.loop) mark(0, IM_COL32(110, 230, 120, 255), "loop"), mark(float(s.loop_end ? s.loop_end : frames), IM_COL32(110, 230, 120, 255), "back");
        if (cursor.playing || cursor.play) mark(float(cursor.play), IM_COL32(255, 255, 255, 255), nullptr);
    }

    Data data_;
    SoundBank bank_;
    std::string error_, device_error_, filter_;
    std::size_t chosen_ = 0;
    std::vector<std::int16_t> samples_;
    std::unique_ptr<audio::Voice> voice_;
    bool loop_ = false;
    int volume_ = 80, peak_ = 0;
    float zoom_ = 1, from_ = 0;
};
} // namespace

std::unique_ptr<Tab> open_sounds(App& app, const Library::Item& item) { return std::make_unique<SoundTab>(app, item); }
} // namespace xmn::editor
