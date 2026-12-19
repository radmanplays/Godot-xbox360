#ifndef GODOT_XBOX360_MATERIAL_HELPERS_H
#define GODOT_XBOX360_MATERIAL_HELPERS_H
#include <stddef.h>
#include <string.h>
enum Xbox360MaterialCullMode { XBOX360_MATERIAL_CULL_BACK=0, XBOX360_MATERIAL_CULL_FRONT=1, XBOX360_MATERIAL_CULL_DISABLED=2 };
static inline bool xbox360_shader_source_has_token(const char *begin,const char *end,const char *token){if(!begin||!end||!token||end<begin)return false;const size_t n=strlen(token),available=(size_t)(end-begin);if(n>available)return false;for(size_t i=0;i+n<=available;++i){const char *p=begin+i;if(strncmp(p,token,n)!=0)continue;const bool left=p==begin||!((p[-1]>='a'&&p[-1]<='z')||(p[-1]>='A'&&p[-1]<='Z')||(p[-1]>='0'&&p[-1]<='9')||p[-1]=='_');const char *after=p+n;const bool right=after==end||!((*after>='a'&&*after<='z')||(*after>='A'&&*after<='Z')||(*after>='0'&&*after<='9')||*after=='_');if(left&&right)return true;}return false;}
static inline int xbox360_material_cull_mode_from_shader_source(const char *source){if(!source)return XBOX360_MATERIAL_CULL_BACK;const char *mode=strstr(source,"render_mode");if(!mode)return XBOX360_MATERIAL_CULL_BACK;const char *end=strchr(mode,';');if(!end)end=mode+strlen(mode);if(xbox360_shader_source_has_token(mode,end,"cull_disabled"))return XBOX360_MATERIAL_CULL_DISABLED;if(xbox360_shader_source_has_token(mode,end,"cull_front"))return XBOX360_MATERIAL_CULL_FRONT;return XBOX360_MATERIAL_CULL_BACK;}
#endif
