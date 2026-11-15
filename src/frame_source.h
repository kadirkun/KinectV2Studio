// Where frames come from: the live sensor (KinectDevice) or a recording (RecordingPlayer).
// The UI, recorder and point cloud only see this interface.
#pragma once

#include "calibration.h"

#include <opencv2/core.hpp>

#include <cstdint>
#include <string>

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
    // Playback of a recording (RecordingPlayer) only; serial/firmware/pipeline are then the recorded ones.
    bool playback = false;
    std::string recording;         // recording dir
    std::uint64_t frameIndex = 0;  // 0-based row of frames.csv being shown
    std::uint64_t frameCount = 0;
};

// Latest frames. Mats are fresh buffers per frame and never written after publishing,
// so copies share data safely across threads.
struct FrameSet {
    std::uint64_t id = 0;     // increments per published set; 0 = none yet
    std::uint64_t timestampMs = 0;  // depth frame time on the sensor's clock (arbitrary epoch), ms
    cv::Mat colour;           // CV_8UC4, 1920x1080, BGRX or RGBX (see colourIsBgr), X undefined
    bool colourIsBgr = true;
    cv::Mat depth;            // CV_32FC1, 512x424, mm, 0 = invalid (raw, distorted)
    cv::Mat undistorted;      // CV_32FC1, 512x424, mm, 0 = invalid (lens distortion removed, IR intrinsics apply)
    cv::Mat ir;               // CV_32FC1, 512x424, 0..65535
    cv::Mat registered;       // CV_8UC4, 512x424, colour mapped onto undistorted (same order as colour), 0 = unmapped
};

class FrameSource {
public:
    virtual ~FrameSource() = default;
    virtual DeviceInfo info() const = 0;
    // Copies the latest frames into `out` if they are newer than out.id. Returns true if it did.
    virtual bool latestFrames(FrameSet& out) const = 0;
    // Camera params of the frames; all zero until known (a live device reads them when streaming starts).
    virtual Calibration calibration() const = 0;
};
