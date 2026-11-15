#include "viewer_ui.h"

#include "frame_convert.h"

#include <GLFW/glfw3.h>
#include <imgui.h>

#include <algorithm>
#include <cstdint>

#ifndef GL_TEXTURE_SWIZZLE_A
#define GL_TEXTURE_SWIZZLE_A 0x8E45  // GL 3.3 core; not in the GL 1.x header GLFW includes
#endif

namespace {

constexpr float kSidebarWidth = 260.0f;
constexpr float kDepthMinMm = 500.0f;   // Kinect v2 range is ~0.5-4.5 m
constexpr float kDepthMaxMm = 4500.0f;
constexpr float kIrMax = 20000.0f;      // typical indoor IR sits far below 65535; this keeps it visible
constexpr ImGuiWindowFlags kFixed =
    ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
    ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus;
const ImVec4 kWarn(1.0f, 0.45f, 0.35f, 1.0f);
constexpr const char* kNoDevice = "No Kinect v2 detected";

using Status = DeviceInfo::Status;

void drawSidebar(const DeviceInfo& info, ImVec2 size) {
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(size);
    ImGui::Begin("KinectV2Studio", nullptr, kFixed);
    switch (info.status) {
        case Status::Opening:
            ImGui::TextUnformatted("Opening Kinect v2...");
            break;
        case Status::NoDevice:
            ImGui::TextColored(kWarn, "%s", kNoDevice);
            ImGui::TextWrapped("Plug the sensor into a USB 3 port and its power supply, then restart.");
            break;
        case Status::Error:
            ImGui::TextColored(kWarn, "Error");
            ImGui::TextWrapped("%s", info.error.c_str());
            break;
        case Status::Streaming:
            ImGui::TextUnformatted("Device: streaming");
            ImGui::Separator();
            ImGui::Text("Serial:   %s", info.serial.c_str());
            ImGui::Text("Firmware: %s", info.firmware.c_str());
            ImGui::Text("Pipeline: %s", info.pipeline.c_str());
            ImGui::Separator();
            ImGui::Text("Colour FPS: %5.1f", info.colourFps);
            ImGui::Text("Depth FPS:  %5.1f", info.depthFps);
            ImGui::Text("IR FPS:     %5.1f", info.irFps);
            break;
    }
    ImGui::End();
}

void drawCentredText(const char* msg, bool warn) {
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const ImVec2 text = ImGui::CalcTextSize(msg);
    ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + (avail.x - text.x) * 0.5f,
                               ImGui::GetCursorPosY() + (avail.y - text.y) * 0.5f));
    if (warn) {
        ImGui::TextColored(kWarn, "%s", msg);
    } else {
        ImGui::TextUnformatted(msg);
    }
}

// Aspect-fits the texture into the panel, centred.
void drawImage(const StreamTexture& tex) {
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const float scale = std::min(avail.x / tex.width(), avail.y / tex.height());
    const ImVec2 size(tex.width() * scale, tex.height() * scale);
    ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + (avail.x - size.x) * 0.5f,
                               ImGui::GetCursorPosY() + (avail.y - size.y) * 0.5f));
    ImGui::Image(static_cast<ImTextureID>(tex.id()), size);
}

// tex == nullptr: the stream isn't available yet (Registered is KVS-03).
void drawPanel(const char* title, const StreamTexture* tex, const DeviceInfo& info, ImVec2 pos, ImVec2 size) {
    ImGui::SetNextWindowPos(pos);
    ImGui::SetNextWindowSize(size);
    ImGui::Begin(title, nullptr, kFixed);
    if (tex && tex->width() > 0) {
        drawImage(*tex);
    } else if (info.status == Status::NoDevice) {
        drawCentredText(kNoDevice, true);
    } else if (info.status == Status::Error) {
        drawCentredText("No stream (see sidebar)", true);
    } else {
        drawCentredText(tex ? "Waiting for frames..." : "Not available yet", false);
    }
    ImGui::End();
}

}  // namespace

StreamTexture::StreamTexture() {
    glGenTextures(1, &id_);
    glBindTexture(GL_TEXTURE_2D, id_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_A, GL_ONE);  // Kinect colour's 4th byte is undefined
}

StreamTexture::~StreamTexture() { glDeleteTextures(1, &id_); }

void StreamTexture::upload(const cv::Mat& rgba, bool bgr) {
    CV_Assert(rgba.type() == CV_8UC4 && rgba.isContinuous());
    glBindTexture(GL_TEXTURE_2D, id_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, rgba.cols, rgba.rows, 0, bgr ? GL_BGRA : GL_RGBA, GL_UNSIGNED_BYTE,
                 rgba.data);
    width_ = rgba.cols;
    height_ = rgba.rows;
}

void ViewerUi::update(const FrameSet& frames) {
    if (frames.id == shownId_ || frames.id == 0) return;
    shownId_ = frames.id;
    colour_.upload(frames.colour, frames.colourIsBgr);
    depth_.upload(frame_convert::depthToRgba(frames.depth, kDepthMinMm, kDepthMaxMm));
    ir_.upload(frame_convert::irToRgba(frames.ir, kIrMax));
}

void ViewerUi::draw(const DeviceInfo& info) const {
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    drawSidebar(info, ImVec2(kSidebarWidth, display.y));

    // 2x2 grid of panels to the right of the sidebar.
    const float w = (display.x - kSidebarWidth) * 0.5f;
    const float h = display.y * 0.5f;
    const char* titles[4] = {"Colour", "Depth", "IR", "Registered"};
    const StreamTexture* textures[4] = {&colour_, &depth_, &ir_, nullptr};
    for (int i = 0; i < 4; ++i) {
        const ImVec2 pos(kSidebarWidth + (i % 2) * w, (i / 2) * h);
        drawPanel(titles[i], textures[i], info, pos, ImVec2(w, h));
    }
}
