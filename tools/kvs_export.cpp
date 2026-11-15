// kvs_export: converts a kinect_viewer recording (format v1) into an RGB-D dataset layout.
// Exit codes: 0 ok, 1 export failed (message on stderr), 2 bad arguments (usage on stderr).
#include "dataset_export.h"

#include <cstdio>
#include <exception>
#include <string>
#include <vector>

namespace {

void printUsage(std::FILE* to) {
    std::fputs("usage: kvs_export --format tum|open3d IN_DIR OUT_DIR\n"
               "  --format tum     TUM RGB-D: rgb/ depth/ (mm x 5), rgb.txt, depth.txt, associations.txt, intrinsics.txt\n"
               "  --format open3d  Open3D/Redwood: color/*.jpg, depth/*.png (mm), intrinsic.json\n"
               "  IN_DIR           a recording written by kinect_viewer --record\n"
               "  OUT_DIR          created; must not exist or must be empty\n",
               to);
}

int badArgs(const std::string& message) {
    std::fprintf(stderr, "kvs_export: %s\n", message.c_str());
    printUsage(stderr);
    return 2;
}

}  // namespace

int main(int argc, char** argv) {
    std::string format;
    std::vector<std::string> positional;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            printUsage(stdout);
            return 0;
        }
        if (arg == "--format" && i + 1 < argc) format = argv[++i];
        else if (!arg.empty() && arg[0] == '-') return badArgs("unknown or incomplete option " + arg);
        else positional.push_back(arg);
    }
    if (format.empty()) return badArgs("--format is required");
    if (format != "tum" && format != "open3d") return badArgs("unknown format " + format);
    if (positional.size() != 2) return badArgs("expected IN_DIR and OUT_DIR");

    try {
        const std::size_t frames = format == "tum" ? exportTum(positional[0], positional[1])
                                                   : exportOpen3d(positional[0], positional[1]);
        std::printf("exported %zu frames to %s (%s)\n", frames, positional[1].c_str(), format.c_str());
    } catch (const std::exception& e) {
        std::fprintf(stderr, "kvs_export: %s\n", e.what());
        return 1;
    }
    return 0;
}
