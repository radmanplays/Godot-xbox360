#include "user_data_path.h"
#include <assert.h>
#include <string.h>

int main() {
    assert(strcmp(xbox360_user_data_root(true), "save:/") == 0);
    assert(strcmp(xbox360_user_data_root(false), "game:/") == 0);
    return 0;
}
