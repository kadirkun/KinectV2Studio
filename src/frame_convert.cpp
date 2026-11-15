#include "frame_convert.h"

#include <opencv2/imgproc.hpp>

#include <cstdio>

namespace frame_convert {

cv::Mat depthToRgba(const cv::Mat& depth, float minMm, float maxMm) {
    CV_Assert(depth.type() == CV_32FC1 && maxMm > minMm);
    // Map [minMm, maxMm] -> [0, 255]; convertTo saturates out-of-range values.
    const double scale = 255.0 / (maxMm - minMm);
    cv::Mat grey;
    depth.convertTo(grey, CV_8U, scale, -minMm * scale);

    cv::Mat bgr;
    cv::applyColorMap(grey, bgr, cv::COLORMAP_TURBO);
    bgr.setTo(cv::Scalar::all(0), depth <= 0.0f);  // invalid pixels -> black

    cv::Mat rgba;
    cv::cvtColor(bgr, rgba, cv::COLOR_BGR2RGBA);
    return rgba;
}

cv::Mat irToRgba(const cv::Mat& ir, float maxValue, float gamma) {
    CV_Assert(ir.type() == CV_32FC1 && maxValue > 0.0f && gamma > 0.0f);
    cv::Mat norm;
    ir.convertTo(norm, CV_32F, 1.0 / maxValue);
    cv::threshold(norm, norm, 1.0, 1.0, cv::THRESH_TRUNC);  // saturate above maxValue
    cv::max(norm, 0.0, norm);
    if (gamma != 1.0f) cv::pow(norm, gamma, norm);
    cv::Mat grey;
    norm.convertTo(grey, CV_8U, 255.0);
    cv::Mat rgba;
    cv::cvtColor(grey, rgba, cv::COLOR_GRAY2RGBA);
    return rgba;
}

float depthAt(const cv::Mat& depth, int x, int y) {
    CV_Assert(depth.type() == CV_32FC1);
    if (x < 0 || y < 0 || x >= depth.cols || y >= depth.rows) return 0.0f;
    return depth.at<float>(y, x);
}

std::string depthReadout(int x, int y, float mm) {
    char buf[64];
    if (mm > 0.0f) {
        std::snprintf(buf, sizeof buf, "%d, %d: %.0f mm", x, y, mm);
    } else {
        std::snprintf(buf, sizeof buf, "%d, %d: —", x, y);
    }
    return buf;
}

}  // namespace frame_convert
