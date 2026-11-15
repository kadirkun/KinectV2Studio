// Calibration JSON round trip and Registration from saved params. No hardware.
#include "calibration.h"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>

namespace {

// Plausible Kinect v2 values, with every field distinct so a swapped field is caught.
Calibration sampleCalibration() {
    Calibration cal;
    cal.ir = {365.456f, 365.457f, 257.123f, 205.321f, 0.0912f, -0.2713f, 0.0934f, 0.00012f, -0.00034f};
    float* colour = &cal.colour.fx;  // ColorCameraParams is 26 floats
    for (int i = 0; i < 26; ++i) colour[i] = 1.0f / 3.0f * (i + 1) + 1e-6f * i;
    cal.colour.fx = 1081.37f;
    cal.colour.fy = 1081.38f;
    cal.colour.cx = 959.5f;
    cal.colour.cy = 539.5f;
    cal.colour.shift_d = 863.0f;
    cal.colour.shift_m = 52.0f;
    return cal;
}

void testRoundTrip(const std::string& path) {
    const Calibration saved = sampleCalibration();
    assert(saveCalibration(path, saved));
    Calibration loaded;
    assert(loadCalibration(path, loaded));
    assert(std::memcmp(&saved.ir, &loaded.ir, sizeof saved.ir) == 0);
    assert(std::memcmp(&saved.colour, &loaded.colour, sizeof saved.colour) == 0);
}

void testLoadFailures(const std::string& path) {
    Calibration cal;
    cal.ir.fx = 42.0f;
    assert(!loadCalibration(path + ".missing", cal));
    std::ofstream(path) << "{ \"colour\": { \"fx\": 1.0 } }";  // no ir section
    assert(!loadCalibration(path, cal));
    std::ofstream(path) << "not json {";
    assert(!loadCalibration(path, cal));
    assert(cal.ir.fx == 42.0f);  // untouched on failure
}

void testRegistration() {
    const auto registration = makeRegistration(sampleCalibration());
    assert(registration);
    libfreenect2::Frame colour(1920, 1080, 4), depth(512, 424, 4), undistorted(512, 424, 4), registered(512, 424, 4);
    std::memset(colour.data, 0x80, 1920 * 1080 * 4);
    float* d = reinterpret_cast<float*>(depth.data);
    for (int i = 0; i < 512 * 424; ++i) d[i] = 1000.0f;
    registration->apply(&colour, &depth, &undistorted, &registered);
    const float centre = reinterpret_cast<float*>(undistorted.data)[212 * 512 + 256];
    assert(centre == 1000.0f);  // undistortion moves pixels, it does not change constant depth
}

}  // namespace

int main() {
    const std::string path = "calibration_test.json";
    testRoundTrip(path);
    testLoadFailures(path);
    testRegistration();
    std::remove(path.c_str());
    std::puts("calibration_test: OK");
    return 0;
}
