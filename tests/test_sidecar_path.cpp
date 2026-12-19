#include "sidecar_path.h"

#include <assert.h>
#include <string.h>

static void expect_path(const char *image, const char *expected) {
    char output[260];
    assert(xbox360_make_sidecar_pck_path(image, output, sizeof(output)));
    assert(strcmp(output, expected) == 0);
}

int main() {
    expect_path("game:\\my_game.xex", "game:\\my_game.pck");
    expect_path("game:/my_game.xex", "game:/my_game.pck");
    expect_path("game:\\folder.with.dots\\title", "game:\\folder.with.dots\\title.pck");
    expect_path("title", "title.pck");

    char too_small[8];
    assert(!xbox360_make_sidecar_pck_path("game:\\title.xex", too_small, sizeof(too_small)));
    assert(!xbox360_make_sidecar_pck_path(nullptr, too_small, sizeof(too_small)));
    assert(!xbox360_make_sidecar_pck_path("title.xex", nullptr, sizeof(too_small)));
    assert(!xbox360_make_sidecar_pck_path("title.xex", too_small, 0));
    return 0;
}
