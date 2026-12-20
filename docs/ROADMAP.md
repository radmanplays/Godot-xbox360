# Roadmap — code and CI scope

This roadmap tracks work that can be implemented or validated through source changes, host-side tests and reproducible local builds. It intentionally excludes console/emulator execution and hardware-only validation. Engine services and rendering are the active priority; exporter distribution and release automation are deferred until those areas reach their code/CI gates. See [Engine Services and Rendering Research](ENGINE_SERVICES_RENDERING_RESEARCH.md) for the source/API audit and implementation order.

Status is based on the source currently in this branch. A checked item means the code or automated build exists; it does not imply full Godot feature parity.

## Stage 0 — reproducible toolchain and source integration

- [x] Pin the Godot 3.5.3 source revision and xsdk revision.
- [x] Add an idempotent installer for the Xbox 360 platform overlay.
- [x] Add version-checked Godot compatibility patches for the offline xsdk target.
- [x] Detect the PowerPC xsdk toolchain and configure the SCons compiler/linker.
- [x] Build the xsdk runtime library and ELF-to-XEX packaging tool in CI.
- [x] Add the pinned PowerPC cross-build and XEX packaging target. A run for current HEAD remains required before marking the generated template verified.
- [x] Make clean-checkout setup a single documented command with explicit dependency/version checks and useful failure messages. (`scripts/setup.sh` with `--check`/`--build`, version and pin checks, and host preflight tests.)
- [x] Add CI caching and artifact naming/version metadata so debug/release outputs are reproducible and easy to consume. Workflows cache pinned Godot/xsdk sources and toolchain caches, run `scripts/ci_checks.sh`, and name artifacts with `VERSION` and commit metadata. `VERSION` is synchronized to `0.7.0-experimental` and checked against the newest CHANGELOG heading. The current-head CI run remains required.
- [x] Fix the SCons overlay `SCsub` path lookup to use SCons nodes instead of Python's script-file global; host fixture executes the SConscript without that global. Actual PowerPC build verification remains required.
- [x] Make C++ and Python XEX title-version validators overflow-safe and range-checked before arithmetic overflow, with bidirectional accept/reject/value parity tests for boundaries, malformed components and 4096-digit inputs.

## Stage 1 — Godot engine platform and operating-system services

- [x] Add the Godot platform entry point, SCons platform detector and build target.
- [x] Add the `OS_Xbox360` singleton using supported Unix core services.
- [x] Use xsdk `CLOCK_MONOTONIC` as the elapsed-time baseline, bridge the GPU clock to that epoch, and clamp ticks across GPU reset/teardown; host-test timespec conversion and monotonic arithmetic.
- [x] Translate XAM controller state into Godot joypad events.
- [x] Add the xsdk 48 kHz audio output driver and host-side sample conversion tests.
- [x] Derive the sidecar PCK filename from the loaded XEX path.
- [x] Add an XAM per-title content-save mount and map `user://` to `save:/` when mounted; flush and unmount during OS core finalization. Explicitly map mount failure to `game:/` instead of Godot's base `.` working-directory fallback; host root-selection test is present.
- [x] Host-test XAM save wait transitions: start on `ERROR_IO_PENDING`, retry only `ERROR_IO_INCOMPLETE`, and return terminal success/failure statuses without another wait.
- [x] Route Godot's global data/config/cache directory APIs to the same title-scoped user-data root instead of inheriting the base `.` directory. Actual XAM save read-back still requires console validation.
- [x] Audit xsdk path normalization and FATX constraints against the pinned source: slash/backslash and drive roots, dot/dot-dot normalization, 549-byte resolved-path buffer and 42-character filename-component limit.
- [x] Keep Godot's optional `.tmp` backup-save suffix within FATX's 42-character component limit; longer valid final names use direct writes, without backup-save atomicity.
- [x] Explicitly reject POSIX symlink creation on FATX and report XAM save unmount errors using both close and flush statuses.
- [x] Enumerate xsdk-mounted directory roots in Godot's directory browser instead of advertising Unix `/` and `$HOME`; probe media/save roots with `stat()` and retain `game:/` as a fallback (installer regression test).
- [x] Translate xsdk `ENAMETOOLONG`/`EILSEQ` path-boundary failures to `ERR_FILE_BAD_PATH` for FileAccess opens (including late aggregate-path resolution failures) and DirAccess create/change/rename/remove operations; keep `FileAccess::get_error()` synchronized with the returned error.
- [x] Validate drive-qualified prefixes in xsdk's separate resolver branch and filter unsupported ANSI directory-entry names before Godot's UTF-8 decoder; host helper and installer regressions cover the ASCII/42-byte boundary.
- [x] Match case-insensitive FATX root lookup in Godot's `DirAccessUnix` containment and `get_current_dir()` logic; normalize slash/backslash separators (including the stripped virtual-root suffix) and cover with host helper/installer regressions.
- [x] Complete remaining FATX path/resource and save semantics: audit operation coverage for `res://`, `user://` and `game:`, and verify source-visible save-package lifetime/error behavior. `resource_path_helpers.h` and host tests map `res://` to `game:/`, `user://` to `save:/` only when mounted, reject unsupported schemes, and document the non-persistent `game:/` fallback. Host logic checks do not claim FATX kernel runtime validation.
- [x] Give each exported project a unique XEX title ID so XAM content saves are isolated. The native exporter now patches title ID/name/version and rebuilds XEX security/digests in the copied template (`xex_metadata_patch.h`, `modify_template()`, and presets `xbox360/title_id`, `xbox360/title_name`, `xbox360/title_version`). Host fixture tests pass; a pinned host-editor export and console save-isolation test remain required.
- [x] Poll all four XAM controller slots, track connection state per device, release stale input only on `ERROR_DEVICE_NOT_CONNECTED`, preserve state on transient XAM errors, and map Godot vibration strength/duration to XAM motor output (host tests cover poll classification, axis/trigger endpoints, motor conversion and connection transitions).
- [x] Match Godot 3.5.3 Windows XInput stick/trigger center thresholds, signed normalization and Y inversion; InputMap owns action-level deadzones. Host tests cover button press/release edges, axis change detection, stick/trigger endpoints and four-slot connection transitions.
- [x] Make audio-driver initialization idempotently finish any previous worker/device state before reinitializing; collect xsdk played/silent/queue-wait statistics and count frame timeouts/errors at shutdown.
- [x] Test stereo and six-channel interleaved-to-planar mapping against xsdk's FL/FR/C/LFE/BL/BR order.
- [x] Classify xsdk audio queue-ready, timeout, unexpected-error, device-closed and shutdown outcomes; stop the feeder on a closed handle and avoid counting shutdown races as runtime failures (host helper tests).
- [x] Execute the patched xsdk callback in a host pthread fixture: verify stale callbacks are ignored after close and reopen, and verify close blocks until an in-flight callback drains.
- [x] Extend the host xsdk callback fixture to exercise a queued frame followed by sustained silent/underrun callbacks, close while idle, close/reopen counter reset and stale-generation rejection; the real XAudio device and full Godot AudioServer worker are not host-simulated.
- [x] Integrate Godot's POSIX TCP/UDP and IP/DNS sources behind Xbox-specific guards, with IPv4-only socket and datagram-destination validation, unsupported multicast rejection, null-address interface handling, an explicit no-`ioctl` byte-count fallback and an honest one-time verbose no-op for unsupported `SO_REUSEPORT`, and XAM's `SO_ERROR`/`POLLERR` mapping without stale `errno`, plus explicit `POLLNVAL` to `EBADF` handling for invalid descriptors. Mbed TLS per-socket waits use xsdk `poll()` rather than the pinned library's `FD_SETSIZE`-bounded `select()`. Monotonic remaining-time recomputation preserves finite deadlines across `EINTR` and long-timeout poll chunks while keeping each Mbed TLS API's different infinite-timeout sentinel. IPv6/System Link remain unsupported.
- [x] Enable the Godot mbedTLS module in source and adapt its platform entropy poll to xsdk `getentropy()` in bounded 256-byte chunks; helper and installer regression tests added.
- [x] Audit the retained POSIX nonblocking and close-on-exec fcntl paths against pinned xsdk: `O_NONBLOCK` maps through XAM `FIONBIO`, while `F_GETFD`/`F_SETFD` are documented no-ops for titles with no child executables.
- [ ] Pass current-head PowerPC compilation of the Mbed TLS module and validate TLS stream/socket error mapping; a cross-build alone does not establish a successful TLS handshake. `tls_error_helpers.h` and host tests cover the 3.5.3 socket/Mbed TLS error classification; target compilation and a real handshake remain required.
- [x] Return empty paths for unsupported desktop system directories and map xsdk's console language to Godot locale tags with host tests.
- [x] Implement nonblocking XAM message-box and text-input APIs with persistent UTF-16 buffers, zero-timeout overlapped polling in the rendered frame loop and deferred ObjectID-based callbacks; add host conversion and source-wiring regression tests.
- [x] Keep the frame pump and XAM-owned buffers alive until an outstanding dialog completes before honoring Godot/OS exit requests.
- [x] Add host-side XAM overlapped-operation transition tests for pending start, incomplete poll, successful completion, cancellation/error and quit deferral; the pure helper executes without kernel/XAM calls.
- [x] Override `OS::debug_break()` with a diagnostic log and keep inherited POSIX signal handler installation disabled; remove duplicate XAM dialog declarations and guard their uniqueness with a host regression.
- [x] Audit process/dynamic-library/signal behavior: keep the verified xsdk `getpid()` title PID for `OS_Unix::get_process_id()`, disable child creation/wait/kill and dynamic-library APIs, and avoid installing POSIX signal handlers because xsdk signals can terminate the only title process.
- [x] Bind Godot processor-count/thread-pool sizing to xsdk's pinned six-hardware-thread constant; verify it agrees with xsdk `sysconf(_SC_NPROCESSORS_ONLN)`.
- [x] Return `ERR_UNAVAILABLE` explicitly from `OS::move_to_trash()`; the pinned FATX filesystem has no recycle-bin or restore operation.
- [x] Audit remaining registered OS services and inherited `OS_Unix` methods outside the process/dynamic-library/signal group; implement supported services or return explicit unsupported results. `OS_Xbox360` now overrides `shell_open`, `set_cwd`, screen/display queries, power state, virtual-keyboard APIs, native video, mouse mode/warp, window state, IME, icons, attention, model/unique-ID queries, keep-screen-on, handheld vibration and screen orientation with explicit console behavior or safe no-ops; host source/helper checks pass.
- [x] Report `OS::is_userfs_persistent()` from the actual XAM save-mount state (`user_data_mounted`) instead of an inherited platform assumption; `tests/test_os_helpers.py` checks the declaration, definition and mount-state return.

## Stage 2 — 2D rendering

- [x] Add the 1280×720 CPU framebuffer and xsdk presentation path.
- [x] Implement the current CanvasItem subset: transformed rectangles, lines, circles, polygon/triangle commands and textured primitives.
- [x] Add supported vertex-colour interpolation, gradient lines, clipping and straight-alpha blending.
- [x] Add host-side unit tests for the implemented raster operations and pixel conversion.
- [x] Implement nine-patch drawing with independent stretch, tile and tile-fit axis modes, optional center omission, texture regions and transformed quads.
- [x] Implement the CanvasItem 2D Mesh triangle-list, triangle-strip and triangle-fan paths, including indexed/unindexed surfaces, per-vertex color/UV and mesh transform/modulation.
- [x] Add CPU MultiMesh storage for 2D/3D transforms, float/8-bit colors and custom data, bulk updates, visible-instance limits and transformed AABB calculation; render visible 2D instances through CanvasItem MultiMesh commands.
- [x] Honor `TEXTURE_FLAG_FILTER` with nearest/bilinear CPU sampling and `TEXTURE_FLAG_MIRRORED_REPEAT` with mirrored addressing in both 2D CanvasItem draws and 3D material albedo textures (including sorted transparent triangles).
- [x] Implement CPU mipmap generation and sampling, triangle-footprint LOD selection, anisotropic LOD approximation, trilinear mip filtering, sRGB-aware linear-light filtering and mip downsampling in the shared sampler; wire mip chains and `TEXTURE_FLAG_MIPMAPS`, `TEXTURE_FLAG_ANISOTROPIC_FILTER` and `TEXTURE_FLAG_CONVERT_TO_LINEAR` into both 2D and 3D texture caches. `tests/test_rendering_features.cpp` covers sampler, sRGB, LOD and cache-wiring behavior; target rendering remains unverified.
- [x] Wire Godot 3.5.3 shared MultiMesh physics interpolation into the CPU backend for 2D and 3D transforms, instance colors and custom data; seed snapshots on enable, commit current state on disable, and remove RID entries from interpolation lists on free. The 2D transform path schedules shared interpolation directly and forces linear quality because Godot's quality-1 path assumes a 12-float 3D transform. Host source-wiring checks added; target runtime/visual behavior remains unverified.
- [ ] Add 2D and 3D particle rendering. CanvasItemMaterial blend-mode dispatch is implemented; shader pixel programs and custom material parameters remain unsupported.
- [x] Explicitly dispatch all 12 pinned Godot 3.5.3 CanvasItem command types; report unsupported particles and unknown future enum values once rather than silently ignoring them.
- [x] Implement CanvasModulate and CPU 2D Light2D Add/Subtract/Mix passes with GLES3-style per-item light passes: light texture/colour/energy, transform/scale/offset UVs, z range, item mask, dynamically sized light contexts (no fixed 16-light cap), and CanvasItem `unshaded`/`light_only` render modes. CanvasModulate applies to the base pass only, matching GLES3. Host pixel/source tests pass; target rendering is unverified. CanvasLightMode::MASK uses Godot's `light_masked` flag to suppress the affected item's base pass; light shadows/occluders and 2D normal maps remain open.
- [x] Add CPU antialiasing for CanvasItem line and polyline commands using distance-based coverage and coverage-aware blending. Connected and closed polylines assign each pixel to the nearest segment so joins draw one union coverage value without double-blending translucent vertices. Host pixel tests cover partial coverage, multiply blending and translucent straight/sharp-corner joins.
- [x] Add CPU antialiasing for untextured CanvasItem polygons as a filled polygon plus a coverage-based outline. The outline follows point order or `antialiasing_use_indices`, and closed point-order outlines treat the last and first segments as neighbours. Host pixel/source tests pass; textured antialiased polygons, triangle-strip polylines and target rendering remain open/unverified.
- [ ] Implement CanvasItem shader execution and particle rendering. CanvasItemMaterial blend-mode metadata is dispatched, basic 2D lights, line/polyline antialiasing and untextured polygon antialiasing work; custom shader pixels/parameters, particles, light shadows, 2D normal maps, textured polygon antialiasing and polygon skinning remain unsupported and are reported.
- [x] Support BitmapFont/DynamicFont glyph atlases through the textured CanvasItem rectangle path, including grayscale-alpha atlas conversion to RGBA8; add alpha/modulation pixel coverage. Full Control/theme parity remains open.
- [x] Add independent software Viewport color/depth storage, target switching, resize, clear/update support, backing ViewportTextures, transparent/vertical-flip flags, screen compositing and sampled-use tracking.
- [ ] Complete external XR surfaces, depth texture export, full render-target flag behavior and MSAA/FXAA.
- [ ] Expand font, text, clipping and transform behavior to cover the common Godot 3.5 UI/control use cases.
- [x] Add deterministic host image tests for representative 2D scenes and rendering edge cases. `tests/test_rendering_features.cpp` asserts fixed FNV-1a digests for a 2D canvas scene and a 3D triangle scene, plus alpha-scissor/ordering/helper cases. These are small deterministic reference images, not full Godot scene captures or console pixels.
- [ ] Evaluate and implement a Xenos-accelerated 2D path if the CPU renderer cannot meet the documented performance budget.

## Stage 3 — 3D rendering

- [x] Wire a custom `RasterizerSceneXbox360` into Godot's scene-render callback.
- [x] Rasterize indexed/unindexed triangles, strips and fans with clipping and a depth buffer.
- [x] Support camera transforms, perspective/orthographic projection, vertex colours/normals and perspective-correct UV interpolation.
- [x] Add basic SpatialMaterial albedo colour/texture support and directional, omni and spot diffuse lighting.
- [x] Honor material `cull_back`, `cull_front` and `cull_disabled` render modes using the pinned GLES3 clockwise-front convention; retain shader source for this metadata and cover token parsing/winding with host tests.
- [x] Add ambient environment colour, solid backgrounds and an approximate transparent-triangle pass.
- [x] Add sky RID storage and a CPU equirectangular `ENV_BG_SKY` background pass for panorama and Godot-generated `ProceduralSky` textures. Camera pixels unproject through the active projection (or custom sky FOV), apply sky orientation and background energy, and sample with repeated linear LOD-0 filtering. Transparent targets skip sky rendering like pinned GLES3; missing panoramas log once and fall back to black. Linear RGBE9995 ProceduralSky pixels are sRGB-encoded for the RGBA8 cache, and energy scales in linear light. Ambient sky contribution mixes ambient colour with a revision-cached solid-angle panorama average; missing sky falls back to ambient colour with one diagnostic. Host mapping/unprojection/RGBE-conversion/energy/averaging/ambient-mix and source-wiring tests pass; values above 1 clamp, the ambient average is not directional, and target rendering is unverified.
- [x] Add host-side tests for depth, interpolation, alpha and texture sampling.
- [x] Wire basic material state into the CPU mesh path: material alpha scissor with opaque cutout colour and depth writes, emission add/multiply, and approximate Blinn-Phong specular/roughness response. Host helper and source-wiring tests pass; target rendering remains unverified.
- [x] Add a restricted CPU vertex-lit normal-map path for `SpatialMaterial.texture_normal` and `normal_scale`, using `ARRAY_TANGENT` handedness and the pinned GLES3 tangent-space XY/Z reconstruction. Normal samples use the shared texture cache; host helper and renderer-wiring tests cover neutral, tangent/bitangent, handedness, strength and invalid frames. This is vertex-lit (normal map sampled per mesh vertex at mip level 0), not per-fragment GLES3 shading; target rendering is unverified.
- [x] Add an approximate `SpatialMaterial` metallic workflow: `metallic` controls diffuse attenuation and blends the specular tint between the scalar specular parameter and albedo; the scalar specular factor is applied once. `flags_unshaded` outputs albedo plus emission without lighting. Host helper and source-wiring tests pass; this is not a full PBR/energy-conserving BRDF, and target rendering is unverified.
- [x] Render material next passes and `MeshInstance.material_overlay`: each material chain allows four total passes including its base pass, repeated materials stop cycles, and overlays start a separate four-pass chain before rendering as extra geometry passes. Host source-wiring tests pass; target rendering and full overlap/blending parity remain unverified.
- [ ] Complete remaining material state and shader behavior: full PBR response, per-fragment normal mapping, shader execution and unrestricted material pass graphs. Shader bodies are still not compiled; unsupported requests are diagnosed.
- [x] Render 3D MultiMesh instances through the CPU triangle pipeline, including 2D/3D instance transforms, per-instance color, and visible-instance limits.
- [x] Wire Godot 3.5.3 shared MultiMesh physics interpolation for 2D/3D instance transforms, colors and custom data; 2D transforms use the safe linear path. Target build/runtime validation is pending.
- [x] Add basic CPU 3D skeletal mesh skinning for four bone indices/weights per vertex, using the attached Godot skeleton's per-bone transforms. Positions use the weighted affine transform; normals use the inverse-transpose of the weighted skin basis and tangents preserve mirrored handedness. Host source-wiring checks added; target compilation/rendering is pending.
- [x] Add CPU 3D blend shapes using `mesh_surface_get_blend_shape_arrays`, instance blend weights and normalized/relative base-weight rules. Positions, normals, tangents, colours and UVs blend before skinning, normal mapping, clipping and lighting; UV2 and blend-shape skin-weight arrays are not blended. Host helper/source tests pass; target compilation/rendering remains pending.
- [ ] Implement 2D/3D particles, LOD, immediate geometry and the remaining polygon/2D skeletal paths.
- [x] Report unsupported immediate geometry, 3D particles, GI probes and lightmap captures instead of silently skipping their scene instances.
- [x] Integrate depth fog, exact Godot 3.5.3 GLES3 tone mapping (linear/Reinhard/filmic/ACES/matrix-based ACES-fitted) and color adjustment into the scene post-process path using the shared helpers. Host helper/reference tests distinguish ACES from ACES-fitted and verify white/exposure behavior; target rendering remains unverified.
- [x] Add CPU post-process approximations for SSAO, depth-of-field blur and glow: two-ring 8-sample depth SSAO, near/far box-blur DOF mixed by depth, and thresholded box-blur glow with additive/screen/softlight/replace modes. Two scratch buffers are reused across frames and glow blurs in place. SSAO light/AO-channel affects, bilateration and HDR glow bleed/quality settings remain approximations. Host helper and source-wiring tests pass; these are screen-space approximations (not GLES3 multi-pass kernels), and target rendering is unverified.
- [ ] Implement shadow maps, reflection/GI probes, sky radiance/irradiance/reflection maps, SSR, auto exposure, fog color ramps, sky sun scattering, height fog and transparent transmission. Sky background sampling and constant-average ambient sky contribution are implemented separately; these unsupported environment requests are still diagnosed while depth fog, tonemap/adjustment and the approximate SSAO/DOF/glow pass stay active.
- [ ] Improve transparent ordering beyond average triangle depth and cover intersecting/cyclic geometry. The scene pass now uses the stable back-to-front helper for equal-depth ties, but average-depth ordering is still not exact for intersecting or cyclic geometry.
- [x] Add host reference-image tests for the supported 3D feature matrix. Fixed digests cover the supported CPU 3D triangle scene in `tests/test_rendering_features.cpp`; wider feature-matrix and intersecting-transparency golden images remain follow-up work.
- [ ] Design and implement a Xenos GPU backend, shader translation/compilation and GPU resource lifecycle; begin with CanvasItem and a basic textured mesh, then expand coverage. Retain the CPU renderer as a fallback/reference path. A source-informed design and staging plan is documented in `docs/XENOS_BACKEND_DESIGN.md`; no GPU backend code exists yet.

- [x] Generate an atomic JSON sidecar for each XEX template with actual Godot/xsdk revisions, pin-match flags, build target, architecture, title metadata, byte size and SHA-256 digest; host manifest tests run in the repository suite.

## Stage 4 — deferred: native editor exporter and templates

These tasks remain in the PR but should not displace engine-service or renderer work until Stages 1–3 reach their code/CI gates.

- [x] Add a native Godot 3.5.3 `EditorExportPlatform` for Xbox 360.
- [x] Use SCons' platform-exporter discovery to compile the exporter and generate its registration call in the custom editor.
- [x] Compile the host editor and exporter source in CI; the build log includes `platform/xbox360/export/export.cpp` and generated exporter registration.
- [x] Define the Xbox 360 preset as 32-bit PowerPC and hide desktop-only texture compression options.
- [x] Inherit Godot's resource export pipeline to create a sidecar PCK beside the XEX template.
- [x] Finish the editor CI smoke test: correct the output binary path and verify both debug/release exports using valid synthetic XEX fixtures plus generated PCK files. `scripts/validate_editor_export.sh` and the editor workflow are updated; the CI run itself remains pending.
- [x] Verify preset persistence, include/exclude filters, script export modes and custom template selection in automated project fixtures. The validation script now has three presets and assertions for XEX title metadata, PCK include/exclude, text/binary script modes, default bundle template lookup and repeat-export stability; `inspect_pck.py` and host PCK tests are added.
- [x] Parameterize the runtime build script and SCons packaging target for distinct debug/release XEX filenames; the current branch still needs fresh builds and artifact inspection.
- [ ] Independently build both debug and release templates with the pinned local toolchain and inspect their title metadata; this requires xsdk and the PowerPC compiler.
- [x] Add a no-`.tpz` custom editor bundle that includes/configures the matching templates; keep a `.tpz` as an optional convenience package only. `scripts/package_release.py` builds a versioned ZIP with templates/editor/manifests/SHA256SUMS and `scripts/install_editor_bundle.sh` installs templates into Godot's template directory; host tests pass.
- [x] Wire export-preset title metadata into XEX packaging. `modify_template()` patches the copied XEX2 template in place rather than requiring the original ELF; execution/resource/title-database fields and SHA-1 page/header digests are rebuilt, with host fixture tests. Per-preset editor export and console save isolation still need target validation.
- [x] Add CI artifact manifests, checksums and a release packaging script for the editor plus templates. `package_release.py`, manifest verification, checksums and versioned workflow artifacts are added; host tests pass, CI run pending.

## Stage 5 — deferred: compatibility, diagnostics and maintainability

Continue this stage alongside later integration only after the active engine-service and rendering milestones are stable.

- [x] Add host regression tests for platform helpers, software raster primitives, audio conversion and sidecar path handling.
- [x] Add host validation and PowerPC build workflows.
- [x] Build a feature-compatibility matrix mapping Godot 3.5 classes/properties to implemented, partial and unsupported behavior in FEATURES.md; keep its entries synchronized with source and tests.
- [x] Add CI checks for formatting, patch idempotence, clean installation, source revision pinning and generated-file cleanliness. `scripts/ci_checks.sh` runs shell/Python syntax, trailing-whitespace/newline checks, pin consistency, generated-artifact checks and the host suite; `run_host_tests.sh` passed locally.
- [x] Add headless project-import/export fixtures for 2D, basic 3D, audio, input mappings, resource loading and script modes. `validate_editor_export.sh` builds a fixture with input mappings, 2D scene, script, text resource, included/excluded files and script modes; the actual headless Godot run requires the CI editor build and is not yet executed here.
- [x] Add host-side performance/memory regression benchmarks for the CPU rasterizers and texture caches. `scripts/run_benchmarks.sh` and `tests/bench_software_3d.cpp`/`bench_software_canvas.cpp` measure 720p CPU triangles/textured canvas and report framebuffer sizes; `tests/test_benchmarks.py` smoke-runs them. No console timing is implied.
- [ ] Remove stale scaffolding and duplicate packaging paths once the native editor workflow fully replaces the manual PCK helper. `scripts/export_and_package.sh` is retained as a fallback until the native host-editor export smoke test runs green in CI.
- [x] Document supported project settings, renderer limits, unsupported APIs and reproducible editor/runtime build commands. README, PORT_STATUS, FEATURES, ARCHITECTURE, PORTING_NOTES and this roadmap are updated; Xenos backend design is in `docs/XENOS_BACKEND_DESIGN.md`.

## Completion criteria for this repository

The engine-services/rendering milestone is complete when a clean CI job installs the pinned sources, builds the PowerPC runtime, validates persistent `user://` storage and the supported filesystem/network/input/audio paths, exercises independent Viewports, and passes host reference fixtures for the documented 2D/3D feature matrix. Exporter/template distribution is a later milestone. Unsupported Godot features must be documented and rejected predictably rather than silently pretending to work.
