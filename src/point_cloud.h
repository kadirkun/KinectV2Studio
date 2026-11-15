// Coloured 3D points from undistorted depth + registered colour, and a binary PLY writer. No GL, no device.
#pragma once

#include "calibration.h"

#include <opencv2/core.hpp>

#include <string>
#include <vector>

struct PointCloud {
    std::vector<cv::Vec3f> xyz;  // metres, IR camera frame (same axes as libfreenect2 getPointXYZ: y down, z forward)
    std::vector<cv::Vec3b> rgb;  // R, G, B; one per xyz entry
};

// undistorted: CV_32FC1 mm, 0 = invalid. registered: CV_8UC4 BGRX of the same size (convert RGBX first).
// Pinhole on cal.ir (fx, fy, cx, cy), pixel centres like Registration::getPointXYZ. Skips invalid depth;
// unmapped colour (0) keeps its point, black.
PointCloud buildPointCloud(const cv::Mat& undistorted, const cv::Mat& registered, const Calibration& cal);

// Binary little-endian PLY: float x y z, uchar red green blue. False if the file can't be written.
bool writePly(const std::string& path, const PointCloud& cloud);
