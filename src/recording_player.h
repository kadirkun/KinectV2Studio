// Plays a recording (format v1, see mem/specs/recording.md) as a FrameSource: decodes frames on its own thread,
// recomputes undistorted depth and registered colour from calibration.json, publishes each frame at its recorded
// timestamp and loops.
#pragma once

#include "frame_source.h"
#include "recording_reader.h"

#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>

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
    Calibration calibration() const override { return reader_.calibration(); }  // immutable after construction

private:
    void run();

    const RecordingReader reader_;  // load() only on the playback thread

    mutable std::mutex mutex_;  // guards info_, frames_, stop_
    std::condition_variable wake_;
    DeviceInfo info_;
    FrameSet frames_;
    bool stop_ = false;
    std::thread thread_;  // last: starts after everything above is initialised
};
