#include "kinect_device.h"

#include <libfreenect2/packet_pipeline.h>

#include <dlfcn.h>

#include <cstdlib>
#include <cstring>

namespace {

constexpr int kWaitMs = 100;  // bounds how long a stop request waits for the capture loop

// libfreenect2 builds a CL pipeline and opens the device fine even with no OpenCL platform, then
// never produces depth. Its first failing call is clGetPlatformIDs, so ask that directly.
// ponytail: a platform without a usable device would still pass; upgrade path is probing devices too.
bool openClAvailable() {
    void* lib = dlopen("libOpenCL.so.1", RTLD_LAZY);  // the ICD loader libfreenect2 already links
    if (!lib) return false;
    using GetPlatformIds = int (*)(unsigned, void*, unsigned*);
    const auto getPlatformIds = reinterpret_cast<GetPlatformIds>(dlsym(lib, "clGetPlatformIDs"));
    unsigned count = 0;
    const bool ok = getPlatformIds && getPlatformIds(0, nullptr, &count) == 0 && count > 0;
    dlclose(lib);
    return ok;
}

cv::Mat copyFrame(const libfreenect2::Frame& frame, int type) {
    return cv::Mat(static_cast<int>(frame.height), static_cast<int>(frame.width), type, frame.data).clone();
}

}  // namespace

bool parsePipeline(const char* name, Pipeline& out) {
    const struct { const char* name; Pipeline value; } table[] = {
        {"cpu", Pipeline::Cpu}, {"gl", Pipeline::Gl}, {"cl", Pipeline::Cl}, {"cuda", Pipeline::Cuda}};
    for (const auto& entry : table) {
        if (std::strcmp(name, entry.name) == 0) {
            out = entry.value;
            return true;
        }
    }
    return false;
}

void KinectDevice::FpsCounter::frame(std::uint32_t sequence) {
    if (count > 0 && sequence == lastSequence) return;
    lastSequence = sequence;
    ++count;
    const auto now = std::chrono::steady_clock::now();
    const float elapsed = std::chrono::duration<float>(now - windowStart).count();
    if (elapsed >= 1.0f) {
        fps = (count - 1) / elapsed;  // frames after the one that opened the window
        count = 1;
        windowStart = now;
    }
}

KinectDevice::KinectDevice(Pipeline pipeline)
    : listener_(libfreenect2::Frame::Color | libfreenect2::Frame::Ir | libfreenect2::Frame::Depth) {
    // ponytail: libfreenect2 picks the VA-API JPEG decoder whenever libva initialises, but the
    // NVIDIA (NVDEC) VA-API driver fails vaGetImage, so colour frames never arrive (and its teardown
    // segfaults). A non-existent driver name makes VA-API init fail and libfreenect2 falls back to
    // TurboJPEG (CPU, fine for 1080p30). Overwrites the host's LIBVA_DRIVER_NAME (=nvidia here) for
    // this process only. Upgrade path if a VA-API decoder is ever wanted: a --vaapi flag that skips this.
    setenv("LIBVA_DRIVER_NAME", "kinectv2studio-disable-vaapi", /*overwrite=*/1);

    if (pipeline == Pipeline::Auto) pipeline = openClAvailable() ? Pipeline::Cl : Pipeline::Cpu;
    switch (pipeline) {
        case Pipeline::Auto:  // resolved above
        case Pipeline::Cpu:
            pipeline_ = std::make_unique<libfreenect2::CpuPacketPipeline>();
            pipelineName_ = "cpu";
            break;
        case Pipeline::Gl:
            pipeline_ = std::make_unique<libfreenect2::OpenGLPacketPipeline>();
            pipelineName_ = "gl";
            break;
        case Pipeline::Cl:
            pipeline_ = std::make_unique<libfreenect2::OpenCLPacketPipeline>();
            pipelineName_ = "cl";
            break;
        case Pipeline::Cuda:
#ifdef LIBFREENECT2_WITH_CUDA_SUPPORT
            pipeline_ = std::make_unique<libfreenect2::CudaPacketPipeline>();
            pipelineName_ = "cuda";
#else
            setError("CUDA pipeline not supported by this libfreenect2 build (use nix develop .#cuda)");
            return;
#endif
            break;
    }
    thread_ = std::thread(&KinectDevice::run, this);
}

KinectDevice::~KinectDevice() {
    stop_ = true;
    if (thread_.joinable()) thread_.join();
    if (device_) {
        if (started_) device_->stop();
        device_->close();
    }
}

DeviceInfo KinectDevice::info() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return info_;
}

bool KinectDevice::latestFrames(FrameSet& out) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (frames_.id == out.id) return false;
    out = frames_;  // shares the Mat buffers; they are never written after publishing
    return true;
}

Calibration KinectDevice::calibration() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return calibration_;
}

void KinectDevice::setDepthConfig(const DepthConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);
    pendingConfig_ = config;
    configPending_ = true;
}

void KinectDevice::setError(const std::string& message) {
    std::lock_guard<std::mutex> lock(mutex_);
    info_.status = DeviceInfo::Status::Error;
    info_.error = message;
}

void KinectDevice::run() {
    if (freenect2_.enumerateDevices() == 0) {
        std::lock_guard<std::mutex> lock(mutex_);
        info_.status = DeviceInfo::Status::NoDevice;
        return;
    }
    device_.reset(freenect2_.openDevice(0, pipeline_.release()));  // takes ownership, even on failure
    if (!device_) {
        setError("failed to open the Kinect v2 (" + pipelineName_ + " pipeline)");
        return;
    }
    device_->setColorFrameListener(&listener_);
    device_->setIrAndDepthFrameListener(&listener_);
    if (stop_) return;
    if (!device_->start()) {
        setError("failed to start streaming");
        return;
    }
    started_ = true;
    // Camera params are read from the device during start(), so take them (and build registration) afterwards.
    const Calibration calibration{device_->getIrCameraParams(), device_->getColorCameraParams()};
    registration_ = makeRegistration(calibration);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        info_.status = DeviceInfo::Status::Streaming;
        info_.pipeline = pipelineName_;
        info_.serial = device_->getSerialNumber();
        info_.firmware = device_->getFirmwareVersion();
        calibration_ = calibration;
    }
    libfreenect2::Frame undistorted(512, 424, 4), registered(512, 424, 4);

    FpsCounter colourFps, depthFps, irFps;
    libfreenect2::FrameMap frames;
    while (!stop_) {
        DepthConfig config;
        bool reconfigure = false;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            std::swap(reconfigure, configPending_);
            config = pendingConfig_;
        }
        if (reconfigure) {  // see setDepthConfig: only safe while the pipeline is stopped
            device_->stop();
            started_ = false;
            device_->setConfiguration(config);
            if (!device_->start()) {
                setError("failed to restart streaming after changing depth settings");
                return;
            }
            started_ = true;
        }
        if (!listener_.waitForNewFrame(frames, kWaitMs)) continue;
        const libfreenect2::Frame* colour = frames[libfreenect2::Frame::Color];
        const libfreenect2::Frame* depth = frames[libfreenect2::Frame::Depth];
        const libfreenect2::Frame* ir = frames[libfreenect2::Frame::Ir];
        FrameSet set;
        set.timestampMs = depth->timestamp / 8;  // Frame::timestamp unit is 0.125 ms
        set.colour = copyFrame(*colour, CV_8UC4);
        set.colourIsBgr = colour->format != libfreenect2::Frame::RGBX;
        set.depth = copyFrame(*depth, CV_32FC1);
        set.ir = copyFrame(*ir, CV_32FC1);
        registration_->apply(colour, depth, &undistorted, &registered);
        set.undistorted = copyFrame(undistorted, CV_32FC1);
        set.registered = copyFrame(registered, CV_8UC4);
        colourFps.frame(colour->sequence);
        depthFps.frame(depth->sequence);
        irFps.frame(ir->sequence);
        listener_.release(frames);

        std::lock_guard<std::mutex> lock(mutex_);
        set.id = frames_.id + 1;
        frames_ = std::move(set);
        info_.colourFps = colourFps.fps;
        info_.depthFps = depthFps.fps;
        info_.irFps = irFps.fps;
    }
}
