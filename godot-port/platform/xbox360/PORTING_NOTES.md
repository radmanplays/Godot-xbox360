# Xbox 360 platform port — implementation boundary

This folder adds an experimental Godot 3.5.3 platform target for xsdk. It includes a restricted **CPU-based 2D software canvas renderer** and a first **CPU-based 3D mesh scene renderer**. It is not a finished production renderer. A fresh pinned PowerPC cross-build and XEX packaging run is required for the current branch; runtime behavior on emulator/console remains unverified.

## Implemented in source

- Godot `main()` entry point and `Main::setup / start / iteration / cleanup` loop.
- `OS_Xbox360` OS singleton and Unix-style resource file/directory access registration.
- Xbox controller polling with reconnect handling and conversion to Godot joypad events.
- Correct signed trigger-axis range: -1 released and +1 fully pressed.
- xsdk 48 kHz audio output driver with stereo/surround selection, planar float conversion and guarded teardown.
- SCons compiler configuration for `powerpc-xsdk-elf`, static linking against `libxsdk.a`, and XEX packaging through xsdk's `elf2xex.py`. `SCsub` resolves `title_metadata.py` with SCons `env.Dir`/`env.File` nodes (no Python script-file global); the current PowerPC build itself still needs verification.
- Bounded sidecar PCK path derivation from XAM's loaded XEX image name; the `.xex` suffix is replaced by `.pck`, matching Godot's standard PC exporter output basename.
- Native Godot 3.5.3 `EditorExportPlatformPC`-based Xbox 360 preset, auto-discovered by SCons; it fixes the architecture to 32-bit PowerPC, disables desktop block-compression options, exports an XEX template plus sidecar PCK, and patches per-preset title ID/name/version into the copied XEX via `xex_metadata_patch.h`.
- `RasterizerXbox360`, a restricted `RasterizerDummy`-derived platform rasterizer that initializes xsdk GPU/display ownership, renders into a 1280×720 CPU framebuffer and presents via `xsdk_texture_upload_rows` / `xsdk_present_*`.
- RasterizerCanvasXbox360 handles rectangles, lines, circles, Godot-triangulated polygons, indexed/sequential triangle arrays, triangle-strip polylines, textured rectangles, nine-patches, 2D mesh/MultiMesh commands, UV clipping, repeat/mirrored repeat, nearest/bilinear/trilinear mip sampling, anisotropic LOD approximation and sRGB-aware texture filtering. CanvasModulate multiplies the base item pass. 2D Light2D Add/Subtract/Mix lights run as GLES3-style per-item passes using light texture, colour, energy, transform/scale/offset UVs, z range, item mask, dynamic allocation for every eligible light (no fixed per-item light cap) and `unshaded`/`light_only` metadata; the base pass keeps CanvasModulate and light passes exclude it, matching GLES3.
- `RasterizerSceneXbox360`, wired through `Rasterizer::get_scene()`, which handles mesh instances with triangle, triangle-strip and triangle-fan surfaces; vertex positions, normals, colours and UV0; indexed and unindexed arrays; camera/model transforms; near/far clipping; perspective-correct interpolation; z-buffering; solid-colour world backgrounds; and CPU equirectangular `ENV_BG_SKY` backgrounds from panorama or Godot-generated ProceduralSky textures (custom sky FOV/orientation, linear-light energy, linear RGBE9995 encoded to sRGB for the cache, values above 1 clamped, transparent-target sky skip).
- A restricted material/light path: instance-wide material overrides and per-instance surface materials, then mesh-surface fallback; `SpatialMaterial` albedo colour and albedo texture; mipmapped/anisotropic/sRGB-aware CPU sampling cached for one scene render; directional/omni/spot diffuse light with colour, energy, range, attenuation, spot cone and cull masks; alpha-scissor cutouts with opaque colour and depth writes; emission add/multiply; approximate Blinn-Phong specular/roughness; environment ambient colour/energy, depth fog, exact Godot 3.5.3 GLES3 linear/Reinhard/filmic/ACES/ACES-fitted tone mapping and colour adjustment.
- `software_3d.h`, a testable CPU triangle rasterizer with top-left edge coverage, depth testing, perspective-correct attribute interpolation, source-over blending, shared RGBA8 mip/anisotropic-LOD/sRGB sampler support, repeat/clamp/mirrored-repeat and alpha-scissor depth-write support.
- A bridged monotonic tick source: system-time ticks before GPU startup, then the xsdk GPU clock rebased to the same elapsed-time epoch.
- Host-unit-tested software primitives for clipping, straight-alpha blending, gradient lines, interpolated triangles, circles and textured sampling.

## Renderer limitations

The renderer is deliberately a small compatibility slice, not a port of GLES2/GLES3 or a Xenos shader compiler. The basic 3D code is implemented in source but has not been target-built or hardware-validated. It currently does not implement:

- Xenos GPU-accelerated drawing, GLES, shader translation or custom spatial/canvas shaders.
- Full PBR/material response, UV2/lightmaps, detail/triplanar textures, unrestricted material pass graphs and full texture-flag coverage remain unsupported. Mip/anisotropic-LOD/sRGB-aware sampling, alpha scissor, emission, approximate specular/roughness, approximate metallic shading (scalar specular applied once), `flags_unshaded`, material next passes (four total passes per chain including the base, cycle detection), `material_overlay` (separate chain), CPU blend shapes (UV2 and blend-shape skin weights not blended), depth/height fog, transparent depth-fog transmission, auto exposure, tonemap and color adjustment are wired into the CPU scene path. Normal maps are supported only as a vertex-lit tangent-space approximation (not per-fragment); target rendering remains unverified.
- Shadow maps, shadow receiving, reflection probes, GI probes, sky radiance/irradiance/reflection maps, SSR, fog ramps/sky sun scattering and full PBR remain unsupported. Unsupported scene requests are still diagnosed. Auto exposure is a 60 Hz-assumed temporal RGB8 approximation; height fog reconstructs world height from depth/projection and fog transmission acts in display colour space. Sky RID storage, equirectangular sky backgrounds and constant-average ambient sky contribution are implemented in source for panorama and Godot-generated ProceduralSky textures; missing panoramas log once and fall back to black or ambient colour. The ambient sky blend uses display colour space and is not a directional irradiance map. SSAO, near/far depth-of-field blur and glow use documented CPU screen-space approximations with reusable scratch buffers (not GLES3 multi-pass kernels).
- Particles, immediate geometry, LOD and shadow geometry passes remain unsupported. Basic CPU skeletal deformation (four weighted bone influences), CPU blend shapes, Godot's shared MultiMesh physics interpolation for 2D/3D transforms/colors/custom data, material next passes and overlays are wired into the CPU path; target compilation and visual validation remain pending.
- Exact 3D transparency sorting for intersecting/cyclic geometry. Average-depth ordering now uses the stable tie-order helper; alpha-zero fragments do not write depth, partial alpha blends without depth writes, and alpha-scissor cutouts write opaque depth.
- Advanced render-target behavior such as external XR surfaces, depth texture export, MSAA/FXAA and every update/flag combination remains unsupported. Independent software Viewport color/depth buffers and ViewportTexture publication are implemented.
- CanvasItem shader pixel execution, custom material parameters, particles, screen-copy effects, light shadows/occluders and normal maps remain unsupported; distinct Light2D MASK behavior remains approximate. Antialiased lines and connected/closed polylines use distance-based coverage; polyline joins assign each pixel to the nearest segment to avoid double-blending translucent vertices. Antialiased polygons (including textured and skinned vertices) fill and then draw a vertex-colour coverage-based outline in point order or `antialiasing_use_indices`; closed outlines include the seam edge; the outline does not sample the polygon texture. Triangle-strip polyline fills submit their strip geometry like pinned non-overlay GLES3. CPU skeleton storage and 2D polygon skinning use the pinned `S * sum(weight * bone) * S^-1` formula. Light2D Add/Subtract/Mix considers all eligible lights using dynamically sized per-item contexts; dense-light performance remains unmeasured. Nine-patches, 2D meshes/MultiMeshes, BitmapFont/DynamicFont glyph atlas rectangles, CanvasItemMaterial blend modes, basic Light2D Add/Subtract/Mix passes, CanvasModulate, line/polyline antialiasing and the shared texture sampler are implemented. Text rendering uses the texture-region path; full Control/theme parity is not claimed.
- Polygon triangulation is supplied by Godot's `Geometry::triangulate_polygon`; the renderer consumes that index list. Triangle-array commands without an index vector are interpreted as sequential groups of three vertices.
- CanvasItemMaterial mix/add/sub/mul/premultiplied-alpha/disabled blend-mode dispatch is implemented and host-fixtured; line/polyline/polygon antialiasing, textured/skinned polygon outlines and CPU 2D skinning are implemented, while GPU-side texture management remains unsupported.

Textured rectangles are sampled from Godot image data using CPU nearest or bilinear filtering according to the texture filter flag. The path is not yet optimized and must be profiled on actual hardware.

## Platform services still needing validation

- Rebuild the current commit using the pinned PowerPC toolchain, then execute the generated XEX on Xbox 360 hardware or a compatible emulator and inspect startup/SDK logs.
- Verify memory usage and allocation failures, frame pacing, image formats, texture uploads and display orientation on hardware.
- Verify `game:` path semantics and loaded-image-derived sidecar PCK resource discovery on console.
- Validate the bridged timer on hardware. The platform uses `KeQuerySystemTime` before renderer startup and the documented xsdk GPU clock afterwards, preserving the elapsed-time epoch; the XSDK clock's rate and monotonic behaviour still need target verification.
- Validate the per-title XAM save mount, `user://` persistence reporting and save read-back on console.
- Validate channel layout, audio underruns, audio teardown and controller reconnect/vibration.
- Build a host Godot editor with the new exporter and validate preset creation, template selection, resource export and XEX/PCK output end to end; package and install official debug/release XEX templates.

## Build and test

Install this folder as `GODOT_SOURCE/platform/xbox360`, then run `scripts/build_godot_port.sh` from the kit. XBOX360_TITLE_ID must contain eight hexadecimal digits, XBOX360_TITLE_NAME must be non-empty and printable, and XBOX360_TITLE_VERSION must use major.minor.build.fix with 4/4/16/8-bit components. Build-time metadata and per-preset editor metadata (`xbox360/title_id`, `xbox360/title_name`, `xbox360/title_version`) are both validated; the editor exporter patches the copied XEX template. The desktop demo project starts with `scenes/Basic3D.tscn`, a rotating cube/sphere scene that exercises basic mesh geometry, albedo materials, a directional light, ambient light and a solid world background. It provides a desktop reference, not proof of Xbox hardware support. Shell URL opening, cwd changes and native video return `ERR_UNAVAILABLE`; clipboard storage is process-local; screen queries report logical 1280x720/96 DPI/60 Hz and power state reports mains/no-battery with unknown seconds/percent. `is_userfs_persistent()` reports the actual XAM mount state. Mouse/window/IME/icon/attention/model/ID/keep-screen-on/vibration/orientation methods are explicit console overrides or safe no-ops.

Host tests and CI checks can be run with:

```bash
bash scripts/run_host_tests.sh
bash scripts/ci_checks.sh
```

Clean-checkout setup is `bash scripts/setup.sh --check` followed by `bash scripts/setup.sh --build` (or `--source-dir` for an existing Godot checkout).

The host tests do not compile the Godot platform overlay, verify SDK ABI compatibility, create an XEX, or test a console. A host helper test run does not compile the whole Godot overlay against the PowerPC toolchain, produce a target-verified XEX, execute the project on a console, or validate XAM/XAudio/Xenos runtime behavior. A fresh target build and hardware run remain separate validation gates. Do not treat a successful helper test as complete port validation.


## XEX artifact manifest

The repository build script creates an atomic `<XEX filename>.manifest.json` beside the copied template. It contains the actual Git revisions of the Godot source and xsdk checkout, explicit booleans for whether each equals the pinned revision, the debug/release target, PowerPC architecture, validated XEX title fields, file size and SHA-256. The script refuses to create a manifest for a missing or empty XEX. The manifest can be checked with standard JSON and SHA-256 tools. It is per-template metadata, not a combined editor/template distribution bundle.
