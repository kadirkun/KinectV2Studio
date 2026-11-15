// ImGui layout of the viewer: a sidebar, the four stream panels (plus their GL textures) and the 3D panel's place.
#pragma once

#include "frame_source.h"

#include <imgui.h>
#include <libfreenect2/libfreenect2.hpp>

// One GL texture holding the latest image of a stream. Needs a current GL context for its lifetime.
class StreamTexture {
public:
    StreamTexture();
    ~StreamTexture();
    StreamTexture(const StreamTexture&) = delete;
    StreamTexture& operator=(const StreamTexture&) = delete;

    // rgba: CV_8UC4. bgr: channel order is B,G,R. Alpha is always shown as opaque.
    void upload(const cv::Mat& rgba, bool bgr = false);
    unsigned int id() const { return id_; }
    int width() const { return width_; }
    int height() const { return height_; }

private:
    unsigned int id_ = 0;
    int width_ = 0, height_ = 0;  // 0 until the first upload
};

// What the sidebar shows about recording; filled by main from its Recorder.
struct RecordingStatus {
    bool active = false;
    std::string dir;
    std::uint64_t written = 0, dropped = 0;
    std::string error;  // last start/write error, shown even when not recording
};

// What the user did in the sidebar this frame.
struct UiActions {
    bool recordClicked = false;       // Record/Stop button
    bool depthConfigChanged = false;  // a depth filter edit finished (slider released, checkbox toggled)
};

class ViewerUi {
public:
    // Uploads frames newer than the ones already shown.
    void update(const FrameSet& frames);
    // Draws one frame of UI filling the whole display. Call between ImGui::NewFrame and ImGui::Render.
    // depthConfig: the live device's depth settings, edited in place by the sidebar; nullptr (playback) hides them.
    UiActions draw(const DeviceInfo& info, const RecordingStatus& recording,
                   libfreenect2::Freenect2Device::Config* depthConfig) const;
    // Where the 3D panel (PointCloudView) goes: the right half of the area beside the sidebar.
    static void cloudPanelRect(ImVec2& pos, ImVec2& size);

private:
    std::uint64_t shownId_ = 0;
    StreamTexture colour_, depth_, ir_, registered_;
    cv::Mat depthMm_;  // depth frame shown in the Depth panel, for the hover readout
};
