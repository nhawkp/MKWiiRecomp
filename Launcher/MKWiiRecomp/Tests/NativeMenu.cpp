#include "mkwii_menu.h"
#include <imgui_internal.h>

#include <cstdio>
#include <cstdlib>

namespace {
MKWiiMenu::State menu;
bool quitRequested = false;

void Check(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(1);
    }
}

void Frames(int count = 3) {
    for (int i = 0; i < count; ++i) {
        ImGui::NewFrame();
        MKWiiMenu::Draw(menu, nullptr, nullptr, [](MKWiiMenu::Page) {
            ImGui::Button("Synthetic setting");
        }, [] { quitRequested = true; });
        ImGui::Render();
    }
}

void Press(ImGuiKey key) {
    auto& io = ImGui::GetIO();
    io.AddKeyEvent(key, true);
    Frames(2);
    io.AddKeyEvent(key, false);
    Frames(2);
}

ImGuiWindow* Visible(const char* name) {
    auto* window = ImGui::FindWindowByName(name);
    Check(window && window->Active, name);
    return window;
}
}

int main() {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.DeltaTime = 1.0f / 60.0f;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
    unsigned char* pixels;
    int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    io.AddFocusEvent(true);
    for (auto size : {ImVec2(854, 480), ImVec2(1920, 1080), ImVec2(480, 320)}) {
        io.DisplaySize = size;
        menu.Start(MKWiiMenu::Launch::Title);
        Frames(6);
        auto* rail = Visible("##MKWiiTitleRail");
        Check(rail->Pos.x < size.x * .10f && rail->Pos.x + rail->Size.x <= size.x * .53f,
              "Title rail must leave the right side clear");
        Check(rail->Pos.y >= 0 && rail->Pos.y + rail->Size.y <= size.y + 1, "Title rail overflow");
        Check(menu.passThrough, "Ordinary launch should allow the first game confirm");
        bool translucent = false;
        for (const auto& vertex : rail->DrawList->VtxBuffer) {
            const auto alpha = (vertex.col >> IM_COL32_A_SHIFT) & 255;
            if (alpha == 180) translucent = true;
        }
        Check(translucent, "The title panel should be translucent");
        menu.SetVisible(false);
        menu.SetVisible(true);
        Frames(6);
        auto* bar = Visible("##MKWiiPlayBar");
        Check(bar->Pos.y < size.y * .12f && bar->Size.y < size.y * .33f, "Toolbar must stay at the top");
        Check(bar->Pos.x + bar->Size.x <= size.x + 1, "Toolbar overflow");
        menu.Open(MKWiiMenu::Page::Controls);
        Frames();
        auto* pane = Visible("##MKWiiSettings");
        Check(pane->Pos.y >= bar->Pos.y + bar->Size.y - 1, "Settings must sit below the toolbar");
        Check(pane->Pos.y + pane->Size.y <= size.y + 1, "Settings pane overflow");
        menu.Back();
        Check(menu.page == MKWiiMenu::Page::Home && menu.visible, "Back returns to the toolbar");
        menu.Back();
        Check(!menu.visible, "Back from the toolbar resumes play");
        Frames();
    }

    io.DisplaySize = {854, 480};
    menu.Start(MKWiiMenu::Launch::Settings);
    Frames(6);
    Press(ImGuiKey_Tab);
    Press(ImGuiKey_Enter);
    Check(menu.page == MKWiiMenu::Page::Graphics, "Keyboard navigation failed to open Graphics");
    menu.Back();
    Frames(4);
    Press(ImGuiKey_GamepadDpadDown);
    Press(ImGuiKey_GamepadFaceDown);
    Check(menu.page == MKWiiMenu::Page::Graphics, "Gamepad navigation failed to open Graphics");
    menu.Back();
    Frames(4);
    auto* rail = Visible("##MKWiiTitleRail");
    const ImVec2 play = rail->NavRectRel[ImGuiNavLayer_Main].GetCenter();
    io.AddMousePosEvent(rail->Pos.x + play.x, rail->Pos.y + play.y);
    Frames();
    io.AddMouseButtonEvent(0, true);
    Frames();
    io.AddMouseButtonEvent(0, false);
    Frames();
    Check(!menu.visible && !menu.title && !quitRequested, "Mouse Play action failed");
    menu.Start(MKWiiMenu::Launch::Direct);
    Check(!menu.visible && !menu.title && !menu.passThrough, "Direct launch must skip the title rail");
    ImGui::DestroyContext();
    std::puts("Verified title transparency, three viewport layouts, mouse, keyboard and simulated gamepad navigation.");
}
