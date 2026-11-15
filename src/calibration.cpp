#include "calibration.h"

#include <opencv2/core.hpp>

namespace {

using IrParams = libfreenect2::Freenect2Device::IrCameraParams;
using ColourParams = libfreenect2::Freenect2Device::ColorCameraParams;

// One table per struct drives both save and load, so the two can't drift apart.
struct IrField { const char* name; float IrParams::*member; };
struct ColourField { const char* name; float ColourParams::*member; };

#define F(type, name) {#name, &type::name}
const IrField kIrFields[] = {F(IrParams, fx), F(IrParams, fy), F(IrParams, cx), F(IrParams, cy), F(IrParams, k1),
                             F(IrParams, k2), F(IrParams, k3), F(IrParams, p1), F(IrParams, p2)};
const ColourField kColourFields[] = {
    F(ColourParams, fx),      F(ColourParams, fy),      F(ColourParams, cx),      F(ColourParams, cy),
    F(ColourParams, shift_d), F(ColourParams, shift_m),
    F(ColourParams, mx_x3y0), F(ColourParams, mx_x0y3), F(ColourParams, mx_x2y1), F(ColourParams, mx_x1y2),
    F(ColourParams, mx_x2y0), F(ColourParams, mx_x0y2), F(ColourParams, mx_x1y1), F(ColourParams, mx_x1y0),
    F(ColourParams, mx_x0y1), F(ColourParams, mx_x0y0),
    F(ColourParams, my_x3y0), F(ColourParams, my_x0y3), F(ColourParams, my_x2y1), F(ColourParams, my_x1y2),
    F(ColourParams, my_x2y0), F(ColourParams, my_x0y2), F(ColourParams, my_x1y1), F(ColourParams, my_x1y0),
    F(ColourParams, my_x0y1), F(ColourParams, my_x0y0)};
#undef F

template <typename Params, typename Field, std::size_t N>
void writeSection(cv::FileStorage& fs, const char* section, const Params& params, const Field (&fields)[N]) {
    fs << section << "{";
    for (const Field& f : fields) fs << f.name << static_cast<double>(params.*f.member);
    fs << "}";
}

template <typename Params, typename Field, std::size_t N>
bool readSection(const cv::FileStorage& fs, const char* section, Params& params, const Field (&fields)[N]) {
    const cv::FileNode node = fs[section];
    if (!node.isMap()) return false;
    for (const Field& f : fields) {
        const cv::FileNode value = node[f.name];
        if (!value.isReal() && !value.isInt()) return false;
        params.*f.member = static_cast<float>(static_cast<double>(value));
    }
    return true;
}

}  // namespace

bool saveCalibration(const std::string& path, const Calibration& cal) {
    try {
        cv::FileStorage fs(path, cv::FileStorage::WRITE | cv::FileStorage::FORMAT_JSON);
        if (!fs.isOpened()) return false;
        writeSection(fs, "ir", cal.ir, kIrFields);
        writeSection(fs, "colour", cal.colour, kColourFields);
        fs.release();
        return true;
    } catch (const cv::Exception&) {
        return false;
    }
}

bool loadCalibration(const std::string& path, Calibration& cal) {
    try {
        cv::FileStorage fs(path, cv::FileStorage::READ | cv::FileStorage::FORMAT_JSON);
        if (!fs.isOpened()) return false;
        Calibration read;
        if (!readSection(fs, "ir", read.ir, kIrFields) || !readSection(fs, "colour", read.colour, kColourFields))
            return false;
        cal = read;
        return true;
    } catch (const cv::Exception&) {  // malformed JSON
        return false;
    }
}

std::unique_ptr<libfreenect2::Registration> makeRegistration(const Calibration& cal) {
    return std::make_unique<libfreenect2::Registration>(cal.ir, cal.colour);
}
