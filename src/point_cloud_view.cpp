#include "point_cloud_view.h"

#define GL_GLEXT_PROTOTYPES  // GL 3.3 entry points are exported by libGL/libOpenGL (glvnd) on Linux
#define GLFW_INCLUDE_GLEXT
#include <GLFW/glfw3.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>

namespace {

constexpr ImGuiWindowFlags kPanelFlags =
    ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
    ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollbar |
    ImGuiWindowFlags_NoScrollWithMouse;
constexpr float kFovY = 1.0f;  // radians (~57°), close to the Kinect v2 depth camera's 60° vertical FOV
constexpr float kNear = 0.05f, kFar = 50.0f;

const char* kVertexShader = R"(#version 330 core
layout(location = 0) in vec3 xyz;
layout(location = 1) in vec3 rgb;
uniform mat4 mvp;
out vec3 colour;
void main() {
    gl_Position = mvp * vec4(xyz, 1.0);
    colour = rgb;
}
)";

const char* kFragmentShader = R"(#version 330 core
in vec3 colour;
out vec4 fragColour;
void main() { fragColour = vec4(colour, 1.0); }
)";

unsigned int compile(GLenum type, const char* source) {
    const GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024] = {};
        glGetShaderInfoLog(shader, sizeof log, nullptr, log);
        glDeleteShader(shader);
        throw std::runtime_error(std::string("point cloud shader: ") + log);
    }
    return shader;
}

cv::Vec3f normalised(const cv::Vec3f& v) { return v * (1.0f / static_cast<float>(cv::norm(v))); }

// Right-handed view matrix (gluLookAt).
cv::Matx44f lookAt(const cv::Vec3f& eye, const cv::Vec3f& target, const cv::Vec3f& up) {
    const cv::Vec3f f = normalised(target - eye);
    const cv::Vec3f s = normalised(f.cross(up));
    const cv::Vec3f u = s.cross(f);
    return {s[0], s[1], s[2], -s.dot(eye),
            u[0], u[1], u[2], -u.dot(eye),
            -f[0], -f[1], -f[2], f.dot(eye),
            0, 0, 0, 1};
}

cv::Matx44f perspective(float fovY, float aspect, float near, float far) {
    const float t = 1.0f / std::tan(fovY / 2.0f);
    return {t / aspect, 0, 0, 0,
            0, t, 0, 0,
            0, 0, (far + near) / (near - far), 2 * far * near / (near - far),
            0, 0, -1, 0};
}

}  // namespace

PointCloudView::PointCloudView() {
    const GLuint vs = compile(GL_VERTEX_SHADER, kVertexShader);
    const GLuint fs = compile(GL_FRAGMENT_SHADER, kFragmentShader);
    program_ = glCreateProgram();
    glAttachShader(program_, vs);
    glAttachShader(program_, fs);
    glLinkProgram(program_);
    glDeleteShader(vs);  // flagged; freed with the program
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(program_, GL_LINK_STATUS, &ok);
    if (!ok) {
        glDeleteProgram(program_);
        throw std::runtime_error("point cloud shader: link failed");
    }
    mvpLoc_ = glGetUniformLocation(program_, "mvp");

    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &xyzVbo_);
    glGenBuffers(1, &rgbVbo_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, xyzVbo_);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(cv::Vec3f), nullptr);
    glEnableVertexAttribArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, rgbVbo_);
    glVertexAttribPointer(1, 3, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(cv::Vec3b), nullptr);
    glEnableVertexAttribArray(1);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    glGenFramebuffers(1, &fbo_);
    glGenTextures(1, &colourTex_);
    glGenRenderbuffers(1, &depthRb_);
}

PointCloudView::~PointCloudView() {
    glDeleteRenderbuffers(1, &depthRb_);
    glDeleteTextures(1, &colourTex_);
    glDeleteFramebuffers(1, &fbo_);
    glDeleteBuffers(1, &rgbVbo_);
    glDeleteBuffers(1, &xyzVbo_);
    glDeleteVertexArrays(1, &vao_);
    glDeleteProgram(program_);
}

void PointCloudView::upload(const PointCloud& cloud) {
    glBindBuffer(GL_ARRAY_BUFFER, xyzVbo_);
    glBufferData(GL_ARRAY_BUFFER, cloud.xyz.size() * sizeof(cv::Vec3f), cloud.xyz.data(), GL_STREAM_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, rgbVbo_);
    glBufferData(GL_ARRAY_BUFFER, cloud.rgb.size() * sizeof(cv::Vec3b), cloud.rgb.data(), GL_STREAM_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    count_ = static_cast<int>(cloud.xyz.size());
}

void PointCloudView::resizeTarget(int width, int height) {
    if (width == fboWidth_ && height == fboHeight_) return;
    glBindTexture(GL_TEXTURE_2D, colourTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glBindRenderbuffer(GL_RENDERBUFFER, depthRb_);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colourTex_, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depthRb_);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::fprintf(stderr, "point cloud framebuffer incomplete (%dx%d)\n", width, height);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
    fboWidth_ = width;
    fboHeight_ = height;
}

// Mouse on the last item (the image area): left drag orbits, right/middle drag pans, wheel zooms.
void PointCloudView::handleInput() {
    const ImGuiIO& io = ImGui::GetIO();
    Camera& c = camera_;
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.0f)) {
        c.yaw -= io.MouseDelta.x * 0.01f;
        c.pitch = std::clamp(c.pitch + io.MouseDelta.y * 0.01f, -1.55f, 1.55f);
    }
    if (ImGui::IsItemActive() && (ImGui::IsMouseDragging(ImGuiMouseButton_Right, 0.0f) ||
                                  ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0.0f))) {
        // Move the target in the view plane: right = (cos yaw, 0, -sin yaw), up = world up rotated by pitch.
        const float k = c.distance * 0.002f;
        const float sy = std::sin(c.yaw), cy = std::cos(c.yaw), sp = std::sin(c.pitch), cp = std::cos(c.pitch);
        const float dx = -io.MouseDelta.x * k, dy = io.MouseDelta.y * k;
        c.targetX += dx * cy + dy * -sp * sy;
        c.targetY += dy * cp;
        c.targetZ += dx * -sy + dy * -sp * cy;
    }
    if (ImGui::IsItemHovered() && io.MouseWheel != 0.0f) {
        c.distance = std::clamp(c.distance * std::pow(0.9f, io.MouseWheel), 0.1f, 20.0f);
    }
}

void PointCloudView::render(int width, int height) {
    resizeTarget(width, height);
    const Camera& c = camera_;
    const cv::Vec3f target(c.targetX, c.targetY, c.targetZ);
    const cv::Vec3f eye = target + c.distance * cv::Vec3f(std::cos(c.pitch) * std::sin(c.yaw), std::sin(c.pitch),
                                                          std::cos(c.pitch) * std::cos(c.yaw));
    // Cloud axes are image axes (y down, z forward); display is GL (y up, camera looks down -z).
    const cv::Matx44f flip(1, 0, 0, 0, 0, -1, 0, 0, 0, 0, -1, 0, 0, 0, 0, 1);
    const cv::Matx44f mvp = perspective(kFovY, static_cast<float>(width) / height, kNear, kFar) *
                            lookAt(eye, target, cv::Vec3f(0, 1, 0)) * flip;

    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glViewport(0, 0, width, height);
    glClearColor(0.12f, 0.12f, 0.14f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    glUseProgram(program_);
    glUniformMatrix4fv(mvpLoc_, 1, GL_TRUE, mvp.val);  // Matx is row-major
    glPointSize(pointSize_);
    glBindVertexArray(vao_);
    glDrawArrays(GL_POINTS, 0, count_);
    glBindVertexArray(0);
    glUseProgram(0);
    glDisable(GL_DEPTH_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

bool PointCloudView::draw(ImVec2 pos, ImVec2 size, const std::string& message) {
    ImGui::SetNextWindowPos(pos);
    ImGui::SetNextWindowSize(size);
    ImGui::Begin("3D", nullptr, kPanelFlags);
    if (ImGui::Button("Reset view")) camera_ = Camera{};
    ImGui::SameLine();
    const bool save = ImGui::Button("Save PLY");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::SliderFloat("##pointsize", &pointSize_, 1.0f, 10.0f, "Point size %.0f px");
    if (!message.empty()) ImGui::TextWrapped("%s", message.c_str());

    const ImVec2 avail = ImGui::GetContentRegionAvail();
    if (avail.x >= 1.0f && avail.y >= 1.0f) {
        ImGui::InvisibleButton("##view", avail, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight |
                                                    ImGuiButtonFlags_MouseButtonMiddle);
        handleInput();
        const ImVec2 scale = ImGui::GetIO().DisplayFramebufferScale;
        render(std::max(1, static_cast<int>(avail.x * scale.x)), std::max(1, static_cast<int>(avail.y * scale.y)));
        // GL textures are bottom-up: flip v.
        ImGui::GetWindowDrawList()->AddImage(static_cast<ImTextureID>(colourTex_), ImGui::GetItemRectMin(),
                                             ImGui::GetItemRectMax(), ImVec2(0, 1), ImVec2(1, 0));
        if (count_ == 0) {
            const char* text = "Waiting for points...";
            const ImVec2 t = ImGui::CalcTextSize(text);
            const ImVec2 min = ImGui::GetItemRectMin();
            ImGui::GetWindowDrawList()->AddText(ImVec2(min.x + (avail.x - t.x) / 2, min.y + (avail.y - t.y) / 2),
                                                ImGui::GetColorU32(ImGuiCol_TextDisabled), text);
        }
    }
    ImGui::End();
    return save;
}
