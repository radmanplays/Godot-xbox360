#include "fatx_path_helpers.h"
#include <assert.h>
#include <string>
int main() {
    assert(xbox360_fatx_component_length("save:/") == 0);
    assert(xbox360_fatx_component_length("save:/profiles/config.cfg") == 10);
    assert(xbox360_fatx_component_length("save:\\profiles\\config.cfg") == 10);
    assert(!xbox360_fatx_component_fits(""));
    assert(!xbox360_fatx_component_fits("save:/"));
    assert(xbox360_fatx_component_fits("save:/slots/" + std::string(42, 'x')));
    assert(!xbox360_fatx_component_fits("save:/slots/" + std::string(43, 'x')));
    assert(xbox360_fatx_backup_path_fits("save:/slots/" + std::string(38, 'x')));
    assert(!xbox360_fatx_backup_path_fits("save:/slots/" + std::string(39, 'x')));
    assert(!xbox360_fatx_backup_path_fits("save:/slots/" + std::string(42, 'x')));
    assert(!xbox360_fatx_backup_path_fits(nullptr));
    return 0;
}
