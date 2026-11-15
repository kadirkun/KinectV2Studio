// "3D" panel: the latest point cloud as GL points rendered into an FBO and shown as an ImGui image, with an
// orbit camera (left drag orbit, right/middle drag pan, wheel zoom), Reset view, point size and a Save PLY button.
#pragma once

#include "point_cloud.h"

#include <imgui.h>

#include <string>

class PointCloudView {
public:
    PointCloudView();  // needs a current GL 3.3 context for its whole lifetime
    ~PointCloudView();
    PointCloudView(const PointCloudView&) = delete;
    PointCloudView& operator=(const PointCloudView&) = delete;

    void upload(const PointCloud& cloud);
    // Draws the panel at pos/size (call between ImGui::NewFrame and ImGui::Render). Returns true when Save PLY
    // was clicked. `message` is shown under the controls (last save result).
    bool draw(ImVec2 pos, ImVec2 size, const std::string& message);

private:
    struct Camera {
        float yaw = 0.35f, pitch = 0.17f;  // radians; slightly off-axis so depth is visible at a glance
        float distance = 3.0f;             // metres from target: eye ~1 m behind the sensor, whole room in view
        float targetX = 0.0f, targetY = 0.0f, targetZ = -2.0f;  // display coords (y up, -z forward)
    };

    void handleInput();
    void render(int width, int height);
    void resizeTarget(int width, int height);

    unsigned int program_ = 0, vao_ = 0, xyzVbo_ = 0, rgbVbo_ = 0;
    unsigned int fbo_ = 0, colourTex_ = 0, depthRb_ = 0;
    int fboWidth_ = 0, fboHeight_ = 0;
    int mvpLoc_ = -1;
    int count_ = 0;  // points in the VBOs
    float pointSize_ = 2.0f;
    Camera camera_;
};
