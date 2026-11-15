// Pure image conversions for the viewer: Kinect float frames -> RGBA for display.
// No GL, no hardware; unit-tested in tests/frame_convert_test.cpp.
#pragma once

#include <opencv2/core.hpp>

#include <string>

namespace frame_convert {

// depth: CV_32FC1 in mm (libfreenect2 Frame::Depth). Values in [minMm, maxMm]
// map onto the colormap (near = blue end of TURBO); 0 (invalid) is black;
// values outside the range are clamped. Returns CV_8UC4 RGBA.
cv::Mat depthToRgba(const cv::Mat& depth, float minMm, float maxMm);

// ir: CV_32FC1, 0..65535 (libfreenect2 Frame::Ir). Grey = 255 * clamp(ir / maxValue, 0, 1)^gamma,
// so values >= maxValue saturate to white; gamma < 1 lifts dark values. Returns CV_8UC4 RGBA.
cv::Mat irToRgba(const cv::Mat& ir, float maxValue, float gamma = 1.0f);

// Depth in mm at (x, y) of a CV_32FC1 depth frame; 0 if out of bounds.
float depthAt(const cv::Mat& depth, int x, int y);

// Hover readout label: "x, y: 1234 mm", or "x, y: —" for 0 (invalid). UTF-8.
std::string depthReadout(int x, int y, float mm);

}  // namespace frame_convert
