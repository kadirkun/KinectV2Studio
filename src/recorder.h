// Writes frame sets to disk as recording format v1 (see mem/specs/recording.md) on its own writer thread.
#pragma once

#include "frame_source.h"

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <fstream>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>

struct RecorderError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

class Recorder {
public:
    // Creates dir, writes calibration.json and recording.json, starts the writer thread.
    // Throws RecorderError if dir can't be created/written or already holds a recording.
    Recorder(const std::string& dir, const Calibration& cal, const DeviceInfo& info, std::size_t capacity = 16);
    // Writes every queued frame, then rewrites recording.json with the final frame count.
    ~Recorder();
    Recorder(const Recorder&) = delete;
    Recorder& operator=(const Recorder&) = delete;

    // Never blocks: if the queue is full (or writing failed) the frame is dropped and counted.
    void push(const FrameSet& frames);

    const std::string& dir() const { return dir_; }
    std::uint64_t written() const { return written_; }
    std::uint64_t dropped() const { return dropped_; }
    std::string error() const;  // first write error, empty if none

private:
    void run();
    void writeFrame(const FrameSet& frames, std::uint64_t index);
    void writeRecordingJson(std::uint64_t frames) const;

    const std::string dir_;
    const DeviceInfo info_;
    const std::string started_;  // UTC ISO 8601
    const std::size_t capacity_;
    std::ofstream csv_;

    mutable std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<FrameSet> queue_;
    bool stop_ = false;
    std::string error_;
    std::atomic<std::uint64_t> written_{0}, dropped_{0};
    std::thread writer_;  // last: starts after everything above is initialised
};
