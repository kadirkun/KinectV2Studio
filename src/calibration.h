// Kinect v2 camera calibration: the IR and colour params libfreenect2 reads from the device,
// saved as JSON so playback and export can rebuild registration without the sensor.
#pragma once

#include <libfreenect2/libfreenect2.hpp>
#include <libfreenect2/registration.h>

#include <memory>
#include <string>

struct Calibration {
    libfreenect2::Freenect2Device::IrCameraParams ir{};
    libfreenect2::Freenect2Device::ColorCameraParams colour{};
};

// Writes {ir: {fx, fy, cx, cy, k1, k2, k3, p1, p2}, colour: {fx, ..., my_x0y0}} (libfreenect2 field names).
bool saveCalibration(const std::string& path, const Calibration& cal);
// Reads a file written by saveCalibration. Returns false (cal untouched) if it is missing, unreadable or lacks a field.
bool loadCalibration(const std::string& path, Calibration& cal);
std::unique_ptr<libfreenect2::Registration> makeRegistration(const Calibration& cal);
