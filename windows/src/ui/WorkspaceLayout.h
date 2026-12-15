#pragma once
#include "imgui.h"
#include <functional>
#include <string>

namespace visual_spc {
enum class Layout { Single, Analysis, Split, Focus };
struct WorkspaceMode {
    Layout layout = Layout::Single, previous = Layout::Single;
    void choose(Layout next) {
        if (next == Layout::Focus && layout != Layout::Focus) previous = layout;
        layout = next;
    }
    void exitFocus() { if (layout == Layout::Focus) layout = previous; }
    bool split(int panel) const { return layout == Layout::Split && (panel == 0 || panel == 3); }
    bool inspect(int panel) const { return layout == Layout::Analysis && panel >= 0 && panel <= 3; }
    bool aramVisible(int panel) const { return panel == 0 || split(panel); }
    bool spectrumVisible(int panel) const { return panel == 3 || split(panel); }
};
struct SplitGeometry { ImVec2 first, second; bool horizontal; };
SplitGeometry splitGeometry(ImVec2 available, float dpi, float gap);
bool segmentButton(const char* label, bool selected, bool tab = false);
inline constexpr ImGuiWindowFlags fixedRegionFlags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
struct SidebarState { bool open = true, pinned = false; };
struct FooterText { std::string inspection, legend, live, performance, detail; };
struct WorkspaceGeometry {
    ImVec2 playerPosition, playerSize, libraryPosition, librarySize, tabPosition, tabSize, footerPosition, footerSize;
};
WorkspaceGeometry workspaceGeometry(ImVec2 origin, ImVec2 size, float footerHeight, float dpi, SidebarState);
// Draw player first, then the overlaid library/tab. Only a pinned, open library
// reserves width. Callbacks inherit independent child clipping/input regions.
bool drawWorkspace(SidebarState&, const std::function<void()>& player,
    const std::function<void()>& library, const std::function<FooterText()>& footer);

class FlowToolbar {
    float right_;
    bool first_ = true;
public:
    FlowToolbar() : right_(ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x) {}
    void next(float width) {
        if (!first_ && ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + width <= right_)
            ImGui::SameLine();
        first_ = false;
    }
    static float buttonWidth(const char* label) {
        return ImGui::CalcTextSize(label, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2;
    }
    static float toggleWidth(const char* label) {
        return ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x + ImGui::CalcTextSize(label).x;
    }
};
}
