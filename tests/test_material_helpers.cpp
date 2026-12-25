#include "material_helpers.h"
#include <assert.h>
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
return 0;}
