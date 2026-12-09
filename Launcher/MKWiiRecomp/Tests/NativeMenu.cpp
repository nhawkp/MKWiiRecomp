#include "mkwii_menu.h"
#include "mkwii_shortcuts.h"
#include <imgui_internal.h>

#include <cstdio>
#include <cstdlib>

namespace {
MKWiiMenu::State menu;
bool quitRequested = false;
bool quitConfirmed = false;
int opacity = 86;
ImFont* bodyFont = nullptr;
ImFont* titleFont = nullptr;

void Check(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(1);
    }
}

void Frames(int count = 3) {
    for (int i = 0; i < count; ++i) {
        ImGui::NewFrame();
        {
            MKWiiMenu::Skin skin(opacity, bodyFont);
            MKWiiMenu::Draw(menu, titleFont, "Open settings   F10  /  L3 + R3", [](MKWiiMenu::Page) {
                ImGui::Button("Synthetic setting");
            }, [] { quitRequested = true; });
            if (MKWiiMenu::Confirm("##TestQuit", quitRequested, titleFont, "Quit the game?", "Return to the desktop?",
                                   "Keep playing", "Quit game")) {
                quitConfirmed = true;
            }
        }

        MKWiiMenu::SetNextStatusWindowPos(menu, ImGuiDir_Right);
        if (ImGui::Begin("##TestFPS", nullptr, ImGuiWindowFlags_NoDecoration |
                         ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs))
            ImGui::TextUnformatted("FPS: 60.0");
        ImGui::End();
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

void TestShortcuts() {
    using namespace MKWiiMenu;
    Shortcuts shortcuts;
    auto key = [&](SDL_Scancode sc, bool down, bool repeat = false) {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        e.key.scancode = sc;
        e.key.repeat = repeat;
        return shortcuts.Handle(e,true,true);
    };
    auto pad = [&](int device, SDL_GamepadButton b, bool down) {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_GAMEPAD_BUTTON_DOWN : SDL_EVENT_GAMEPAD_BUTTON_UP;
        e.gbutton.which = device;
        e.gbutton.button = b;
        return shortcuts.Handle(e,true,true);
    };
    auto axis = [&](int value) {
        SDL_Event e{};
        e.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
        e.gaxis.which = 1;
        e.gaxis.axis = SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
        e.gaxis.value = static_cast<Sint16>(value);
        return shortcuts.Handle(e,true,true);
    };
    Check(key(SDL_SCANCODE_F10,true) == ShortcutEvent::Toggle,"Default F10");
    Check(key(SDL_SCANCODE_F10,true,true) != ShortcutEvent::Toggle,"Repeat toggled");
    key(SDL_SCANCODE_F10,false);
    shortcuts.EndFrame(); shortcuts.EndFrame();
    Check(!shortcuts.Guarded(),"Keyboard release guard");
    pad(1,SDL_GAMEPAD_BUTTON_LEFT_STICK,true);
    Check(pad(2,SDL_GAMEPAD_BUTTON_RIGHT_STICK,true) != ShortcutEvent::Toggle,"Two-controller false chord");
    Check(pad(1,SDL_GAMEPAD_BUTTON_RIGHT_STICK,true) == ShortcutEvent::Toggle,"Same-controller chord");
    pad(1,SDL_GAMEPAD_BUTTON_LEFT_STICK,false);
    pad(1,SDL_GAMEPAD_BUTTON_RIGHT_STICK,false);
    shortcuts.capture = Capture::Key;
    Check(key(SDL_SCANCODE_F6,true) == ShortcutEvent::KeyChanged,"Keyboard capture");
    key(SDL_SCANCODE_F6,false);
    Check(key(SDL_SCANCODE_F10,true) != ShortcutEvent::Toggle,"Replaced key still active");
    Check(key(SDL_SCANCODE_F6,true) == ShortcutEvent::Toggle,"New key");
    key(SDL_SCANCODE_F6,false);
    shortcuts.capture = Capture::Pad;
    Check(pad(2,SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,true) == ShortcutEvent::PadChanged,"Controller capture");
    pad(2,SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,false);
    Check(pad(1,SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,true) == ShortcutEvent::Toggle,"Bound controller button");
    pad(1,SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,false);
    shortcuts.capture = Capture::Pad;
    Check(key(SDL_SCANCODE_ESCAPE,true) == ShortcutEvent::Canceled && shortcuts.pad == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
          "Cancel must preserve binding");
    key(SDL_SCANCODE_ESCAPE,false);
    shortcuts.capture = Capture::Pad;
    Check(axis(29000) == ShortcutEvent::PadChanged && shortcuts.pad == RightTrigger,"Trigger capture");
    Check(axis(26000) != ShortcutEvent::Toggle,"Held trigger reopened menu");
    axis(0);
    Check(axis(29000) == ShortcutEvent::Toggle,"Trigger press");
    SDL_Event focus{};
    focus.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    shortcuts.Handle(focus,false,true);
    shortcuts.Load(SDL_SCANCODE_F6,RightTrigger);
    Check(shortcuts.key == SDL_SCANCODE_F6 && shortcuts.pad == RightTrigger,"Restored preferences");
    shortcuts.Load(SDL_SCANCODE_RETURN,SDL_GAMEPAD_BUTTON_SOUTH);
    SDL_Event confirm{};
    confirm.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    confirm.gbutton.which = 1;
    confirm.gbutton.button = SDL_GAMEPAD_BUTTON_SOUTH;
    Check(shortcuts.UsesMenuNavigation(confirm) && shortcuts.Handle(confirm,true,false) == ShortcutEvent::None,
          "A bound confirm must remain usable inside the menu");
    Check(shortcuts.Handle(confirm,true,true) == ShortcutEvent::Toggle,"Face button must open from gameplay");
    shortcuts.Load(8888,999);
    Check(shortcuts.key == SDL_SCANCODE_F10 && shortcuts.pad == StickChord,"Invalid preference fallback");
}

int main() {
    TestShortcuts();
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.DeltaTime = 1.0f / 60.0f;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
    io.Fonts->AddFontDefault();
    ImFontConfig fontConfig;
    fontConfig.SizePixels = 21.0f;
    bodyFont = io.Fonts->AddFontDefault(&fontConfig);
    fontConfig.SizePixels = 30.0f;
    titleFont = io.Fonts->AddFontDefault(&fontConfig);
    unsigned char* pixels;
    int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    io.AddFocusEvent(true);
    for (auto size : {ImVec2(854, 480), ImVec2(1280, 720), ImVec2(1920, 1080), ImVec2(480, 320), ImVec2(3840, 2160)}) {
        io.DisplaySize = size;
        menu.Start(MKWiiMenu::Launch::Title);
        Frames(6);
        auto* rail = Visible("##MKWiiTitleRail");
        Check(rail->Pos.x < size.x * .10f && rail->Pos.x + rail->Size.x <= size.x * .53f,
              "Title rail must leave the right side clear");
        Check(rail->Pos.y == 0 && rail->Size.y == size.y && (rail->Flags & ImGuiWindowFlags_NoBackground),
              "Rail must be transparent from top to bottom");
        Check(!rail->DC.ChildWindows.empty() && (rail->DC.ChildWindows.front()->ChildFlags & ImGuiChildFlags_NavFlattened),
              "The rail itself must never receive a focus outline");
        Check(menu.passThrough, "Ordinary launch should allow the first game confirm");
        auto* footer = Visible("##MKWiiStartHelp");
        Check(footer->Pos.y >= size.y*.60f && footer->Pos.y+footer->Size.y <= size.y,
              "Instructions must stay at the bottom");
        Check(!rail->DC.ChildWindows.empty() && !rail->DC.ChildWindows[0]->ScrollbarY,
              "Five choices should fit above the help banner");
        Check(rail->DC.ChildWindows[0]->Pos.y+rail->DC.ChildWindows[0]->Size.y <= footer->Pos.y+1,
              "Title actions overlap the help banner");

        menu.SetVisible(false);
        menu.SetVisible(true);
        Frames(6);
        auto* bar = Visible("##MKWiiPlayBar");
        Check(bar->Pos.y < size.y * .12f && bar->Size.y < size.y * .33f, "Toolbar must stay at the top");
        Check(bar->Pos.x + bar->Size.x <= size.x + 1, "Toolbar overflow");
        Check(!bar->ScrollbarY, "The complete toolbar should fit without a scrollbar");
        auto* fps = Visible("##TestFPS");
        Check(fps->Pos.y >= bar->Pos.y + bar->Size.y && fps->Pos.y + fps->Size.y <= size.y,
              "The frame counter must remain visible outside the toolbar");
        menu.Open(MKWiiMenu::Page::Controls);
        Frames();
        auto* pane = Visible("##MKWiiSettings");
        Check(pane->Pos.y >= bar->Pos.y + bar->Size.y - 1, "Settings must sit below the toolbar");
        Check(pane->Pos.y + pane->Size.y <= size.y + 1 && pane->Size.x > .90f*size.x &&
              pane->Size.y > .58f*size.y, "Settings must cover most of the viewport");
        quitRequested = true;
        Frames(4);
        auto* dialog = Visible("##TestQuit");
        Check(dialog->Size.x >= size.x*.65f && dialog->Size.y >= size.y*.16f &&
              dialog->Pos.x >= 0 && dialog->Pos.y >= 0, "Confirmation must be large and centered");
        Press(ImGuiKey_Enter);
        Check(!quitRequested && !quitConfirmed,"Confirmation must default to Keep playing");
        for (int value : {0,100}) {
            opacity = value;
            ImGui::NewFrame();
            { MKWiiMenu::Skin skin(opacity,bodyFont);
              Check(ImGui::GetStyleColorVec4(ImGuiCol_WindowBg).w == value/100.f &&
                    ImGui::GetStyleColorVec4(ImGuiCol_Button).w == value/100.f &&
                    ImGui::GetStyleColorVec4(ImGuiCol_Text).w == 1.f,"Opacity must affect surfaces only"); }
            ImGui::Render();
        }
        opacity = 86;
        menu.Back();
        Check(menu.page == MKWiiMenu::Page::Home && menu.visible, "Back returns to the toolbar");
        menu.Back();
        Check(!menu.visible, "Back from the toolbar resumes play");
        Frames();
        Check(Visible("##TestFPS")->Pos.y < size.y * .1f, "Resume must return the counter to the top");
    }

    io.DisplaySize = {480, 180};
    menu.Start(MKWiiMenu::Launch::Title);
    Frames(6);
    Check(Visible("##MKWiiTitleRail")->DC.ChildWindows[0]->ScrollbarY, "Short windows must still scroll to reach Quit");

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
    auto* rail = Visible("##MKWiiTitleRail")->DC.ChildWindows[0];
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
    std::puts("Verified viewport layouts, bottom help, confirmations, opacity, input capture, defaults and navigation.");
}
