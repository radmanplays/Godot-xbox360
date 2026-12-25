#include "xex_metadata_patch.h"

#include <iostream>
#include <string>

int main(int argc, char **argv) {
    if (argc != 2) {
        std::cerr << "usage: xex_version_tool <major.minor.build.fix>\n";
        return 2;
    }
    uint32_t version = 0;
    std::string error;
    if (!xbox360_xex::parse_version(argv[1], version, error)) {
        std::cerr << error << "\n";
        return 1;
    }
    std::cout << version << "\n";
    return 0;
}
