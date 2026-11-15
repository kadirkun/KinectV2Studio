// Exports a synthetic recording (written by Recorder) to TUM RGB-D and Open3D/Redwood and checks layout, timestamps,
// depth scaling, registered colour and intrinsics; rejects a non-empty out dir and a bad recording. No hardware.
#include "dataset_export.h"
#include "recorder.h"
#include "recording_reader.h"

#include <opencv2/imgcodecs.hpp>
#include <unistd.h>

#include <cassert>
#include <cstdio>
#include <cstdlib>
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
    f.timestampMs = 5000 + 100 * i;
    f.colour = cv::Mat(1080, 1920, CV_8UC4, cv::Scalar(200, 100, 50, 0));  // BGRX
    f.depth = cv::Mat(424, 512, CV_32FC1, cv::Scalar(1000.0f + i));
    f.ir = cv::Mat(424, 512, CV_32FC1, cv::Scalar(1234.0f));
    return f;
}

// Same ballpark params as playback_test: zero colour polynomial maps every valid depth pixel near the colour centre.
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

// Non-comment lines of a text file.
std::vector<std::string> dataLines(const fs::path& path) {
    std::ifstream in(path);
    assert(in);
    std::vector<std::string> lines;
    for (std::string line; std::getline(in, line);)
        if (!line.empty() && line[0] != '#') lines.push_back(line);
    return lines;
}

template <class F>
bool throwsExportError(F&& f) {
    try {
        f();
    } catch (const ExportError& e) {
        std::printf("rejected as expected: %s\n", e.what());
        return true;
    }
    return false;
}

}  // namespace

int main(int argc, char** argv) {
    const fs::path tmp = fs::temp_directory_path() / ("export_test_" + std::to_string(::getpid()));
    const fs::path rec = tmp / "rec", out = tmp / "tum";
    fs::remove_all(tmp);
    fs::create_directories(tmp);
    {
        Recorder recorder(rec.string(), syntheticCalibration(), DeviceInfo{}, kFrames);
        for (int i = 0; i < kFrames; ++i) recorder.push(syntheticFrames(i));
    }

    assert(exportTum(rec.string(), out.string()) == kFrames);

    // Index files: one line per frame, increasing timestamps in seconds, paths that exist.
    const auto rgb = dataLines(out / "rgb.txt"), depth = dataLines(out / "depth.txt"),
               assoc = dataLines(out / "associations.txt");
    assert(rgb.size() == kFrames && depth.size() == kFrames && assoc.size() == kFrames);
    assert(rgb[0] == "5.000000 rgb/5.000000.png" && depth[1] == "5.100000 depth/5.100000.png");
    assert(assoc[4] == "5.400000 rgb/5.400000.png 5.400000 depth/5.400000.png");
    assert(std::distance(fs::directory_iterator(out / "rgb"), fs::directory_iterator()) == kFrames);
    assert(std::distance(fs::directory_iterator(out / "depth"), fs::directory_iterator()) == kFrames);

    for (int i = 0; i < kFrames; ++i) {
        std::istringstream line(assoc[i]);
        double tRgb, tDepth;
        std::string rgbFile, depthFile;
        line >> tRgb >> rgbFile >> tDepth >> depthFile;
        assert(tRgb == tDepth && (i == 0 || tRgb > std::stod(assoc[i - 1])));

        const cv::Mat d = cv::imread((out / depthFile).string(), cv::IMREAD_UNCHANGED);
        assert(d.type() == CV_16UC1 && d.cols == 512 && d.rows == 424);
        assert(d.at<std::uint16_t>(205, 257) == (1000 + i) * 5);  // principal point: undistorted = raw, mm x 5

        const cv::Mat c = cv::imread((out / rgbFile).string(), cv::IMREAD_UNCHANGED);
        assert(c.type() == CV_8UC3 && c.cols == 512 && c.rows == 424);
        const cv::Vec3b px = c.at<cv::Vec3b>(205, 257);
        assert(std::abs(px[0] - 200) <= 3 && std::abs(px[1] - 100) <= 3 && std::abs(px[2] - 50) <= 3);
    }
    std::printf("depth[205,257] frame 0 = %u\n",
                cv::imread((out / "depth/5.000000.png").string(), cv::IMREAD_UNCHANGED).at<std::uint16_t>(205, 257));

    const auto intr = dataLines(out / "intrinsics.txt");
    assert(intr.size() == 1);
    std::istringstream intrLine(intr[0]);
    int w, h;
    float fx, fy, cx, cy;
    intrLine >> w >> h >> fx >> fy >> cx >> cy;
    assert(w == 512 && h == 424 && fx == 365.5f && fy == 365.5f && cx == 257.1f && cy == 205.3f);

    // The CLI (argv[1] = kvs_export) succeeds on the same recording and writes the same index.
    if (argc > 1) {
        const fs::path cliOut = tmp / "tum_cli";
        const std::string cmd = std::string(argv[1]) + " --format tum '" + rec.string() + "' '" + cliOut.string() + "'";
        assert(std::system(cmd.c_str()) == 0);
        assert(dataLines(cliOut / "associations.txt") == assoc);
    }

    // Never overwrites: a second export into the same dir fails and leaves the files alone.
    const auto before = fs::last_write_time(out / "rgb.txt");
    assert(throwsExportError([&] { exportTum(rec.string(), out.string()); }));
    assert(fs::last_write_time(out / "rgb.txt") == before && dataLines(out / "rgb.txt").size() == kFrames);

    // Bad recording: missing dir -> PlaybackError, nothing created.
    bool rejected = false;
    try {
        exportTum((tmp / "missing").string(), (tmp / "out2").string());
    } catch (const PlaybackError& e) {
        std::printf("rejected as expected: %s\n", e.what());
        rejected = true;
    }
    assert(rejected && !fs::exists(tmp / "out2"));

    // Open3D/Redwood: color/*.jpg + depth/*.png (mm) by index, intrinsic.json from calibration.json (contract C4.2).
    const fs::path o3d = tmp / "open3d";
    assert(exportOpen3d(rec.string(), o3d.string()) == kFrames);
    assert(std::distance(fs::directory_iterator(o3d / "color"), fs::directory_iterator()) == kFrames);
    assert(std::distance(fs::directory_iterator(o3d / "depth"), fs::directory_iterator()) == kFrames);
    for (int i = 0; i < kFrames; ++i) {
        char name[16];
        std::snprintf(name, sizeof name, "%06d", i);
        const cv::Mat d = cv::imread((o3d / "depth" / (std::string(name) + ".png")).string(), cv::IMREAD_UNCHANGED);
        assert(d.type() == CV_16UC1 && d.cols == 512 && d.rows == 424);
        assert(d.at<std::uint16_t>(205, 257) == 1000 + i);  // principal point: undistorted = raw, mm
        const cv::Mat c = cv::imread((o3d / "color" / (std::string(name) + ".jpg")).string(), cv::IMREAD_UNCHANGED);
        assert(c.type() == CV_8UC3 && c.cols == 512 && c.rows == 424);
        const cv::Vec3b px = c.at<cv::Vec3b>(205, 257);
        assert(std::abs(px[0] - 200) <= 3 && std::abs(px[1] - 100) <= 3 && std::abs(px[2] - 50) <= 3);
    }
    {
        Calibration cal;
        assert(loadCalibration((rec / "calibration.json").string(), cal));
        cv::FileStorage fsIntr((o3d / "intrinsic.json").string(), cv::FileStorage::READ);
        assert(fsIntr.isOpened() && static_cast<int>(fsIntr["width"]) == 512 && static_cast<int>(fsIntr["height"]) == 424);
        std::vector<double> m;
        fsIntr["intrinsic_matrix"] >> m;
        const std::vector<double> expected = {cal.ir.fx, 0, 0, 0, cal.ir.fy, 0, cal.ir.cx, cal.ir.cy, 1};
        assert(m.size() == 9);
        for (int k = 0; k < 9; ++k) assert(static_cast<float>(m[k]) == static_cast<float>(expected[k]));
        std::printf("open3d intrinsic_matrix = [%g %g %g %g %g %g %g %g %g]\n", m[0], m[1], m[2], m[3], m[4], m[5], m[6],
                    m[7], m[8]);
    }
    assert(throwsExportError([&] { exportOpen3d(rec.string(), o3d.string()); }));
    if (argc > 1) {
        const fs::path cliOut = tmp / "open3d_cli";
        const std::string cmd = std::string(argv[1]) + " --format open3d '" + rec.string() + "' '" + cliOut.string() + "'";
        assert(std::system(cmd.c_str()) == 0 && fs::exists(cliOut / "intrinsic.json") && fs::exists(cliOut / "depth/000004.png"));
    }
    rejected = false;
    try {
        exportOpen3d((tmp / "missing").string(), (tmp / "out4").string());
    } catch (const PlaybackError&) {
        rejected = true;
    }
    assert(rejected && !fs::exists(tmp / "out4"));

    // Non-increasing timestamps would collide as TUM file names.
    {
        std::ifstream in(rec / "frames.csv");
        std::stringstream csv;
        csv << in.rdbuf();
        std::string s = csv.str();
        s.replace(s.find(",5100,"), 6, ",5000,");
        std::ofstream(rec / "frames.csv") << s;
    }
    assert(throwsExportError([&] { exportTum(rec.string(), (tmp / "out3").string()); }));

    fs::remove_all(tmp);
    std::printf("export_test passed\n");
    return 0;
}
