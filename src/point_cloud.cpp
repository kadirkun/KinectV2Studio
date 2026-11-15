#include "point_cloud.h"

#include <cmath>
#include <cstring>
#include <fstream>

static_assert(sizeof(float) == 4, "PLY float is 4 bytes");
static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "writePly writes native floats; add a byte swap for BE hosts");

PointCloud buildPointCloud(const cv::Mat& undistorted, const cv::Mat& registered, const Calibration& cal) {
    CV_Assert(undistorted.type() == CV_32FC1 && registered.type() == CV_8UC4 && undistorted.size() == registered.size());
    PointCloud cloud;
    cloud.xyz.reserve(undistorted.total());
    cloud.rgb.reserve(undistorted.total());
    const float fxInv = 1.0f / cal.ir.fx, fyInv = 1.0f / cal.ir.fy;
    for (int r = 0; r < undistorted.rows; ++r) {
        const float* depth = undistorted.ptr<float>(r);
        const cv::Vec4b* colour = registered.ptr<cv::Vec4b>(r);
        for (int c = 0; c < undistorted.cols; ++c) {
            const float d = depth[c];
            if (!(d > 0.0f) || !std::isfinite(d)) continue;  // !(d > 0) also rejects NaN
            const float z = d / 1000.0f;
            cloud.xyz.emplace_back((c + 0.5f - cal.ir.cx) * fxInv * z, (r + 0.5f - cal.ir.cy) * fyInv * z, z);
            cloud.rgb.emplace_back(colour[c][2], colour[c][1], colour[c][0]);
        }
    }
    return cloud;
}

bool writePly(const std::string& path, const PointCloud& cloud) {
    std::ofstream out(path, std::ios::binary);
    if (!out) return false;
    out << "ply\nformat binary_little_endian 1.0\nelement vertex " << cloud.xyz.size()
        << "\nproperty float x\nproperty float y\nproperty float z"
           "\nproperty uchar red\nproperty uchar green\nproperty uchar blue\nend_header\n";
    std::vector<char> body(cloud.xyz.size() * 15);
    for (size_t i = 0; i < cloud.xyz.size(); ++i) {
        std::memcpy(&body[i * 15], cloud.xyz[i].val, 12);
        std::memcpy(&body[i * 15 + 12], cloud.rgb[i].val, 3);
    }
    out.write(body.data(), static_cast<std::streamsize>(body.size()));
    out.close();
    return static_cast<bool>(out);
}
