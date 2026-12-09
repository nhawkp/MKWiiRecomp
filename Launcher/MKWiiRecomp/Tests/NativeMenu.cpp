#include "mkwii_menu.h"
#include "mkwii_shortcuts.h"
#include <imgui_internal.h>

#include <cstdio>
#include <cstdlib>
#include <chrono>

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

void CheckTitleArtwork(const ImGuiWindow& actions, ImVec2 viewport) {
    ImRect mark(FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX);
    ImRect buttons = mark;
    const auto& drawing = *actions.DrawList;
    for (const auto& cmd : drawing.CmdBuffer) {
        for (unsigned i = 0; i < cmd.ElemCount; ++i) {
            const auto& v = drawing.VtxBuffer[cmd.VtxOffset + drawing.IdxBuffer[cmd.IdxOffset + i]];
            const auto color = v.col | IM_COL32_A_MASK;
            if (color == IM_COL32(10, 22, 49, 255)) mark.Add(v.pos);
            if (color != IM_COL32(255, 216, 79, 255) && color != IM_COL32(168, 219, 238, 255)) continue;
            buttons.Add(v.pos);
            Check(v.pos.x >= cmd.ClipRect.x && v.pos.x <= cmd.ClipRect.z &&
                  v.pos.y >= cmd.ClipRect.y && v.pos.y <= cmd.ClipRect.w,
                  "A title button outline crosses its renderer clip rectangle");
        }
    }
    Check(!mark.IsInverted() && !buttons.IsInverted(), "Title artwork missing");
    const float pictureHeight = std::min(viewport.y, viewport.x * 9.f / 16.f);
    Check(mark.Min.y >= (viewport.y-pictureHeight)*.5f + pictureHeight*.26f,
          "Project mark overlaps the game's title lettering");
    Check(buttons.Max.x <= viewport.x*.262f + 1.f, "Title buttons extend into the character artwork");
}

int MenuDrawCalls() {
    int count = 0;
    for (const ImDrawList* list : ImGui::GetDrawData()->CmdLists)
        for (const auto& cmd : list->CmdBuffer)
            if (cmd.ElemCount) ++count;
    return count;
}

void TestFontDensity() {
    auto& io = ImGui::GetIO();
    auto& atlas = *io.Fonts;
    for (const auto& [size, pixelScale] : {std::pair{ImVec2(854,480), 1.f}, {ImVec2(2560,1600), 1.f},
                                         {ImVec2(1920,1080), 2.f}, {ImVec2(854,480), 1.f}}) {
        io.DisplaySize = size;
        io.DisplayFramebufferScale = {pixelScale, pixelScale};
        menu.Start(MKWiiMenu::Launch::Title);
        Frames(5);
        const int originalCalls = MenuDrawCalls();
        const float density = MKWiiMenu::FontDensity(size, io.DisplayFramebufferScale);
        Check(MKWiiMenu::SetFontDensity(atlas, bodyFont, titleFont, density) && !atlas.IsBuilt(),
              "Display changes must invalidate the old font pixels");
        const auto start = std::chrono::steady_clock::now();
        unsigned char* pixels = nullptr;
        int w = 0, h = 0;
        atlas.GetTexDataAsRGBA32(&pixels, &w, &h);
        const auto elapsed = std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        Check(pixels && atlas.IsBuilt() && bodyFont->FontSize == 21.f && titleFont->FontSize == 30.f &&
              atlas.Fonts[0]->Sources->RasterizerDensity == 1.f, "Rebuilding must preserve logical sizes and other fonts");
        for (auto* font : {bodyFont, titleFont}) {
            const auto* glyph = font->FindGlyphNoFallback('H');
            Check(glyph && (glyph->V1-glyph->V0)*h + 1.f >=
                  (glyph->Y1-glyph->Y0)*MKWiiMenu::Scale(size)*pixelScale,
                  "Glyph texture has too few texels for its on-screen size");
        }
        Frames(4);
        Check(MenuDrawCalls() == originalCalls, "Sharper fonts added menu draw calls");
        Check(!MKWiiMenu::SetFontDensity(atlas, bodyFont, titleFont, density) && atlas.IsBuilt(),
              "Stable viewports must reuse the uploaded atlas");
        std::printf("%.0fx%.0f @ %.1fx: font density %.3f, atlas %dx%d (%.2f MiB RGBA), %d draw calls, %.1f ms to bake\n",
                    size.x,size.y,pixelScale,density,w,h,w*h/262144.,originalCalls,elapsed);
    }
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

int main(int argc, char** argv) {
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
    bodyFont = argc == 3 ? io.Fonts->AddFontFromFileTTF(argv[1], 21.f) : io.Fonts->AddFontDefault(&fontConfig);
    fontConfig.SizePixels = 30.0f;
    titleFont = argc == 3 ? io.Fonts->AddFontFromFileTTF(argv[2], 30.f) : io.Fonts->AddFontDefault(&fontConfig);
    Check(bodyFont && titleFont, "Could not load menu test fonts");
    unsigned char* pixels;
    int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    std::printf("Original 1x atlas %dx%d (%.2f MiB RGBA)\n", width, height, width*height/262144.);
    io.AddFocusEvent(true);
    TestFontDensity();
    for (auto size : {ImVec2(854, 480), ImVec2(1280, 720), ImVec2(1920, 1080), ImVec2(480, 320),
                      ImVec2(640, 480), ImVec2(2560, 1600), ImVec2(2560, 1080), ImVec2(3840, 2160)}) {
        io.DisplaySize = size;
        if (MKWiiMenu::SetFontDensity(*io.Fonts, bodyFont, titleFont, MKWiiMenu::FontDensity(size,{1.f,1.f})))
            io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
        menu.Start(MKWiiMenu::Launch::Title);
        Frames(6);
        auto* rail = Visible("##MKWiiTitleRail");
        Check(rail->Pos.x < size.x * .10f && rail->Pos.x + rail->Size.x <= size.x * .53f,
              "Title rail must leave the right side clear");
        Check(rail->Pos.y == 0 && rail->Size.y == size.y && (rail->Flags & ImGuiWindowFlags_NoBackground),
              "Rail must be transparent from top to bottom");
        Check(!rail->DC.ChildWindows.empty() && (rail->DC.ChildWindows.front()->ChildFlags & ImGuiChildFlags_NavFlattened),
              "The rail itself must never receive a focus outline");
        CheckTitleArtwork(*rail->DC.ChildWindows.front(), size);
        Check(menu.passThrough, "Ordinary launch should allow the first game confirm");
        auto* footer = Visible("##MKWiiStartHelp");
        const float bottomMargin = size.y - (footer->Pos.y + footer->Size.y);
        Check(bottomMargin >= 0.f && bottomMargin <= 3.f*MKWiiMenu::Scale()+1.f &&
              footer->ContentSize.y <= titleFont->FontSize*MKWiiMenu::Scale()+1.f,
              "Default shortcuts should occupy a single line against the bottom edge");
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
