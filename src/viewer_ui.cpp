#include "viewer_ui.h"

#include "frame_convert.h"
#include "kinect_device.h"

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
// Live indoor survey (KVS-08): IR median ~800, p99 ~4400, so white at 4500 and
// gamma 0.5 to lift the dark majority; reflectors above 4500 saturate.
constexpr float kIrMax = 4500.0f;
constexpr float kIrGamma = 0.5f;
constexpr ImGuiWindowFlags kFixed =
    ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
    ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus;
const ImVec4 kWarn(1.0f, 0.45f, 0.35f, 1.0f);
constexpr const char* kNoDevice = "No Kinect v2 detected";

using Status = DeviceInfo::Status;

// Record/Stop button (only while streaming) and recording state. Returns true when the button was clicked.
bool drawRecording(const DeviceInfo& info, const RecordingStatus& rec) {
    bool clicked = false;
    ImGui::Separator();
    if (info.status == Status::Streaming && !info.playback) {
        clicked = ImGui::Button(rec.active ? "Stop" : "Record", ImVec2(-1.0f, 0.0f));
    }
    if (rec.active) {
        ImGui::TextColored(kWarn, "REC");
        ImGui::SameLine();
        ImGui::TextWrapped("%s", rec.dir.c_str());
        ImGui::Text("Frames:  %llu", static_cast<unsigned long long>(rec.written));
        ImGui::Text("Dropped: %llu", static_cast<unsigned long long>(rec.dropped));
    }
    if (!rec.error.empty()) {
        ImGui::TextColored(kWarn, "Recording error");
        ImGui::TextWrapped("%s", rec.error.c_str());
    }
    return clicked;
}

// Min/max depth sliders and filter checkboxes. Returns true when an edit finished: sliders report on
// release, so dragging doesn't restart the stream every frame.
bool drawDepthConfig(DepthConfig& config) {
    constexpr float kMinGapM = 0.1f;
    constexpr ImGuiSliderFlags kClamp = ImGuiSliderFlags_AlwaysClamp;
    ImGui::Separator();
    ImGui::TextUnformatted("Depth filter");
    ImGui::SliderFloat("Min (m)", &config.MinDepth, kDepthLimitMinM, config.MaxDepth - kMinGapM, "%.2f", kClamp);
    bool changed = ImGui::IsItemDeactivatedAfterEdit();
    ImGui::SliderFloat("Max (m)", &config.MaxDepth, config.MinDepth + kMinGapM, kDepthLimitMaxM, "%.2f", kClamp);
    changed |= ImGui::IsItemDeactivatedAfterEdit();
    changed |= ImGui::Checkbox("Bilateral filter", &config.EnableBilateralFilter);
    changed |= ImGui::Checkbox("Edge-aware filter", &config.EnableEdgeAwareFilter);
    return changed;
}

UiActions drawSidebar(const DeviceInfo& info, const RecordingStatus& rec, DepthConfig* depthConfig, ImVec2 size) {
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
            if (info.playback) {
                ImGui::TextUnformatted("Playback");
                ImGui::TextWrapped("%s", info.recording.c_str());
                ImGui::Text("Frame: %llu / %llu", static_cast<unsigned long long>(info.frameIndex + 1),
                            static_cast<unsigned long long>(info.frameCount));
            } else {
                ImGui::TextUnformatted("Device: streaming");
            }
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
    UiActions actions;
    if (depthConfig && info.status == Status::Streaming && !info.playback) {
        actions.depthConfigChanged = drawDepthConfig(*depthConfig);
    }
    actions.recordClicked = drawRecording(info, rec);
    ImGui::End();
    return actions;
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

// ponytail: ImGui's embedded fonts have no U+2014 glyph (it renders as "?"), so a trailing em dash
// is drawn as a line. Upgrade path: load a TTF with that glyph and use TextUnformatted directly.
void textWithEmDash(const std::string& text) {
    static const std::string kEmDash = "—";
    const std::size_t at = text.find(kEmDash);
    if (at == std::string::npos) {
        ImGui::TextUnformatted(text.c_str());
        return;
    }
    ImGui::TextUnformatted(text.substr(0, at).c_str());
    ImGui::SameLine(0.0f, 0.0f);
    const ImVec2 size(ImGui::CalcTextSize("M").x * 1.5f, ImGui::GetTextLineHeight());
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const float y = pos.y + size.y * 0.55f;
    ImGui::GetWindowDrawList()->AddLine(ImVec2(pos.x, y), ImVec2(pos.x + size.x, y),
                                        ImGui::GetColorU32(ImGuiCol_Text), 1.0f);
    ImGui::Dummy(size);
}

// Tooltip with the depth (mm) of the pixel under the cursor, if the last drawn item is hovered.
void drawDepthReadout(const cv::Mat& depthMm) {
    if (depthMm.empty() || !ImGui::IsItemHovered()) return;
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 size = ImGui::GetItemRectSize();
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const int x = std::min(static_cast<int>((mouse.x - min.x) * depthMm.cols / size.x), depthMm.cols - 1);
    const int y = std::min(static_cast<int>((mouse.y - min.y) * depthMm.rows / size.y), depthMm.rows - 1);
    ImGui::BeginTooltip();
    textWithEmDash(frame_convert::depthReadout(x, y, frame_convert::depthAt(depthMm, x, y)));
    ImGui::EndTooltip();
}

// depthMm: non-empty only for the Depth panel, enables the hover readout.
void drawPanel(const char* title, const StreamTexture& tex, const cv::Mat& depthMm, const DeviceInfo& info,
               ImVec2 pos, ImVec2 size) {
    ImGui::SetNextWindowPos(pos);
    ImGui::SetNextWindowSize(size);
    ImGui::Begin(title, nullptr, kFixed);
    if (tex.width() > 0) {
        drawImage(tex);
        drawDepthReadout(depthMm);
    } else if (info.status == Status::NoDevice) {
        drawCentredText(kNoDevice, true);
    } else if (info.status == Status::Error) {
        drawCentredText("No stream (see sidebar)", true);
    } else {
        drawCentredText("Waiting for frames...", false);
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
    depthMm_ = frames.depth;  // shared buffer, never written after publishing
    depth_.upload(frame_convert::depthToRgba(frames.depth, kDepthMinMm, kDepthMaxMm));
    ir_.upload(frame_convert::irToRgba(frames.ir, kIrMax, kIrGamma));
    registered_.upload(frames.registered, frames.colourIsBgr);
}

UiActions ViewerUi::draw(const DeviceInfo& info, const RecordingStatus& recording, DepthConfig* depthConfig) const {
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    const UiActions actions = drawSidebar(info, recording, depthConfig, ImVec2(kSidebarWidth, display.y));

    // 2x2 grid of panels in the left half of the area right of the sidebar; the right half is the 3D panel.
    const float w = (display.x - kSidebarWidth) * 0.25f;
    const float h = display.y * 0.5f;
    const char* titles[4] = {"Colour", "Depth", "IR", "Registered"};
    const StreamTexture* textures[4] = {&colour_, &depth_, &ir_, &registered_};
    const cv::Mat none;
    for (int i = 0; i < 4; ++i) {
        const ImVec2 pos(kSidebarWidth + (i % 2) * w, (i / 2) * h);
        drawPanel(titles[i], *textures[i], textures[i] == &depth_ ? depthMm_ : none, info, pos, ImVec2(w, h));
    }
    return actions;
}

void ViewerUi::cloudPanelRect(ImVec2& pos, ImVec2& size) {
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    const float half = (display.x - kSidebarWidth) * 0.5f;
    pos = ImVec2(kSidebarWidth + half, 0.0f);
    size = ImVec2(half, display.y);
}
