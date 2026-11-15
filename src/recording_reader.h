// Reads a recording (format v1, see mem/specs/recording.md) synchronously: metadata, calibration, the frame list,
// and decodes any frame with undistorted depth and registered colour recomputed from calibration.json.
// Shared by RecordingPlayer (timed playback) and dataset export.
#pragma once

#include "frame_source.h"

#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

struct PlaybackError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

class RecordingReader {
public:
    // Reads recording.json (version 1), calibration.json and frames.csv (at least one frame).
    // Throws PlaybackError if any of them is missing or malformed.
    explicit RecordingReader(const std::string& dir);

    const std::string& dir() const { return dir_; }
    // Streaming, playback, recording = dir, frameCount, serial/firmware/pipeline from recording.json.
    const DeviceInfo& deviceInfo() const { return info_; }
    const Calibration& calibration() const { return calibration_; }
    std::size_t frameCount() const { return entries_.size(); }
    std::uint64_t timestampMs(std::size_t i) const { return entries_.at(i).timestampMs; }

    // Decodes frame i (id 0): colour BGRA, depth/IR CV_32FC1, undistorted + registered via Registration::apply.
    // Throws PlaybackError if a frame file can't be decoded. Not thread-safe (shares one Registration).
    FrameSet load(std::size_t i) const;

private:
    struct Entry {
        std::uint64_t timestampMs;
        std::string colour, depth, ir;  // paths relative to dir_
    };

    std::string dir_;
    DeviceInfo info_;
    Calibration calibration_;
    std::vector<Entry> entries_;
    std::unique_ptr<libfreenect2::Registration> registration_;
};
