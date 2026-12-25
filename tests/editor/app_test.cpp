#include "samples.h"

#include "../render/fake_device.h"
#include "editor/app.h"

#include <gtest/gtest.h>
#include <imgui_internal.h>
#include <thread>

namespace xmn::editor {
namespace {
struct AppTest : testing::Test {
    samples::Folder folder;
    ::xmn::render::test::FakeDevice device;
    Renderer renderer{device};
    ImGuiContext* context = ImGui::CreateContext();

    AppTest() {
        ImGui::SetCurrentContext(context);
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = io.LogFilename = nullptr;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        io.DisplaySize = {1280, 720};
        io.DeltaTime = 1 / 60.f;
        samples::make_game(folder.path / "game");
    }
    ~AppTest() override { ImGui::DestroyContext(context); }

    static void frame(const std::function<void()>& draw) {
        ImGui::NewFrame();
        draw();
        ImGui::EndFrame();
    }
};

TEST_F(AppTest, ValueTypedIntoAFieldIsNamedInTheUndoText) {
    auto made = Project::create(folder.path / "mod", {}, nullptr);
    ASSERT_TRUE(made) << made.error();
    Options options;
    options.project = folder.path / "mod";
    App app(renderer, nullptr, options, folder.path / "game");
    ASSERT_NE(app.project(), nullptr);
    for (int i = 0; i < 2000 && !app.shared_library(); ++i) {
        frame([&] { app.frame(); });
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    ASSERT_NE(app.shared_library(), nullptr);
    const auto tab = open_xml(app, *app.library().find("assets/Tuning.xml"));
    const int first = ImGui::GetFrameCount() + 1;
    const auto draw = [&] {
        ImGui::SetNextWindowSize({900, 600});
        if (ImGui::GetFrameCount() == first) ImGui::SetNextWindowFocus();
        ImGui::Begin("tab");
        tab->draw(app);
        ImGui::End();
    };
    const auto press = [&](ImGuiKey key) {
        for (const bool down : {true, false}) {
            ImGui::GetIO().AddKeyEvent(key, down);
            for (int i = 0; i < 3; ++i) frame(draw);
        }
    };
    for (int i = 0; i < 3; ++i) frame(draw);
    // The table scrolls, so it is a window in the window.
    const auto& windows = context->Windows;
    const auto table = std::ranges::find_if(windows, [](const ImGuiWindow* w) { return std::string_view(w->Name).starts_with("tab/values"); });
    ASSERT_NE(table, windows.end());
    ImGui::SetWindowFocus((*table)->Name);
    press(ImGuiKey_Tab); // to the first value; all of it is selected
    ImGui::GetIO().AddInputCharacter('9');
    for (int i = 0; i < 3; ++i) frame(draw);
    press(ImGuiKey_Enter);

    ASSERT_EQ(app.project()->state().edits.size(), 1u);
    const Edit& edit = app.project()->state().edits[0];
    EXPECT_EQ(edit.value, "9");
    EXPECT_NE(edit.label.find("Speed"), std::string::npos) << edit.label;
    EXPECT_EQ(app.project()->undo_text(), "Value of " + edit.label);
}
} // namespace
} // namespace xmn::editor
