#ifndef GODOT_XBOX360_LOCALE_HELPERS_H
#define GODOT_XBOX360_LOCALE_HELPERS_H

#include <stdint.h>

/* Values match XSDK_LANGUAGE_* in the pinned xsdk include/xsdk/system.h.
 * Return the language tag Godot uses for locale-sensitive defaults. */
static inline const char *xbox360_locale_for_language(uint32_t p_language) {
    switch (p_language) {
        case 1: return "en";
        case 2: return "ja";
        case 3: return "de";
        case 4: return "fr";
        case 5: return "es";
        case 6: return "it";
        case 7: return "ko";
        case 8: return "zh_TW";
        case 9: return "pt";
        case 10: return "zh_CN";
        case 11: return "pl";
        case 12: return "ru";
        default: return "en";
    }
}

#endif
