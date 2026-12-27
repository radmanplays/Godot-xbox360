#include "material_helpers.h"
#include "software_canvas.h"
#include <assert.h>
#include <stdint.h>
int main(){assert(xbox360_material_cull_mode_from_shader_source("shader_type spatial;")==XBOX360_MATERIAL_CULL_BACK);assert(xbox360_material_cull_mode_from_shader_source("shader_type spatial; render_mode cull_back, diffuse_burley;")==XBOX360_MATERIAL_CULL_BACK);assert(xbox360_material_cull_mode_from_shader_source("shader_type spatial; render_mode cull_front, depth_draw_opaque;")==XBOX360_MATERIAL_CULL_FRONT);assert(xbox360_material_cull_mode_from_shader_source("shader_type spatial; render_mode cull_disabled;")==XBOX360_MATERIAL_CULL_DISABLED);assert(xbox360_material_cull_mode_from_shader_source("shader_type spatial; render_mode cull_frontish;")==XBOX360_MATERIAL_CULL_BACK);assert(xbox360_material_cull_mode_from_shader_source("shader_type spatial; render_mode cull_front, cull_disabled;")==XBOX360_MATERIAL_CULL_DISABLED);assert(xbox360_material_cull_mode_from_shader_source("// render_mode cull_front;\nshader_type spatial; render_mode cull_back;")==XBOX360_MATERIAL_CULL_BACK);assert(xbox360_material_cull_mode_from_shader_source("/* render_mode cull_front; */ shader_type spatial; render_mode cull_back;")==XBOX360_MATERIAL_CULL_BACK);assert(xbox360_material_cull_mode_from_shader_source("shader_type spatial; render_mode cull_front, /* cull_disabled */ diffuse_burley;")==XBOX360_MATERIAL_CULL_FRONT);assert(xbox360_material_cull_mode_from_shader_source("shader_type spatial; render_mode cull_front; // cull_disabled\n")==XBOX360_MATERIAL_CULL_FRONT);
assert(xbox360_canvas_blend_mode_from_shader_source("shader_type canvas_item;") == XBOX360_CANVAS_BLEND_MIX);
assert(xbox360_canvas_blend_mode_from_shader_source("shader_type canvas_item; render_mode blend_add;") == XBOX360_CANVAS_BLEND_ADD);
assert(xbox360_canvas_blend_mode_from_shader_source("shader_type canvas_item; render_mode blend_sub;") == XBOX360_CANVAS_BLEND_SUB);
assert(xbox360_canvas_blend_mode_from_shader_source("shader_type canvas_item; render_mode blend_mul;") == XBOX360_CANVAS_BLEND_MUL);
assert(xbox360_canvas_blend_mode_from_shader_source("shader_type canvas_item; render_mode blend_premul_alpha;") == XBOX360_CANVAS_BLEND_PREMULTIPLIED_ALPHA);
assert(xbox360_canvas_blend_mode_from_shader_source("shader_type canvas_item; render_mode blend_disabled;") == XBOX360_CANVAS_BLEND_DISABLED);
assert(xbox360_canvas_blend_mode_from_shader_source("shader_type spatial; render_mode blend_add;") == XBOX360_CANVAS_BLEND_MIX);
assert(xbox360_canvas_blend_mode_from_shader_source("shader_type canvas_item; render_mode blend_additive;") == XBOX360_CANVAS_BLEND_MIX);
assert(xbox360_canvas_blend_mode_from_shader_source("shader_type canvas_item; render_mode blend_sub, /* blend_mul */ blend_add;") == XBOX360_CANVAS_BLEND_ADD);
assert(xbox360_canvas_blend_mode_from_shader_source("// shader_type canvas_item; render_mode blend_add;\nshader_type canvas_item; render_mode blend_mul;") == XBOX360_CANVAS_BLEND_MUL);
assert(xbox360_canvas_light_mode_from_shader_source("shader_type canvas_item;") == XBOX360_CANVAS_LIGHT_MODE_SHADED);
assert(xbox360_canvas_light_mode_from_shader_source("shader_type canvas_item; render_mode unshaded;") == XBOX360_CANVAS_LIGHT_MODE_UNSHADED);
assert(xbox360_canvas_light_mode_from_shader_source("shader_type canvas_item; render_mode light_only;") == XBOX360_CANVAS_LIGHT_MODE_LIGHT_ONLY);
assert(xbox360_canvas_light_mode_from_shader_source("shader_type spatial; render_mode unshaded;") == XBOX360_CANVAS_LIGHT_MODE_SHADED);
assert(xbox360_canvas_light_mode_from_shader_source("shader_type canvas_item; render_mode blend_add, /* unshaded */ light_only;") == XBOX360_CANVAS_LIGHT_MODE_LIGHT_ONLY);
assert(xbox360_canvas_light_mode_from_shader_source("// render_mode unshaded;\nshader_type canvas_item; render_mode blend_mix;") == XBOX360_CANVAS_LIGHT_MODE_SHADED);
assert(!xbox360_shader_has_custom_code("shader_type canvas_item;"));
assert(!xbox360_shader_has_custom_code("shader_type canvas_item; render_mode blend_add, unshaded;"));
assert(!xbox360_shader_has_custom_code("// uniform vec4 x;\nshader_type canvas_item; render_mode blend_mix;"));
assert(xbox360_shader_has_custom_code("shader_type canvas_item; uniform vec4 tint; void fragment() {}"));
assert(xbox360_shader_has_custom_code("shader_type canvas_item; void fragment() { COLOR = vec4(1.0); }"));
assert(xbox360_shader_has_custom_code("shader_type canvas_item; vertex();"));
assert(!xbox360_shader_has_custom_code(nullptr));
/* CanvasItem fragment-tint subset: one COLOR statement with constant values. */
{
    float tint[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    assert(xbox360_canvas_shader_constant_tint(
            "shader_type canvas_item;\nvoid fragment() {\n    COLOR = COLOR * vec4(0.5, 0.25, 1.0, 1.0);\n}\n", tint));
    assert(tint[0] == 0.5f && tint[1] == 0.25f && tint[2] == 1.0f && tint[3] == 1.0f);
    assert(xbox360_canvas_shader_constant_tint(
            "shader_type canvas_item; void fragment() { COLOR *= vec4(0.5,1,0.25,2); }", tint));
    assert(tint[0] == 0.5f && tint[1] == 1.0f && tint[2] == 0.25f && tint[3] == 2.0f);
    assert(xbox360_canvas_shader_constant_tint(
            "shader_type canvas_item; render_mode blend_add; void fragment() { COLOR = COLOR * vec4(-0.5, 0.125, 1.5, 1.0); }", tint));
    assert(tint[0] == -0.5f && tint[1] == 0.125f && tint[2] == 1.5f);
    /* Anything else keeps the unsupported diagnostic. */
    assert(!xbox360_canvas_shader_constant_tint(
            "shader_type canvas_item; uniform vec4 tint : hint_color; void fragment() { COLOR = COLOR * tint; }", tint));
    assert(!xbox360_canvas_shader_constant_tint(
            "shader_type canvas_item; void fragment() { COLOR = vec4(1.0); }", tint));
    assert(!xbox360_canvas_shader_constant_tint(
            "shader_type canvas_item; void fragment() { COLOR = COLOR * vec4(0.5); }", tint));
    assert(!xbox360_canvas_shader_constant_tint(
            "shader_type canvas_item; void fragment() { COLOR = COLOR * vec4(1.0, 1.0, 1.0, 1.0); COLOR.a = 0.5; }", tint));
    assert(!xbox360_canvas_shader_constant_tint(
            "shader_type spatial; void fragment() { COLOR = COLOR * vec4(1.0, 1.0, 1.0, 1.0); }", tint));
    assert(!xbox360_canvas_shader_constant_tint(
            "shader_type canvas_item; void vertex() { COLOR = COLOR * vec4(1.0, 1.0, 1.0, 1.0); }", tint));
    assert(!xbox360_canvas_shader_constant_tint(nullptr, tint));
    assert(!xbox360_canvas_shader_constant_tint("shader_type canvas_item;", nullptr));
}
/* The accepted tint multiplies the item colour, which is the shader's effect. */
{
    float tint[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    assert(xbox360_canvas_shader_constant_tint(
            "shader_type canvas_item; void fragment() { COLOR = COLOR * vec4(0.5, 0.25, 1.0, 1.0); }", tint));
    const float item_modulate[4] = { 0.8f, 0.6f, 0.4f, 1.0f };
    const uint32_t tinted = ((uint32_t)(item_modulate[3] * tint[3] * 255.0f + 0.5f) << 24) |
            ((uint32_t)(item_modulate[0] * tint[0] * 255.0f + 0.5f) << 16) |
            ((uint32_t)(item_modulate[1] * tint[1] * 255.0f + 0.5f) << 8) |
            (uint32_t)(item_modulate[2] * tint[2] * 255.0f + 0.5f);
    assert(tinted == 0xFF662666u);
    uint32_t pixels[4 * 4];
    Xbox360SoftwareCanvas canvas;
    canvas.configure(pixels, 4, 4);
    canvas.clear(0xFF000000u);
    canvas.fill_rect(1, 1, 2, 2, tinted);
    assert(pixels[1 * 4 + 1] == 0xFF662666u);
    assert(pixels[0] == 0xFF000000u);
}
return 0;}
