#include "locale_helpers.h"
#include <assert.h>
#include <string.h>

int main() {
    assert(strcmp(xbox360_locale_for_language(1), "en") == 0);
    assert(strcmp(xbox360_locale_for_language(2), "ja") == 0);
    assert(strcmp(xbox360_locale_for_language(3), "de") == 0);
    assert(strcmp(xbox360_locale_for_language(4), "fr") == 0);
    assert(strcmp(xbox360_locale_for_language(5), "es") == 0);
    assert(strcmp(xbox360_locale_for_language(6), "it") == 0);
    assert(strcmp(xbox360_locale_for_language(7), "ko") == 0);
    assert(strcmp(xbox360_locale_for_language(8), "zh_TW") == 0);
    assert(strcmp(xbox360_locale_for_language(9), "pt") == 0);
    assert(strcmp(xbox360_locale_for_language(10), "zh_CN") == 0);
    assert(strcmp(xbox360_locale_for_language(11), "pl") == 0);
    assert(strcmp(xbox360_locale_for_language(12), "ru") == 0);
    assert(strcmp(xbox360_locale_for_language(0), "en") == 0);
    assert(strcmp(xbox360_locale_for_language(99), "en") == 0);
    return 0;
}
