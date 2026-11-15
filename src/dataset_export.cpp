#include "dataset_export.h"

#include "recording_reader.h"

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iomanip>

namespace fs = std::filesystem;

namespace {

constexpr double kTumDepthPerMm = 5.0;  // TUM depth factor: 5000 units per metre

// Creates outDir (and subdirs); refuses an existing non-empty dir so an export never overwrites or mixes datasets.
void prepareOutDir(const std::string& outDir, std::initializer_list<const char*> subdirs) {
    std::error_code ec;
    if (fs::exists(outDir, ec) && !(fs::is_directory(outDir, ec) && fs::is_empty(outDir, ec)))
        throw ExportError(outDir + " exists and is not an empty directory");
    for (const char* sub : subdirs) {
        if (!fs::create_directories(fs::path(outDir) / sub, ec) && ec)
            throw ExportError("cannot create " + (fs::path(outDir) / sub).string() + ": " + ec.message());
    }
}

void writeImage(const std::string& path, const cv::Mat& image) {
    if (!cv::imwrite(path, image)) throw ExportError("cannot write " + path);
}

// Exact ms -> "S.ffffff" (no floating point).
std::string seconds(std::uint64_t ms) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%llu.%03llu000", static_cast<unsigned long long>(ms / 1000),
                  static_cast<unsigned long long>(ms % 1000));
    return buf;
}

std::ofstream openText(const std::string& path) {
    std::ofstream out(path);
    if (!out) throw ExportError("cannot write " + path);
    return out;
}

}  // namespace

std::size_t exportTum(const std::string& recordingDir, const std::string& outDir) {
    const RecordingReader reader(recordingDir);
    for (std::size_t i = 1; i < reader.frameCount(); ++i) {  // TUM names files by timestamp: equal ones would collide
        if (reader.timestampMs(i) <= reader.timestampMs(i - 1))
            throw ExportError(recordingDir + "/frames.csv: timestamps not strictly increasing at row " + std::to_string(i));
    }
    prepareOutDir(outDir, {"rgb", "depth"});
    const std::string out = outDir + "/";

    const auto& ir = reader.calibration().ir;
    auto intrinsics = openText(out + "intrinsics.txt");
    intrinsics << std::setprecision(9)  // exact float round trip
               << "# IR camera pinhole intrinsics (rgb and depth are registered to it, undistorted)\n"
               << "# width height fx fy cx cy\n"
               << 512 << ' ' << 424 << ' ' << ir.fx << ' ' << ir.fy << ' ' << ir.cx << ' ' << ir.cy << '\n';

    auto rgbTxt = openText(out + "rgb.txt"), depthTxt = openText(out + "depth.txt"),
         assoc = openText(out + "associations.txt");
    rgbTxt << "# color images\n# file: '" << recordingDir << "'\n# timestamp filename\n";
    depthTxt << "# depth maps\n# file: '" << recordingDir << "'\n# timestamp filename\n";

    cv::Mat rgb, depth;
    for (std::size_t i = 0; i < reader.frameCount(); ++i) {
        const FrameSet frames = reader.load(i);
        const std::string t = seconds(frames.timestampMs);
        const std::string rgbFile = "rgb/" + t + ".png", depthFile = "depth/" + t + ".png";
        cv::cvtColor(frames.registered, rgb, cv::COLOR_BGRA2BGR);  // recordings decode colour as BGR(A)
        frames.undistorted.convertTo(depth, CV_16U, kTumDepthPerMm);  // rounds; saturates past 13.1 m
        writeImage(out + rgbFile, rgb);
        writeImage(out + depthFile, depth);
        rgbTxt << t << ' ' << rgbFile << '\n';
        depthTxt << t << ' ' << depthFile << '\n';
        assoc << t << ' ' << rgbFile << ' ' << t << ' ' << depthFile << '\n';
    }
    if (!rgbTxt.flush() || !depthTxt.flush() || !assoc.flush() || !intrinsics.flush())
        throw ExportError("cannot write the index files in " + outDir);
    return reader.frameCount();
}

std::size_t exportOpen3d(const std::string& recordingDir, const std::string& outDir) {
    const RecordingReader reader(recordingDir);
    prepareOutDir(outDir, {"color", "depth"});
    const std::string out = outDir + "/";

    const auto& ir = reader.calibration().ir;
    auto intrinsic = openText(out + "intrinsic.json");
    intrinsic << std::setprecision(9)  // exact float round trip
              << "{\n  \"width\": 512,\n  \"height\": 424,\n  \"intrinsic_matrix\": [" << ir.fx << ", 0, 0, 0, "
              << ir.fy << ", 0, " << ir.cx << ", " << ir.cy << ", 1]\n}\n";
    if (!intrinsic.flush()) throw ExportError("cannot write " + out + "intrinsic.json");

    cv::Mat rgb, depth;
    for (std::size_t i = 0; i < reader.frameCount(); ++i) {
        const FrameSet frames = reader.load(i);
        char name[24];
        std::snprintf(name, sizeof name, "%06zu", i);
        cv::cvtColor(frames.registered, rgb, cv::COLOR_BGRA2BGR);
        frames.undistorted.convertTo(depth, CV_16U);  // mm, rounds
        writeImage(out + "color/" + name + ".jpg", rgb);
        writeImage(out + "depth/" + name + ".png", depth);
    }
    return reader.frameCount();
}
