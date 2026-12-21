/**************************************************************************/
/*  export.cpp                                                            */
/**************************************************************************/
/* Godot 3.5.3 Xbox 360 export preset.                                     */
/* The XEX template is built separately with xsdk; Godot exports project   */
/* resources to a sidecar PCK beside that template. The exporter can also  */
/* repackage per-project title ID/name/version into the copied XEX.        */
/**************************************************************************/

#include "export.h"

#include "editor/editor_export.h"
#include "core/os/file_access.h"
#include "platform/xbox360/xex_metadata_patch.h"

#include <cstring>
#include <string>
#include <vector>

class EditorExportPlatformXbox360 : public EditorExportPlatformPC {
public:
	virtual void get_export_options(List<ExportOption> *r_options);
	virtual bool get_option_visibility(const String &p_option, const Map<StringName, Variant> &p_options) const;
	virtual void get_preset_features(const Ref<EditorExportPreset> &p_preset, List<String> *r_features);
	virtual Error modify_template(const Ref<EditorExportPreset> &p_preset, bool p_debug, const String &p_path, int p_flags);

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

	// Per-project title metadata is written into the copied XEX template by
	// modify_template() using the XEX2 execution-info, resource entry and title
	// database blocks. Distinct IDs isolate the XAM content-save namespace.
	r_options->push_back(ExportOption(PropertyInfo(Variant::STRING, "xbox360/title_id"), "474F4432"));
	r_options->push_back(ExportOption(PropertyInfo(Variant::STRING, "xbox360/title_name"), "Godot Xbox 360"));
	r_options->push_back(ExportOption(PropertyInfo(Variant::STRING, "xbox360/title_version"), "0.1.0.0"));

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

Error EditorExportPlatformXbox360::modify_template(const Ref<EditorExportPreset> &p_preset,
		bool p_debug, const String &p_path, int p_flags) {
	(void)p_debug;
	(void)p_flags;

	const String title_id = p_preset->get("xbox360/title_id");
	const String title_name = p_preset->get("xbox360/title_name");
	const String title_version = p_preset->get("xbox360/title_version");
	std::string error;
	std::vector<uint8_t> xex;

	{
		FileAccess *file = FileAccess::open(p_path, FileAccess::READ);
		if (!file) {
			add_message(EXPORT_MESSAGE_ERROR, TTR("Xbox 360 metadata"),
					vformat(TTR("Cannot read the copied XEX template: \"%s\"."), p_path));
			return ERR_FILE_CANT_OPEN;
		}
		const uint64_t length = file->get_len();
		if (length == 0 || length > 512ull * 1024ull * 1024ull) {
			file->close();
			memdelete(file);
			add_message(EXPORT_MESSAGE_ERROR, TTR("Xbox 360 metadata"),
					TTR("The copied XEX template is empty or too large."));
			return ERR_INVALID_DATA;
		}
		xex.resize((size_t)length);
		const uint64_t bytes_read = file->get_buffer(xex.data(), length);
		const Error read_error = file->get_error();
		file->close();
		memdelete(file);
		if (bytes_read != length || read_error != OK) {
			add_message(EXPORT_MESSAGE_ERROR, TTR("Xbox 360 metadata"),
					TTR("The copied XEX template could not be read completely."));
			return ERR_FILE_CANT_READ;
		}
	}

	if (!xbox360_xex::patch_metadata(xex, title_id.utf8().get_data(), title_name.utf8().get_data(),
				title_version.utf8().get_data(), error)) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Xbox 360 metadata"), String(error.c_str()));
		return ERR_INVALID_DATA;
	}

	{
		FileAccess *file = FileAccess::open(p_path, FileAccess::WRITE);
		if (!file) {
			add_message(EXPORT_MESSAGE_ERROR, TTR("Xbox 360 metadata"),
					vformat(TTR("Cannot write the patched XEX: \"%s\"."), p_path));
			return ERR_FILE_CANT_WRITE;
		}
		file->store_buffer(xex.data(), xex.size());
		file->flush();
		file->close();
		memdelete(file);
	}

	/* FileAccess::store_buffer() and flush() return void in Godot 3.5.3,
	 * and the Unix implementation does not reliably copy stdio write errors
	 * into get_error(). Re-open the closed file and compare it in bounded
	 * chunks so a short/failed write cannot be reported as a successful export
	 * without allocating another full XEX-sized buffer. */
	{
		FileAccess *verify = FileAccess::open(p_path, FileAccess::READ);
		if (!verify) {
			add_message(EXPORT_MESSAGE_ERROR, TTR("Xbox 360 metadata"),
					vformat(TTR("Cannot verify the patched XEX: %s."), p_path));
			return ERR_FILE_CANT_WRITE;
		}

		const uint64_t verify_length = verify->get_len();
		std::vector<uint8_t> verify_buffer(64 * 1024);
		uint64_t verify_offset = 0;
		bool verified = verify_length == xex.size();
		while (verified && verify_offset < verify_length) {
			const uint64_t verify_bytes = MIN((uint64_t)verify_buffer.size(),
					verify_length - verify_offset);
			const uint64_t bytes_read = verify->get_buffer(verify_buffer.data(), verify_bytes);
			if (bytes_read != verify_bytes ||
					std::memcmp(verify_buffer.data(), xex.data() + verify_offset,
						(size_t)verify_bytes) != 0) {
				verified = false;
				break;
			}
			verify_offset += verify_bytes;
		}
		const Error verify_error = verify->get_error();
		verify->close();
		memdelete(verify);
		if (!verified || verify_error != OK) {
			add_message(EXPORT_MESSAGE_ERROR, TTR("Xbox 360 metadata"),
					vformat(TTR("The patched XEX could not be written or verified: %s."), p_path));
			return ERR_FILE_CANT_WRITE;
		}
	}

	return OK;
}

void register_xbox360_exporter() {
	Ref<EditorExportPlatformXbox360> platform;
	platform.instance();
	EditorExport::get_singleton()->add_export_platform(platform);
}
