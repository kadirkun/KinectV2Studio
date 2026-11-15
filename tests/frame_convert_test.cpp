// Assert-based check of frame_convert (built with asserts on, see CMakeLists.txt).
#include "frame_convert.h"

#include <cassert>
#include <cstdio>

using frame_convert::depthAt;
using frame_convert::depthReadout;
using frame_convert::depthToRgba;
using frame_convert::irToRgba;

static cv::Vec4b px(const cv::Mat& m, int x) { return m.at<cv::Vec4b>(0, x); }

int main() {
    // Depth: invalid, below range, min, max, above range.
    cv::Mat depth = (cv::Mat_<float>(1, 5) << 0.0f, 100.0f, 500.0f, 4500.0f, 8000.0f);
    cv::Mat rgba = depthToRgba(depth, 500.0f, 4500.0f);
    assert(rgba.type() == CV_8UC4 && rgba.cols == 5 && rgba.rows == 1);
    assert(px(rgba, 0) == cv::Vec4b(0, 0, 0, 255));  // invalid -> opaque black
    assert(px(rgba, 1) == px(rgba, 2));              // clamped to near end
    assert(px(rgba, 3) == px(rgba, 4));              // clamped to far end
    assert(px(rgba, 2) != px(rgba, 3));              // near and far differ
    assert(px(rgba, 2) != cv::Vec4b(0, 0, 0, 255));  // valid near is not black
    // TURBO: near (0) is blue-ish, far (255) is red-ish.
    assert(px(rgba, 2)[2] > px(rgba, 2)[0]);
    assert(px(rgba, 3)[0] > px(rgba, 3)[2]);

    // IR: scaled grey, saturating above maxValue.
    cv::Mat ir = (cv::Mat_<float>(1, 3) << 0.0f, 10000.0f, 65535.0f);
    cv::Mat grey = irToRgba(ir, 20000.0f);
    assert(grey.type() == CV_8UC4);
    assert(px(grey, 0) == cv::Vec4b(0, 0, 0, 255));
    assert(px(grey, 1) == cv::Vec4b(128, 128, 128, 255));  // 10000/20000*255 = 127.5 -> 128
    assert(px(grey, 2) == cv::Vec4b(255, 255, 255, 255));

    // IR with gamma (viewer setting: 4500, 0.5): darks lifted, saturation kept.
    cv::Mat irG = (cv::Mat_<float>(1, 4) << 0.0f, 1125.0f, 4500.0f, 65535.0f);
    cv::Mat greyG = irToRgba(irG, 4500.0f, 0.5f);
    assert(px(greyG, 0) == cv::Vec4b(0, 0, 0, 255));
    assert(px(greyG, 1) == cv::Vec4b(128, 128, 128, 255));  // sqrt(0.25)*255 = 127.5 -> 128
    assert(px(greyG, 2) == cv::Vec4b(255, 255, 255, 255));
    assert(px(greyG, 3) == cv::Vec4b(255, 255, 255, 255));  // saturates above maxValue

    // Depth lookup, including out of bounds.
    assert(depthAt(depth, 3, 0) == 4500.0f);
    assert(depthAt(depth, -1, 0) == 0.0f);
    assert(depthAt(depth, 5, 0) == 0.0f);
    assert(depthAt(depth, 0, 1) == 0.0f);

    // Hover readout label.
    assert(depthReadout(12, 345, 1234.4f) == "12, 345: 1234 mm");
    assert(depthReadout(0, 0, 0.0f) == "0, 0: —");

    std::puts("frame_convert_test: OK");
    return 0;
}
