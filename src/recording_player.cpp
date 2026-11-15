#include "recording_player.h"

#include <opencv2/core.hpp>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace {

using Clock = std::chrono::steady_clock;
constexpr std::uint64_t kLoopGapMs = 33;  // pause between the last frame and frame 0 again (one frame at 30 fps)
constexpr auto kMaxLate = std::chrono::seconds(1);  // further behind than this: resync instead of rushing frames

cv::Mat readImage(const std::string& path, int type, int width, int height) {
    const cv::Mat m = cv::imread(path, cv::IMREAD_UNCHANGED);
    if (m.type() != type || m.cols != width || m.rows != height) throw PlaybackError("cannot read frame " + path);
    return m;
}

cv::Mat toFloat(const cv::Mat& m) {
    cv::Mat out;
    m.convertTo(out, CV_32F);
    return out;
}

}  // namespace

RecordingPlayer::RecordingPlayer(const std::string& dir) : dir_(dir) {
    cv::FileStorage meta;
    try {
        std::error_code ec;  // checked first: FileStorage logs an OpenCV error for a missing file
        if (std::filesystem::is_regular_file(dir + "/recording.json", ec)) meta.open(dir + "/recording.json", cv::FileStorage::READ | cv::FileStorage::FORMAT_JSON);
    } catch (const cv::Exception&) {  // malformed JSON
    }
    if (!meta.isOpened()) throw PlaybackError(dir + " is not a recording (no readable recording.json)");
    if (!meta["version"].isInt() || static_cast<int>(meta["version"]) != 1)
        throw PlaybackError(dir + "/recording.json: unsupported version (expected 1)");
    info_.serial = static_cast<std::string>(meta["serial"]);
    info_.firmware = static_cast<std::string>(meta["firmware"]);
    info_.pipeline = static_cast<std::string>(meta["pipeline"]);

    if (!loadCalibration(dir + "/calibration.json", calibration_))
        throw PlaybackError("cannot read " + dir + "/calibration.json");

    std::ifstream csv(dir + "/frames.csv");
    std::string line;
    if (!std::getline(csv, line) || line != "index,timestamp_ms,colour,depth,ir")
        throw PlaybackError("cannot read " + dir + "/frames.csv (missing or wrong header)");
    while (std::getline(csv, line)) {
        if (line.empty()) continue;
        std::istringstream row(line);
        std::string index, ts;
        Entry e;
        std::getline(row, index, ',');
        std::getline(row, ts, ',');
        std::getline(row, e.colour, ',');
        std::getline(row, e.depth, ',');
        std::getline(row, e.ir);
        try {
            e.timestampMs = std::stoull(ts);
        } catch (const std::exception&) {
            e.colour.clear();  // reported below
        }
        if (e.colour.empty() || e.depth.empty() || e.ir.empty())
            throw PlaybackError(dir + "/frames.csv: malformed row \"" + line + "\"");
        entries_.push_back(std::move(e));
    }
    if (entries_.empty()) throw PlaybackError(dir + "/frames.csv has no frames");

    registration_ = makeRegistration(calibration_);
    info_.status = DeviceInfo::Status::Streaming;
    info_.playback = true;
    info_.recording = dir;
    info_.frameCount = entries_.size();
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

FrameSet RecordingPlayer::load(const Entry& entry) const {
    FrameSet set;
    set.timestampMs = entry.timestampMs;
    cv::cvtColor(readImage(dir_ + "/" + entry.colour, CV_8UC3, 1920, 1080), set.colour, cv::COLOR_BGR2BGRA);
    set.colourIsBgr = true;
    set.depth = toFloat(readImage(dir_ + "/" + entry.depth, CV_16UC1, 512, 424));
    set.ir = toFloat(readImage(dir_ + "/" + entry.ir, CV_16UC1, 512, 424));
    set.undistorted.create(424, 512, CV_32FC1);
    set.registered.create(424, 512, CV_8UC4);
    // Frames wrapping our Mats (non-owning); apply only reads/writes data (4 bytes per pixel).
    libfreenect2::Frame colour(1920, 1080, 4, set.colour.data), depth(512, 424, 4, set.depth.data),
        undistorted(512, 424, 4, set.undistorted.data), registered(512, 424, 4, set.registered.data);
    registration_->apply(&colour, &depth, &undistorted, &registered);
    return set;
}

void RecordingPlayer::run() {
    Clock::time_point start = Clock::now();  // wall time of entries_[0]
    int fpsCount = 0;
    Clock::time_point fpsWindow = start;
    for (std::size_t i = 0, played = 0;; i = (i + 1) % entries_.size(), ++played) {
        if (i == 0 && played > 0) {  // looped: frame 0 follows the last one after one frame gap
            start += std::chrono::milliseconds(entries_.back().timestampMs - entries_.front().timestampMs + kLoopGapMs);
        }
        FrameSet set;
        try {
            set = load(entries_[i]);
        } catch (const std::exception& e) {
            std::lock_guard<std::mutex> lock(mutex_);
            info_.status = DeviceInfo::Status::Error;
            info_.error = e.what();
            return;
        }
        // Timestamps are not guaranteed monotonic (sensor clock); an earlier one just plays at once.
        const auto offset = entries_[i].timestampMs > entries_.front().timestampMs
                                ? entries_[i].timestampMs - entries_.front().timestampMs
                                : 0;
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
