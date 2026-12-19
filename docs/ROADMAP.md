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
- [ ] Make clean-checkout setup a single documented command with explicit dependency/version checks and useful failure messages.
- [ ] Add CI caching and artifact naming/version metadata so debug/release outputs are reproducible and easy to consume.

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
- [ ] Complete remaining FATX path/resource and save semantics: audit operation coverage for `res://`, `user://` and `game:`, and verify source-visible save-package lifetime/error behavior. Metadata, no-symlink semantics, case-insensitive root matching and component/ANSI limits are now explicitly handled or documented; host logic checks do not claim kernel runtime validation.
- [ ] Give each exported project a unique XEX title ID so XAM content saves are isolated. **BLOCKED by the ELF/template boundary above:** the editor exporter only copies a prebuilt XEX and cannot change its title identity. Build-specific IDs are configurable and now validated.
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
- [ ] Pass current-head PowerPC compilation of the Mbed TLS module and validate TLS stream/socket error mapping; a cross-build alone does not establish a successful TLS handshake.
- [x] Return empty paths for unsupported desktop system directories and map xsdk's console language to Godot locale tags with host tests.
- [x] Implement nonblocking XAM message-box and text-input APIs with persistent UTF-16 buffers, zero-timeout overlapped polling in the rendered frame loop and deferred ObjectID-based callbacks; add host conversion and source-wiring regression tests.
- [x] Keep the frame pump and XAM-owned buffers alive until an outstanding dialog completes before honoring Godot/OS exit requests.
- [x] Add host-side XAM overlapped-operation transition tests for pending start, incomplete poll, successful completion, cancellation/error and quit deferral; the pure helper executes without kernel/XAM calls.
- [x] Override `OS::debug_break()` with a diagnostic log and keep inherited POSIX signal handler installation disabled; remove duplicate XAM dialog declarations and guard their uniqueness with a host regression.
- [x] Audit process/dynamic-library/signal behavior: keep the verified xsdk `getpid()` title PID for `OS_Unix::get_process_id()`, disable child creation/wait/kill and dynamic-library APIs, and avoid installing POSIX signal handlers because xsdk signals can terminate the only title process.
- [x] Bind Godot processor-count/thread-pool sizing to xsdk's pinned six-hardware-thread constant; verify it agrees with xsdk `sysconf(_SC_NPROCESSORS_ONLN)`.
- [x] Return `ERR_UNAVAILABLE` explicitly from `OS::move_to_trash()`; the pinned FATX filesystem has no recycle-bin or restore operation.
- [ ] Audit remaining registered OS services and inherited `OS_Unix` methods outside the process/dynamic-library/signal group; implement supported services or return explicit unsupported results.

## Stage 2 — 2D rendering

- [x] Add the 1280×720 CPU framebuffer and xsdk presentation path.
- [x] Implement the current CanvasItem subset: transformed rectangles, lines, circles, polygon/triangle commands and textured primitives.
- [x] Add supported vertex-colour interpolation, gradient lines, clipping and straight-alpha blending.
- [x] Add host-side unit tests for the implemented raster operations and pixel conversion.
- [x] Implement nine-patch drawing with independent stretch, tile and tile-fit axis modes, optional center omission, texture regions and transformed quads.
- [x] Implement the CanvasItem 2D Mesh triangle-list, triangle-strip and triangle-fan paths, including indexed/unindexed surfaces, per-vertex color/UV and mesh transform/modulation.
- [x] Add CPU MultiMesh storage for 2D/3D transforms, float/8-bit colors and custom data, bulk updates, visible-instance limits and transformed AABB calculation; render visible 2D instances through CanvasItem MultiMesh commands.
- [x] Honor `TEXTURE_FLAG_FILTER` with nearest/bilinear CPU sampling and `TEXTURE_FLAG_MIRRORED_REPEAT` with mirrored addressing in both 2D CanvasItem draws and 3D material albedo textures (including sorted transparent triangles); unsupported mipmap, anisotropic and sRGB conversion flags are reported.
- [ ] Add particle rendering, MultiMesh physics interpolation, mipmap selection, anisotropic filtering and sRGB-to-linear conversion. CanvasItemMaterial blend-mode dispatch (mix/add/sub/mul/premultiplied-alpha/disabled) is implemented in the CPU path; shader pixel programs and custom material parameters remain unsupported.
- [x] Explicitly dispatch all 12 pinned Godot 3.5.3 CanvasItem command types; report unsupported particles and unknown future enum values once rather than silently ignoring them.
- [ ] Implement CanvasItem shader execution and particle rendering. CanvasItemMaterial blend-mode metadata is dispatched; custom shader pixels/parameters, Canvas lights, normal maps, antialiasing and polygon skinning remain unsupported and are reported.
- [x] Support BitmapFont/DynamicFont glyph atlases through the textured CanvasItem rectangle path, including grayscale-alpha atlas conversion to RGBA8; add alpha/modulation pixel coverage. Full Control/theme parity remains open.
- [x] Add independent software Viewport color/depth storage, target switching, resize, clear/update support, backing ViewportTextures, transparent/vertical-flip flags, screen compositing and sampled-use tracking.
- [ ] Complete external XR surfaces, depth texture export, full render-target flag behavior and MSAA/FXAA.
- [ ] Expand font, text, clipping and transform behavior to cover the common Godot 3.5 UI/control use cases.
- [ ] Add deterministic host image tests for representative 2D scenes and rendering edge cases. Current sampler parity, FATX boundary and save-flush checks are host source/helper regressions; they are not full-scene golden-image or FATX runtime tests.
- [ ] Evaluate and implement a Xenos-accelerated 2D path if the CPU renderer cannot meet the documented performance budget.

## Stage 3 — 3D rendering

- [x] Wire a custom `RasterizerSceneXbox360` into Godot's scene-render callback.
- [x] Rasterize indexed/unindexed triangles, strips and fans with clipping and a depth buffer.
- [x] Support camera transforms, perspective/orthographic projection, vertex colours/normals and perspective-correct UV interpolation.
- [x] Add basic SpatialMaterial albedo colour/texture support and directional, omni and spot diffuse lighting.
- [x] Honor material `cull_back`, `cull_front` and `cull_disabled` render modes using the pinned GLES3 clockwise-front convention; retain shader source for this metadata and cover token parsing/winding with host tests.
- [x] Add ambient environment colour, solid backgrounds and an approximate transparent-triangle pass.
- [x] Add host-side tests for depth, interpolation, alpha and texture sampling.
- [ ] Complete material state and shader behavior: mipmapped sampling, normal maps, specular/metallic/roughness, emission, alpha-scissor/depth behavior, overlays, next passes and shader execution. Shader source is retained for cull metadata only; bilinear CPU albedo sampling is implemented for 2D and 3D.
- [x] Render 3D MultiMesh instances through the CPU triangle pipeline, including 2D/3D instance transforms, per-instance color, and visible-instance limits.
- [ ] Implement skeleton deformation, blend shapes, MultiMesh physics interpolation, particles, LOD and immediate geometry.
- [x] Report unsupported immediate geometry, 3D particles, GI probes and lightmap captures instead of silently skipping their scene instances.
- [ ] Implement shadow maps, reflection/GI probes, sky rendering, fog, SSAO/SSR, DOF/glow, non-default tonemapping and color adjustment.
- [x] Explicitly report enabled shadow/reflection/GI/sky/fog/post-processing requests, unsupported sky/background modes and viewport debug-draw modes; keep the CPU path limited to the documented environment subset.
- [ ] Improve transparent ordering beyond average triangle depth and cover intersecting/cyclic geometry.
- [ ] Add host reference-image tests for the supported 3D feature matrix.
- [ ] Design and implement a Xenos GPU backend, shader translation/compilation and GPU resource lifecycle; begin with CanvasItem and a basic textured mesh, then expand coverage. Retain the CPU renderer as a fallback/reference path.

- [x] Generate an atomic JSON sidecar for each XEX template with actual Godot/xsdk revisions, pin-match flags, build target, architecture, title metadata, byte size and SHA-256 digest; the host manifest tests are added but have not yet been run as part of the repository suite.

## Stage 4 — deferred: native editor exporter and templates

These tasks remain in the PR but should not displace engine-service or renderer work until Stages 1–3 reach their code/CI gates.

- [x] Add a native Godot 3.5.3 `EditorExportPlatform` for Xbox 360.
- [x] Use SCons' platform-exporter discovery to compile the exporter and generate its registration call in the custom editor.
- [x] Compile the host editor and exporter source in CI; the build log includes `platform/xbox360/export/export.cpp` and generated exporter registration.
- [x] Define the Xbox 360 preset as 32-bit PowerPC and hide desktop-only texture compression options.
- [x] Inherit Godot's resource export pipeline to create a sidecar PCK beside the XEX template.
- [ ] Finish the editor CI smoke test: correct the output binary path and verify both debug/release exports using mock XEX templates plus generated PCK files.
- [ ] Verify preset persistence, include/exclude filters, script export modes and custom template selection in automated project fixtures.
- [x] Parameterize the runtime build script and SCons packaging target for distinct debug/release XEX filenames; the current branch still needs fresh builds and artifact inspection.
- [ ] Independently build both debug and release templates with the pinned local toolchain and inspect their title metadata; this requires xsdk and the PowerPC compiler.
- [ ] Add a no-`.tpz` custom editor bundle that includes/configures the matching templates; keep a `.tpz` as an optional convenience package only.
- [ ] Wire export-preset title metadata into XEX packaging. **BLOCKED:** the pinned xsdk elf2xex.py embeds metadata during ELF-to-XEX conversion, while EditorExportPlatformPC exports from a prebuilt XEX template and has no linked ELF to pass back to elf2xex. Build-time title ID/name/version inputs are now validated; per-preset assignment needs an export architecture that builds/repackages an ELF for the selected preset.
- [ ] Add CI artifact manifests, checksums and a release packaging script for the editor plus templates.

## Stage 5 — deferred: compatibility, diagnostics and maintainability

Continue this stage alongside later integration only after the active engine-service and rendering milestones are stable.

- [x] Add host regression tests for platform helpers, software raster primitives, audio conversion and sidecar path handling.
- [x] Add host validation and PowerPC build workflows.
- [x] Build a feature-compatibility matrix mapping Godot 3.5 classes/properties to implemented, partial and unsupported behavior in FEATURES.md; keep its entries synchronized with source and tests.
- [ ] Add CI checks for formatting, patch idempotence, clean installation, source revision pinning and generated-file cleanliness.
- [ ] Add headless project-import/export fixtures for 2D, basic 3D, audio, input mappings, resource loading and script modes.
- [ ] Add host-side performance/memory regression benchmarks for the CPU rasterizers and texture caches.
- [ ] Remove stale scaffolding and duplicate packaging paths once the native editor workflow fully replaces the manual PCK helper.
- [ ] Document supported project settings, renderer limits, unsupported APIs and reproducible editor/runtime build commands.

## Completion criteria for this repository

The engine-services/rendering milestone is complete when a clean CI job installs the pinned sources, builds the PowerPC runtime, validates persistent `user://` storage and the supported filesystem/network/input/audio paths, exercises independent Viewports, and passes host reference fixtures for the documented 2D/3D feature matrix. Exporter/template distribution is a later milestone. Unsupported Godot features must be documented and rejected predictably rather than silently pretending to work.
