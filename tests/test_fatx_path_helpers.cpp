#include "fatx_path_helpers.h"
#include <assert.h>
#include <string>
int main() {
    assert(xbox360_fatx_path_supported("save:/"));
    assert(xbox360_fatx_path_supported("save:/profiles/config.cfg"));
    assert(xbox360_fatx_path_supported("game:/project/main.pck"));
    assert(xbox360_fatx_path_supported("relative/path/file.txt"));
    assert(!xbox360_fatx_path_supported(""));
    assert(!xbox360_fatx_path_supported(nullptr));
    const std::string path_component_42 = std::string("save:/") + std::string(42, 'x');
    const std::string path_component_43 = std::string("save:/") + std::string(43, 'x');
    assert(xbox360_fatx_path_supported(path_component_42.c_str()));
    assert(!xbox360_fatx_path_supported(path_component_43.c_str()));
    const std::string drive_component_43 = std::string(43, 'x') + ":/file";
    assert(!xbox360_fatx_path_supported(drive_component_43.c_str()));
    assert(!xbox360_fatx_path_supported("bad\xC3:/file"));
    assert(!xbox360_fatx_path_supported("save:/bad/\xC3\xA9.txt"));
    assert(!xbox360_fatx_path_supported("save:/bad/line\nfeed"));
    assert(xbox360_fatx_component_length("save:/") == 0);
    assert(xbox360_fatx_component_length("save:/profiles/config.cfg") == 10);
    assert(xbox360_fatx_component_length("save:\\profiles\\config.cfg") == 10);
    assert(xbox360_fatx_component_supported("."));
    assert(xbox360_fatx_component_supported(".."));
    assert(xbox360_fatx_component_supported("SAVE_SLOT_01"));
    assert(!xbox360_fatx_component_supported(""));
    assert(!xbox360_fatx_component_supported(nullptr));
    const std::string directory_name_42(42, 'd');
    const std::string directory_name_43(43, 'd');
    assert(xbox360_fatx_component_supported(directory_name_42.c_str()));
    assert(!xbox360_fatx_component_supported(directory_name_43.c_str()));
    assert(!xbox360_fatx_component_supported("bad\xC3name"));
    assert(!xbox360_fatx_component_supported("line\nfeed"));
    assert(!xbox360_fatx_component_supported("two\\parts"));
    assert(!xbox360_fatx_component_supported("two/parts"));
    assert(!xbox360_fatx_component_fits(""));
    assert(!xbox360_fatx_component_fits("save:/"));
    const std::string component_42 = std::string("save:/slots/") + std::string(42, 'x');
    const std::string component_43 = std::string("save:/slots/") + std::string(43, 'x');
    assert(xbox360_fatx_component_fits(component_42.c_str()));
    assert(!xbox360_fatx_component_fits(component_43.c_str()));
    const std::string backup_38 = std::string("save:/slots/") + std::string(38, 'x');
    const std::string backup_39 = std::string("save:/slots/") + std::string(39, 'x');
    const std::string backup_42 = std::string("save:/slots/") + std::string(42, 'x');
    assert(xbox360_fatx_backup_path_fits(backup_38.c_str()));
    assert(!xbox360_fatx_backup_path_fits(backup_39.c_str()));
    assert(!xbox360_fatx_backup_path_fits(backup_42.c_str()));
    assert(!xbox360_fatx_backup_path_fits(nullptr));
    assert(xbox360_fatx_errno_is_path_error(ENAMETOOLONG));
    assert(xbox360_fatx_errno_is_path_error(EILSEQ));
    assert(!xbox360_fatx_errno_is_path_error(ENOENT));
    assert(!xbox360_fatx_errno_is_path_error(EBUSY));
    assert(!xbox360_fatx_errno_is_path_error(EINVAL));
    return 0;
}
