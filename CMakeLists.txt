cmake_minimum_required(VERSION 3.24)
project(KinectV2Studio LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Only the OpenCV modules we use: the full opencv4.pc set drags in videoio/highgui
# deps (alsa) that fail to link in this dev shell.
find_package(OpenCV REQUIRED COMPONENTS core imgproc imgcodecs)
find_package(OpenGL REQUIRED)
find_package(glfw3 REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(FREENECT2 REQUIRED IMPORTED_TARGET freenect2)

# Dear ImGui has no CMake build of its own: fetch the pinned tag, compile core + GLFW/OpenGL3 backends.
include(FetchContent)
FetchContent_Declare(imgui
  GIT_REPOSITORY https://github.com/ocornut/imgui.git
  GIT_TAG v1.93.0
  GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(imgui)
add_library(imgui STATIC
  ${imgui_SOURCE_DIR}/imgui.cpp
  ${imgui_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_SOURCE_DIR}/imgui_tables.cpp
  ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp)
target_include_directories(imgui SYSTEM PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
target_link_libraries(imgui PUBLIC glfw OpenGL::GL)

enable_testing()

# Pure conversions: no GL, no hardware.
add_library(frame_convert STATIC src/frame_convert.cpp)
target_include_directories(frame_convert PUBLIC src)
target_link_libraries(frame_convert PUBLIC opencv_core opencv_imgproc)
target_compile_options(frame_convert PRIVATE -Wall -Wextra)

# Camera params <-> JSON and Registration from saved params: no GL, no device.
add_library(calibration STATIC src/calibration.cpp)
target_include_directories(calibration PUBLIC src)
target_link_libraries(calibration PUBLIC opencv_core PkgConfig::FREENECT2)
target_compile_options(calibration PRIVATE -Wall -Wextra)

# Recording format v1 writer thread: no GL, no device.
add_library(recorder STATIC src/recorder.cpp)
target_include_directories(recorder PUBLIC src)
target_link_libraries(recorder PUBLIC calibration opencv_imgproc opencv_imgcodecs)
target_compile_options(recorder PRIVATE -Wall -Wextra)

# Recording format v1 reader (synchronous decode + registration): no GL, no device.
add_library(recording_reader STATIC src/recording_reader.cpp)
target_include_directories(recording_reader PUBLIC src)
target_link_libraries(recording_reader PUBLIC calibration opencv_imgproc opencv_imgcodecs)
target_compile_options(recording_reader PRIVATE -Wall -Wextra)

# Playback thread on top of the reader: no GL, no device.
add_library(recording_player STATIC src/recording_player.cpp)
target_include_directories(recording_player PUBLIC src)
target_link_libraries(recording_player PUBLIC recording_reader)
target_compile_options(recording_player PRIVATE -Wall -Wextra)

# Undistorted depth + registered colour -> XYZRGB points, binary PLY: no GL, no device.
add_library(point_cloud STATIC src/point_cloud.cpp)
target_include_directories(point_cloud PUBLIC src)
target_link_libraries(point_cloud PUBLIC calibration opencv_core)
target_compile_options(point_cloud PRIVATE -Wall -Wextra)

# Recording -> dataset layouts (TUM RGB-D): no GL, no device.
add_library(dataset_export STATIC src/dataset_export.cpp)
target_include_directories(dataset_export PUBLIC src)
target_link_libraries(dataset_export PUBLIC recording_reader)
target_compile_options(dataset_export PRIVATE -Wall -Wextra)

add_executable(kinect_viewer src/main.cpp src/kinect_device.cpp src/viewer_ui.cpp src/point_cloud_view.cpp)
target_link_libraries(kinect_viewer PRIVATE frame_convert calibration recorder recording_player point_cloud imgui opencv_imgcodecs PkgConfig::FREENECT2 ${CMAKE_DL_LIBS})
target_compile_options(kinect_viewer PRIVATE -Wall -Wextra)

add_executable(frame_convert_test tests/frame_convert_test.cpp)
target_link_libraries(frame_convert_test PRIVATE frame_convert)
target_compile_options(frame_convert_test PRIVATE -Wall -Wextra -UNDEBUG)  # asserts on in every build type
add_test(NAME frame_convert_test COMMAND frame_convert_test)

add_executable(calibration_test tests/calibration_test.cpp)
target_link_libraries(calibration_test PRIVATE calibration)
target_compile_options(calibration_test PRIVATE -Wall -Wextra -UNDEBUG)
add_test(NAME calibration_test COMMAND calibration_test)

add_executable(recorder_test tests/recorder_test.cpp)
target_link_libraries(recorder_test PRIVATE recorder)
target_compile_options(recorder_test PRIVATE -Wall -Wextra -UNDEBUG)
add_test(NAME recorder_test COMMAND recorder_test)

add_executable(playback_test tests/playback_test.cpp)
target_link_libraries(playback_test PRIVATE recorder recording_player)
target_compile_options(playback_test PRIVATE -Wall -Wextra -UNDEBUG)
add_test(NAME playback_test COMMAND playback_test)

add_executable(point_cloud_test tests/point_cloud_test.cpp)
target_link_libraries(point_cloud_test PRIVATE point_cloud)
target_compile_options(point_cloud_test PRIVATE -Wall -Wextra -UNDEBUG)
add_test(NAME point_cloud_test COMMAND point_cloud_test)

add_executable(export_test tests/export_test.cpp)
target_link_libraries(export_test PRIVATE recorder dataset_export)
target_compile_options(export_test PRIVATE -Wall -Wextra -UNDEBUG)
add_test(NAME export_test COMMAND export_test $<TARGET_FILE:kvs_export>)

add_executable(kvs_export tools/kvs_export.cpp)
target_link_libraries(kvs_export PRIVATE dataset_export)
target_compile_options(kvs_export PRIVATE -Wall -Wextra)

# Named export_test_* so the C4.1 check (`ctest -R export_test`) runs it too.
add_test(NAME export_test_cli COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/tests/export_cli_test.sh $<TARGET_FILE:kvs_export>)

# `nix build .#kinect-viewer` / `cmake --install`: just the two programs (no libs or headers).
include(GNUInstallDirs)
install(TARGETS kinect_viewer kvs_export RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
