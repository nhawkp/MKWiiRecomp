#pragma once

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace MKWiiMenu {

enum class Page { Home, Graphics, Audio, Controls };
enum class Launch { Title, Settings, Direct };

struct State {
    Page page = Page::Home;
    bool title = true;
    bool visible = false;
    bool passThrough = false;
    bool focus = false;

    void Start(Launch launch) {
        title = launch != Launch::Direct;
        visible = title;
        passThrough = launch == Launch::Title;
        page = Page::Home;
        focus = visible;
    }

    void SetVisible(bool show) {
        if (!show) title = false;
        passThrough = false;
        visible = show;
        page = Page::Home;
        focus = show;
    }

    void Open(Page next) {
        page = next;
        passThrough = false;
        focus = true;
    }

    void Back() {
        if (page == Page::Home) SetVisible(false);
        else Open(Page::Home);
    }
};

inline constexpr std::array<std::pair<const char*, Page>, 3> Sections{{
    {"Graphics", Page::Graphics}, {"Audio", Page::Audio}, {"Controls", Page::Controls}
}};

inline void SetNextStatusWindowPos(const State& menu, ImGuiDir side) {
    const ImGuiViewport* view = ImGui::GetMainViewport();
    constexpr float inset = 10.0f;
    const bool right = side == ImGuiDir_Right;
    const bool bottom = menu.visible && !menu.title;
    ImGui::SetNextWindowPos(ImVec2(view->Pos.x + (right ? view->Size.x - inset : inset),
                                  view->Pos.y + (bottom ? view->Size.y - inset : inset)),
                            ImGuiCond_Always, ImVec2(right ? 1.0f : 0.0f, bottom ? 1.0f : 0.0f));
}

inline void Brand(float side, ImFont* titleFont) {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    auto v = [&](float x, float y) { return ImVec2(p.x + x * side, p.y + y * side); };
    constexpr ImU32 teal = IM_COL32(0, 235, 219, 255), amber = IM_COL32(255, 155, 24, 255);
    draw->AddRectFilled(p, v(1, 1), IM_COL32(12, 19, 56, 240), side * .19f);
    // Three strokes and an apex form the fork's racing-line mark.
    draw->AddQuadFilled(v(.09f,.73f), v(.31f,.31f), v(.46f,.31f), v(.25f,.73f), teal);
    draw->AddQuadFilled(v(.31f,.31f), v(.45f,.31f), v(.58f,.62f), v(.46f,.63f), teal);
    draw->AddQuadFilled(v(.46f,.63f), v(.60f,.41f), v(.80f,.41f), v(.57f,.63f), teal);
    draw->AddQuadFilled(v(.73f,.41f), v(.88f,.41f), v(.76f,.73f), v(.63f,.73f), teal);
    draw->AddQuadFilled(v(.60f,.41f), v(.72f,.28f), v(.85f,.28f), v(.88f,.41f), amber);
    ImGui::Dummy(ImVec2(side, side));
    ImGui::SameLine();
    constexpr const char* name = "MKWiiRecomp";
    ImGui::PushFont(titleFont ? titleFont : ImGui::GetFont());
    const bool headingFits = ImGui::CalcTextSize(name).x <= ImGui::GetContentRegionAvail().x;
    if (!headingFits) ImGui::PopFont();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(name);
    if (headingFits) ImGui::PopFont();
}

template<class Quit>
void Choices(State& menu, bool horizontal, bool focus, Quit quit) {
    const float line = ImGui::GetTextLineHeight();
    const float width = horizontal
        ? std::max(1.0f, (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x * 4) / 5)
        : -1.0f;
    const ImVec2 size(width, line * (horizontal ? 1.65f : 2.15f));
    if (focus) {
        ImGui::SetKeyboardFocusHere();
        ImGui::SetNavCursorVisible(true);
    }
    if (ImGui::Button(menu.title ? "Play" : "Resume", size)) menu.SetVisible(false);
    for (const auto& [label, page] : Sections) {
        if (horizontal) ImGui::SameLine();
        if (ImGui::Button(label, size)) menu.Open(page);
    }
    if (horizontal) ImGui::SameLine();
    if (ImGui::Button("Quit", size)) {
        menu.passThrough = false;
        quit();
    }
}

// Only native controls are drawn here. The game's own title sequence or race
// continues rendering behind them. This layer owns no footage or game textures.
template<class Settings, class Quit>
void Draw(State& menu, ImFont* bodyFont, ImFont* titleFont, Settings settings, Quit quit) {
    if (!menu.visible) return;
    const ImGuiViewport* view = ImGui::GetMainViewport();
    const float scale = std::clamp(view->Size.y / 680.0f, 1.0f, 1.5f);
    const float margin = std::clamp(view->Size.y * .028f, 7.0f, 27.0f);
    const ImVec2 origin(view->Pos.x + margin, view->Pos.y + margin);
    const float width = std::max(1.0f, view->Size.x - 2 * margin);
    const float height = std::max(1.0f, view->Size.y - 2 * margin);
    const float railWidth = std::min(width, std::clamp(view->Size.x * .29f, 222.0f, 370.0f));
    const bool title = menu.title, home = menu.page == Page::Home;
    const bool focus = std::exchange(menu.focus, false);
    const ImGuiWindowFlags fixed = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;
    ImGui::PushFont(bodyFont ? bodyFont : ImGui::GetFont());
    const float line = ImGui::GetFont()->FontSize * scale;
    ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(9, 22, 41, 180));
    ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(146, 222, 219, 102));
    ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(25, 56, 73, 136));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(22, 107, 113, 218));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(17, 130, 125, 226));
    ImGui::PushStyleColor(ImGuiCol_NavCursor, IM_COL32(255, 183, 67, 255));
    // ImGui truncates constrained window sizes before comparing their scroll extents.
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(std::round(margin), std::round(margin * .84f)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.0f * scale);
    float bottom = origin.y;
    if (!title || home) {
        const bool oneLine = !title && width > line * 38;
        const float navWidth = title ? railWidth : width;
        ImGui::SetNextWindowPos(title ? ImVec2(origin.x, view->Pos.y + view->Size.y * .5f) : origin,
            ImGuiCond_Always, title ? ImVec2(0, .5f) : ImVec2(0, 0));
        ImGui::SetNextWindowSizeConstraints(ImVec2(navWidth, 1), ImVec2(navWidth, height));
        if (focus && home) ImGui::SetNextWindowFocus();
        if (ImGui::Begin(title ? "##MKWiiTitleRail" : "##MKWiiPlayBar", nullptr,
                         fixed | ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::SetWindowFontScale(scale);
            Brand(line * (title ? 1.92f : 1.65f), titleFont);
            if (oneLine) ImGui::SameLine(0, margin * 1.4f);
            else { ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing(); }
            Choices(menu, !title, focus && home, quit);
        }
        bottom = ImGui::GetWindowPos().y + ImGui::GetWindowHeight();
        ImGui::End();
    }
    if (!home && menu.visible) {
        const float y = title ? origin.y : bottom + margin * .5f;
        const float panel = std::min(width, std::clamp(view->Size.x * .64f, 430.0f, 720.0f));
        ImGui::SetNextWindowPos(ImVec2(origin.x, y), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(panel, std::max(1.0f,
            std::min(line * 23.5f, view->Pos.y + view->Size.y - margin - y))), ImGuiCond_Always);
        if (focus) ImGui::SetNextWindowFocus();
        if (ImGui::Begin("##MKWiiSettings", nullptr, fixed)) {
            ImGui::SetWindowFontScale(scale);
            if (focus) {
                ImGui::SetScrollY(0);
                ImGui::SetKeyboardFocusHere();
                ImGui::SetNavCursorVisible(true);
            }
            if (ImGui::Button("Back")) menu.Back();
            else {
                ImGui::SameLine();
                ImGui::AlignTextToFramePadding();
                for (const auto& [label, page] : Sections)
                    if (menu.page == page) ImGui::TextColored(ImVec4(.40f,.98f,.89f,1), "%s", label);
                ImGui::Separator();
                ImGui::PushItemWidth(std::min(230.0f * scale, ImGui::GetContentRegionAvail().x * .40f));
                ImGui::PushTextWrapPos(0);
                settings(menu.page);
                ImGui::PopTextWrapPos();
                ImGui::PopItemWidth();
            }
        }
        ImGui::End();
    }
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor(6);
    ImGui::PopFont();
}

} // namespace MKWiiMenu
