#pragma once

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>
#include <string>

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

inline constexpr ImGuiWindowFlags Fixed = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove |
    ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings;

inline float Scale(ImVec2 size) {
    return std::clamp(std::min(size.y / 560.f, size.x / 730.f), .85f, 2.65f);
}

inline float Scale() { return Scale(ImGui::GetMainViewport()->Size); }

inline float FontDensity(ImVec2 size, ImVec2 framebufferScale) {
    const float physicalScale = Scale(size) * std::max(framebufferScale.x, framebufferScale.y);
    return std::clamp(std::round(physicalScale * 16.f) / 16.f, .75f, 6.f);
}

// Keep the logical font sizes and live font pointers. Aurora uploads the new
// texels before its next ImGui frame, after the old GPU draw lists finish.
inline bool SetFontDensity(ImFontAtlas& atlas, ImFont* body, ImFont* title, float density) {
    if (atlas.Locked) return false;
    bool changed = false;
    for (auto& source : atlas.Sources) {
        if ((source.DstFont == body || source.DstFont == title) && source.RasterizerDensity != density) {
            source.RasterizerDensity = density;
            changed = true;
        }
    }
    if (changed) {
        atlas.ClearTexData();
        atlas.TexReady = false;
    }
    return changed;
}

struct Skin {
    int colors = 0;
    explicit Skin(int opacity, ImFont* font) {
        const int fill = std::clamp(opacity, 0, 100) * 255 / 100;
        const auto color = [&](ImGuiCol id, ImU32 value) { ImGui::PushStyleColor(id, value); ++colors; };
        color(ImGuiCol_WindowBg, IM_COL32(9, 23, 43, fill));
        color(ImGuiCol_PopupBg, IM_COL32(13, 30, 50, fill));
        color(ImGuiCol_ChildBg, IM_COL32(0, 0, 0, 0));
        color(ImGuiCol_Text, IM_COL32(247, 252, 255, 255));
        color(ImGuiCol_TextDisabled, IM_COL32(192, 210, 227, 255));
        color(ImGuiCol_Border, IM_COL32(140, 212, 245, 138));
        color(ImGuiCol_Separator, IM_COL32(124, 208, 243, 150));
        color(ImGuiCol_Button, IM_COL32(22, 59, 91, fill));
        color(ImGuiCol_FrameBg, IM_COL32(30, 65, 94, fill));
        color(ImGuiCol_Header, IM_COL32(24, 83, 124, fill));
        for (auto id : {ImGuiCol_ButtonHovered, ImGuiCol_FrameBgHovered, ImGuiCol_HeaderHovered})
            color(id, IM_COL32(19, 104, 159, fill));
        for (auto id : {ImGuiCol_ButtonActive, ImGuiCol_FrameBgActive, ImGuiCol_HeaderActive})
            color(id, IM_COL32(17, 119, 177, fill));
        color(ImGuiCol_NavCursor, IM_COL32(255, 211, 68, 255));
        color(ImGuiCol_CheckMark, IM_COL32(112, 231, 255, 255));
        color(ImGuiCol_SliderGrab, IM_COL32(88, 214, 249, 255));
        color(ImGuiCol_SliderGrabActive, IM_COL32(255, 211, 68, 255));
        color(ImGuiCol_ModalWindowDimBg, IM_COL32(3, 12, 25, fill / 2));
        const float s = Scale();
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(std::round(16*s), std::round(12*s)));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(std::round(9*s), std::round(5*s)));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(std::round(8*s), std::round(6*s)));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 6*s);
        ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 6*s);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3*s);
        ImGui::PushFont(font ? font : ImGui::GetFont());
    }
    ~Skin() { ImGui::PopFont(); ImGui::PopStyleVar(6); ImGui::PopStyleColor(colors); }
};

inline void Mark(ImDrawList* draw, ImVec2 p, float side) {
    auto v = [&](float x, float y) { return ImVec2(p.x + x * side, p.y + y * side); };
    constexpr ImU32 teal = IM_COL32(0, 235, 219, 255), amber = IM_COL32(255, 155, 24, 255);
    draw->AddRectFilled(p, v(1, 1), IM_COL32(10, 22, 49, 245), side * .19f);
    draw->AddQuadFilled(v(.09f,.73f), v(.31f,.31f), v(.46f,.31f), v(.25f,.73f), teal);
    draw->AddQuadFilled(v(.31f,.31f), v(.45f,.31f), v(.58f,.62f), v(.46f,.63f), teal);
    draw->AddQuadFilled(v(.46f,.63f), v(.60f,.41f), v(.80f,.41f), v(.57f,.63f), teal);
    draw->AddQuadFilled(v(.73f,.41f), v(.88f,.41f), v(.76f,.73f), v(.63f,.73f), teal);
    draw->AddQuadFilled(v(.60f,.41f), v(.72f,.28f), v(.85f,.28f), v(.88f,.41f), amber);
}

inline void Lettering(ImDrawList* draw, ImVec2 pos, const char* text) {
    const float edge = std::max(1.f, std::round(Scale() * .55f));
    const ImU32 ink = IM_COL32(5, 14, 28, 230);
    draw->AddText({pos.x-edge, pos.y}, ink, text);
    draw->AddText({pos.x+edge, pos.y}, ink, text);
    draw->AddText({pos.x, pos.y-edge}, ink, text);
    draw->AddText({pos.x, pos.y+edge}, ink, text);
    draw->AddText(pos, IM_COL32(250, 254, 255, 255), text);
}

inline void Brand(float side, ImFont* titleFont) {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    Mark(ImGui::GetWindowDrawList(), p, side);
    ImGui::PushFont(titleFont ? titleFont : ImGui::GetFont());
    constexpr const char* name = "MKWiiRecomp";
    const bool big = ImGui::CalcTextSize(name).x + side + gap <= ImGui::GetContentRegionAvail().x;
    if (!big) ImGui::PopFont();
    const ImVec2 text = ImGui::CalcTextSize(name);
    const float height = std::max(side, text.y);
    Lettering(ImGui::GetWindowDrawList(), {p.x + side + gap, p.y + (height-text.y)*.5f}, name);
    ImGui::Dummy({side + gap + text.x, height});
    if (big) ImGui::PopFont();
}

// Keep ImGui's button hit testing and navigation, then paint an original slanted race plate.
inline bool RaceButton(const char* label, ImVec2 size, bool selected = false) {
    if (size.x <= 0) size.x = std::max(1.f, ImGui::GetContentRegionAvail().x);
    const ImVec4 normal = ImGui::GetStyleColorVec4(ImGuiCol_Button);
    ImGui::PushID(label);
    for (auto id : {ImGuiCol_Button, ImGuiCol_ButtonHovered, ImGuiCol_ButtonActive, ImGuiCol_NavCursor})
        ImGui::PushStyleColor(id, ImVec4(0, 0, 0, 0));
    const bool pressed = ImGui::Button("##action", size);
    ImGui::PopStyleColor(4);
    const bool hot = ImGui::IsItemHovered() || (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible);
    ImDrawList* d = ImGui::GetWindowDrawList();
    const auto a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    const float scale = Scale();
    const float stroke = (hot ? 2.3f : 1.15f) * scale;
    // The outline is centered on the path. Leave room for its sharp joins and
    // anti-aliasing even at fullscreen scale and when a button touches a clip edge.
    const float inset = std::min(std::ceil(2.3f * scale + 1.f), .25f * std::min(b.x-a.x, b.y-a.y));
    const ImVec2 lo(a.x + inset, a.y + inset), hi(b.x - inset, b.y - inset);
    const float cut = std::min((hi.y-lo.y)*.24f, (hi.x-lo.x)*.12f);
    const ImVec2 corners[] = {{lo.x+cut,lo.y},{hi.x,lo.y},{hi.x-cut,hi.y},{lo.x,hi.y}};
    d->AddConvexPolyFilled(corners, 4, hot || selected ? ImGui::GetColorU32(ImGuiCol_ButtonHovered)
                                                       : ImGui::GetColorU32(normal));
    const ImU32 edge = hot ? IM_COL32(255, 216, 79, 255) :
                       selected ? IM_COL32(93, 228, 254, 255) : IM_COL32(168, 219, 238, 174);
    const float stripe = std::min(3.f * scale, (hi.x-lo.x)*.10f);
    d->AddQuadFilled(corners[0], {corners[0].x+stripe,lo.y}, {lo.x+stripe,hi.y}, corners[3], edge);
    d->AddPolyline(corners, 4, edge, ImDrawFlags_Closed, stroke);
    const auto t = ImGui::CalcTextSize(label);
    Lettering(d, {std::floor((a.x+b.x-t.x)*.5f), std::floor((a.y+b.y-t.y)*.5f)}, label);
    ImGui::PopID();
    return pressed;
}

inline void Heading(const char* label, ImFont* titleFont = nullptr) {
    ImGui::PushFont(titleFont ? titleFont : ImGui::GetFont());
    const auto p = ImGui::GetCursorScreenPos();
    auto* d = ImGui::GetWindowDrawList();
    const float h = ImGui::GetTextLineHeight(), w = h * .18f;
    d->AddQuadFilled({p.x+w,p.y+2},{p.x+2*w,p.y+2},{p.x+w,p.y+h-2},{p.x,p.y+h-2},
                     IM_COL32(75, 216, 249, 255));
    Lettering(d, {p.x+w*3,p.y}, label);
    ImGui::Dummy({ImGui::CalcTextSize(label).x+w*3,h});
    ImGui::PopFont();
    ImGui::Separator();
}

inline bool BeginDialog(const char* id, bool& open) {
    if (!open && !ImGui::IsPopupOpen(id)) return false;
    if (open && !ImGui::IsPopupOpen(id)) ImGui::OpenPopup(id);
    const auto* v = ImGui::GetMainViewport();
    const float w = std::min(v->Size.x - 12.f, std::max(320.f*Scale(), v->Size.x*.70f));
    ImGui::SetNextWindowPos(v->GetCenter(), ImGuiCond_Always, {.5f,.5f});
    ImGui::SetNextWindowSizeConstraints({w,std::min(v->Size.y*.36f,170.f*Scale())},
                                        {w,std::max(1.f,v->Size.y-12.f)});
    if (!ImGui::BeginPopupModal(id, &open, Fixed | ImGuiWindowFlags_AlwaysAutoResize)) return false;
    ImGui::SetWindowFontScale(Scale());
    return true;
}

inline bool Confirm(const char* id, bool& open, ImFont* titleFont, const char* title,
                    const char* message, const char* cancel, const char* accept) {
    if (!BeginDialog(id, open)) return false;
    Heading(title, titleFont);
    ImGui::Spacing();
    ImGui::TextWrapped("%s", message);
    ImGui::Spacing();
    const ImVec2 size((ImGui::GetContentRegionAvail().x-ImGui::GetStyle().ItemSpacing.x)*.5f,
                      ImGui::GetTextLineHeight()*1.9f);
    if (ImGui::IsWindowAppearing()) { ImGui::SetKeyboardFocusHere(); ImGui::SetNavCursorVisible(true); }
    if (RaceButton(cancel,size)) open = false;
    ImGui::SameLine();
    const bool accepted = RaceButton(accept,size);
    if (accepted) open = false;
    if (!open) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
    return accepted;
}

inline float DrawHint(const std::string& shortcut, ImFont* titleFont) {
    const auto* v = ImGui::GetMainViewport();
    const float scale = Scale();
    const float gap = std::round(9.f * scale);
    const float bottomInset = std::round(3.f * scale);
    ImGui::SetNextWindowPos({v->Pos.x+gap,v->Pos.y+v->Size.y-bottomInset},ImGuiCond_Always,{0,1});
    ImGui::SetNextWindowSizeConstraints({std::max(1.f,v->Size.x-2*gap),1},
                                        {std::max(1.f,v->Size.x-2*gap),v->Size.y});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {ImGui::GetStyle().WindowPadding.x, std::round(5.f * scale)});
    ImGui::Begin("##MKWiiStartHelp", nullptr, Fixed | ImGuiWindowFlags_AlwaysAutoResize |
                 ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoFocusOnAppearing);
    ImGui::SetWindowFontScale(Scale());
    ImGui::PushFont(titleFont ? titleFont : ImGui::GetFont());
    ImGui::TextWrapped("%s", shortcut.c_str());
    ImGui::PopFont();
    const float height = ImGui::GetWindowHeight() + bottomInset;
    ImGui::End();
    ImGui::PopStyleVar();
    return height;
}

template<class Quit>
void Choices(State& menu, ImVec2 size, bool focus, Quit quit) {
    const bool horizontal = !menu.title;
    if (focus) { ImGui::SetKeyboardFocusHere(); ImGui::SetNavCursorVisible(true); }
    if (RaceButton(menu.title ? "Play" : "Resume",size)) menu.SetVisible(false);
    for (const auto& [label,page] : Sections) {
        if (horizontal) ImGui::SameLine();
        if (RaceButton(label,size,menu.page == page)) menu.Open(page);
    }
    if (horizontal) ImGui::SameLine();
    if (RaceButton("Quit",size)) { menu.passThrough = false; quit(); }
}

template<class Settings, class Quit>
void Draw(State& menu, ImFont* titleFont, const std::string& shortcut, Settings settings, Quit quit) {
    if (!menu.visible) return;
    const auto* view = ImGui::GetMainViewport();
    const float s = Scale(), gap = std::round(10*s);
    const float width = std::max(1.f,view->Size.x-2*gap);
    const bool home = menu.page == Page::Home, title = menu.title;
    const bool focus = std::exchange(menu.focus,false);
    float bottom = view->Pos.y;
    if (title && home) {
        const float footer = DrawHint(shortcut,titleFont);
        const float railWidth = std::min(width,std::clamp(view->Size.x*.31f,216.f*s,370.f*s));
        ImGui::SetNextWindowPos(view->Pos, ImGuiCond_Always);
        ImGui::SetNextWindowSize({railWidth,view->Size.y},ImGuiCond_Always);
        if (focus) ImGui::SetNextWindowFocus();
        if (ImGui::Begin("##MKWiiTitleRail",nullptr,Fixed|ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_NoScrollbar)) {
            ImGui::SetWindowFontScale(s);
            const float available = std::max(1.f,view->Size.y-footer-2*ImGui::GetStyle().WindowPadding.y-gap);
            if (ImGui::BeginChild("TitleActions", {0, available}, ImGuiChildFlags_NavFlattened, ImGuiWindowFlags_NoBackground)) {
                const float line = ImGui::GetTextLineHeight();
                const bool compact = view->Size.y <= 360.f;
                const float spacing = std::round((compact ? 3.f : 5.f) * s);
                ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {ImGui::GetStyle().ItemSpacing.x, spacing});
                const float brandSide = line * (compact ? 1.52f : 1.8f);
                const float buttonHeight = std::round(line * (compact ? 1.38f : 1.69f));
                const float left = ImGui::GetCursorScreenPos().x - view->Pos.x;
                const float buttonWidth = std::max(1.f, std::min(ImGui::GetContentRegionAvail().x * .9f,
                                                                 view->Size.x * .262f - left));
                // Position the mark below the title artwork in the centered widescreen picture.
                const float pictureHeight = std::min(view->Size.y, view->Size.x * 9.f / 16.f);
                const float titleTop = (view->Size.y-pictureHeight)*.5f + pictureHeight*.285f;
                const float groupHeight = brandSide + 5.f * (buttonHeight + spacing);
                const float topInChild = view->Pos.y + titleTop - ImGui::GetWindowPos().y;
                ImGui::SetCursorPosY(std::floor(std::clamp(topInChild, 0.f, std::max(0.f, available-groupHeight))));
                Brand(brandSide, titleFont);
                Choices(menu, {buttonWidth, buttonHeight}, focus, quit);
                ImGui::PopStyleVar();
            }
            ImGui::EndChild();
        }
        ImGui::End();
    } else if (!title) {
        ImGui::SetNextWindowPos({view->Pos.x+gap,view->Pos.y+gap},ImGuiCond_Always);
        ImGui::SetNextWindowSizeConstraints({width,1},{width,std::max(1.f,view->Size.y-2*gap)});
        if (focus && home) ImGui::SetNextWindowFocus();
        if (ImGui::Begin("##MKWiiPlayBar",nullptr,Fixed|ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::SetWindowFontScale(s);
            const float line = ImGui::GetTextLineHeight();
            Brand(line*1.55f,titleFont);
            if (width > line*43) ImGui::SameLine(0,gap*1.5f);
            const float buttonWidth = std::max(1.f, (ImGui::GetContentRegionAvail().x-4*ImGui::GetStyle().ItemSpacing.x)/5);
            Choices(menu, {buttonWidth, line*1.65f}, focus && home, quit);
        }
        bottom = ImGui::GetWindowPos().y + ImGui::GetWindowHeight();
        ImGui::End();
    }
    if (!home && menu.visible) {
        const float y = bottom + gap;
        ImGui::SetNextWindowPos({view->Pos.x+gap,y},ImGuiCond_Always);
        ImGui::SetNextWindowSize({width,std::max(1.f,view->Pos.y+view->Size.y-gap-y)},ImGuiCond_Always);
        if (focus) ImGui::SetNextWindowFocus();
        if (ImGui::Begin("##MKWiiSettings",nullptr,Fixed)) {
            ImGui::SetWindowFontScale(s);
            if (focus) { ImGui::SetScrollY(0); ImGui::SetKeyboardFocusHere(); ImGui::SetNavCursorVisible(true); }
            if (RaceButton("Back",{ImGui::GetTextLineHeight()*4,ImGui::GetTextLineHeight()*1.6f})) menu.Back();
            else {
                ImGui::SameLine(0,gap*1.6f);
                for (const auto& [label,page] : Sections) if (menu.page == page) Heading(label,titleFont);
                ImGui::PushItemWidth(std::min(ImGui::GetContentRegionAvail().x*.48f,370*s));
                ImGui::PushTextWrapPos(0);
                settings(menu.page);
                ImGui::PopTextWrapPos();
                ImGui::PopItemWidth();
            }
        }
        ImGui::End();
    }
}

} // namespace MKWiiMenu
