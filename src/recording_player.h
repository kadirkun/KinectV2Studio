// Plays a recording (format v1, see mem/specs/recording.md) as a FrameSource: decodes frames on its own thread,
// recomputes undistorted depth and registered colour from calibration.json, publishes each frame at its recorded
// timestamp and loops.
#pragma once

#include "frame_source.h"

#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

struct PlaybackError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

class RecordingPlayer : public FrameSource {
public:
    // Reads recording.json (version 1), calibration.json and frames.csv (at least one frame), starts playing.
    // Throws PlaybackError if any of them is missing or malformed.
    explicit RecordingPlayer(const std::string& dir);
    ~RecordingPlayer();  // stops and joins the playback thread
    RecordingPlayer(const RecordingPlayer&) = delete;
    RecordingPlayer& operator=(const RecordingPlayer&) = delete;

    DeviceInfo info() const override;
    bool latestFrames(FrameSet& out) const override;
    Calibration calibration() const override { return calibration_; }  // immutable after construction

private:
    struct Entry {
        std::uint64_t timestampMs;
        std::string colour, depth, ir;  // paths relative to dir_
    };

    FrameSet load(const Entry& entry) const;  // throws PlaybackError; playback thread only (uses registration_)
    void run();

    const std::string dir_;
    Calibration calibration_;
    std::vector<Entry> entries_;
    std::unique_ptr<libfreenect2::Registration> registration_;

    mutable std::mutex mutex_;  // guards info_, frames_, stop_
    std::condition_variable wake_;
    DeviceInfo info_;
    FrameSet frames_;
    bool stop_ = false;
    std::thread thread_;  // last: starts after everything above is initialised
};
