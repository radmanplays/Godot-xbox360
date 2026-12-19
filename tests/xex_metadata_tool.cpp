#include "xex_metadata_patch.h"

#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

int main(int argc, char **argv) {
    if (argc != 6) {
        std::cerr << "usage: xex_metadata_tool <input.xex> <output.xex> <title-id> <title-name> <title-version>\n";
        return 2;
    }
    std::ifstream input(argv[1], std::ios::binary);
    if (!input) {
        std::cerr << "cannot open input\n";
        return 2;
    }
    std::vector<uint8_t> xex((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    std::string error;
    if (!xbox360_xex::patch_metadata(xex, argv[3], argv[4], argv[5], error)) {
        std::cerr << error << "\n";
        return 1;
    }
    std::ofstream output(argv[2], std::ios::binary);
    if (!output) {
        std::cerr << "cannot open output\n";
        return 2;
    }
    output.write(reinterpret_cast<const char *>(xex.data()), (std::streamsize)xex.size());
    return output ? 0 : 2;
}
