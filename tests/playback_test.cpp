// RecordingPlayer plays a synthetic recording written by Recorder: order, pixel values, recomputed
// undistorted/registered, timing and looping, and rejects bad dirs. No hardware.
#include "recorder.h"
#include "recording_player.h"

#include <unistd.h>

#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

namespace {

constexpr int kFrames = 5;
constexpr std::uint64_t kStepMs = 100;

FrameSet syntheticFrames(int i) {
    FrameSet f;
    f.id = i + 1;
    f.timestampMs = 5000 + kStepMs * i;
    f.colour = cv::Mat(1080, 1920, CV_8UC4, cv::Scalar(200, 100, 50, 0));  // BGRX
    f.depth = cv::Mat(424, 512, CV_32FC1, cv::Scalar(1000.0f + i));
    f.ir = cv::Mat(424, 512, CV_32FC1, cv::Scalar(1234.0f));
    return f;
}

// Kinect-like params: IR intrinsics from a real sensor's ballpark; the colour polynomial is zero, so every valid
// depth pixel maps near the colour centre (enough to see registration ran).
Calibration syntheticCalibration() {
    Calibration cal;
    cal.ir = {365.5f, 365.5f, 257.1f, 205.3f, 0.09f, -0.27f, 0.09f, 0.0f, 0.0f};
    cal.colour.fx = cal.colour.fy = 1081.37f;
    cal.colour.cx = 959.5f;
    cal.colour.cy = 539.5f;
    cal.colour.shift_d = 863.0f;
    cal.colour.shift_m = 52.0f;
    return cal;
}

bool throwsPlaybackError(const std::string& dir) {
    try {
        RecordingPlayer player(dir);
    } catch (const PlaybackError& e) {
        std::printf("rejected as expected: %s\n", e.what());
        return true;
    }
    return false;
}

// Waits (up to 3 s) for a frame set newer than `frames`.
bool next(const RecordingPlayer& player, FrameSet& frames) {
    for (const auto until = Clock::now() + std::chrono::seconds(3); Clock::now() < until;) {
        if (player.latestFrames(frames)) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return false;
}

}  // namespace

int main() {
    const fs::path dir = fs::temp_directory_path() / ("playback_test_" + std::to_string(::getpid()));
    fs::remove_all(dir);
    DeviceInfo recorded;
    recorded.serial = "000000000000";
    recorded.firmware = "1.2.3";
    recorded.pipeline = "cpu";
    {
        Recorder rec(dir.string(), syntheticCalibration(), recorded, kFrames);
        for (int i = 0; i < kFrames; ++i) rec.push(syntheticFrames(i));
    }

    {
        RecordingPlayer player(dir.string());
        const DeviceInfo info = player.info();
        assert(info.status == DeviceInfo::Status::Streaming && info.playback);
        assert(info.frameCount == kFrames && info.recording == dir.string());
        assert(info.serial == recorded.serial && info.firmware == recorded.firmware && info.pipeline == "cpu");
        assert(player.calibration().ir.fx == 365.5f && player.calibration().colour.shift_d == 863.0f);

        FrameSet frames;
        Clock::time_point first;
        // Two passes: frames 0..4 in order, then the loop starts again at 0.
        for (int n = 0; n < 2 * kFrames; ++n) {
            assert(next(player, frames));
            const int i = n % kFrames;
            if (n == 0) first = Clock::now();
            if (n == kFrames - 1) {
                const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - first).count();
                std::printf("frame 0 -> %d: %lld ms (recorded %llu ms)\n", i, static_cast<long long>(ms),
                            static_cast<unsigned long long>(kStepMs * (kFrames - 1)));
                assert(ms >= 350 && ms <= 1500);  // played at recorded timestamps, not as fast as possible
            }
            assert(frames.timestampMs == 5000 + kStepMs * i);
            const std::uint64_t shown = player.info().frameIndex;  // may already be the next frame
            assert(shown == static_cast<std::uint64_t>(i) || shown == static_cast<std::uint64_t>((i + 1) % kFrames));
            assert(frames.colour.type() == CV_8UC4 && frames.colour.cols == 1920 && frames.colourIsBgr);
            const cv::Vec4b c = frames.colour.at<cv::Vec4b>(540, 960);
            assert(std::abs(c[0] - 200) <= 3 && std::abs(c[1] - 100) <= 3 && std::abs(c[2] - 50) <= 3);
            assert(frames.depth.type() == CV_32FC1 && frames.depth.at<float>(200, 300) == 1000.0f + i);
            assert(frames.ir.type() == CV_32FC1 && frames.ir.at<float>(6, 6) == 1234.0f);
            assert(frames.undistorted.type() == CV_32FC1 && frames.undistorted.size() == cv::Size(512, 424));
            assert(frames.undistorted.at<float>(205, 257) == 1000.0f + i);  // principal point: unchanged depth
            assert(frames.registered.type() == CV_8UC4 && frames.registered.size() == cv::Size(512, 424));
            const cv::Vec4b r = frames.registered.at<cv::Vec4b>(205, 257);
            assert(std::abs(r[0] - 200) <= 3 && std::abs(r[1] - 100) <= 3 && std::abs(r[2] - 50) <= 3);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(300));  // FPS is measured over 1 s windows
        std::printf("playback fps: %.1f\n", player.info().depthFps);
        assert(player.info().depthFps > 5.0f && player.info().depthFps < 15.0f);  // 10 fps recorded
    }  // destructor joins the playback thread

    // Bad dirs are rejected up front.
    assert(throwsPlaybackError((dir / "missing").string()));
    const fs::path bad = dir.string() + "_bad";
    fs::remove_all(bad);
    fs::create_directories(bad);
    fs::copy_file(dir / "recording.json", bad / "recording.json");
    assert(throwsPlaybackError(bad.string()));  // no calibration.json
    fs::copy_file(dir / "calibration.json", bad / "calibration.json");
    std::ofstream(bad / "frames.csv") << "index,timestamp_ms,colour,depth,ir\n";
    assert(throwsPlaybackError(bad.string()));  // no frames
    std::ofstream(bad / "frames.csv") << "index,timestamp_ms,colour,depth,ir\n0,x,a,b,c\n";
    assert(throwsPlaybackError(bad.string()));  // malformed row
    std::ofstream(bad / "recording.json") << "{\"version\": 2}";
    assert(throwsPlaybackError(bad.string()));  // unsupported version

    fs::remove_all(dir);
    fs::remove_all(bad);
    std::printf("playback_test passed\n");
    return 0;
}
