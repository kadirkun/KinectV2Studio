// Kinect v2 capture: owns libfreenect2, streams colour/IR/depth on its own thread
// and publishes the latest frame set and device info behind a mutex.
#pragma once

#include <libfreenect2/frame_listener_impl.h>
#include <libfreenect2/libfreenect2.hpp>
#include <libfreenect2/registration.h>
#include <opencv2/core.hpp>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

enum class Pipeline { Auto, Cpu, Gl, Cl, Cuda };

// Parses a --pipeline value: cpu|gl|cl|cuda. Returns false on anything else.
bool parsePipeline(const char* name, Pipeline& out);

struct DeviceInfo {
    enum class Status { Opening, Streaming, NoDevice, Error };
    Status status = Status::Opening;
    std::string error;     // set when status == Error
    std::string serial;
    std::string firmware;
    std::string pipeline;  // pipeline in use: cpu|gl|cl|cuda
    float colourFps = 0.0f;
    float depthFps = 0.0f;
    float irFps = 0.0f;
};

// Latest frames. Mats are fresh buffers per frame and never written after publishing,
// so copies share data safely across threads.
struct FrameSet {
    std::uint64_t id = 0;     // increments per published set; 0 = none yet
    cv::Mat colour;           // CV_8UC4, 1920x1080, BGRX or RGBX (see colourIsBgr), X undefined
    bool colourIsBgr = true;
    cv::Mat depth;            // CV_32FC1, 512x424, mm, 0 = invalid
    cv::Mat ir;               // CV_32FC1, 512x424, 0..65535
    cv::Mat registered;       // CV_8UC4, 512x424, colour mapped onto depth (same order as colour), 0 = unmapped
};

class KinectDevice {
public:
    // Construct on the main thread after glfwInit: the gl pipeline creates its own GLFW window here.
    // It may change GLFW window hints and the current context; reset both before creating your window.
    explicit KinectDevice(Pipeline pipeline);
    ~KinectDevice();  // stops streaming, joins the thread, closes the device

    KinectDevice(const KinectDevice&) = delete;
    KinectDevice& operator=(const KinectDevice&) = delete;

    DeviceInfo info() const;
    // Copies the latest frames into `out` if they are newer than out.id. Returns true if it did.
    bool latestFrames(FrameSet& out) const;

private:
    struct FpsCounter {
        std::uint32_t lastSequence = 0;
        int count = 0;
        std::chrono::steady_clock::time_point windowStart = std::chrono::steady_clock::now();
        float fps = 0.0f;
        void frame(std::uint32_t sequence);  // counts a frame if its sequence is new
    };

    void run();
    void setError(const std::string& message);

    // Destroyed in reverse order: listener (its pending frames belong to the device's pipeline
    // allocators, so it must go first; the device is already stopped by then), device, context.
    libfreenect2::Freenect2 freenect2_;
    std::unique_ptr<libfreenect2::PacketPipeline> pipeline_;  // handed to openDevice, which takes ownership
    std::string pipelineName_;
    std::unique_ptr<libfreenect2::Freenect2Device> device_;
    libfreenect2::SyncMultiFrameListener listener_;
    std::unique_ptr<libfreenect2::Registration> registration_;  // capture thread only, built after start()
    bool started_ = false;  // touched by the capture thread, read after join

    mutable std::mutex mutex_;  // guards info_ and frames_
    DeviceInfo info_;
    FrameSet frames_;

    std::atomic<bool> stop_{false};
    std::thread thread_;
};
