// ImGui layout of the viewer: a sidebar and the four stream panels, plus the GL textures they show.
#pragma once

#include "kinect_device.h"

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

class ViewerUi {
public:
    // Uploads frames newer than the ones already shown.
    void update(const FrameSet& frames);
    // Draws one frame of UI filling the whole display. Call between ImGui::NewFrame and ImGui::Render.
    void draw(const DeviceInfo& info) const;

private:
    std::uint64_t shownId_ = 0;
    StreamTexture colour_, depth_, ir_, registered_;
    cv::Mat depthMm_;  // depth frame shown in the Depth panel, for the hover readout
};
