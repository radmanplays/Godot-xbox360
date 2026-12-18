/**************************************************************************/
/*  export.cpp                                                            */
/**************************************************************************/
/* Godot 3.5.3 Xbox 360 export preset.                                     */
/* The XEX template is built separately with xsdk; Godot exports project   */
/* resources to a sidecar PCK beside that template.                       */
/**************************************************************************/

#include "export.h"

#include "editor/editor_export.h"

class EditorExportPlatformXbox360 : public EditorExportPlatformPC {
public:
	virtual void get_export_options(List<ExportOption> *r_options);
	virtual bool get_option_visibility(const String &p_option, const Map<StringName, Variant> &p_options) const;
	virtual void get_preset_features(const Ref<EditorExportPreset> &p_preset, List<String> *r_features);

	EditorExportPlatformXbox360();
};

EditorExportPlatformXbox360::EditorExportPlatformXbox360() {
	set_name("Xbox 360");
	set_os_name("Xbox 360");
	set_extension("xex");
	set_release_32("xbox360_release.xex");
	set_debug_32("xbox360_debug.xex");

	// Godot's PC exporter uses these features to select import variants.
	// Xbox 360 is a 32-bit PowerPC target and does not expose desktop GPU
	// texture-compression capabilities through this software-renderer build.
	add_platform_feature("xbox360");
	add_platform_feature("powerpc");
	add_platform_feature("32");
}

void EditorExportPlatformXbox360::get_export_options(List<ExportOption> *r_options) {
	EditorExportPlatformPC::get_export_options(r_options);

	// Xbox 360 is always a 32-bit PowerPC target. Keep the shared PC export
	// options for custom debug/release templates and PCK embedding, but make
	// the architecture choice fixed and hide the irrelevant toggle.
	for (List<ExportOption>::Element *E = r_options->front(); E; E = E->next()) {
		if (E->get().option.name == "binary_format/64_bits") {
			E->get().default_value = false;
		}
	}
}

bool EditorExportPlatformXbox360::get_option_visibility(const String &p_option,
		const Map<StringName, Variant> &p_options) const {
	if (p_option == "binary_format/64_bits" || p_option == "texture_format/s3tc" ||
			p_option == "texture_format/etc" || p_option == "texture_format/etc2" ||
			p_option == "texture_format/bptc") {
		return false;
	}
	return EditorExportPlatformPC::get_option_visibility(p_option, p_options);
}

void EditorExportPlatformXbox360::get_preset_features(const Ref<EditorExportPreset> &p_preset,
		List<String> *r_features) {
	EditorExportPlatformPC::get_preset_features(p_preset, r_features);
	r_features->push_back("xbox360");
	r_features->push_back("powerpc");
}

void register_xbox360_exporter() {
	Ref<EditorExportPlatformXbox360> platform;
	platform.instance();
	EditorExport::get_singleton()->add_export_platform(platform);
}
