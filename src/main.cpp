// kinect_viewer entry point: CLI flags, GLFW window, ImGui frame loop, --screenshot check mode.
#include "kinect_device.h"
#include "point_cloud.h"
#include "point_cloud_view.h"
#include "recorder.h"
#include "recording_player.h"
#include "viewer_ui.h"

#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <opencv2/core.hpp>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <memory>
#include <string>

namespace {

struct Options {
    std::string screenshot;  // empty = interactive
    int frames = 60;
    Pipeline pipeline = Pipeline::Auto;
    bool hover = false;  // --hover: fixed mouse position fed to ImGui every frame
    float hoverX = 0.0f, hoverY = 0.0f;
    std::string record;  // --record DIR: record from the first frame set; empty = off
    std::string play;    // --play DIR: play a recording instead of the sensor; empty = live
    std::string ply;     // --ply FILE: write the point cloud after N frames and exit; empty = off
    DepthConfig depth;   // live depth settings; --depth-range sets min/max
    bool depthRange = false;
};

void printUsage() {
    std::fprintf(stderr,
                 "usage: kinect_viewer [--pipeline cpu|gl|cl|cuda] [--screenshot FILE.png] [--ply FILE.ply] [--frames N] [--hover X Y] [--depth-range MIN MAX] [--record DIR | --play DIR]\n"
                 "  --pipeline P       depth pipeline (default: cl if an OpenCL platform exists, else cpu)\n"
                 "  --screenshot FILE  render N frames, save the window to FILE, exit\n"
                 "  --ply FILE         render N frames, write the current point cloud to FILE (binary PLY), exit\n"
                 "  --frames N         frames to render before --screenshot / --ply (default 60)\n"
                 "  --hover X Y        hold the mouse at window (not framebuffer) coordinates X Y (checks the depth readout)\n"
                 "  --depth-range MIN MAX  live depth clipping in metres, 0.1 <= MIN < MAX <= 8 (default 0.5 4.5; sidebar adjusts it)\n"
                 "  --record DIR     record from launch into DIR (recording format v1) until the app exits\n"
                 "  --play DIR         play the recording in DIR (looping) instead of the sensor\n");
}

bool parseCoord(const char* text, float& out) {
    char* end = nullptr;
    out = std::strtof(text, &end);
    return end != text && *end == '\0' && out >= 0.0f && out < 100000.0f;
}

// Returns false on invalid arguments.
bool parseArgs(int argc, char** argv, Options& opt) {
    for (int i = 1; i < argc; ++i) {
        const bool hasValue = i + 1 < argc;
        if (std::strcmp(argv[i], "--screenshot") == 0 && hasValue) {
            opt.screenshot = argv[++i];
        } else if (std::strcmp(argv[i], "--frames") == 0 && hasValue) {
            char* end = nullptr;
            const long n = std::strtol(argv[++i], &end, 10);
            if (*end != '\0' || n < 1 || n > 100000) return false;
            opt.frames = static_cast<int>(n);
        } else if (std::strcmp(argv[i], "--pipeline") == 0 && hasValue) {
            if (!parsePipeline(argv[++i], opt.pipeline)) return false;
        } else if (std::strcmp(argv[i], "--hover") == 0 && i + 2 < argc) {
            if (!parseCoord(argv[++i], opt.hoverX) || !parseCoord(argv[++i], opt.hoverY)) return false;
            opt.hover = true;
        } else if (std::strcmp(argv[i], "--depth-range") == 0 && i + 2 < argc) {
            float& lo = opt.depth.MinDepth;
            float& hi = opt.depth.MaxDepth;
            if (!parseCoord(argv[++i], lo) || !parseCoord(argv[++i], hi)) return false;
            if (lo < kDepthLimitMinM || hi > kDepthLimitMaxM || lo >= hi) return false;
            opt.depthRange = true;
        } else if (std::strcmp(argv[i], "--record") == 0 && hasValue) {
            opt.record = argv[++i];
        } else if (std::strcmp(argv[i], "--play") == 0 && hasValue) {
            opt.play = argv[++i];
        } else if (std::strcmp(argv[i], "--ply") == 0 && hasValue) {
            opt.ply = argv[++i];
        } else {
            return false;
        }
    }
    if (opt.depthRange && !opt.play.empty()) return false;  // depth settings apply to the live sensor only
    return opt.record.empty() || opt.play.empty();  // recording a playback would loop its timestamps
}

// Reads the back buffer (call after rendering, before swapping) and writes it as an image.
bool saveFramebuffer(const std::string& path, int width, int height) {
    cv::Mat rgba(height, width, CV_8UC4);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data);
    cv::Mat bgr;
    cv::cvtColor(rgba, bgr, cv::COLOR_RGBA2BGR);
    cv::flip(bgr, bgr, 0);  // GL origin is bottom-left
    return cv::imwrite(path, bgr);
}

// YYYYmmdd-HHMMSS in local time: names of Record button dirs and Save PLY snapshots.
std::string localTimestamp() {
    const std::time_t now = std::time(nullptr);
    std::tm tm{};
    localtime_r(&now, &tm);
    char buf[32];
    std::strftime(buf, sizeof buf, "%Y%m%d-%H%M%S", &tm);
    return buf;
}

// The cloud of a frame set; empty until frames and calibration exist.
PointCloud cloudOf(const FrameSet& frames, const Calibration& cal) {
    if (frames.undistorted.empty() || frames.registered.empty() || cal.ir.fx <= 0.0f) return {};
    if (frames.colourIsBgr) return buildPointCloud(frames.undistorted, frames.registered, cal);
    cv::Mat bgrx;
    cv::cvtColor(frames.registered, bgrx, cv::COLOR_RGBA2BGRA);
    return buildPointCloud(frames.undistorted, bgrx, cal);
}

// Writes `cloud` to `path`, creating parent dirs. Returns a one-line result for the user.
bool savePly(const std::string& path, const PointCloud& cloud, std::string& message) {
    if (cloud.xyz.empty()) {
        message = "no point cloud yet (no depth frames)";
        return false;
    }
    std::error_code ec;
    const std::filesystem::path parent = std::filesystem::path(path).parent_path();
    if (!parent.empty()) std::filesystem::create_directories(parent, ec);
    if (ec || !writePly(path, cloud)) {
        message = "cannot write " + path;
        return false;
    }
    message = "ply written: " + path + " (" + std::to_string(cloud.xyz.size()) + " points)";
    return true;
}

struct GlfwSession {
    bool ok = glfwInit() == GLFW_TRUE;
    ~GlfwSession() { glfwTerminate(); }
};

struct ImGuiSession {
    explicit ImGuiSession(GLFWwindow* window) {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGui::GetIO().IniFilename = nullptr;
        ImGui::StyleColorsDark();
        ImGui_ImplGlfw_InitForOpenGL(window, true);
        ImGui_ImplOpenGL3_Init("#version 330");
    }
    ~ImGuiSession() {
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();
    }
};

}  // namespace

int main(int argc, char** argv) {
    Options opt;
    if (!parseArgs(argc, argv, opt)) {
        printUsage();
        return 2;
    }

    // A recording is opened before any window, so a bad DIR fails fast (no display needed).
    std::unique_ptr<RecordingPlayer> player;
    if (!opt.play.empty()) {
        try {
            player = std::make_unique<RecordingPlayer>(opt.play);
        } catch (const PlaybackError& e) {
            std::fprintf(stderr, "cannot play: %s\n", e.what());
            return 1;
        }
    }

    glfwSetErrorCallback([](int code, const char* msg) { std::fprintf(stderr, "GLFW error %d: %s\n", code, msg); });
    GlfwSession glfw;
    if (!glfw.ok) return 1;
    // Before the window: the gl pipeline creates its own GLFW window (main thread only) and may change
    // window hints and the current context. Destroyed after ImGui, before glfwTerminate.
    std::unique_ptr<KinectDevice> device;
    if (!player) {
        device = std::make_unique<KinectDevice>(opt.pipeline);
        if (opt.depthRange) device->setDepthConfig(opt.depth);  // applied once streaming starts
    }
    const FrameSource& source = player ? static_cast<const FrameSource&>(*player) : *device;
    glfwDefaultWindowHints();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    GLFWwindow* window = glfwCreateWindow(1280, 800, "KinectV2Studio", nullptr, nullptr);
    if (!window) {  // windows are destroyed by glfwTerminate
        std::fprintf(stderr, "failed to create the OpenGL window\n");
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    ImGuiSession imgui(window);
    ViewerUi ui;  // owns GL textures: destroyed while the context is still alive
    PointCloudView cloudView;  // owns GL buffers/FBO: same
    PointCloud cloud;          // latest frame set's cloud, for Save PLY / --ply
    std::string cloudMessage;  // last Save PLY result, shown in the 3D panel
    FrameSet frames;
    std::unique_ptr<Recorder> recorder;
    std::string recordDir = opt.record;  // non-empty: start recording once frames (and calibration) exist
    std::string recordError;
    int frame = 0;
    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        if (opt.hover) ImGui::GetIO().AddMousePosEvent(opt.hoverX, opt.hoverY);
        ImGui::NewFrame();
        const bool fresh = source.latestFrames(frames);
        if (fresh) {
            ui.update(frames);
            cloud = cloudOf(frames, source.calibration());
            cloudView.upload(cloud);
        }
        if (!recordDir.empty() && frames.id != 0) {
            try {
                recorder = std::make_unique<Recorder>(recordDir, source.calibration(), source.info());
                recordError.clear();
            } catch (const RecorderError& e) {
                if (!opt.record.empty()) {  // --record: fail fast
                    std::fprintf(stderr, "cannot record: %s\n", e.what());
                    return 1;
                }
                recordError = e.what();
            }
            recordDir.clear();
            opt.record.clear();
        }
        if (fresh && recorder) recorder->push(frames);

        RecordingStatus recording;
        recording.error = recorder ? recorder->error() : recordError;
        if (recorder) {
            recording.active = true;
            recording.dir = recorder->dir();
            recording.written = recorder->written();
            recording.dropped = recorder->dropped();
        }
        const UiActions actions = ui.draw(source.info(), recording, device ? &opt.depth : nullptr);
        if (actions.depthConfigChanged) device->setDepthConfig(opt.depth);
        if (actions.recordClicked) {
            if (recorder) {
                recorder.reset();  // drains the queue, finalises recording.json
            } else {
                recordDir = "recordings/" + localTimestamp();
            }
        }
        ImVec2 cloudPos, cloudSize;
        ViewerUi::cloudPanelRect(cloudPos, cloudSize);
        if (cloudView.draw(cloudPos, cloudSize, cloudMessage)) {
            // ponytail: second-resolution names, so two saves within one second overwrite each other.
            savePly("recordings/snapshots/" + localTimestamp() + ".ply", cloud, cloudMessage);
        }
        ImGui::Render();

        int width = 0, height = 0;
        glfwGetFramebufferSize(window, &width, &height);
        glViewport(0, 0, width, height);
        glClearColor(0.08f, 0.08f, 0.09f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        if ((!opt.screenshot.empty() || !opt.ply.empty()) && ++frame >= opt.frames) {
            if (!opt.ply.empty()) {
                std::string message;
                const bool ok = savePly(opt.ply, cloud, message);
                std::fprintf(ok ? stdout : stderr, "%s\n", message.c_str());
                if (!ok) return 1;
            }
            if (opt.screenshot.empty()) return 0;
            if (!saveFramebuffer(opt.screenshot, width, height)) {
                std::fprintf(stderr, "failed to write screenshot %s\n", opt.screenshot.c_str());
                return 1;
            }
            int windowWidth = 0, windowHeight = 0;  // --hover coordinates are in this space
            glfwGetWindowSize(window, &windowWidth, &windowHeight);
            std::printf("screenshot written: %s (%dx%d, window %dx%d)\n", opt.screenshot.c_str(), width, height,
                        windowWidth, windowHeight);
            return 0;
        }
        glfwSwapBuffers(window);
    }
    return 0;
}
