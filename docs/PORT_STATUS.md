# Port status — 18 December 2026

## What the repository contains

The package has two related deliverables:

1. `bootstrap/`: an xsdk-only title for checking GPU/display ownership, controller polling and frame presentation independently of Godot.
2. `godot-port/platform/xbox360/`: a Godot 3.5.3 SCons platform overlay with the OS singleton, controller adapter, audio driver, restricted software 2D canvas renderer, a first CPU 3D scene renderer and ELF-to-XEX packaging hook.

The OS layer mounts an XAM content package as `save:` during `initialize_core()`, exposes `save:/` through `OS::get_user_data_dir()` so Godot's `user://` paths resolve into the package, and flushes/unmounts it during `finalize_core()`. It uses the no-profile XAM save identity when no user is signed in. If mounting fails, it logs the XAM status and explicitly maps `user://` to `game:/` rather than inheriting Godot 3.5.3's base `.` path; the title-drive fallback is not claimed to be persistent. Unmount diagnostics inspect both the XAM close status and the independent `XsdkSave::flush_result`. Asynchronous mount/unmount waits use 30-second intervals and log continued pending operations. A host-tested state classifier distinguishes initial `ERROR_IO_PENDING` from repeated `ERROR_IO_INCOMPLETE` and terminal results; the OS retains the save object and does not abandon an overlapped operation while XAM may still own it. XAM save isolation depends on the executable's title ID; the template default `0x474F4432` is shared, so the exporter does not yet guarantee per-project save namespaces.

The Godot renderer is no longer a pure headless dummy path. `RasterizerXbox360` derives from `RasterizerDummy` for portions of storage and canvas plumbing, but replaces both the CanvasItem renderer and the scene renderer. `RasterizerCanvasXbox360` draws a subset of 2D commands; `RasterizerSceneXbox360` draws a subset of 3D mesh instances. The display has a 1280×720 CPU framebuffer and a CPU depth buffer; software Viewports allocate independent color/depth buffers and publish backing textures for sampling/compositing. The framebuffer is converted to the PowerPC/Xenos front-buffer byte order, uploaded through xsdk and presented. This is not a Xenos-accelerated renderer.

## OS service compatibility

`OS::move_to_trash()` returns `ERR_UNAVAILABLE` because FATX has no trash/recycle-bin service; permanent removal remains available through `DirAccess`. The platform reports `XSDK_HARDWARE_THREADS` directly for `OS::get_processor_count()`. The pinned xsdk constant and `sysconf(_SC_NPROCESSORS_ONLN)` both report six hardware threads (three cores with two hardware threads each), which is the value Godot's default thread-pool sizing consumes. This is an explicit platform contract, not a physical-core count.

The inherited Unix processor-count implementation is compatible with xsdk: both configured and online processor queries report six hardware threads. The Xbox OS layer maps the console language returned by xsdk_system_language() to Godot locale tags, with host coverage for all twelve languages. System-directory requests return an empty path because xsdk has no desktop Documents/Downloads folder service. XAM message boxes and text-input dialogs are asynchronous and frame-pumped; callbacks are deferred to the originating Godot object, and the frame loop continues presenting while XAM UI is open. Godot's data, config and cache roots resolve to the same title-scoped `user://` root (`save:/` when mounted, `game:/` as a nonpersistent fallback), avoiding the base OS `.` path.

Elapsed ticks use xsdk `CLOCK_MONOTONIC`, backed by the CPU timebase, rather than `KeQuerySystemTime`/`CLOCK_REALTIME`, which can step. Date/time calendar conversion is 64-bit and does not depend on PowerPC `time_t` width; `delay_usec()` uses xsdk `nanosleep()` to wait through the documented early kernel-tick boundary. The GPU clock is bridged to this monotonic epoch; the returned value is clamped across GPU reset and teardown. Host helper assertions cover timespec conversion, elapsed subtraction and monotonic clamping. This is source/helper validation, not runtime timing validation.

`OS::debug_break()` is overridden to log a request rather than raise a POSIX signal; the base Unix debugging signal handler is disabled by the pinned-source installer patch. This is diagnostic logging, not an interactive debugger break. The Xbox OS header's duplicated dialog method declarations have been removed; a host structural regression now asserts each dialog override is declared exactly once.

Synchronous stdin-backed dialogs have been replaced with frame-pumped XAM APIs. Both message-box and keyboard creation paths classify immediate success, pending completion and failure through the same host-tested helper; message-box button counts are validated before allocating XAM-owned pointer arrays. Message boxes and text input use persistent UTF-16 buffers and an XAM overlapped operation stored in the OS object. The main loop continues rendering while polling the overlapped result with timeout zero; callbacks are queued with call_deferred() only after resolving the original ObjectID through ObjectDB. XAM notification polling is initialized during OS core setup and `xsdk_system_ui_open()` is called once per frame before controller polling and rendering. Both Godot quit requests and the controller exit chord are deferred until the active dialog completes, preserving XAM access to the overlapped structure and its buffers. A pure host-tested lifecycle helper distinguishes an initial pending start, an incomplete poll, successful completion and cancellation/error, and verifies quit deferral while active. Host tests cover UTF-16 conversion and source wiring, but actual console XAM dialog behavior remains unvalidated by host CI.
Directory browsing now enumerates mounted xsdk roots (`game:/`, `cache:/`, `save:/`, `hdd:/`, `usb:/`, `dvd:/`, `mu:/`) by checking each with `stat()`; absent media and unmounted saves are omitted, while `game:/` remains the fallback. The host installer regression verifies the generated Xbox branch. FATX remains a restricted POSIX approximation, not a fully compatible Unix filesystem.

## Filesystem contract and remaining limits

FATX resource/user root containment now compares drive prefixes case-insensitively and treats slash/backslash as equivalent, matching the pinned xsdk resolver; `get_current_dir()` strips the matching root by prefix length rather than a case-sensitive replacement. Directory enumeration now checks each xsdk ANSI name as a single FATX component before passing it through Godot's UTF-8 decoder; empty, overlong, non-ASCII/control, or separator-containing names are skipped with a verbose diagnostic. This avoids displaying a filename string that the platform's own open path cannot address. The pinned xsdk path resolver accepts slash and backslash separators, drive-qualified roots, and dot/dot-dot normalization. Its internal resolved-path buffer is 549 bytes; the build patch additionally rejects FATX components and both initial and in-path drive names over 42 bytes, non-ASCII/control bytes, and empty drive prefixes before they reach the kernel ANSI_STRING interface. The installer patches Godot's backup-save path so the `.tmp` suffix is used only when it fits that component limit; otherwise a longer valid final name is written directly, without the temporary-file atomicity guarantee. FATX has no symlinks: link creation returns `ERR_UNAVAILABLE`, link queries resolve through `stat()`, and `read_link()` returns an empty string rather than invoking an unsupported POSIX `readlink()` path. Open-file removal/rename may fail with `EBUSY`; permissions are not general POSIX permissions; and timestamps have two-second granularity. The installer maps xsdk's `ENAMETOOLONG` and `EILSEQ` errors to Godot `ERR_FILE_BAD_PATH` for FileAccess opens and directory creation, changes, renames and removals. FileAccess handles both its early component guard and late `fopen()` failures from xsdk's aggregate resolved-path bound; each path-error return updates `last_error`, so `get_error()` stays consistent. The xsdk resolver validates the distinct drive-prefix branch as well as ordinary components. Directory enumeration validates each returned ANSI name as a single supported component before UTF-8 decoding and skips unsupported names with a verbose diagnostic. These limitations are documented rather than represented as full Unix filesystem compatibility.

The XAM content package name is constant (`godot_user_data`) and its isolation key is the XEX title ID. The current SCons template default ID is shared (`0x474F4432`); builds can set XBOX360_TITLE_ID to use a distinct ID per project-specific XEX template. Multiple exported projects using the same title ID may share save data. The editor exporter cannot set IDs per project because it selects an already-packaged XEX template.

## Controller input status

Four controller slots are polled through the pinned xsdk XAM input API. `ERROR_DEVICE_NOT_CONNECTED` is the only result treated as a physical disconnect; other XAM errors are logged once per distinct error code and preserve the previous state rather than synthesizing releases. The vibration timer is still serviced during transient read failures, preventing a duration-limited request from being held until the next successful input read. Host C++ tests cover poll-result classification, connection transitions and the axis-neutral contract: sticks reset to zero while released triggers reset to -1. Disconnect cleanup no longer leaves the trigger axes at a non-neutral midpoint. Actual hotplug, analog calibration, trigger response and vibration remain unvalidated without target runtime execution.

## Audio service status

The driver feeds xsdk's fixed 48 kHz, 256-sample PCM frames in stereo or 5.1. The source converts Godot's interleaved Q31 mix into xsdk's planar six-channel order. The worker now classifies frame-ready, no-free-slot timeout, unexpected error, device-closed and shutdown outcomes; it never runs the mixer or queues a frame when no valid frame pointer was returned, and it terminates on an unexpectedly closed queue rather than spinning. Timeout/error diagnostics exclude shutdown. Open failures and close failures from sample-allocation rollback, worker-creation rollback and normal finish are logged with their NTSTATUS and lifecycle context. Shutdown sets the worker exit flag, closes the xsdk client to wake a blocked frame wait, and joins the worker before freeing its sample buffer. A worker already mixing a frame checks the exit flag before conversion and queue submission. The pinned-xsdk build patch adds a registration generation token to reject late callbacks after close/reopen and drains callbacks already in flight before close returns; the persistent xsdk ring is not freed at close.

Host tests cover Q31/channel mapping and wait-state classification. The pinned-xsdk callback-generation/drain patcher is also applied to a host pthread fixture, then compiled and executed. The fixture executes the patched callback with an initially empty queue, consumes a queued frame, verifies sustained post-drain callbacks increment xsdk's silent-frame counter, closes while idle, reopens with reset counters, rejects stale callbacks and proves close waits for an in-flight callback to drain. This does not compile the PowerPC xsdk runtime or verify physical XAudio output; Godot's complete AudioServer worker and XAudio hardware integration remain separate validation boundaries.

## Renderer feature slice

### CanvasItem blend-mode dispatch

The CPU CanvasItem renderer resolves the effective material owner and parses the shader render-mode statement only for canvas_item shaders. It dispatches the six pinned Godot blend choices: mix, add, subtract, multiply, premultiplied alpha and disabled. The software canvas applies each mode to its current color buffer. Transparent render targets carry their transparency flag into the blend path; disabled blending on an opaque target falls back to mix, matching the pinned GLES3 state selection. Unknown shader types and absent/unknown render-mode tokens default to mix. Host fixtures cover parser token boundaries/comments and pixel results for the modes and transparent-target alpha behavior.

This does not execute CanvasItem shader programs or evaluate custom material parameters. Canvas lights, particles, screen-copy effects, normal maps, antialiasing and polygon skinning remain unsupported and are diagnosed separately.


Implemented in source:

- Solid rectangles transformed by item transforms.
- Lines and filled circles.
- Godot-triangulated polygons and indexed or sequential triangle-array commands, plus triangle-strip polyline fills.
- Per-vertex colour interpolation for supported triangle commands and gradient line segments.
- Textured rectangles (including per-fragment `CANVAS_RECT_CLIP_UV` source-region clamping), nine-patches (Godot's default scaling mode plus fixed mode, stretch/tile/tile-fit per axis, optional center omission) and textured primitive/polygon triangles using CPU nearest or bilinear sampling according to `TEXTURE_FLAG_FILTER`, including region, flip, transpose, tile, repeat and mirrored-repeat flags. Both triangles of a textured CanvasItem quad receive identical filter, repeat and clip settings.
- Image-backed public texture dimensions for 2D texture resources, despite reusing Godot's dummy storage implementation for the underlying CPU image retention.
- Basic clip rectangles and straight-alpha source-over blending.
- Unindexed triangle-array commands consume sequential vertex triples; Godot-triangulated polygons consume their index list.
- xsdk GPU/display ownership and front-buffer presentation.


All 12 pinned Godot 3.5.3 CanvasItem command enum values have explicit dispatch cases. `TYPE_PARTICLES` is explicitly unsupported; unknown future enum values are caught by the default branch. Unsupported command types are logged once per renderer instance. Canvas lights, CanvasItem materials/shaders, normal maps, antialiased edges and polygon skinning are also logged when encountered; these diagnostics do not implement those features.
### Basic 3D scene rendering implemented in source

- A custom `RasterizerSceneXbox360` is wired into Godot's `Rasterizer::get_scene()` path; 3D is enabled in the platform feature profile.
- `MeshInstance` surfaces using indexed or unindexed triangles, triangle strips and triangle fans.
- Godot 3.5 surface arrays for positions, normals, vertex colours, UV0 and indices; compressed mesh arrays are expanded by `VisualServer::mesh_surface_get_arrays` before rasterization.
- Model/view transforms, inverse-transpose normal transforms, perspective/orthographic projection, near/far clipping, viewport clipping and a per-pixel z-buffer.
- Perspective-correct interpolation for depth, vertex colour and UV; RGBA8 albedo sampling with nearest or bilinear CPU filtering according to `TEXTURE_FLAG_FILTER`, plus repeat/clamp/mirrored-repeat selection for 3D material textures.
- `SpatialMaterial` albedo colour and albedo texture parameters. Material resolution respects instance override, per-instance surface material and mesh-surface material precedence; converted RGBA8 images are cached across frames with texture-revision invalidation, 120-frame inactivity pruning and a 16 MiB LRU target per renderer; one active texture larger than the target may temporarily exceed it. Conversion operates on an image copy so the retained resource is not mutated.
- Lazy per-surface caching of model/view positions, inverse-transpose normals and lit vertex colours for reused mesh indices, avoiding repeated per-triangle transform and lighting calculations.
- Approximate transparent triangle sorting back-to-front after opaque geometry. Blended fragments retain depth testing against opaque geometry but do not write depth; sorting by average triangle depth is not sufficient for intersecting or cyclically overlapping transparent surfaces.
- The framebuffer is initialized opaque black once. Per-frame colour clearing follows Godot's render-target clear mode (including `NEVER`), and each 3D scene pass clears depth once.
- Directional, omni and spot diffuse lighting using colour, energy, range, attenuation, spot cone and cull masks, plus environment ambient colour/energy and solid colour backgrounds.
- CPU host tests cover triangle fill, depth ordering, perspective/orthographic interpolation, shared-edge coverage, alpha-zero depth rejection, translucent blending and texture wrap/clamp.
- A desktop reference scene at `godot-demo/scenes/Basic3D.tscn` uses a rotating cube and sphere with a directional light.

### Not implemented or not yet compatible

- Xenos GPU-accelerated draws, shader translation or GLES; the 3D renderer is CPU-only.
- Shadow maps, shadow receiving, reflection/GI probes, sky rendering, fog, SSAO, SSR, DOF, glow, non-default tonemapping, color adjustment and physical material response/PBR remain unsupported. Enabled shadow requests are detected from light state; enabled fog/post-processing/tonemapping/color-adjustment requests are reported once per effect category; sky requests are also reported. Backface culling and per-material front/back/disabled cull modes are implemented from comment-aware shader `render_mode` tokens using the pinned GLES3 clockwise-front convention.
- Custom spatial shaders, shader uniforms, normal maps, specular/metallic/roughness workflows, emission, UV2/lightmaps, triplanar/detail textures, texture mipmaps, anisotropic filtering and sRGB-to-linear conversion.
- Skeletal deformation, blend shapes, particles, immediate geometry, LOD and proper material-overlay/next-pass rendering remain unsupported; immediate geometry, 3D particles, GI probes and lightmap captures are now explicitly reported when encountered. MultiMesh storage renders 2D CanvasItem instances and 3D `MultiMeshInstance` geometry through the CPU scene path, including per-instance transforms/colors and visible-instance limits. Physics interpolation and custom-data shader semantics remain unsupported.
- Exact transparent-object sorting for intersecting/cyclic geometry, per-object sorting semantics, and alpha-scissor modes. The current back-to-front average-depth triangle sort is only an approximation.
- Advanced render-target behavior remains unsupported: external XR textures, depth texture export, MSAA/FXAA/debanding/sharpening and some update/flag semantics. Enabled requests are reported once per category. Software targets are bounded to 4096 per side and a 16 MiB combined color/depth allocation budget; invalid dimensions, budget overflow and allocation failures are diagnosed. Repeated same-size requests retain existing buffers. Independent software color/depth targets, backing ViewportTextures, on-demand-use tracking and screen compositing are implemented in source.
- High polygon throughput and hardware performance profiling; the CPU path is intended for simple scenes and bring-up only. Vertex transforms are cached per used vertex and converted textures are cached with a memory budget, but there are no Xbox 360 frame-time measurements.
- CanvasItem 2D Mesh and MultiMesh triangle surfaces/instances now render from CPU storage, including visible-instance limits, instance transforms and colors. CanvasItem particles, material shaders, advanced blend modes, screen-copy effects, mipmapping, anisotropic filtering and sRGB-to-linear conversion remain unsupported; mirrored-repeat sampling is implemented. Region, flip, transpose, clip-UV, tile, repeat, nearest and bilinear paths are implemented.
- Arbitrary polygon triangulation inside this renderer, per-vertex colour interpolation on every CanvasItem command, and mipmapped, anisotropic and sRGB-to-linear texture modes.
- Host-editor build and end-to-end validation of the new native Xbox 360 `EditorExportPlatform`; its source is now present and auto-discovered by Godot's SCons exporter scan.

This is enough to attempt simple 2D and basic 3D scenes, not enough to claim broad Godot compatibility or production readiness.

## Platform files

- `platform_config.h`: supplies the libc compatibility headers needed by Godot core and maps `lstat` to `stat` because FATX does not expose POSIX symbolic links; no GLES headers are defined because rendering is CPU-based.
- `detect.py`: enables the graphical platform when xsdk and the PowerPC toolchain exist; configures the cross-compiler, enables Godot 3D code and avoids Godot's dedicated-server build define.
- `SCsub`: builds the engine executable and packages an XEX using xsdk's `elf2xex.py`.
- `godot_xbox360.cpp` and `sidecar_path.h`: Godot entry point and bounded derivation of the sidecar PCK path from XAM's loaded XEX image path.
- `os_xbox360.*`: OS singleton layered on `OS_Unix` core services, XAM content-save lifecycle for `user://`, monotonic CPU/GPU tick bridging, XAM time-zone offset, four-controller event translation, Windows-XInput-compatible 10-count stick/trigger center deadzones, inverted Y axes, linear triggers and XAM vibration output and main loop. InputMap retains responsibility for action deadzones. Controller connection/disconnection transitions are isolated in a host-tested helper.
- `timer_helpers.h`: overflow-safe GPU-clock conversion, monotonic timespec conversion/epoch clamping, and testable Windows/XAM time-zone bias conversion. `tests/test_timer_helpers.cpp` executes those pure conversions with strict host compiler warnings, including dates on both sides of the Unix epoch and beyond the 2038 boundary.
- `audio_driver_xsdk.*`: asynchronous 48 kHz audio output using xsdk's audio queue, with reinitialization cleanup and shutdown queue statistics.
- `audio_frame_converter.h`: unit-testable Q31-to-planar-float and controller-axis conversion. Godot 5.1 output uses three stereo-pair buffers (six interleaved channels); the adapter maps those indices into xsdk's six planar slots. Host tests validate conversion layout, not physical speaker routing.
- `software_canvas.h`, `software_3d.h`, `rasterizer_xbox360.*`: the CPU CanvasItem and basic mesh rasterizers, texture/material/light storage and xsdk display presenter.

## Export workflow

The SCons XEX packaging step validates build-time metadata before invoking the pinned xsdk `elf2xex.py`: the ID must be exactly eight hexadecimal digits, the title name must be non-empty and printable, and the version components must fit xsdk's 4/4/16/8-bit `major.minor.build.fix` fields. The build script passes these values into SCons and tracks the validator as a packaging dependency. Per-preset metadata at editor export time is blocked by the XEX template boundary: `elf2xex.py` consumes a linked ELF, whereas the editor exporter selects a prebuilt XEX template and has no ELF to repackage.

The overlay includes `platform/xbox360/export/export.cpp`, a native `EditorExportPlatformPC` subclass registered by Godot 3.5.3's existing SCons exporter discovery. It exposes an **Xbox 360** preset, fixes the target to 32-bit PowerPC, disables desktop block-compressed texture imports, accepts custom debug/release XEX templates (or installed `xbox360_debug.xex` / `xbox360_release.xex` templates), and delegates resource filtering/pack creation to Godot's standard exporter. The standard PC export path writes a sidecar PCK using the chosen XEX output basename.

The runtime now derives the sidecar path from XAM's loaded image path, replacing the XEX extension with `.pck`. This matches Godot's standard exporter output even when the user chooses a project-specific XEX filename. The bounded path conversion is covered by C++ host tests.

The exporter source is present and the SCons overlay includes its registration hook, but a pinned host-editor build and end-to-end export smoke test have not been independently repeated for the current PR head. The existing editor exporter selects prebuilt debug/release XEX templates and delegates project resource/PCK generation to Godot's PC exporter. `scripts/export_and_package.sh` remains a legacy manual helper until the editor workflow has been validated.

## Networking and TLS service status

Godot's POSIX TCP/UDP, poll/select and DNS adapters are included with Xbox-specific IPv4 restrictions. The upstream nonblocking fcntl path is supported by xsdk (`F_GETFL`/`F_SETFL` map to XAM `FIONBIO`); `F_GETFD`/`F_SETFD` return success as no-ops because there are no child executables. `SO_BROADCAST`, `TCP_NODELAY`, `SO_REUSEADDR` and xsdk's send/receive timeout wrappers remain supported. The pinned xsdk default zero-valued network limits defer to XAM defaults (32 stream sockets, 8 datagram sockets, 16 KiB receive/send buffers). DNS accepts only Godot `TYPE_IPV4` and `TYPE_ANY` requests and uses `AF_INET` hints; unsupported address-type values are rejected. xsdk has no IPv6, multicast group support or System Link transport. `SO_REUSEPORT` is a thread-safe one-time verbose no-op (not aliased to `SO_REUSEADDR`), datagram destination addresses are validated as IPv4 before `sendto()`, and the ioctl-based available-byte query returns -1. On `POLLERR`, the patched adapter reads xsdk's `SO_ERROR` value (generic `EIO` after XAM marks the socket failed) into `errno` before Godot's existing mapper runs. On `POLLNVAL`, it sets `errno = EBADF` and returns `FAILED`; xsdk reports invalid descriptors through `revents` with a positive poll result, so checking only `ret < 0` would be insufficient. Mbed TLS per-socket waits are patched to use xsdk `poll()` on one descriptor, avoiding its library-level `FD_SETSIZE`-bound `select()` path. Finite timeouts retain a monotonic deadline across interrupted waits and poll's signed-millisecond upper bound. The two Mbed TLS APIs keep their own infinite sentinels (`UINT32_MAX` for net_poll, zero for recv_timeout), so `UINT32_MAX` remains a valid long finite receive timeout. xsdk reserves 232 socket slots, but each `poll()` call is limited to 64 descriptors by XAM's `WSA_FD_SET` capacity (overflow returns `EINVAL`); `select()` is limited to the first 29 socket descriptors. Empty `poll()`/`select()` sets with an infinite timeout return `EINVAL` rather than sleeping indefinitely. The single `eth0` interface may have a null address while XAM is still configuring the network, and the Godot source retains its null check.

The Godot mbedTLS module is enabled in the platform detector. Its entropy source is patched from `/dev/urandom` to xsdk `getentropy()`, using a chunk helper for the 256-byte per-call maximum. Both pinned Mbed TLS POSIX source guards are patched to explicitly accept the Xbox build define. The current pinned PowerPC build and TLS/DTLS handshake behavior have not been verified in this session.

## xsdk Unix compatibility patch

`scripts/patch_godot_xbox360.py` is run by the installer against the pinned Godot 3.5.3 checkout. It changes the top-level `drivers/SCsub` to omit GLES2/GLES3 and GL-context sources for this CPU-renderer target, and changes `drivers/unix/SCsub` to compile the Unix filesystem/directory/OS/thread files plus the IPv4-guarded POSIX socket and IP/DNS adapter (omitting only syslog). It disables optional pthread thread naming (`PTHREAD_NO_RENAME`), guards socket cleanup with `NO_NETWORK`, and supplies Xbox-only unavailable stubs for inherited desktop process creation/termination/waiting, POSIX signal registration and dynamic-library loading. The inherited process-ID query is intentionally retained: pinned xsdk `src/exit.c` reports the single title process as `TITLE_PID = 1` from `getpid()`. Godot child-process `kill()` remains unavailable because xsdk's `kill(1, signal)` terminates the entire title. The Xbox OS layer provides its own process overrides; the base Unix stubs keep the inherited vtable linkable without pretending those desktop services exist. `platform_config.h` avoids xsdk newlib's `<malloc.h>` because its vector allocation declarations conflict with later C++ standard-library C linkage. The patch checks expected source fragments, fails rather than silently patching an unknown Godot revision, and is idempotent.

## PowerPC build automation

`The reproducible local target build entry point is `scripts/build_godot_port.sh`. It preserves the pinned source revisions, rebuilds the patched xsdk archive, checks the PowerPC compiler target, invokes SCons and verifies the requested XEX path. This session did not execute that build, so the current branch head is not marked target-build verified.

## Remaining code and CI work — engine services and rendering first

1. Validate the new XAM `save:` mount, `user://` mapping and flush/unmount path in the pinned PowerPC build; add host-side lifecycle/path checks.
2. Complete filesystem path/directory semantics against xsdk's POSIX/FATX capabilities.
3. Re-enable the compatible Godot POSIX network sources, add required-symbol link probes and explicitly scope out IPv6/System Link gaps.
4. Finalize stick dead-zone/trigger normalization policy and add host state-transition tests; four-controller polling, disconnect cleanup and XAM vibration mapping are now implemented in source.
5. Extend audio channel fixtures and recovery policy; audio reinitialization cleanup, queue/underrun statistics, close-wakes-worker shutdown and callback-generation/drain protection are implemented in source.
6. Add independent Viewport/render-target storage and ViewportTexture support, including resize and clear/update modes.
7. Complete common CanvasItem command/material/filter/font behavior and add host reference-image fixtures.
8. Expand 3D geometry/material/transparency support, then environment/shadow/probe effects; design the Xenos GPU backend and shader/resource lifecycle.
9. Add a feature matrix, import/render fixtures, patch/idempotence checks and host memory/performance benchmarks.

### Deferred until engine services and rendering are stable

- Complete the host-editor export smoke test, debug/release template artifacts, editor bundle and release packaging. Build-time title metadata validation is implemented; per-preset metadata is blocked by the prebuilt-XEX/ELF boundary described above.
- Verify preset persistence, filters, script export modes and custom template selection with export fixtures.

## Validation performed here

- Host-suite entry point: `bash scripts/run_host_tests.sh`; the current PR head has not had this suite rerun in this session.

- Python structural checks for the platform detector, build scripts and source wiring, including rejection of compilers with the wrong target triple.
- C++ host unit tests for the software pixel canvas, PowerPC front-buffer word conversion and audio/controller conversion helpers.
- Shell syntax checks for the build/install/package scripts.
- AddressSanitizer and UndefinedBehaviorSanitizer runs for the host-side software 2D canvas, 3D rasterizer and audio/controller helper tests.
- ZIP integrity validation at packaging time.

A separate host-only 1280×720 perspective-textured-quad microbenchmark is included at `tests/bench_software_3d.cpp`; on the host used for this package, the earlier 0.5.0 rasterizer measured about 30–31 FPS and the optimized 0.5.1 rasterizer about 48–55 FPS on that synthetic test (about 40% lower frame time). These figures are not a Godot frame rate and must not be interpreted as Xbox 360 performance.

The current repository revision has not been independently built or tested in this session. The new CanvasItem blend-mode fixtures and XEX metadata validation tests are committed but unexecuted here. Run the host suite, build with the pinned PowerPC toolchain, exercise the host editor exporter and then validate the resulting XEX on compatible hardware. No host compile or cross-build success is inferred from older repository history.
