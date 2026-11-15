#include "recorder.h"

#include <opencv2/core.hpp>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include <cstdio>
#include <ctime>
#include <filesystem>

namespace fs = std::filesystem;

namespace {

std::string utcNowIso8601() {
    const std::time_t now = std::time(nullptr);
    std::tm tm{};
    gmtime_r(&now, &tm);
    char buf[32];
    std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%SZ", &tm);
    return buf;
}

std::string frameName(std::uint64_t index, const char* ext) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%06llu.%s", static_cast<unsigned long long>(index), ext);
    return buf;
}

// Float mm / IR -> 16-bit, rounded and clamped to 0..65535 (saturate_cast).
cv::Mat to16u(const cv::Mat& m) {
    cv::Mat out;
    m.convertTo(out, CV_16U);
    return out;
}

}  // namespace

Recorder::Recorder(const std::string& dir, const Calibration& cal, const DeviceInfo& info, std::size_t capacity)
    : dir_(dir), info_(info), started_(utcNowIso8601()), capacity_(capacity) {
    std::error_code ec;
    if (fs::exists(fs::path(dir) / "recording.json", ec)) throw RecorderError(dir + " already holds a recording");
    for (const char* sub : {"colour", "depth", "ir"}) {
        fs::create_directories(fs::path(dir) / sub, ec);
        if (ec) throw RecorderError("cannot create " + dir + "/" + sub + ": " + ec.message());
    }
    if (!saveCalibration(dir + "/calibration.json", cal)) throw RecorderError("cannot write " + dir + "/calibration.json");
    writeRecordingJson(0);
    csv_.open(dir + "/frames.csv");
    csv_ << "index,timestamp_ms,colour,depth,ir\n" << std::flush;
    if (!csv_) throw RecorderError("cannot write " + dir + "/frames.csv");
    writer_ = std::thread(&Recorder::run, this);
}

Recorder::~Recorder() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = true;
    }
    wake_.notify_one();
    writer_.join();
    try {
        writeRecordingJson(written_);
    } catch (const std::exception& e) {  // never throw from a destructor; frames are already on disk
        std::fprintf(stderr, "recorder: %s\n", e.what());
    }
    std::printf("recording finished: %s (%llu frames, %llu dropped)\n", dir_.c_str(),
                static_cast<unsigned long long>(written_), static_cast<unsigned long long>(dropped_));
}

void Recorder::push(const FrameSet& frames) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (queue_.size() >= capacity_ || !error_.empty()) {
            ++dropped_;
            return;
        }
        queue_.push_back(frames);  // shares the Mat buffers; they are never written after publishing
    }
    wake_.notify_one();
}

std::string Recorder::error() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return error_;
}

void Recorder::run() {
    for (;;) {
        FrameSet frames;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait(lock, [this] { return stop_ || !queue_.empty(); });
            if (queue_.empty()) return;  // stop requested and drained
            frames = std::move(queue_.front());
            queue_.pop_front();
        }
        try {
            writeFrame(frames, written_);
            ++written_;
        } catch (const std::exception& e) {
            std::lock_guard<std::mutex> lock(mutex_);
            if (error_.empty()) error_ = e.what();
            dropped_ += queue_.size() + 1;
            queue_.clear();
        }
    }
}

void Recorder::writeFrame(const FrameSet& frames, std::uint64_t index) {
    const std::string colour = "colour/" + frameName(index, "jpg");
    const std::string depth = "depth/" + frameName(index, "png");
    const std::string ir = "ir/" + frameName(index, "png");

    cv::Mat bgr;
    cv::cvtColor(frames.colour, bgr, frames.colourIsBgr ? cv::COLOR_BGRA2BGR : cv::COLOR_RGBA2BGR);
    if (!cv::imwrite(dir_ + "/" + colour, bgr, {cv::IMWRITE_JPEG_QUALITY, 95}) ||
        !cv::imwrite(dir_ + "/" + depth, to16u(frames.depth)) || !cv::imwrite(dir_ + "/" + ir, to16u(frames.ir))) {
        throw RecorderError("cannot write frame " + std::to_string(index) + " to " + dir_);
    }
    csv_ << index << ',' << frames.timestampMs << ',' << colour << ',' << depth << ',' << ir << '\n' << std::flush;
    if (!csv_) throw RecorderError("cannot write " + dir_ + "/frames.csv");
}

void Recorder::writeRecordingJson(std::uint64_t frames) const {
    const std::string path = dir_ + "/recording.json";
    cv::FileStorage fs(path, cv::FileStorage::WRITE | cv::FileStorage::FORMAT_JSON);
    if (!fs.isOpened()) throw RecorderError("cannot write " + path);
    fs << "version" << 1;
    fs << "serial" << info_.serial;
    fs << "firmware" << info_.firmware;
    fs << "pipeline" << info_.pipeline;
    fs << "frames" << static_cast<int>(frames);  // FileStorage has no 64-bit ints; 2^31 frames is ~2 years at 30 fps
    fs << "started" << started_;
}
