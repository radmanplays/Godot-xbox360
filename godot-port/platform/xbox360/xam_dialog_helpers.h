#ifndef XBOX360_XAM_DIALOG_HELPERS_H
#define XBOX360_XAM_DIALOG_HELPERS_H

#include <stddef.h>
#include <stdint.h>

template <typename CharT>
static inline uint32_t xbox360_unicode_scalar(CharT p_value) {
    uint32_t codepoint = (uint32_t)p_value;
    if (codepoint > 0x10FFFFU || (codepoint >= 0xD800U && codepoint <= 0xDFFFU)) {
        return 0xFFFDU;
    }
    return codepoint;
}

template <typename CharT>
static inline size_t xbox360_utf16_encoded_length(const CharT *p_source, size_t p_count) {
    if (!p_source && p_count) return 0;
    size_t length = 0;
    for (size_t i = 0; i < p_count; ++i) {
        length += xbox360_unicode_scalar(p_source[i]) > 0xFFFFU ? 2U : 1U;
    }
    return length;
}

template <typename CharT>
static inline bool xbox360_utf16_encode(const CharT *p_source, size_t p_count,
        uint16_t *p_destination, size_t p_capacity, size_t *r_written) {
    if ((!p_source && p_count) || !p_destination || !r_written) return false;
    const size_t required = xbox360_utf16_encoded_length(p_source, p_count);
    if (p_capacity < required) return false;
    size_t output = 0;
    for (size_t i = 0; i < p_count; ++i) {
        uint32_t codepoint = xbox360_unicode_scalar(p_source[i]);
        if (codepoint <= 0xFFFFU) {
            p_destination[output++] = (uint16_t)codepoint;
        } else {
            codepoint -= 0x10000U;
            p_destination[output++] = (uint16_t)(0xD800U + (codepoint >> 10));
            p_destination[output++] = (uint16_t)(0xDC00U + (codepoint & 0x3FFU));
        }
    }
    *r_written = output;
    return true;
}

static inline uint32_t xbox360_utf16_decode_next(const uint16_t *p_source,
        size_t p_length, size_t *r_index) {
    if (!p_source || !r_index || *r_index >= p_length) return 0xFFFDU;
    const uint16_t first = p_source[(*r_index)++];
    if (first >= 0xD800U && first <= 0xDBFFU) {
        if (*r_index < p_length) {
            const uint16_t second = p_source[*r_index];
            if (second >= 0xDC00U && second <= 0xDFFFU) {
                ++(*r_index);
                return 0x10000U + (((uint32_t)first - 0xD800U) << 10) +
                        ((uint32_t)second - 0xDC00U);
            }
        }
        return 0xFFFDU;
    }
    if (first >= 0xDC00U && first <= 0xDFFFU) return 0xFFFDU;
    return first;
}

#endif
