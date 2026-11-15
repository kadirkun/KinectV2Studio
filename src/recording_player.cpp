#include "recording_player.h"

#include <chrono>

namespace {

using Clock = std::chrono::steady_clock;
constexpr std::uint64_t kLoopGapMs = 33;  // pause between the last frame and frame 0 again (one frame at 30 fps)
constexpr auto kMaxLate = std::chrono::seconds(1);  // further behind than this: resync instead of rushing frames

}  // namespace

RecordingPlayer::RecordingPlayer(const std::string& dir) : reader_(dir), info_(reader_.deviceInfo()) {
    thread_ = std::thread(&RecordingPlayer::run, this);
}

RecordingPlayer::~RecordingPlayer() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = true;
    }
    wake_.notify_one();
    thread_.join();
}

DeviceInfo RecordingPlayer::info() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return info_;
}

bool RecordingPlayer::latestFrames(FrameSet& out) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (frames_.id == out.id) return false;
    out = frames_;  // shares the Mat buffers; they are never written after publishing
    return true;
}

void RecordingPlayer::run() {
    const std::size_t count = reader_.frameCount();
    const std::uint64_t ts0 = reader_.timestampMs(0);
    Clock::time_point start = Clock::now();  // wall time of frame 0
    int fpsCount = 0;
    Clock::time_point fpsWindow = start;
    for (std::size_t i = 0, played = 0;; i = (i + 1) % count, ++played) {
        if (i == 0 && played > 0) {  // looped: frame 0 follows the last one after one frame gap
            start += std::chrono::milliseconds(reader_.timestampMs(count - 1) - ts0 + kLoopGapMs);
        }
        FrameSet set;
        try {
            set = reader_.load(i);
        } catch (const std::exception& e) {
            std::lock_guard<std::mutex> lock(mutex_);
            info_.status = DeviceInfo::Status::Error;
            info_.error = e.what();
            return;
        }
        // Timestamps are not guaranteed monotonic (sensor clock); an earlier one just plays at once.
        const std::uint64_t ts = reader_.timestampMs(i);
        const auto offset = ts > ts0 ? ts - ts0 : 0;
        Clock::time_point due = start + std::chrono::milliseconds(offset);
        const Clock::time_point now = Clock::now();
        if (now - due > kMaxLate) {  // decoding stalled: resync instead of rushing to catch up
            start += now - due;
            due = now;
        }

        std::unique_lock<std::mutex> lock(mutex_);
        if (wake_.wait_until(lock, due, [this] { return stop_; })) return;
        set.id = frames_.id + 1;
        frames_ = std::move(set);
        info_.frameIndex = i;
        ++fpsCount;
        const Clock::time_point published = Clock::now();
        if (published - fpsWindow >= std::chrono::seconds(1)) {
            const float fps = fpsCount / std::chrono::duration<float>(published - fpsWindow).count();
            info_.colourFps = info_.depthFps = info_.irFps = fps;
            fpsCount = 0;
            fpsWindow = published;
        }
    }
}
