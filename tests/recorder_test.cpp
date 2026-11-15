// Recorder writes recording format v1: synthetic frames in, layout and pixel values checked. No hardware.
#include "recorder.h"

#include <opencv2/core.hpp>
#include <opencv2/imgcodecs.hpp>

#include <unistd.h>

#include <cassert>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr int kFrames = 5;

FrameSet syntheticFrames(int i) {
    FrameSet f;
    f.id = i + 1;
    f.timestampMs = 1000 + 33 * i;
    f.colour = cv::Mat(1080, 1920, CV_8UC4, cv::Scalar(200, 100, 50, 0));  // BGRX
    f.colourIsBgr = true;
    f.depth = cv::Mat(424, 512, CV_32FC1, cv::Scalar(1000.0f + i));
    f.depth.at<float>(0, 0) = 0.0f;           // invalid stays 0
    f.depth.at<float>(10, 20) = 4321.4f;      // rounds to 4321
    f.ir = cv::Mat(424, 512, CV_32FC1, cv::Scalar(1234.0f));
    f.ir.at<float>(5, 5) = 70000.0f;          // clamps to 65535
    f.undistorted = f.depth.clone();
    f.registered = cv::Mat(424, 512, CV_8UC4, cv::Scalar::all(0));
    return f;
}

std::vector<std::string> readLines(const fs::path& path) {
    std::ifstream in(path);
    std::vector<std::string> lines;
    for (std::string line; std::getline(in, line);) lines.push_back(line);
    return lines;
}

}  // namespace

int main() {
    const fs::path dir = fs::temp_directory_path() / ("recorder_test_" + std::to_string(::getpid()));
    fs::remove_all(dir);

    Calibration cal;
    cal.ir = {365.5f, 365.6f, 257.1f, 205.3f, 0.09f, -0.27f, 0.09f, 0.0f, 0.0f};
    cal.colour.fx = 1081.37f;
    DeviceInfo info;
    info.serial = "044154341047";
    info.firmware = "4.0.3911.0";
    info.pipeline = "cl";

    {
        Recorder rec(dir.string(), cal, info, kFrames);  // capacity holds every frame: none can drop
        for (int i = 0; i < kFrames; ++i) rec.push(syntheticFrames(i));
        assert(rec.dropped() == 0);
        bool threw = false;
        try {
            Recorder again(dir.string(), cal, info);  // recording.json already exists
        } catch (const RecorderError&) {
            threw = true;
        }
        assert(threw);
    }  // destructor drains the queue and writes the final frame count

    // recording.json
    cv::FileStorage meta((dir / "recording.json").string(), cv::FileStorage::READ);
    assert(meta.isOpened());
    assert(static_cast<int>(meta["version"]) == 1);
    assert(static_cast<int>(meta["frames"]) == kFrames);
    assert(static_cast<std::string>(meta["serial"]) == info.serial);
    assert(static_cast<std::string>(meta["firmware"]) == info.firmware);
    assert(static_cast<std::string>(meta["pipeline"]) == info.pipeline);
    const std::string started = meta["started"];
    assert(started.size() == 20 && started[10] == 'T' && started.back() == 'Z');

    // calibration.json
    Calibration loaded;
    assert(loadCalibration((dir / "calibration.json").string(), loaded));
    assert(std::memcmp(&loaded.ir, &cal.ir, sizeof cal.ir) == 0);
    assert(loaded.colour.fx == cal.colour.fx);

    // frames.csv and the files it names
    const auto lines = readLines(dir / "frames.csv");
    assert(lines.size() == kFrames + 1);
    assert(lines[0] == "index,timestamp_ms,colour,depth,ir");
    assert(lines[1] == "0,1000,colour/000000.jpg,depth/000000.png,ir/000000.png");
    for (int i = 0; i < kFrames; ++i) {
        std::istringstream row(lines[i + 1]);
        std::string index, ts, colour, depth, ir;
        std::getline(row, index, ',');
        std::getline(row, ts, ',');
        std::getline(row, colour, ',');
        std::getline(row, depth, ',');
        std::getline(row, ir, ',');
        assert(std::stoi(index) == i && std::stoull(ts) == 1000u + 33u * i);

        const cv::Mat c = cv::imread((dir / colour).string(), cv::IMREAD_UNCHANGED);
        assert(c.type() == CV_8UC3 && c.cols == 1920 && c.rows == 1080);
        const cv::Vec3b px = c.at<cv::Vec3b>(540, 960);
        assert(std::abs(px[0] - 200) <= 3 && std::abs(px[1] - 100) <= 3 && std::abs(px[2] - 50) <= 3);

        const cv::Mat d = cv::imread((dir / depth).string(), cv::IMREAD_UNCHANGED);
        assert(d.type() == CV_16UC1 && d.cols == 512 && d.rows == 424);
        assert(d.at<std::uint16_t>(0, 0) == 0);
        assert(d.at<std::uint16_t>(10, 20) == 4321);
        assert(d.at<std::uint16_t>(200, 300) == 1000 + i);

        const cv::Mat r = cv::imread((dir / ir).string(), cv::IMREAD_UNCHANGED);
        assert(r.type() == CV_16UC1 && r.cols == 512 && r.rows == 424);
        assert(r.at<std::uint16_t>(5, 5) == 65535);
        assert(r.at<std::uint16_t>(6, 6) == 1234);
    }
    for (const char* sub : {"colour", "depth", "ir"}) {
        assert(std::distance(fs::directory_iterator(dir / sub), fs::directory_iterator{}) == kFrames);
    }

    fs::remove_all(dir);
    return 0;
}
