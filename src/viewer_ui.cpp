#include "viewer_ui.h"

#include <imgui.h>

namespace {

constexpr float kSidebarWidth = 260.0f;
constexpr ImGuiWindowFlags kFixed =
    ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
    ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus;
const ImVec4 kWarn(1.0f, 0.45f, 0.35f, 1.0f);
constexpr const char* kNoDevice = "No Kinect v2 detected";

void drawSidebar(const ViewerState& state, ImVec2 size) {
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(size);
    ImGui::Begin("KinectV2Studio", nullptr, kFixed);
    if (state.deviceFound) {
        ImGui::TextUnformatted("Device: connected");
    } else {
        ImGui::TextColored(kWarn, "%s", kNoDevice);
        ImGui::TextWrapped("Plug the sensor into a USB 3 port and its power supply, then restart.");
    }
    ImGui::End();
}

void drawPanel(const char* title, const ViewerState& state, ImVec2 pos, ImVec2 size) {
    ImGui::SetNextWindowPos(pos);
    ImGui::SetNextWindowSize(size);
    ImGui::Begin(title, nullptr, kFixed);
    const char* msg = state.deviceFound ? "Waiting for frames..." : kNoDevice;
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const ImVec2 text = ImGui::CalcTextSize(msg);
    ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + (avail.x - text.x) * 0.5f,
                               ImGui::GetCursorPosY() + (avail.y - text.y) * 0.5f));
    if (state.deviceFound) {
        ImGui::TextUnformatted(msg);
    } else {
        ImGui::TextColored(kWarn, "%s", msg);
    }
    ImGui::End();
}

}  // namespace

void drawViewer(const ViewerState& state) {
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    drawSidebar(state, ImVec2(kSidebarWidth, display.y));

    // 2x2 grid of panels to the right of the sidebar.
    const float w = (display.x - kSidebarWidth) * 0.5f;
    const float h = display.y * 0.5f;
    const char* titles[4] = {"Colour", "Depth", "IR", "Registered"};
    for (int i = 0; i < 4; ++i) {
        const ImVec2 pos(kSidebarWidth + (i % 2) * w, (i / 2) * h);
        drawPanel(titles[i], state, pos, ImVec2(w, h));
    }
}
