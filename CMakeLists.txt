cmake_minimum_required(VERSION 3.24)
project(KinectV2Studio LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Only the OpenCV modules we use: the full opencv4.pc set drags in videoio/highgui
# deps (alsa) that fail to link in this dev shell.
find_package(OpenCV REQUIRED COMPONENTS core imgproc imgcodecs)

enable_testing()

# Pure conversions: no GL, no hardware.
add_library(frame_convert STATIC src/frame_convert.cpp)
target_include_directories(frame_convert PUBLIC src)
target_link_libraries(frame_convert PUBLIC opencv_core opencv_imgproc)
target_compile_options(frame_convert PRIVATE -Wall -Wextra)

add_executable(frame_convert_test tests/frame_convert_test.cpp)
target_link_libraries(frame_convert_test PRIVATE frame_convert)
target_compile_options(frame_convert_test PRIVATE -Wall -Wextra -UNDEBUG)  # asserts on in every build type
add_test(NAME frame_convert_test COMMAND frame_convert_test)
