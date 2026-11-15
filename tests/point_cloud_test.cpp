// buildPointCloud on a synthetic plane at known depth, and the binary PLY layout. No hardware.
#include "point_cloud.h"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>

namespace {

bool near(float a, float b) { return std::fabs(a - b) < 1e-5f; }

Calibration sampleCalibration() {
    Calibration cal;
    cal.ir.fx = 365.0f;
    cal.ir.fy = 366.0f;
    cal.ir.cx = 257.0f;
    cal.ir.cy = 205.0f;
    return cal;
}

// 1500 mm plane, BGR (10, 20, 30); row 0 invalid (0), one NaN, one pixel with unmapped colour.
PointCloud buildPlane(const Calibration& cal) {
    cv::Mat undistorted(424, 512, CV_32FC1, cv::Scalar(1500.0f));
    cv::Mat registered(424, 512, CV_8UC4, cv::Scalar(10, 20, 30, 0));
    undistorted.row(0).setTo(0.0f);
    undistorted.at<float>(100, 100) = std::numeric_limits<float>::quiet_NaN();
    registered.at<cv::Vec4b>(1, 0) = cv::Vec4b(0, 0, 0, 0);
    return buildPointCloud(undistorted, registered, cal);
}

void testPlane() {
    const Calibration cal = sampleCalibration();
    const PointCloud cloud = buildPlane(cal);
    const size_t expected = 512 * 424 - 512 - 1;
    assert(cloud.xyz.size() == expected && cloud.rgb.size() == expected);
    for (size_t i = 0; i < cloud.xyz.size(); ++i) {
        assert(near(cloud.xyz[i][2], 1.5f));
        if (i != 0) assert(cloud.rgb[i] == cv::Vec3b(30, 20, 10));
    }
    // First point is pixel (row 1, col 0): unmapped colour -> black.
    assert(cloud.rgb[0] == cv::Vec3b(0, 0, 0));
    assert(near(cloud.xyz[0][0], (0 + 0.5f - cal.ir.cx) / cal.ir.fx * 1.5f));
    assert(near(cloud.xyz[0][1], (1 + 0.5f - cal.ir.cy) / cal.ir.fy * 1.5f));
    // Last point is pixel (423, 511).
    const cv::Vec3f last = cloud.xyz.back();
    assert(near(last[0], (511 + 0.5f - cal.ir.cx) / cal.ir.fx * 1.5f));
    assert(near(last[1], (423 + 0.5f - cal.ir.cy) / cal.ir.fy * 1.5f));
}

void testPly(const std::string& path) {
    const PointCloud cloud = buildPlane(sampleCalibration());
    assert(writePly(path, cloud));
    std::ifstream in(path, std::ios::binary);
    const std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const std::string header = "ply\nformat binary_little_endian 1.0\nelement vertex " + std::to_string(cloud.xyz.size()) +
                               "\nproperty float x\nproperty float y\nproperty float z"
                               "\nproperty uchar red\nproperty uchar green\nproperty uchar blue\nend_header\n";
    assert(data.compare(0, header.size(), header) == 0);
    assert(data.size() == header.size() + 15 * cloud.xyz.size());
    float xyz[3];
    std::memcpy(xyz, data.data() + header.size(), 12);
    assert(xyz[0] == cloud.xyz[0][0] && xyz[1] == cloud.xyz[0][1] && xyz[2] == cloud.xyz[0][2]);
    const char* rgb = data.data() + header.size() + 15 + 12;  // second vertex colour
    assert(rgb[0] == 30 && rgb[1] == 20 && rgb[2] == 10);
}

void testWriteFailure() { assert(!writePly("no_such_dir/cloud.ply", PointCloud{})); }

}  // namespace

int main() {
    const std::string path = "point_cloud_test.ply";
    testPlane();
    testPly(path);
    testWriteFailure();
    std::remove(path.c_str());
    std::puts("point_cloud_test: OK");
    return 0;
}
