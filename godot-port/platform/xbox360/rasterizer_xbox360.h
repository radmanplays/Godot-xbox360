#ifndef RASTERIZER_XBOX360_H
#define RASTERIZER_XBOX360_H

#include "core/local_vector.h"
#include "drivers/dummy/rasterizer_dummy.h"
#include "software_canvas.h"
#include "software_3d.h"
#include "xenos_gpu_backend.h"
#include "xbox360_gpu_device.h"
#include "xsdk/texture.h"

/* RasterizerStorageDummy retains CPU image data, but reports zero public
 * dimensions. Derive those dimensions through the public storage API rather
 * than reaching into DummyTexture/texture_owner, which are implementation
 * details and may be private in the pinned Godot 3.5.3 header. */
class RasterizerStorageXbox360 : public RasterizerStorageDummy {
    friend class RasterizerXbox360;
    struct LightData : public RID_Data {
        VS::LightType type;
        Color color;
        float params[VS::LIGHT_PARAM_MAX];
        uint32_t cull_mask;
        bool negative;
        bool casts_shadows;
        bool use_gi;
        VS::LightBakeMode bake_mode;
        uint64_t version;

        LightData() : type(VS::LIGHT_DIRECTIONAL), color(1, 1, 1, 1),
                cull_mask(0xFFFFFFFFu), negative(false), casts_shadows(false), use_gi(false),
                bake_mode(VS::LIGHT_BAKE_DISABLED), version(1) {
            for (int i = 0; i < VS::LIGHT_PARAM_MAX; ++i) params[i] = 0.0f;
            params[VS::LIGHT_PARAM_ENERGY] = 1.0f;
            params[VS::LIGHT_PARAM_INDIRECT_ENERGY] = 1.0f;
            params[VS::LIGHT_PARAM_SPECULAR] = 0.5f;
            params[VS::LIGHT_PARAM_RANGE] = 5.0f;
            params[VS::LIGHT_PARAM_ATTENUATION] = 1.0f;
            params[VS::LIGHT_PARAM_SPOT_ANGLE] = 45.0f;
            params[VS::LIGHT_PARAM_SPOT_ATTENUATION] = 1.0f;
        }
    };

    struct SkyData : public RID_Data {
        RID panorama;
        int radiance_size;
        SkyData() : radiance_size(256) {}
    };
    struct ImmediateChunk {
        VS::PrimitiveType primitive;
        RID texture;
        bool has_normals;
        bool has_tangents;
        bool has_colors;
        bool has_uvs;
        bool has_uvs2;
        Vector<Vector3> vertices;
        Vector<Vector3> normals;
        Vector<Plane> tangents;
        Vector<Color> colors;
        Vector<Vector2> uvs;
        Vector<Vector2> uvs2;
        ImmediateChunk() : primitive(VS::PRIMITIVE_TRIANGLES), has_normals(false),
                has_tangents(false), has_colors(false), has_uvs(false), has_uvs2(false) {}
    };
    struct ImmediateData : public RID_Data {
        bool building;
        uint32_t mask;
        Vector3 current_normal;
        Plane current_tangent;
        Color current_color;
        Vector2 current_uv;
        Vector2 current_uv2;
        RID material;
        RID implicit_material;
        RID mesh;
        AABB aabb;
        Vector<ImmediateChunk> chunks;
        ImmediateData() : building(false), mask(0), current_color(1, 1, 1, 1) {}
    };
    struct ParticlesData : public RID_Data {
        struct ParticleTextureCache {
            RID texture;
            uint32_t revision;
            int width;
            int height;
            PoolVector<uint8_t> rgba;
            bool valid;
            ParticleTextureCache() : revision(0), width(0), height(0), valid(false) {}
        };
        struct ParticlePointTextureCache {
            RID texture;
            uint32_t revision;
            int width;
            int height;
            Vector<Color> pixels;
            bool valid;
            ParticlePointTextureCache() : revision(0), width(0), height(0), valid(false) {}
        };
        struct Particle {
            Vector3 position;
            Vector3 velocity;
            float age;
            float lifetime;
            float scale;
            float base_scale;
            float angle;
            float base_angle;
            float angular_rotation;
            float angular_velocity;
            float angular_velocity_random_factor;
            float angle_random_factor;
            float linear_accel;
            float linear_accel_random_factor;
            float radial_accel;
            float radial_accel_random_factor;
            float tangential_accel;
            float tangential_accel_random_factor;
            float damping;
            float damping_random_factor;
            Color initial_color;
            Color color;
            bool alive;
            Particle() : age(0.0f), lifetime(1.0f), scale(1.0f), base_scale(1.0f),
                    angle(0.0f), base_angle(0.0f), angular_rotation(0.0f),
                    angular_velocity(0.0f), angular_velocity_random_factor(1.0f),
                    angle_random_factor(1.0f), linear_accel(0.0f),
                    linear_accel_random_factor(1.0f), radial_accel(0.0f),
                    radial_accel_random_factor(1.0f), tangential_accel(0.0f),
                    tangential_accel_random_factor(1.0f), damping(0.0f),
                    damping_random_factor(1.0f),
                    initial_color(1, 1, 1, 1), color(1, 1, 1, 1), alive(false) {}
        };
        bool emitting;
        bool one_shot;
        bool use_local_coords;
        bool initialized;
        bool restart_request;
        bool inactive;
        int amount;
        float lifetime;
        float pre_process_time;
        float explosiveness;
        float randomness;
        float speed_scale;
        float frame_remainder;
        float time;
        int fixed_fps;
        bool fractional_delta;
        AABB custom_aabb;
        bool custom_aabb_set;
        RID process_material;
        ParticleTextureCache color_initial_ramp_cache;
        ParticleTextureCache color_ramp_cache;
        ParticleTextureCache scale_curve_cache;
        ParticleTextureCache angle_curve_cache;
        ParticleTextureCache angular_velocity_curve_cache;
        ParticleTextureCache linear_accel_curve_cache;
        ParticleTextureCache radial_accel_curve_cache;
        ParticleTextureCache tangential_accel_curve_cache;
        ParticleTextureCache damping_curve_cache;
        ParticlePointTextureCache emission_points_cache;
        ParticlePointTextureCache emission_normals_cache;
        ParticlePointTextureCache emission_colors_cache;
        bool missing_emission_points_logged;
        bool missing_emission_normals_logged;
        bool unsupported_process_shader_logged;
        bool unsupported_trails_logged;
        VS::ParticlesDrawOrder draw_order;
        Vector<RID> draw_passes;
        Transform emission_transform;
        Vector<Particle> particles;
        uint32_t random_state;
        uint64_t last_update_frame;
        ParticlesData() : emitting(false), one_shot(false), use_local_coords(true),
                initialized(false), restart_request(false), inactive(true), amount(0),
                lifetime(1.0f), pre_process_time(0.0f), explosiveness(0.0f), randomness(0.0f),
                speed_scale(1.0f), frame_remainder(0.0f), time(0.0f), fixed_fps(0),
                fractional_delta(false), custom_aabb_set(false),
                missing_emission_points_logged(false), missing_emission_normals_logged(false),
                unsupported_process_shader_logged(false), unsupported_trails_logged(false),
                draw_order(VS::PARTICLES_DRAW_ORDER_INDEX), random_state(0x1234567u),
                last_update_frame(UINT64_MAX) {}
    };
    struct SkeletonData : public RID_Data {
        bool use_2d;
        Transform2D base_transform_2d;
        Vector<Transform> bones;
        Vector<Transform2D> bones_2d;
        uint32_t revision;
        SkeletonData() : use_2d(false), revision(1) {}
    };
    struct ShaderData : public RID_Data {
        String code;
    };
    struct MaterialParam {
        StringName name;
        Variant value;
    };
    struct MaterialData : public RID_Data {
        RID shader;
        RID next_pass;
        Vector<MaterialParam> params;
        int render_priority;
        float line_width;
        MaterialData() : render_priority(0), line_width(1.0f) {}
    };
    struct SurfaceMaterialLink {
        RID mesh;
        RID material;
        int surface;
    };
    struct MeshCustomAabb {
        RID mesh;
        AABB aabb;
        bool set;
        MeshCustomAabb() : set(false) {}
    };
    struct TextureRevision {
        RID texture;
        RID render_target;
        uint32_t revision;
        TextureRevision() : revision(1) {}
    };
    struct RenderTargetData : public RID_Data {
        RID texture;
        RID depth_texture;
        uint32_t *pixels;
        float *depth;
        /* Optional CPU multisample planes, allocated when the viewport asks
         * for 2x or 4x MSAA and sized width * height * samples. */
        uint32_t *msaa_color;
        float *msaa_depth;
        int msaa_samples;
        int width;
        int height;
        int position_x;
        int position_y;
        uint32_t flags;
        bool used;
        unsigned int external_texture;
        unsigned int external_depth;
        bool use_fxaa;
        RenderTargetData() : pixels(NULL), depth(NULL), msaa_color(NULL),
                msaa_depth(NULL), msaa_samples(1), width(0), height(0),
                position_x(0), position_y(0), flags(0), used(false),
                external_texture(0), external_depth(0), use_fxaa(false) {}
    };
    struct MultiMeshData : public RID_Data {
        RID mesh;
        int instance_count;
        int visible_instances;
        VS::MultimeshTransformFormat transform_format;
        VS::MultimeshColorFormat color_format;
        VS::MultimeshCustomDataFormat custom_data_format;
        int transform_floats;
        int color_floats;
        int custom_floats;
        int stride_floats;
        PoolVector<float> data;
        RasterizerStorage::MMInterpolator interpolator;
        MultiMeshData() : instance_count(0), visible_instances(-1),
                transform_format(VS::MULTIMESH_TRANSFORM_3D),
                color_format(VS::MULTIMESH_COLOR_NONE),
                custom_data_format(VS::MULTIMESH_CUSTOM_DATA_NONE),
                transform_floats(12), color_floats(0), custom_floats(0),
                stride_floats(12) {}
    };

    Vector<TextureRevision> texture_revisions;
    void sync_multimesh_interpolation_data(MultiMeshData *p_multimesh);
    void bump_texture_revision(RID p_texture);
    enum UnsupportedRenderTargetEffect {
        UNSUPPORTED_RT_MSAA = 1u << 0,
        UNSUPPORTED_RT_FXAA = 1u << 1,
        UNSUPPORTED_RT_DEBANDING = 1u << 2,
        UNSUPPORTED_RT_SHARPEN = 1u << 3,
        UNSUPPORTED_RT_DEPTH_TEXTURE = 1u << 4,
        UNSUPPORTED_RT_EXTERNAL_TEXTURE = 1u << 5,
        UNSUPPORTED_RT_DIMENSIONS = 1u << 6,
        UNSUPPORTED_RT_MEMORY_LIMIT = 1u << 7,
        UNSUPPORTED_RT_ALLOCATION = 1u << 8
    };
    mutable uint32_t unsupported_render_target_effects_logged = 0;
    bool unsupported_canvas_light_shadows_logged = false;
    bool unsupported_sky_reflections_logged = false;
    mutable uint32_t unsupported_particle_emission_shapes_logged = 0;
    mutable RID_Owner<LightData> light_owner;
    mutable RID_Owner<SkyData> sky_owner;
    mutable RID_Owner<ImmediateData> immediate_owner;
    mutable RID_Owner<ParticlesData> particles_owner;
    mutable RID_Owner<SkeletonData> skeleton_owner;
    uint64_t particles_frame = 0;
    uint32_t particles_active_count(RID p_particles) const;
    void particles_simulate(ParticlesData *particles, float delta);
    mutable RID_Owner<ShaderData> shader_owner;
    mutable RID_Owner<MaterialData> material_owner;
    mutable RID_Owner<RenderTargetData> render_target_owner;
    mutable RID_Owner<MultiMeshData> multimesh_owner;
    Vector<SurfaceMaterialLink> surface_materials;
    Vector<MeshCustomAabb> custom_aabbs;

public:
    virtual RID canvas_light_shadow_buffer_create(int p_width);
    virtual RID sky_create();
    virtual void sky_set_texture(RID p_sky, RID p_panorama, int p_radiance_size);
    RID sky_get_panorama(RID p_sky) const;
    int sky_get_radiance_size(RID p_sky) const;
    bool owns_sky(RID p_sky) const { return sky_owner.owns(p_sky); }
    virtual RID immediate_create();
    virtual void immediate_begin(RID p_immediate, VS::PrimitiveType p_primitive, RID p_texture = RID());
    virtual void immediate_vertex(RID p_immediate, const Vector3 &p_vertex);
    virtual void immediate_normal(RID p_immediate, const Vector3 &p_normal);
    virtual void immediate_tangent(RID p_immediate, const Plane &p_tangent);
    virtual void immediate_color(RID p_immediate, const Color &p_color);
    virtual void immediate_uv(RID p_immediate, const Vector2 &p_tex_uv);
    virtual void immediate_uv2(RID p_immediate, const Vector2 &p_tex_uv);
    virtual void immediate_end(RID p_immediate);
    virtual void immediate_clear(RID p_immediate);
    virtual void immediate_set_material(RID p_immediate, RID p_material);
    virtual RID immediate_get_material(RID p_immediate) const;
    virtual AABB immediate_get_aabb(RID p_immediate) const;
    bool owns_immediate(RID p_immediate) const { return immediate_owner.owns(p_immediate); }
    RID immediate_get_mesh(RID p_immediate) const;
    virtual RID particles_create();
    virtual void particles_set_emitting(RID p_particles, bool p_emitting);
    virtual void particles_set_amount(RID p_particles, int p_amount);
    virtual void particles_set_lifetime(RID p_particles, float p_lifetime);
    virtual void particles_set_one_shot(RID p_particles, bool p_one_shot);
    virtual void particles_set_pre_process_time(RID p_particles, float p_time);
    virtual void particles_set_explosiveness_ratio(RID p_particles, float p_ratio);
    virtual void particles_set_randomness_ratio(RID p_particles, float p_ratio);
    virtual void particles_set_custom_aabb(RID p_particles, const AABB &p_aabb);
    virtual void particles_set_speed_scale(RID p_particles, float p_scale);
    virtual void particles_set_use_local_coordinates(RID p_particles, bool p_enable);
    virtual void particles_set_process_material(RID p_particles, RID p_material);
    virtual void particles_set_fixed_fps(RID p_particles, int p_fps);
    virtual void particles_set_fractional_delta(RID p_particles, bool p_enable);
    virtual void particles_restart(RID p_particles);
    virtual void particles_set_draw_order(RID p_particles, VS::ParticlesDrawOrder p_order);
    virtual void particles_set_draw_passes(RID p_particles, int p_count);
    virtual void particles_set_draw_pass_mesh(RID p_particles, int p_pass, RID p_mesh);
    virtual void particles_request_process(RID p_particles);
    virtual AABB particles_get_current_aabb(RID p_particles);
    virtual AABB particles_get_aabb(RID p_particles) const;
    virtual void particles_set_emission_transform(RID p_particles, const Transform &p_transform);
    virtual bool particles_get_emitting(RID p_particles);
    virtual int particles_get_draw_passes(RID p_particles) const;
    virtual RID particles_get_draw_pass_mesh(RID p_particles, int p_pass) const;
    virtual bool particles_is_inactive(RID p_particles) const;
    bool owns_particles(RID p_particles) const { return particles_owner.owns(p_particles); }
    void particles_begin_frame() { ++particles_frame; }
    void particles_update(RID p_particles, float delta);
    int particles_get_active_count(RID p_particles) const;
    bool particles_uses_local_coordinates(RID p_particles) const;
    Transform particles_get_emission_transform(RID p_particles) const;
    Transform particles_get_active_transform(RID p_particles, int index) const;
    Color particles_get_active_color(RID p_particles, int index) const;
    VS::ParticlesDrawOrder particles_get_draw_order(RID p_particles) const;
    float particles_get_active_remaining_lifetime(RID p_particles, int index) const;
    virtual RID skeleton_create();
    virtual void skeleton_allocate(RID p_skeleton, int p_bones, bool p_2d_skeleton = false);
    virtual void skeleton_set_base_transform_2d(RID p_skeleton, const Transform2D &p_base_transform);
    virtual void skeleton_set_world_transform(RID p_skeleton, bool p_enable, const Transform &p_world_transform);
    virtual int skeleton_get_bone_count(RID p_skeleton) const;
    virtual void skeleton_bone_set_transform(RID p_skeleton, int p_bone, const Transform &p_transform);
    virtual Transform skeleton_bone_get_transform(RID p_skeleton, int p_bone) const;
    virtual void skeleton_bone_set_transform_2d(RID p_skeleton, int p_bone, const Transform2D &p_transform);
    virtual Transform2D skeleton_bone_get_transform_2d(RID p_skeleton, int p_bone) const;
    virtual uint32_t skeleton_get_revision(RID p_skeleton) const;
    bool skeleton_is_2d(RID p_skeleton) const;
    Transform2D skeleton_get_base_transform_2d(RID p_skeleton) const;
    virtual RID shader_create();
    virtual void shader_set_code(RID p_shader, const String &p_code);
    virtual String shader_get_code(RID p_shader) const;
    void report_unsupported_render_target_effect(uint32_t p_flag, const char *p_name) const;

    virtual void texture_allocate(RID p_texture, int p_width, int p_height, int p_depth_3d,
            Image::Format p_format, VisualServer::TextureType p_type = VS::TEXTURE_TYPE_2D,
            uint32_t p_flags = VS::TEXTURE_FLAGS_DEFAULT);
    virtual void texture_set_data(RID p_texture, const Ref<Image> &p_image, int p_layer = 0);
    virtual void texture_set_data_partial(RID p_texture, const Ref<Image> &p_image,
            int p_src_x, int p_src_y, int p_src_w, int p_src_h,
            int p_dst_x, int p_dst_y, int p_dst_mip, int p_layer = 0);
    virtual void texture_set_flags(RID p_texture, uint32_t p_flags);
    virtual void texture_set_proxy(RID p_proxy, RID p_base);
    uint32_t texture_get_revision(RID p_texture) const;
    RenderTargetData *render_target_get_data(RID p_render_target);
    const RenderTargetData *render_target_get_data(RID p_render_target) const;
    void render_target_update_texture(RID p_render_target);
    void render_target_configure_msaa(RenderTargetData *p_target);
    virtual RID render_target_create();
    virtual void render_target_set_position(RID p_render_target, int p_x, int p_y);
    virtual void render_target_set_size(RID p_render_target, int p_width, int p_height);
    virtual RID render_target_get_texture(RID p_render_target) const;
    virtual uint32_t render_target_get_depth_texture_id(RID p_render_target) const;
    virtual void render_target_set_external_texture(RID p_render_target,
            unsigned int p_texture_id, unsigned int p_depth_id);
    virtual void render_target_set_flag(RID p_render_target, RenderTargetFlags p_flag, bool p_value);
    virtual bool render_target_was_used(RID p_render_target);
    virtual void render_target_clear_used(RID p_render_target);
    virtual void render_target_set_msaa(RID p_render_target, VS::ViewportMSAA p_msaa);
    virtual void render_target_set_use_fxaa(RID p_render_target, bool p_fxaa);
    virtual void render_target_set_use_debanding(RID p_render_target, bool p_debanding);
    virtual void render_target_set_sharpen_intensity(RID p_render_target, float p_intensity);

    virtual uint32_t texture_get_width(RID p_texture) const {
        Ref<Image> image = texture_get_data(p_texture, 0);
        return image.is_null() || image->empty() ? 0 : (uint32_t)image->get_width();
    }
    virtual uint32_t texture_get_height(RID p_texture) const {
        Ref<Image> image = texture_get_data(p_texture, 0);
        return image.is_null() || image->empty() ? 0 : (uint32_t)image->get_height();
    }
    virtual uint32_t texture_get_depth(RID p_texture) const {
        Ref<Image> image = texture_get_data(p_texture, 0);
        return image.is_null() || image->empty() ? 0 : 1;
    }
    virtual Size2 texture_size_with_proxy(RID p_texture) const {
        return Size2(texture_get_width(p_texture), texture_get_height(p_texture));
    }

    virtual RID material_create();
    virtual void material_set_shader(RID p_material, RID p_shader);
    virtual RID material_get_shader(RID p_material) const;
    RID material_get_next_pass(RID p_material) const;
    int material_get_cull_mode(RID p_material) const;
    int material_get_canvas_blend_mode(RID p_material) const;
    int material_get_canvas_light_mode(RID p_material) const;
    virtual void material_set_param(RID p_material, const StringName &p_param, const Variant &p_value);
    virtual Variant material_get_param(RID p_material, const StringName &p_param) const;
    virtual Variant material_get_param_default(RID p_material, const StringName &p_param) const;
    virtual void material_set_render_priority(RID p_material, int p_priority);
    virtual void material_set_line_width(RID p_material, float p_width);
    virtual void material_set_next_pass(RID p_material, RID p_next_pass);
    virtual bool material_is_animated(RID p_material);
    virtual bool material_casts_shadows(RID p_material);
    virtual void mesh_surface_set_material(RID p_mesh, int p_surface, RID p_material);
    virtual RID mesh_surface_get_material(RID p_mesh, int p_surface) const;
    virtual void mesh_remove_surface(RID p_mesh, int p_surface);
    virtual void mesh_clear(RID p_mesh);
    virtual void mesh_set_custom_aabb(RID p_mesh, const AABB &p_aabb);
    virtual AABB mesh_get_custom_aabb(RID p_mesh) const;
    virtual AABB mesh_get_aabb(RID p_mesh, RID p_skeleton) const;
    virtual VS::InstanceType get_base_type(RID p_rid) const;

    /* CPU-backed MultiMesh storage. CanvasItem rendering currently consumes
     * only 2D transforms; 3D transforms remain available to the storage API. */
    virtual RID _multimesh_create();
    virtual void _multimesh_allocate(RID p_multimesh, int p_instances,
            VS::MultimeshTransformFormat p_transform_format,
            VS::MultimeshColorFormat p_color_format,
            VS::MultimeshCustomDataFormat p_data = VS::MULTIMESH_CUSTOM_DATA_NONE);
    virtual int _multimesh_get_instance_count(RID p_multimesh) const;
    virtual void _multimesh_set_mesh(RID p_multimesh, RID p_mesh);
    virtual void _multimesh_instance_set_transform(RID p_multimesh, int p_index, const Transform &p_transform);
    virtual void _multimesh_instance_set_transform_2d(RID p_multimesh, int p_index, const Transform2D &p_transform);
    virtual void _multimesh_instance_set_color(RID p_multimesh, int p_index, const Color &p_color);
    virtual void _multimesh_instance_set_custom_data(RID p_multimesh, int p_index, const Color &p_color);
    virtual RID _multimesh_get_mesh(RID p_multimesh) const;
    virtual Transform _multimesh_instance_get_transform(RID p_multimesh, int p_index) const;
    virtual Transform2D _multimesh_instance_get_transform_2d(RID p_multimesh, int p_index) const;
    virtual Color _multimesh_instance_get_color(RID p_multimesh, int p_index) const;
    virtual Color _multimesh_instance_get_custom_data(RID p_multimesh, int p_index) const;
    virtual void _multimesh_set_as_bulk_array(RID p_multimesh, const PoolVector<float> &p_array);
    virtual void _multimesh_set_visible_instances(RID p_multimesh, int p_visible);
    virtual int _multimesh_get_visible_instances(RID p_multimesh) const;
    virtual AABB _multimesh_get_aabb(RID p_multimesh) const;
    virtual RasterizerStorage::MMInterpolator *_multimesh_get_interpolator(RID p_multimesh) const;
    virtual void multimesh_set_physics_interpolated(RID p_multimesh, bool p_interpolated);
    virtual void multimesh_set_physics_interpolation_quality(RID p_multimesh, int p_quality);
    bool multimesh_uses_2d_transform(RID p_multimesh) const;

    virtual RID light_create(VS::LightType p_type);
    virtual void light_set_color(RID p_light, const Color &p_color);
    virtual void light_set_param(RID p_light, VS::LightParam p_param, float p_value);
    virtual void light_set_shadow(RID p_light, bool p_enabled);
    virtual void light_set_negative(RID p_light, bool p_enable);
    virtual void light_set_cull_mask(RID p_light, uint32_t p_mask);
    virtual void light_set_use_gi(RID p_light, bool p_enable);
    virtual void light_set_bake_mode(RID p_light, VS::LightBakeMode p_bake_mode);
    virtual bool light_has_shadow(RID p_light) const;
    virtual VS::LightType light_get_type(RID p_light) const;
    virtual AABB light_get_aabb(RID p_light) const;
    virtual float light_get_param(RID p_light, VS::LightParam p_param);
    virtual Color light_get_color(RID p_light);
    virtual bool light_get_use_gi(RID p_light);
    virtual VS::LightBakeMode light_get_bake_mode(RID p_light);
    virtual uint64_t light_get_version(RID p_light) const;
    virtual bool free(RID p_rid);

    bool owns_light(RID p_light) const { return light_owner.owns(p_light); }
    uint32_t light_get_cull_mask(RID p_light) const;
    bool light_is_negative(RID p_light) const;
};

class RasterizerSceneXbox360 : public RasterizerSceneDummy {
    struct EnvironmentData : public RID_Data {
        VS::EnvironmentBG background;
        RID sky;
        float sky_custom_fov;
        Basis sky_orientation;
        Color background_color;
        Color ambient_color;
        float background_energy;
        float ambient_energy;
        float ambient_sky_contribution;
        int canvas_max_layer;
        bool fog_enabled;
        bool fog_depth_enabled;
        Color fog_color;
        float fog_depth_begin;
        float fog_depth_end;
        float fog_depth_curve;
        bool fog_transmit_enabled;
        float fog_transmit_curve;
        bool fog_height_enabled;
        float fog_height_min;
        float fog_height_max;
        float fog_height_curve;
        Color fog_sun_color;
        float fog_sun_amount;
        int tonemap_mode;
        float tonemap_exposure;
        float tonemap_white;
        bool tonemap_auto_exposure;
        float tonemap_auto_exposure_min;
        float tonemap_auto_exposure_max;
        float tonemap_auto_exposure_speed;
        float tonemap_auto_exposure_grey;
        float tonemap_auto_exposure_current;
        bool tonemap_auto_exposure_initialized;
        bool adjustment_enabled;
        float adjustment_brightness;
        float adjustment_contrast;
        float adjustment_saturation;
        bool glow_enabled;
        int glow_level_flags;
        float glow_intensity;
        float glow_strength;
        float glow_bloom_threshold;
        int glow_blend_mode;
        float glow_hdr_bleed_threshold;
        float glow_hdr_bleed_scale;
        float glow_hdr_luminance_cap;
        bool glow_bicubic_upscale;
        bool glow_high_quality;
        bool dof_near_enabled;
        float dof_near_distance;
        float dof_near_transition;
        float dof_near_amount;
        int dof_near_quality;
        bool dof_far_enabled;
        float dof_far_distance;
        float dof_far_transition;
        float dof_far_amount;
        int dof_far_quality;
        bool ssr_enabled;
        int ssr_max_steps;
        float ssr_fade_in;
        float ssr_fade_out;
        float ssr_depth_tolerance;
        bool ssr_roughness;
        bool ssao_enabled;
        float ssao_radius;
        float ssao_intensity;
        float ssao_radius2;
        float ssao_intensity2;
        float ssao_bias;
        float ssao_light_affect;
        float ssao_ao_channel_affect;
        Color ssao_color;
        int ssao_quality;
        int ssao_blur;
        float ssao_bilateral_sharpness;
        EnvironmentData() : background(VS::ENV_BG_CLEAR_COLOR),
                sky_custom_fov(0.0f), sky_orientation(),
                background_color(0, 0, 0, 1), ambient_color(0.2f, 0.2f, 0.2f, 1),
                background_energy(1.0f), ambient_energy(1.0f),
                ambient_sky_contribution(0.0f), canvas_max_layer(0),
                fog_enabled(false), fog_depth_enabled(true), fog_color(0.5f, 0.5f, 0.5f, 1.0f),
                fog_depth_begin(10.0f), fog_depth_end(100.0f), fog_depth_curve(0.0f),
                fog_transmit_enabled(false), fog_transmit_curve(1.0f),
                fog_height_enabled(false), fog_height_min(0.0f), fog_height_max(100.0f),
                fog_height_curve(1.0f), fog_sun_color(1.0f, 1.0f, 1.0f, 1.0f),
                fog_sun_amount(0.0f),
                tonemap_mode(0), tonemap_exposure(1.0f), tonemap_white(1.0f),
                tonemap_auto_exposure(false), tonemap_auto_exposure_min(0.05f),
                tonemap_auto_exposure_max(8.0f), tonemap_auto_exposure_speed(0.5f),
                tonemap_auto_exposure_grey(0.4f), tonemap_auto_exposure_current(0.0f),
                tonemap_auto_exposure_initialized(false),
                adjustment_enabled(false), adjustment_brightness(1.0f),
                adjustment_contrast(1.0f), adjustment_saturation(1.0f),
                glow_enabled(false), glow_level_flags(0), glow_intensity(0.8f),
                glow_strength(1.0f), glow_bloom_threshold(1.0f), glow_blend_mode(0),
                glow_hdr_bleed_threshold(1.0f), glow_hdr_bleed_scale(2.0f),
                glow_hdr_luminance_cap(12.0f), glow_bicubic_upscale(false),
                glow_high_quality(false),
                dof_near_enabled(false), dof_near_distance(10.0f), dof_near_transition(5.0f),
                dof_near_amount(0.1f), dof_near_quality(1),
                dof_far_enabled(false), dof_far_distance(100.0f), dof_far_transition(50.0f),
                dof_far_amount(0.1f), dof_far_quality(1),
                ssr_enabled(false), ssr_max_steps(64), ssr_fade_in(0.15f),
                ssr_fade_out(0.15f), ssr_depth_tolerance(0.2f), ssr_roughness(false),
                ssao_enabled(false), ssao_radius(1.0f), ssao_intensity(2.0f),
                ssao_radius2(0.5f), ssao_intensity2(2.0f), ssao_bias(0.01f),
                ssao_light_affect(0.0f), ssao_ao_channel_affect(0.0f),
                ssao_color(0.0f, 0.0f, 0.0f, 1.0f), ssao_quality(1), ssao_blur(1),
                ssao_bilateral_sharpness(0.98f) {}
    };

    struct LightInstanceData : public RID_Data {
        RID light;
        Transform transform;
        bool visible;
        LightInstanceData() : visible(true) {}
    };

    struct TextureCacheEntry {
        RID rid;
        uint32_t revision;
        uint64_t last_used_frame;
        uint64_t byte_size;
        int width;
        int height;
        bool repeat;
        bool mirrored_repeat;
        bool filter;
        bool has_alpha;
        bool mipmaps;
        bool anisotropic;
        bool srgb;
        Vector<int> mip_offsets;
        Vector<int> mip_widths;
        Vector<int> mip_heights;
        PoolVector<uint8_t> rgba;
        TextureCacheEntry() : revision(0), last_used_frame(0), byte_size(0), width(0), height(0),
                repeat(false), mirrored_repeat(false), filter(false), has_alpha(false),
                mipmaps(false), anisotropic(false), srgb(false) {}
    };

    /* CPU work for triangles the Xenos path is expected to present. */
    struct DeferredTriangle {
        Xbox360Software3DVertex vertices[3];
        bool perspective_correct;
    };
    LocalVector<DeferredTriangle> deferred_triangles;
    Xbox360Software3D deferred_renderer;
    /* ENV_BG_COLOR fill, held back with the triangles drawn over it. */
    uint32_t *deferred_background_pixels = 0;
    uint32_t deferred_background_color = 0;

    struct TransparentTriangle {
        Xbox360Software3DVertex vertices[3];
        RID texture;
        float depth;
        bool use_texture;
        bool texture_repeat;
        bool texture_mirrored_repeat;
        bool texture_filter;
        bool perspective_correct;
        float alpha_scissor;
        TransparentTriangle() : depth(0.0f), use_texture(false), texture_repeat(true), texture_mirrored_repeat(false),
                texture_filter(false), perspective_correct(true), alpha_scissor(-1.0f) {}
    };


public:
    struct RenderLight {
        VS::LightType type;
        Color color;
        Vector3 position;
        Vector3 direction;
        float energy;
        float range;
        float attenuation;
        float spot_angle_degrees;
        float spot_attenuation;
        uint32_t cull_mask;
        bool negative;
    };

private:
    RID_Owner<EnvironmentData> environment_owner;
    RID_Owner<LightInstanceData> light_instance_owner;
    Vector<TextureCacheEntry> texture_cache;
    Vector<TransparentTriangle> transparent_triangles;
    RasterizerStorageXbox360 *storage;
    Xbox360XenosGpuBackend *gpu_backend;
    Xbox360Software3D renderer;
    uint32_t *pixels;
    float *depth_buffer;
    int width;
    int height;
    uint64_t cache_frame;
    Vector<uint32_t> postprocess_buffer_a;
    Vector<uint32_t> postprocess_buffer_b;
    /* Two float SSAO channels (radius 1 and 2) plus a blur scratch channel. */
    Vector<float> ssao_buffer;
    bool unsupported_material_shader_logged;
    bool unsupported_material_chain_logged;
    bool unsupported_shadows_logged;
    bool unsupported_reflections_logged;
    bool unsupported_sky_logged;
    uint32_t unsupported_environment_effects_logged;
    bool unsupported_mesh_topology_logged;
    bool unsupported_tangent_logged;
    bool unsupported_skinning_logged;
    uint32_t unsupported_scene_instances_logged;
    bool transparent_order_conflict_logged;
    bool transparent_target;
    bool depth_clear_provided;
    bool sky_ambient_cache_valid;
    RID sky_ambient_cache_panorama;
    uint32_t sky_ambient_cache_revision;
    float sky_ambient_cache_linear[3];
    bool unsupported_sky_ambient_logged;
    float frame_delta;

    enum UnsupportedEnvironmentEffect {
        UNSUPPORTED_ENV_FOG = 1u << 0,
        UNSUPPORTED_ENV_GLOW = 1u << 1,
        UNSUPPORTED_ENV_SSR = 1u << 2,
        UNSUPPORTED_ENV_SSAO = 1u << 3,
        UNSUPPORTED_ENV_DOF = 1u << 4,
        UNSUPPORTED_ENV_TONEMAP = 1u << 5,
        UNSUPPORTED_ENV_ADJUSTMENT = 1u << 6,
        UNSUPPORTED_ENV_SKY_FOV = 1u << 7,
        UNSUPPORTED_ENV_SKY_ORIENTATION = 1u << 8,
        UNSUPPORTED_ENV_CAMERA_FEED = 1u << 9,
        UNSUPPORTED_ENV_KEEP_BACKGROUND = 1u << 10,
        UNSUPPORTED_ENV_DEBUG_DRAW = 1u << 11
    };
    enum UnsupportedSceneInstance {
        UNSUPPORTED_INSTANCE_IMMEDIATE = 1u << 0,
        UNSUPPORTED_INSTANCE_PARTICLES = 1u << 1,
        UNSUPPORTED_INSTANCE_GI_PROBE = 1u << 2,
        UNSUPPORTED_INSTANCE_LIGHTMAP_CAPTURE = 1u << 3
    };
    void report_unsupported_environment_effect(uint32_t p_flag, const char *p_name);
    void report_unsupported_scene_instance(uint32_t p_flag, const char *p_name);
    void prune_texture_cache();
    static uint32_t pack_color(const Color &color);
    TextureCacheEntry *get_texture_cache(RID p_texture);
    bool render_sky_background(const EnvironmentData *environment, RID p_sky,
            const Transform &p_cam_transform, const CameraMatrix &p_cam_projection);
    bool get_sky_ambient_linear(RID p_sky, float out_linear[3]);
    void render_mesh_instance(InstanceBase *instance, RID mesh,
            const Transform &object_transform, const Color &instance_color,
            const Transform &view_transform, const CameraMatrix &projection,
            bool perspective_correct, const Color &ambient,
            const Vector<RenderLight> &lights, RID forced_material = RID(),
            int forced_surface = -1, int material_pass = 0,
            bool material_overlay_pass = false, const RID *material_history = NULL);

public:
    void configure(uint32_t *p_pixels, float *p_depth, int p_width, int p_height);
    /* Attach the active render target's sample planes, or clear them with
     * NULL planes when the target is single-sampled. */
    void set_sample_surfaces(uint32_t *p_color, float *p_depth, int p_samples) {
        renderer.set_sample_buffers(p_color, p_depth, p_samples);
    }
    void clear_depth();
    void set_gpu_backend(Xbox360XenosGpuBackend *p_backend) { gpu_backend = p_backend; }
    void discard_deferred() {
        deferred_triangles.clear();
        deferred_background_pixels = 0;
    }
    bool flush_deferred();
    void set_transparent_target(bool p_transparent) {
        transparent_target = p_transparent;
        if (p_transparent && gpu_backend) gpu_backend->mark_unsupported();
    }
    void set_frame_delta(float p_delta) { frame_delta = p_delta; }
    void mark_depth_clear_provided() { depth_clear_provided = true; }
    void reset_depth_clear_provided() { depth_clear_provided = false; }

    virtual RID environment_create();
    virtual RID light_instance_create(RID p_light);
    virtual void light_instance_set_transform(RID p_light_instance, const Transform &p_transform);
    virtual void light_instance_set_shadow_transform(RID p_light_instance, const CameraMatrix &p_projection,
            const Transform &p_transform, float p_far, float p_split, int p_pass, float p_bias_scale = 1.0f);
    virtual void light_instance_mark_visible(RID p_light_instance);
    virtual void environment_set_background(RID p_env, VS::EnvironmentBG p_bg);
    virtual void environment_set_bg_color(RID p_env, const Color &p_color);
    virtual void environment_set_bg_energy(RID p_env, float p_energy);
    virtual void environment_set_ambient_light(RID p_env, const Color &p_color,
            float p_energy = 1.0f, float p_sky_contribution = 0.0f);
    virtual void environment_set_sky(RID p_env, RID p_sky);
    virtual void environment_set_sky_custom_fov(RID p_env, float p_scale);
    virtual void environment_set_sky_orientation(RID p_env, const Basis &p_orientation);
    virtual void environment_set_canvas_max_layer(RID p_env, int p_max_layer);
    virtual int environment_get_canvas_max_layer(RID p_env);
    virtual void environment_set_dof_blur_near(RID p_env, bool p_enable, float p_distance, float p_transition, float p_far_amount, VS::EnvironmentDOFBlurQuality p_quality);
    virtual void environment_set_dof_blur_far(RID p_env, bool p_enable, float p_distance, float p_transition, float p_far_amount, VS::EnvironmentDOFBlurQuality p_quality);
    virtual void environment_set_glow(RID p_env, bool p_enable, int p_level_flags, float p_intensity, float p_strength, float p_bloom_threshold, VS::EnvironmentGlowBlendMode p_blend_mode, float p_hdr_bleed_threshold, float p_hdr_bleed_scale, float p_hdr_luminance_cap, bool p_bicubic_upscale, bool p_high_quality);
    virtual void environment_set_fog(RID p_env, bool p_enable, float p_begin, float p_end, RID p_gradient_texture);
    virtual void environment_set_ssr(RID p_env, bool p_enable, int p_max_steps, float p_fade_int, float p_fade_out, float p_depth_tolerance, bool p_roughness);
    virtual void environment_set_ssao(RID p_env, bool p_enable, float p_radius, float p_intensity, float p_radius2, float p_intensity2, float p_bias, float p_light_affect, float p_ao_channel_affect, const Color &p_color, VS::EnvironmentSSAOQuality p_quality, VS::EnvironmentSSAOBlur p_blur, float p_bilateral_sharpness);
    virtual void environment_set_tonemap(RID p_env, VS::EnvironmentToneMapper p_tone_mapper, float p_exposure, float p_white, bool p_auto_exposure, float p_min_luminance, float p_max_luminance, float p_auto_exp_speed, float p_auto_exp_scale);
    virtual void environment_set_adjustment(RID p_env, bool p_enable, float p_brightness, float p_contrast, float p_saturation, RID p_ramp);
    virtual void environment_set_fog(RID p_env, bool p_enable, const Color &p_color, const Color &p_sun_color, float p_sun_amount);
    virtual void environment_set_fog_depth(RID p_env, bool p_enable, float p_depth_begin, float p_depth_end, float p_depth_curve, bool p_transmit, float p_transmit_curve);
    virtual void environment_set_fog_height(RID p_env, bool p_enable, float p_min_height, float p_max_height, float p_height_curve);
    virtual bool is_environment(RID p_env);
    virtual void set_debug_draw_mode(VS::ViewportDebugDraw p_debug_draw);
    virtual VS::EnvironmentBG environment_get_background(RID p_env);
    virtual void render_scene(const Transform &p_cam_transform, const CameraMatrix &p_cam_projection,
            const int p_eye, bool p_cam_ortogonal, InstanceBase **p_cull_result, int p_cull_count,
            RID *p_light_cull_result, int p_light_cull_count, RID *p_reflection_probe_cull_result,
            int p_reflection_probe_cull_count, RID p_environment, RID p_shadow_atlas,
            RID p_reflection_atlas, RID p_reflection_probe, int p_reflection_probe_pass);
    virtual bool free(RID p_rid);

    explicit RasterizerSceneXbox360(RasterizerStorageXbox360 *p_storage = NULL);
};

class RasterizerCanvasXbox360 : public RasterizerCanvasDummy {
    struct TextureCacheEntry {
        RID rid;
        uint32_t revision;
        uint64_t last_used_frame;
        uint64_t byte_size;
        int width;
        int height;
        bool repeat;
        bool mirrored_repeat;
        bool filter;
        bool mipmaps;
        bool anisotropic;
        bool srgb;
        Vector<int> mip_offsets;
        Vector<int> mip_widths;
        Vector<int> mip_heights;
        PoolVector<uint8_t> rgba;
        TextureCacheEntry() : revision(0), last_used_frame(0), byte_size(0),
                width(0), height(0), repeat(false), mirrored_repeat(false), filter(false),
                mipmaps(false), anisotropic(false), srgb(false) {}
    };

    RasterizerStorageXbox360 *storage;
    Xbox360XenosGpuBackend *gpu_backend;
    Xbox360SoftwareCanvas canvas;
    Vector<TextureCacheEntry> texture_cache;
    uint64_t cache_frame;
    float frame_delta;
    uint32_t unsupported_command_mask;
    bool unsupported_unknown_logged;
    bool unsupported_canvas_material_logged;
    bool unsupported_canvas_normal_map_logged;
    bool unsupported_canvas_antialias_logged;
    bool unsupported_canvas_skinning_logged;
    bool unsupported_canvas_particle_draw_order_logged;
    void prune_texture_cache();
    TextureCacheEntry *get_texture_cache(RID texture);
    void draw_mesh(RID mesh, const Transform2D &transform, const Color &modulate, RID texture);
    void draw_multimesh(RID multimesh, const Transform2D &transform, const Color &modulate, RID texture);

public:
    void configure(uint32_t *pixels, int width, int height);
    void set_gpu_backend(Xbox360XenosGpuBackend *p_backend) { gpu_backend = p_backend; }
    void set_transparent_target(bool p_transparent) {
        canvas.set_transparent_target(p_transparent);
        if (p_transparent && gpu_backend) gpu_backend->mark_unsupported();
    }
    void set_frame_delta(float p_delta) { frame_delta = p_delta; }
    void begin_frame();
    explicit RasterizerCanvasXbox360(RasterizerStorageXbox360 *p_storage = NULL) :
            storage(p_storage), gpu_backend(NULL), cache_frame(0), frame_delta(0.0f), unsupported_command_mask(0),
            unsupported_unknown_logged(false),
            unsupported_canvas_material_logged(false), unsupported_canvas_normal_map_logged(false),
            unsupported_canvas_antialias_logged(false),
            unsupported_canvas_skinning_logged(false),
            unsupported_canvas_particle_draw_order_logged(false) {}
    virtual void canvas_render_items(Item *p_item_list, int p_z, const Color &p_modulate, Light *p_light,
            const Transform2D &p_transform);
};

class RasterizerXbox360 : public RasterizerDummy {
    RasterizerStorageXbox360 storage_xbox360;
    RasterizerCanvasXbox360 canvas_xbox360;
    RasterizerSceneXbox360 scene_xbox360;
    Xbox360XenosGpuBackend gpu_backend;
    bool gpu_opt_in = false;
    RID gpu_screen_target;
    bool deferred_cpu_clear_pending = false;
    uint32_t deferred_cpu_clear_color = 0xFF000000u;
    uint32_t *deferred_cpu_clear_pixels = 0;
    float *deferred_cpu_clear_depth = 0;
    uint32_t deferred_cpu_clear_pixel_count = 0;
    bool gpu_screen_blit_deferred = false;
    uint32_t *framebuffer;
    uint32_t *upload_buffer;
    float *depthbuffer;
    XsdkTexture display_texture;
    uint32_t width;
    uint32_t height;
    bool gpu_open;
    bool display_open;
    bool texture_ready;
    RID current_render_target;
    uint32_t *current_framebuffer;
    float *current_depthbuffer;
    uint32_t current_width;
    uint32_t current_height;

    static Rasterizer *_create_current();
    void present_frame();
    void apply_deferred_cpu_clear();
    void flush_current_render_target();
    void configure_current_render_target();
    static void on_gpu_frame_rejected(void *p_self);
    bool claim_gpu_screen_target(RID p_render_target);

public:
    static void make_current();
    static bool is_gpu_ready();
    static bool get_gpu_clock(uint64_t &r_ticks);

    virtual RasterizerCanvas *get_canvas();
    virtual RasterizerStorage *get_storage();
    virtual RasterizerScene *get_scene();
    virtual void initialize();
    virtual void set_boot_image(const Ref<Image> &p_image, const Color &p_color, bool p_scale, bool p_use_filter = true);
    virtual void begin_frame(double frame_step);
    virtual void set_current_render_target(RID p_render_target);
    virtual void restore_render_target(bool p_3d_was_drawn);
    virtual void clear_render_target(const Color &p_color);
    virtual void blit_render_target_to_screen(RID p_render_target, const Rect2 &p_screen_rect, int p_screen = 0);
    virtual void output_lens_distorted_to_screen(RID p_render_target, const Rect2 &p_screen_rect,
            float p_k1, float p_k2, const Vector2 &p_eye_center, float p_oversample);
    virtual void end_frame(bool p_swap_buffers);
    virtual void finalize();
    virtual bool is_low_end() const { return false; }

    RasterizerXbox360();
    virtual ~RasterizerXbox360();
};

#endif
