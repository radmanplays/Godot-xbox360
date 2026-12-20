# Changelog

## 0.7.0-experimental — 20 December 2026
- Extended CPU particles with linear, radial and tangential acceleration (each with per-particle random variation), initial angle and angular velocity, plus rotated 2D particle quads. The new forces are integrated consistently during normal updates and pre-process; source-wiring regression tests cover the added material parameters and paths. Particle curves/ramps, turbulence, attractors, collisions, trails, sub-emitters and shader process materials are still unsupported; target runtime remains unverified.
- ImmediateGeometry now preserves and packs per-vertex tangent vectors (including handedness) and UV2 values into the generated mesh surface instead of discarding them. Tangents can drive the existing vertex-lit normal-map approximation; UV2 is retained but not yet consumed by the CPU material pipeline. Added source-wiring regression coverage; target build/rendering remains unverified.
- Added CPU immediate geometry and basic CPU 2D/3D particles. `ImmediateGeometry` stores begin/vertex/normal/tangent/colour/UV/UV2/end chunks, material and AABB, packs a synthetic mesh and renders through the scene mesh path; tangent/UV2 data do not enable per-fragment normal mapping. Shared particle storage simulates deterministic CPU particles with point/sphere/box emission, gravity, direction/spread, initial velocity/randomness, damping, scale/lifetime randomness, colour, explosiveness, fixed FPS, pre-process, one-shot, speed scale and LocalCoords, then renders 3D draw-pass meshes and CanvasItem textured quads. Curves/ramps, turbulence, attractors, collisions, trails, sub-emitters and shader process materials remain open. Host helper/source tests pass; target rendering remains unverified.
- Added render-target FXAA, fog sun scattering and CPU screen-space reflections. FXAA applies a compact luma-edge blur when publishing RGBA8 render-target textures (not full NVIDIA FXAA). Fog sun scattering uses the first non-negative directional light and GLES3's `pow(max(dot(view, -light), 0), 8)` weight before fog transmission; the legacy depth-fog gradient overload remains a GLES3 no-op. SSR reconstructs view-space position and depth-gradient normals, marches reflected rays through the projection and blends depth-buffer hits with fade/fresnel/roughness weighting; it cannot reflect off-screen geometry. Host helper/source tests pass; target rendering remains unverified.
- Recorded research-discovered gaps outside the original roadmap: 2D draw batching/ordering, compressed texture format decode coverage (S3TC/ETC/BPTC/platform), Xenos render-pass/eDRAM and tiling semantics, linear-light 3D shading/gamma-correct output, MSAA/depth-target passes, and fuller particle features. The roadmap, checklist, feature matrix, status docs and research notes now list these gaps with honest status.
- Added CPU skeleton storage for 2D and 3D bones, 2D CanvasItem polygon skinning using the pinned `S * sum(weight * bone) * S^-1` formula, vertex-colour coverage outlines for textured and skinned polygons, and triangle-strip polyline fills without the old unsupported diagnostic. Host skinning helper/source tests pass; target rendering remains unverified and the polygon outline does not sample the polygon texture.
- Added approximate CPU auto exposure and height fog with transparent depth-fog transmission. Auto exposure averages max linear RGB, adapts temporally at an assumed 60 Hz step and clamps to min/max luminance on RGBA8-clamped pixels; height fog reconstructs world height from depth and camera projection, and transmission runs in display colour space. Host helper/source tests pass; target rendering remains unverified.
- Added approximate sky ambient contribution: `ambient_sky_contribution` mixes ambient colour with a cached solid-angle linear average of the sky panorama (scaled by background energy) and applies ambient energy. The average is recomputed when the panorama revision changes; missing sky falls back to ambient colour with one diagnostic. This is a constant panorama average, not a directional irradiance map, and the blend uses display colour space; host helper/source tests pass and target rendering remains unverified.
- Fixed `ProceduralSky` colour handling: RGBE9995 linear HDR pixels are decoded and encoded to sRGB for the RGBA8 texture cache instead of written as raw linear bytes, and sky background energy is applied in linear light before sRGB encoding. Host tests cover RGBE conversion, over-one clamping and linear-light energy; target rendering remains unverified.
- Added CPU antialiased CanvasItem line and polyline drawing through distance-based coverage and coverage-aware compositing (including multiply blending). Connected polylines use nearest-segment ownership so joins draw one union coverage value without double-blending translucent vertices; line scanning follows the major axis. Host pixel tests cover partial coverage, multiply blending and translucent straight/sharp-corner joins. Antialiased triangle-strip polylines and polygons remain unsupported.
- Added CPU 3D blend shapes using Godot blend-shape arrays and instance weights, with normalized/relative base weights and blending of positions, normals, tangents, colours and UVs before skinning and lighting. UV2 and blend-shape skin-weight arrays are not blended.
- Added approximate metallic shading (`metallic` diffuse attenuation and specular tint), material next-pass chains and `MeshInstance.material_overlay` extra passes. Each chain allows four total passes including its base pass; overlays start a separate chain and repeated material references stop cycles. Fixed specular scaling so the scalar specular parameter is applied once.
- Added optional `SpatialMaterial.flags_unshaded` output (albedo plus emission without lighting).
- Added CPU screen-space post-process approximations: two-ring SSAO, near/far depth-of-field box blur and thresholded box-blur glow with additive/screen/softlight/replace modes. Scratch buffers are reused across frames and glow blurs in place. Host helper and source-wiring tests pass; target compilation and visual output remain unverified.
- Fixed CI source-cache restoration: workflows cached only `.git`, so `checkout --detach` left missing worktrees. Restore now uses `reset --hard`, verifies required xsdk/Godot source files, and discards bad caches before retrying.
- Added antialiased untextured CanvasItem polygons: the filled polygon is followed by a coverage-based outline using the polygon's vertex order or antialiasing indices, matching Godot's desktop line-smooth composition. Closed outlines treat the first and last segment as neighbours so the seam does not blend twice. Textured antialiased polygons and triangle-strip polyline antialiasing remain unsupported and diagnosed. Host pixel/source tests pass; target rendering remains unverified.
- Added sky storage (`sky_create`/`sky_set_texture`) and CPU `ENV_BG_SKY` background rendering for panorama and Godot-generated `ProceduralSky` textures. The background unprojects camera pixels, applies sky orientation, samples the equirectangular panorama with repeated linear LOD-0 filtering, and applies background energy; custom sky FOV, sky orientation and transparent-target sky skip follow pinned GLES3 behavior. Textures pass through the RGBA8 cache, so HDR/RGBE values above 1 are clamped and no radiance/irradiance maps, cubemaps, sky ambient contribution, reflections or sky sun scattering are generated. Host math/source tests pass; target rendering remains unverified.
- Added basic CPU 3D skeletal mesh skinning for four bone indices/weights per vertex. The renderer reads the attached Godot skeleton's bone transforms, blends the four affine transforms, skins positions, applies inverse-transpose normal handling, and transforms tangents while preserving handedness under mirrored skin transforms. Missing/incomplete mesh arrays or skeletons are diagnosed. Host source-wiring tests added; current PowerPC build and target visual correctness remain unverified.
- Removed the fixed 16-light-per-CanvasItem limit from CPU 2D lighting. The renderer now counts eligible lights by enabled state, item mask, z range and transformed rect, then dynamically sizes light-context and pinned texture-view arrays before rendering all matching passes. Host source tests assert dynamic allocation and absence of the old truncation branch; target performance with dense light scenes remains unmeasured.
- Added a restricted CPU vertex-lit 3D normal-map path: reads `SpatialMaterial.texture_normal`/`normal_scale`, consumes four-float `ARRAY_TANGENT` frames including handedness, samples normal data through the shared texture cache without sRGB conversion, and applies Godot 3.5.3 GLES3's tangent-space XY remap/Z reconstruction before existing vertex lighting. Host math/source tests cover neutral, tangent, bitangent, handedness, strength and invalid tangent frames. It is not per-fragment normal mapping; Xbox rendering remains unverified.
- Wired the pinned Godot 3.5.3 shared MultiMesh physics interpolator into Xbox 360 storage for 2D/3D transforms, instance colors and custom data; seeded snapshots on enable, committed the latest physics state on disable, routed all 2D/3D transform and per-instance color/custom-data setters through the shared interpolated bulk path, clamped the 2D quality mode to safe linear interpolation, and cleaned up interpolation RID lists on free. Host source-wiring coverage added; target visual validation pending.

- Fixed the SCons overlay build failure (`NameError: name '__file__' is not defined`): `platform/xbox360/SCsub` now resolves the validator directory and dependency with SCons `env.Dir`/`env.File` nodes. A host fixture executes the SConscript without a script-file global; the actual PowerPC build still needs CI/toolchain verification.
- Made XEX title-version parsing overflow-safe in C++ and both Python validators: components accumulate with 4/4/16/8-bit bounds and are rejected as soon as they reach the limit, with ASCII-only digits. Host tests compare C++ and Python accept/reject decisions and parsed values for boundaries, empty/missing/extra components, huge 4096-digit inputs and each component overflow.
- Synchronized `VERSION` to `0.7.0-experimental`, matching the latest CHANGELOG release. Added a CI/host check that `VERSION` matches the newest release heading and that workflows/packages continue to read the shared file.
- Replaced the shared ACES/ACES-fitted approximation with distinct Godot 3.5.3 GLES3 tonemapping helpers: exact linear, Reinhard, filmic, ACES and matrix-based ACES-fitted curves with upstream exposure biases, white scaling and clamping. Host tests now distinguish ACES from ACES-fitted and cover white/exposure/exact values.
- Added CPU 2D lighting: Light2D Add/Subtract/Mix passes now redraw influenced CanvasItems with the GLES3 light-pass blend equations, light texture/colour/energy/alpha, transform/scale/offset UVs, z range and item mask, 16-light-per-item limit, and CanvasItem `unshaded`/`light_only` render-mode metadata. CanvasModulate remains applied to the base pass and is excluded from light passes per GLES3; items marked `light_masked` by Godot's Mask lights correctly skip the base pass. Light shadows, normal maps, particles, custom shader pixels, screen-reading shaders and antialiasing remain unsupported and are diagnosed; target rendering is unverified.
- Fixed the broken host suite baseline (material helper newline fixture, mock Godot source fixtures, POLLERR/POLLNVAL patch expectation, xsdk audio error log substring and manifest verification order).
- Added per-project XEX title metadata patching: a standalone SHA-1/XEX2 parser and title-database patcher (`xex_metadata_patch.h`), exporter options `xbox360/title_id`, `xbox360/title_name`, `xbox360/title_version` in `modify_template()`, and synthetic fixture/patch tests. This replaces the previously blocked per-preset metadata item.
- Added one-command setup/preflight (`scripts/setup.sh`), CI cleanliness/pin checks (`scripts/ci_checks.sh`), release bundling/checksums (`scripts/package_release.py`), no-`.tpz` template installation (`scripts/install_editor_bundle.sh`), PCK inspection (`scripts/inspect_pck.py`) and XEX fixture CLI (`scripts/xex_metadata.py`), with host tests.
- Updated CI workflows with pinned source caches, versioned artifact names, build-manifest verification, checksums and release bundle upload; host validation runs `ci_checks.sh`. The editor validation script covers three presets, per-preset metadata, include/exclude filters, script modes, default bundle templates, PCK entries and repeat-export stability.
- Extended `OS_Xbox360` with explicit overrides for `shell_open`, `set_cwd`, screen/display queries, power state, virtual keyboard and native video; added `is_userfs_persistent()` based on the actual XAM save-mount state and explicit overrides for mouse mode/warp, window state, IME, icons, attention, model/unique-ID queries, keep-screen-on, handheld vibration and screen orientation. Added host helpers/tests for res/user/game path mapping and Godot 3.5.3/Mbed TLS socket error classification.
- Added and integrated the shared CPU texture sampler: mipmap-chain generation, triangle-footprint LOD selection, anisotropic LOD approximation, trilinear filtering, sRGB-aware linear-light filtering and mirrored boundary sampling. Both 2D and 3D rasterizer caches now consume `TEXTURE_FLAG_MIPMAPS`, `TEXTURE_FLAG_ANISOTROPIC_FILTER` and `TEXTURE_FLAG_CONVERT_TO_LINEAR`; host fixtures cover sampler behavior, sRGB, mip downsampling, LOD and software-canvas/3D integration.
- Integrated 3D scene material/environment features: material alpha scissor with opaque cutout colour and depth writes in `software_3d.h` and the scene path, emission add/multiply, approximate Blinn-Phong specular/roughness, depth fog, linear/Reinhard/filmic/ACES tone mapping, color adjustment and stable transparent tie ordering. Unsupported sky, shadows, reflection/GI, auto exposure, fog ramps/sun scattering/transmission/height, normal maps, PBR and shader execution remain diagnosed or open.
- Added deterministic 2D/3D reference digests and 2D/3D host benchmarks; added `docs/XENOS_BACKEND_DESIGN.md` and updated README, roadmap, ledger, feature matrix and status docs.
- Validation: host suites cover the SConscript no-`__file__` fixture, C++/Python XEX version parity, `VERSION`/CHANGELOG synchronization, exact tonemap values, canvas-light pixels and existing platform/rendering tests. No PowerPC cross-build, host-editor export run or console/hardware test was available in this environment, so the SCsub fix is not claimed as target-build verified. Particles, MultiMesh physics interpolation, intersecting transparency, 2D light shadows/normal maps, 3D shadows/PBR/sky, shader execution, remaining environment passes and the Xenos backend remain open and are marked honestly in the roadmap.

## 0.6.0-experimental — 17 December 2026

- Added a pinned PowerPC build workflow that builds xsdk's documented toolchain and runtime, installs the overlay into the pinned Godot 3.5.3 checkout, and attempts a full engine-to-XEX cross-build. This is an automated attempt; the target build is not marked complete until CI passes.

- Added `scripts/export_and_package.sh`, which uses Godot 3.5's documented `--export-pack` CLI option with an existing project export preset, then bundles the resulting PCK beside the built Xbox 360 runtime.
- Added a mock-editor integration test covering command arguments, output filenames, packaging and temporary-directory cleanup; wired it into the standard host test command.
- Added a GitHub Actions workflow to run host checks on pushes, pull requests and manual dispatch.
- Updated the build script to invoke the packager through Bash, and clarified script invocation and the distinction between PCK automation and native editor export-platform support.
- Not validated: a Godot PowerPC cross-build, XEX generation from the full engine, console/emulator execution, PCK path lookup on target, or physical-console rendering/audio/input.

## 0.5.1-experimental — 1 December 2026

- Optimized the software 3D triangle inner loop with incremental edge and barycentric stepping plus shared perspective reciprocals, removing repeated edge equations and per-channel perspective divisions.
- Removed redundant per-frame framebuffer/depth clears: opaque black is established at initialization, Godot's target-clear mode owns subsequent colour clears, and each 3D scene pass clears depth once. This also fixes `clear_mode=NEVER` being erased at frame start.
- Cached transformed positions, inverse-transpose normals and per-vertex lighting lazily for reused indexed mesh vertices, avoiding repeated model/view and lighting work across adjacent triangles.
- Replaced per-frame texture-cache clearing with texture-revision invalidation, 120-frame inactivity pruning and a 16 MiB per-renderer LRU target (one active oversized texture may exceed it); image format conversion now operates on a copy rather than mutating the retained source texture.
- Added approximate back-to-front triangle sorting for transparent 3D fragments, after opaque geometry, while retaining opaque depth testing.
- Expanded source-structure checks for cache invalidation, bounded cache pruning, vertex transform reuse and transparent draw sorting.
- Host microbenchmark (1280×720 perspective textured quad, -O3, same host): the 0.5.0 rasterizer measured 30–31 FPS; this version measures 48–55 FPS, about 40% lower frame time on that isolated pixel loop. This is not a Godot scene benchmark or an Xbox 360 result.
- Validation: host helper tests and ASan/UBSan validate the software pixel rasterizer and helpers; no Godot PowerPC build, XEX, emulator or console frame-time test is available in this environment. This remains a CPU software renderer, not a completed Xenos backend.

## 0.5.0-experimental — 1 December 2026

- Added a first CPU-based 3D scene renderer wired into Godot's `RasterizerScene` callback and enabled the 3D platform profile.
- Added indexed/unindexed triangle, triangle-strip and triangle-fan mesh submission, near/far clipping, perspective/orthographic projection, a depth buffer and perspective-correct colour/UV interpolation.
- Added vertex normal/colour processing, inverse-transpose normal transforms, basic `SpatialMaterial` albedo colour/texture support, and CPU RGBA8 nearest-neighbour texture sampling.
- Added directional, omni and spot diffuse lighting with colour/energy/range/attenuation/spot-cone/cull-mask handling, plus environment ambient light and solid colour background.
- Fixed directional-light diffuse sign and resolved material selection using instance override, per-instance surface material and mesh-surface fallback.
- Fixed alpha-zero fragments writing depth and added transparent/translucent regression cases.
- Added a rotating cube/sphere 3D reference scene and updated the port status/roadmap to describe the actual 3D feature boundary.
- The 3D path remains software-only and unvalidated on the Xbox 360 toolchain/hardware; shadows, PBR, custom shaders, skeletal animation, particles, probes, independent viewports and correctly sorted transparency are not implemented.
- Validation: 33 host tests pass (5 scaffold + 28 port); the software 2D, software 3D and audio helper binaries pass AddressSanitizer and UndefinedBehaviorSanitizer. This does not compile the Godot platform overlay or produce an XEX.

## 0.4.1-experimental — 1 December 2026

- Corrected the PowerPC-to-Xenos front-buffer byte order. The software ARGB framebuffer is now converted into the word representation expected by xsdk's scan-out surface before row upload; host regression vectors cover alpha, black and red values.
- Added a persistent upload staging buffer and guards against presenting when that buffer is unavailable.
- Hardened SCons detection and both build entry points to verify that GCC and G++ really target `powerpc-xsdk-elf`, rather than trusting executable names alone.
- Build preflight now checks the xsdk linker script, static library and ELF-to-XEX packer before invoking SCons/CMake.
- Re-ran the expanded host suite: 25 tests pass. This remains a source-level/host validation, not a PowerPC engine build or hardware test.

## 0.4.0-experimental — 1 December 2026

- Audited CanvasItem commands against the pinned Godot 3.5.3 source and fixed transform/clip handling, polygon index counts, unindexed sequential triangle arrays and triangle-strip polyline semantics.
- Removed the dedicated-server build define from the graphical console target while retaining the 3D-disabled 2D build profile.
- Added per-vertex colour interpolation for triangle and textured-triangle commands, plus gradient line segments for polylines and two-point primitives.
- Improved transformed line-width handling under non-uniform scale and rotation.
- Added a continuous elapsed-time bridge from system ticks to the xsdk GPU clock, with overflow-safe clock conversion and synchronization across threads, including safe GPU-clock reads during teardown.
- Added CPU UV wrapping for tiled texture rectangles so `CANVAS_RECT_TILE` does not clamp repeated UVs at the image edge.
- Added audio sample-buffer allocation failure handling, archive-source version checks and more source-level compatibility checks.
- Replaced the dummy storage's zero-sized public texture queries with image-backed width/height/depth and proxy-size reporting, so Sprite/UI layout can obtain actual dimensions.
- Switched the OS class onto Godot's `OS_Unix` core lifecycle instead of duplicating only part of its setup; this restores common clock and file-service initialization.
- Corrected Godot's `utc=false` date/time semantics and sourced the local offset from XAM's `GetTimeZoneInformation`, including current standard/daylight bias.
- Expanded host tests and verified the software canvas under AddressSanitizer and UndefinedBehaviorSanitizer.

This remains an unbuilt/unvalidated target port. The new checks validate host-side software paths and source assumptions; they do not replace a PowerPC cross-build or Xbox 360 run.

## 0.3.0-experimental — 1 December 2026

- Replaced the pure dummy canvas path with a restricted CPU-based 2D renderer.
- Added shape drawing, basic textured rectangles, clipping and alpha blending.
- Added a per-frame texture-image cache for repeated atlas/glyph sampling.
- Connected renderer initialization and presentation to xsdk GPU/display APIs.
- Corrected Xbox trigger-axis values to Godot's -1..+1 convention.
- Added pinned Godot source retrieval and source-revision checks.
- Added host-side C++ tests for software canvas primitives and audio conversion.

This is still an unbuilt/unvalidated port. See `docs/PORT_STATUS.md` for the precise implementation boundary.

## 0.2.0-experimental

- Added the initial Godot 3.5.3 OS/audio/input platform overlay and XEX packaging action.

## 0.1.0-experimental

- Added the standalone xsdk bootstrap title and initial project scaffold.
