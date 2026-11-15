// Converts a recording (format v1) into RGB-D dataset layouts. Colour is the registered 512x424 image and depth the
// undistorted depth it is aligned to, so the IR camera intrinsics apply to both. See mem/specs/dataset-export.md.
#pragma once

#include <cstddef>
#include <stdexcept>
#include <string>

struct ExportError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// TUM RGB-D: rgb/<t>.png, depth/<t>.png (16-bit, mm x 5 = 5000 per metre), rgb.txt, depth.txt, associations.txt,
// intrinsics.txt (`width height fx fy cx cy`); <t> = seconds with 6 decimals. Returns the number of frames written.
// Throws ExportError (out dir not empty, timestamps not increasing, write failure) or PlaybackError (bad recording).
std::size_t exportTum(const std::string& recordingDir, const std::string& outDir);

// Open3D/Redwood: color/<NNNNNN>.jpg, depth/<NNNNNN>.png (16-bit mm, depth_scale 1000), intrinsic.json in Open3D
// PinholeCameraIntrinsic format (width, height, column-major intrinsic_matrix). Returns the number of frames written.
// Throws ExportError (out dir not empty, write failure) or PlaybackError (bad recording).
std::size_t exportOpen3d(const std::string& recordingDir, const std::string& outDir);
