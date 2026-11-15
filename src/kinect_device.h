// Kinect v2 capture: owns libfreenect2, streams colour/IR/depth on its own thread
// and publishes the latest frame set and device info behind a mutex.
#pragma once

#include "frame_source.h"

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
#include <utility>

enum class Pipeline { Auto, Cpu, Gl, Cl, Cuda };

// Parses a --pipeline value: cpu|gl|cl|cuda. Returns false on anything else.
bool parsePipeline(const char* name, Pipeline& out);

// Depth processing settings: MinDepth/MaxDepth (metres), bilateral and edge-aware filters.
using DepthConfig = libfreenect2::Freenect2Device::Config;
// Range offered for MinDepth/MaxDepth (sidebar sliders, --depth-range); the sensor itself reads ~0.5-4.5 m.
constexpr float kDepthLimitMinM = 0.1f;
constexpr float kDepthLimitMaxM = 8.0f;

class KinectDevice : public FrameSource {
public:
    // Construct on the main thread after glfwInit: the gl pipeline creates its own GLFW window here.
    // It may change GLFW window hints and the current context; reset both before creating your window.
    explicit KinectDevice(Pipeline pipeline);
    ~KinectDevice();  // stops streaming, joins the thread, closes the device

    KinectDevice(const KinectDevice&) = delete;
    KinectDevice& operator=(const KinectDevice&) = delete;

    DeviceInfo info() const override;
    bool latestFrames(FrameSet& out) const override;
    Calibration calibration() const override;

    // Requests new depth settings; any thread. libfreenect2's setConfiguration races its depth processing
    // thread, so the capture thread applies the latest request by restarting the stream (~a second).
    void setDepthConfig(const DepthConfig& config);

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

    mutable std::mutex mutex_;  // guards info_, frames_, calibration_ and the pending depth config
    DeviceInfo info_;
    FrameSet frames_;
    Calibration calibration_;
    DepthConfig pendingConfig_;
    bool configPending_ = false;

    std::atomic<bool> stop_{false};
    std::thread thread_;
};
