#ifndef GODOT_XBOX360_MATERIAL_HELPERS_H
#define GODOT_XBOX360_MATERIAL_HELPERS_H
#include <stddef.h>
#include <string.h>

enum Xbox360MaterialCullMode {
    XBOX360_MATERIAL_CULL_BACK = 0,
    XBOX360_MATERIAL_CULL_FRONT = 1,
    XBOX360_MATERIAL_CULL_DISABLED = 2
};

enum Xbox360CanvasShaderLightMode {
    XBOX360_CANVAS_LIGHT_MODE_SHADED = 0,
    XBOX360_CANVAS_LIGHT_MODE_UNSHADED = 1,
    XBOX360_CANVAS_LIGHT_MODE_LIGHT_ONLY = 2
};

enum Xbox360CanvasBlendMode {
    XBOX360_CANVAS_BLEND_MIX = 0,
    XBOX360_CANVAS_BLEND_ADD = 1,
    XBOX360_CANVAS_BLEND_SUB = 2,
    XBOX360_CANVAS_BLEND_MUL = 3,
    XBOX360_CANVAS_BLEND_PREMULTIPLIED_ALPHA = 4,
    XBOX360_CANVAS_BLEND_DISABLED = 5
};

static inline bool xbox360_shader_identifier_char(char value) {
    return (value >= 'a' && value <= 'z') || (value >= 'A' && value <= 'Z') ||
            (value >= '0' && value <= '9') || value == '_';
}

static inline const char *xbox360_shader_skip_comment_or_string(const char *cursor, const char *end) {
    if (cursor >= end) return end;
    if (end - cursor >= 2 && cursor[0] == '/' && cursor[1] == '/') {
        cursor += 2;
        while (cursor < end && *cursor != '\n') ++cursor;
        return cursor;
    }
    if (end - cursor >= 2 && cursor[0] == '/' && cursor[1] == '*') {
        cursor += 2;
        while (end - cursor >= 2 && !(cursor[0] == '*' && cursor[1] == '/')) ++cursor;
        return end - cursor >= 2 ? cursor + 2 : end;
    }
    if (*cursor == '"' || *cursor == '\'') {
        const char quote = *cursor++;
        bool escaped = false;
        while (cursor < end) {
            if (escaped) {
                escaped = false;
            } else if (*cursor == '\\') {
                escaped = true;
            } else if (*cursor == quote) {
                return cursor + 1;
            }
            ++cursor;
        }
        return end;
    }
    return cursor;
}

static inline const char *xbox360_shader_find_token(const char *begin, const char *end, const char *token) {
    if (!begin || !end || !token || end < begin) return NULL;
    const size_t token_length = strlen(token);
    for (const char *cursor = begin; cursor < end;) {
        const char *next = xbox360_shader_skip_comment_or_string(cursor, end);
        if (next != cursor) {
            cursor = next;
            continue;
        }
        if ((size_t)(end - cursor) >= token_length && strncmp(cursor, token, token_length) == 0) {
            const bool left = cursor == begin || !xbox360_shader_identifier_char(cursor[-1]);
            const char *after = cursor + token_length;
            const bool right = after == end || !xbox360_shader_identifier_char(*after);
            if (left && right) return cursor;
        }
        ++cursor;
    }
    return NULL;
}

static inline const char *xbox360_shader_statement_end(const char *begin, const char *end) {
    for (const char *cursor = begin; cursor < end;) {
        const char *next = xbox360_shader_skip_comment_or_string(cursor, end);
        if (next != cursor) {
            cursor = next;
            continue;
        }
        if (*cursor == ';') return cursor;
        ++cursor;
    }
    return end;
}

static inline bool xbox360_shader_source_has_token(const char *begin, const char *end, const char *token) {
    return xbox360_shader_find_token(begin, end, token) != NULL;
}

/* True when a shader body carries uniforms or functions beyond the
 * `shader_type`/`render_mode` header. Those bodies are not executed by the CPU
 * renderer, while a header-only shader only contributes render-mode metadata
 * that the CPU path does implement. */
static inline bool xbox360_shader_has_custom_code(const char *source) {
    if (!source) return false;
    const char *source_end = source + strlen(source);
    return xbox360_shader_source_has_token(source, source_end, "uniform") ||
            xbox360_shader_source_has_token(source, source_end, "void") ||
            xbox360_shader_source_has_token(source, source_end, "fragment") ||
            xbox360_shader_source_has_token(source, source_end, "vertex");
}

static inline const char *xbox360_shader_skip_space(const char *cursor, const char *end) {
    while (cursor < end && (*cursor == ' ' || *cursor == '\t' || *cursor == '\n' || *cursor == '\r')) {
        ++cursor;
    }
    return cursor;
}

static inline bool xbox360_shader_match_text(const char **cursor, const char *end, const char *text) {
    const char *scan = *cursor;
    for (const char *expected = text; *expected; ++expected, ++scan) {
        if (scan >= end || *scan != *expected) return false;
    }
    *cursor = scan;
    return true;
}

static inline bool xbox360_shader_parse_number(const char **cursor, const char *end, float *value) {
    const char *scan = *cursor;
    bool negative = false;
    if (scan < end && (*scan == '-' || *scan == '+')) {
        negative = *scan == '-';
        ++scan;
    }
    double result = 0.0;
    bool any_digit = false;
    while (scan < end && *scan >= '0' && *scan <= '9') {
        result = result * 10.0 + (double)(*scan - '0');
        ++scan;
        any_digit = true;
    }
    if (scan < end && *scan == '.') {
        ++scan;
        double scale = 0.1;
        while (scan < end && *scan >= '0' && *scan <= '9') {
            result += (double)(*scan - '0') * scale;
            scale *= 0.1;
            ++scan;
            any_digit = true;
        }
    }
    if (!any_digit) return false;
    if (value) *value = (float)(negative ? -result : result);
    *cursor = scan;
    return true;
}

/* CanvasItem fragment-tint subset. The CPU canvas runs no shader interpreter,
 * so it accepts one narrowly defined body: a `canvas_item` shader with no
 * uniforms whose fragment function is exactly one statement,
 *   COLOR = COLOR * vec4(r, g, b, a);
 * or the `COLOR *= vec4(r, g, b, a);` form. The four numbers are returned as
 * written and the caller multiplies the item colour by them, which is what
 * that statement does in Godot's fragment stage. Any other body returns false
 * and keeps the unsupported diagnostic. */
static inline bool xbox360_canvas_shader_constant_tint(const char *source, float tint[4]) {
    if (!source || !tint) return false;
    const char *end = source + strlen(source);
    const char *shader_type = xbox360_shader_find_token(source, end, "shader_type");
    if (!shader_type) return false;
    const char *type_end = xbox360_shader_statement_end(shader_type, end);
    if (!xbox360_shader_source_has_token(shader_type, type_end, "canvas_item")) return false;
    if (xbox360_shader_source_has_token(source, end, "uniform")) return false;
    const char *function = xbox360_shader_find_token(type_end, end, "void");
    if (!function) return false;
    const char *cursor = xbox360_shader_skip_space(function + 4, end);
    if (!xbox360_shader_match_text(&cursor, end, "fragment")) return false;
    cursor = xbox360_shader_skip_space(cursor, end);
    if (!xbox360_shader_match_text(&cursor, end, "(")) return false;
    cursor = xbox360_shader_skip_space(cursor, end);
    if (!xbox360_shader_match_text(&cursor, end, ")")) return false;
    cursor = xbox360_shader_skip_space(cursor, end);
    if (!xbox360_shader_match_text(&cursor, end, "{")) return false;
    cursor = xbox360_shader_skip_space(cursor, end);
    if (!xbox360_shader_match_text(&cursor, end, "COLOR")) return false;
    cursor = xbox360_shader_skip_space(cursor, end);
    if (xbox360_shader_match_text(&cursor, end, "*=")) {
        /* The compound form keeps the sampled colour on the left. */
    } else {
        if (!xbox360_shader_match_text(&cursor, end, "=")) return false;
        cursor = xbox360_shader_skip_space(cursor, end);
        if (!xbox360_shader_match_text(&cursor, end, "COLOR")) return false;
        cursor = xbox360_shader_skip_space(cursor, end);
        if (!xbox360_shader_match_text(&cursor, end, "*")) return false;
    }
    cursor = xbox360_shader_skip_space(cursor, end);
    if (!xbox360_shader_match_text(&cursor, end, "vec4")) return false;
    cursor = xbox360_shader_skip_space(cursor, end);
    if (!xbox360_shader_match_text(&cursor, end, "(")) return false;
    for (int channel = 0; channel < 4; ++channel) {
        cursor = xbox360_shader_skip_space(cursor, end);
        if (!xbox360_shader_parse_number(&cursor, end, &tint[channel])) return false;
        cursor = xbox360_shader_skip_space(cursor, end);
        if (channel < 3) {
            if (!xbox360_shader_match_text(&cursor, end, ",")) return false;
        } else if (!xbox360_shader_match_text(&cursor, end, ")")) {
            return false;
        }
    }
    cursor = xbox360_shader_skip_space(cursor, end);
    if (!xbox360_shader_match_text(&cursor, end, ";")) return false;
    cursor = xbox360_shader_skip_space(cursor, end);
    if (!xbox360_shader_match_text(&cursor, end, "}")) return false;
    cursor = xbox360_shader_skip_space(cursor, end);
    return cursor == end;
}

static inline int xbox360_material_cull_mode_from_shader_source(const char *source) {
    if (!source) return XBOX360_MATERIAL_CULL_BACK;
    const char *source_end = source + strlen(source);
    const char *render_mode = xbox360_shader_find_token(source, source_end, "render_mode");
    if (!render_mode) return XBOX360_MATERIAL_CULL_BACK;
    const char *mode_begin = render_mode + strlen("render_mode");
    const char *mode_end = xbox360_shader_statement_end(mode_begin, source_end);
    if (xbox360_shader_source_has_token(mode_begin, mode_end, "cull_disabled")) return XBOX360_MATERIAL_CULL_DISABLED;
    if (xbox360_shader_source_has_token(mode_begin, mode_end, "cull_front")) return XBOX360_MATERIAL_CULL_FRONT;
    return XBOX360_MATERIAL_CULL_BACK;
}
static inline Xbox360CanvasBlendMode xbox360_canvas_blend_mode_from_shader_source(const char *source) {
    if (!source) return XBOX360_CANVAS_BLEND_MIX;
    const char *source_end = source + strlen(source);
    const char *shader_type = xbox360_shader_find_token(source, source_end, "shader_type");
    if (!shader_type) return XBOX360_CANVAS_BLEND_MIX;
    const char *type_end = xbox360_shader_statement_end(shader_type, source_end);
    if (!xbox360_shader_source_has_token(shader_type, type_end, "canvas_item")) {
        return XBOX360_CANVAS_BLEND_MIX;
    }
    const char *render_mode = xbox360_shader_find_token(type_end, source_end, "render_mode");
    if (!render_mode) return XBOX360_CANVAS_BLEND_MIX;
    const char *mode_begin = render_mode + strlen("render_mode");
    const char *mode_end = xbox360_shader_statement_end(mode_begin, source_end);
    if (xbox360_shader_source_has_token(mode_begin, mode_end, "blend_disabled")) return XBOX360_CANVAS_BLEND_DISABLED;
    if (xbox360_shader_source_has_token(mode_begin, mode_end, "blend_add")) return XBOX360_CANVAS_BLEND_ADD;
    if (xbox360_shader_source_has_token(mode_begin, mode_end, "blend_sub")) return XBOX360_CANVAS_BLEND_SUB;
    if (xbox360_shader_source_has_token(mode_begin, mode_end, "blend_mul")) return XBOX360_CANVAS_BLEND_MUL;
    if (xbox360_shader_source_has_token(mode_begin, mode_end, "blend_premul_alpha")) return XBOX360_CANVAS_BLEND_PREMULTIPLIED_ALPHA;
    return XBOX360_CANVAS_BLEND_MIX;
}

static inline int xbox360_canvas_light_mode_from_shader_source(const char *source) {
    if (!source) return XBOX360_CANVAS_LIGHT_MODE_SHADED;
    const char *source_end = source + strlen(source);
    const char *shader_type = xbox360_shader_find_token(source, source_end, "shader_type");
    if (!shader_type) return XBOX360_CANVAS_LIGHT_MODE_SHADED;
    const char *type_end = xbox360_shader_statement_end(shader_type, source_end);
    if (!xbox360_shader_source_has_token(shader_type, type_end, "canvas_item")) {
        return XBOX360_CANVAS_LIGHT_MODE_SHADED;
    }
    const char *render_mode = xbox360_shader_find_token(type_end, source_end, "render_mode");
    if (!render_mode) return XBOX360_CANVAS_LIGHT_MODE_SHADED;
    const char *mode_begin = render_mode + strlen("render_mode");
    const char *mode_end = xbox360_shader_statement_end(mode_begin, source_end);
    if (xbox360_shader_source_has_token(mode_begin, mode_end, "unshaded")) {
        return XBOX360_CANVAS_LIGHT_MODE_UNSHADED;
    }
    if (xbox360_shader_source_has_token(mode_begin, mode_end, "light_only")) {
        return XBOX360_CANVAS_LIGHT_MODE_LIGHT_ONLY;
    }
    return XBOX360_CANVAS_LIGHT_MODE_SHADED;
}

#endif
