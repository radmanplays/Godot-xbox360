# Godot Xbox 360 + xsdk development kit

**Status: experimental Godot 3.5.3 Xbox 360 runtime port with a CPU 2D canvas, CPU-prepared 3D scene path and a limited Xenos GPU raster path for opaque untextured triangles. The source includes the native editor exporter, platform services and host regression fixtures. The current branch still requires a fresh pinned PowerPC build, a host-editor export smoke test and console validation; no hardware validation is claimed.**

The platform overlay includes a Godot entry point, `OS_Xbox360`, Xbox controller input, xsdk audio output, a CPU software 2D CanvasItem renderer, a CPU-prepared 3D mesh path with an experimental Xenos triangle raster backend, and SCons-to-XEX packaging. For eligible opaque, untextured 3D scenes, CPU-prepared vertices are submitted to the Xenos command processor for triangle rasterization and depth testing; scenes using textures, transparency, custom shaders, post-processing, render targets or visible CanvasItems still use the software path. The CPU reference draw still runs on the same frame, so the picture on screen comes from the CPU path and this is not a performance optimization. This is not a full GPU renderer rewrite. One console run has now happened and it was much too slow to use (see "Status on real hardware"). The 3D path supports indexed and unindexed triangles/strips/fans, a depth buffer, near/far clipping, perspective-correct interpolation, vertex colours/normals, tangent-space SpatialMaterial normal maps (vertex-lit approximation using `texture_normal`/`normal_scale`), albedo colours/textures, alpha-scissor cutouts, emission add/multiply, approximate Blinn-Phong specular/roughness and directional/omni/spot diffuse lights. It also applies CPU blend shapes, approximate metallic shading, `flags_unshaded`, bounded next-pass/material-overlay passes, basic CPU particle simulation, immediate geometry, depth/height fog with sun scattering, tone mapping, colour adjustment, approximate screen-space reflections and screen-space approximations for SSAO, depth of field and glow with reusable scratch buffers. Render-target textures use a compact FXAA publication filter. Both 2D and 3D paths use CPU mipmap/trilinear sampling with anisotropic LOD approximation and sRGB-aware filtering. The software renderer uploads its CPU framebuffer to xsdk's 720p display surface.

This is a restricted compatibility slice, not a full Godot renderer. At this integration stage the CPU software scene rasterizer still runs for reference/fallback even when an eligible frame is submitted to Xenos, so this path is not yet a performance optimization and no speedup is claimed. A later command-buffer/preflight stage is required before CPU rasterization can safely be skipped on GPU-eligible frames. It is not a complete graphical export template. It does not provide GLES or full GPU renderer parity: the experimental Xenos path only rasterizes supported opaque untextured triangle frames, while transforms, clipping and vertex lighting remain CPU-side; GPU texture sampling, custom shader compilation/execution and 2D/viewport rendering remain unsupported. It also does not provide full PBR materials, shadows, full particle features (curves/ramps, turbulence, collisions, trails, sub-emitters), reflection/GI probes, depth texture export, automatic mesh LOD generation (a CPU distance-threshold selector helper is implemented), a linear-light 3D shading pipeline, or all CanvasItem features. CPU 2x/4x multisample Viewport targets are implemented in source for 3D scene passes; the 2D canvas and the main screen stay single-sampled. The CPU renderer retains Godot shader source for limited material metadata (including 3D cull mode) but does not compile or execute shader programs. The CPU canvas explicitly dispatches the supported CanvasItem drawing commands, including textured-rectangle glyph atlas output used by pinned BitmapFont/DynamicFont implementations. Basic CPU particles render through shared storage (scene draw passes and CanvasItem textured quads); full particle features and shader process materials remain open. CanvasItemMaterial blend-mode metadata is dispatched for mix, add, subtract, multiply, premultiplied-alpha and disabled modes. 2D Light2D Add/Subtract/Mix passes are rendered in the CPU canvas using light texture, colour, energy, transform/scale/offset, z range and item mask, with CanvasModulate applied to the base pass and dynamically sized per-item light contexts (no fixed 16-light cap); CanvasItem `unshaded`/`light_only` render modes are parsed. CanvasLightMode::MASK uses Godot's `light_masked` item exclusion (the base pass is suppressed for masked items); canvas-light shadows/occluders, normal maps, screen-reading shaders and full particle features remain unsupported; CanvasItem shader pixel execution/custom parameters and light shadows/occluders remain unsupported and are reported. Textured/skinned polygon outlines and 2D skeleton polygon skinning are implemented; the outline uses vertex colours and does not sample the polygon texture. Antialiased triangle-strip polylines draw their submitted strip geometry like pinned non-overlay GLES3. Antialiased CanvasItem lines and connected/closed polylines use distance-based coverage; joins draw one union coverage value so vertices are not blended twice. Antialiased polygons fill first, then draw a vertex-colour coverage-based outline. Texture rectangles support per-fragment UV clipping, source regions, flips, transpose, tile sampling, repeat and mirrored-repeat addressing, and nearest/bilinear/trilinear mip filtering. Both texture caches generate mip chains and honor `TEXTURE_FLAG_MIPMAPS`, `TEXTURE_FLAG_ANISOTROPIC_FILTER` and `TEXTURE_FLAG_CONVERT_TO_LINEAR` through the shared sRGB-aware sampler. Nine-patches honor Godot's default scaling mode and per-axis stretch/tile/tile-fit. CPU 2D/3D MultiMesh instances and Godot 3.5.3 shared MultiMesh physics interpolation are wired for transforms, instance colors and custom data; the 2D transform path is linear-only. Independent software Viewport render targets are implemented. These remain limited by CPU rasterization and incomplete target/material flags. Transparency uses a stable farthest-vertex-depth triangle order, which is still not exact for intersecting or cyclic surfaces. Panorama and CPU-generated `ProceduralSky` panoramas render as an equirectangular `ENV_BG_SKY` background with FOV, orientation and energy. Linear RGBE9995 sky data is sRGB-encoded into the RGBA8 cache (values above 1 clamp), and energy is applied in linear light. Ambient sky contribution uses a cached constant solid-angle panorama average mixed with ambient colour, not a directional irradiance map; sky radiance/irradiance/reflection maps remain unsupported. CPU auto exposure averages max linear RGB with 60 Hz-assumed temporal adaptation and RGBA8-clamped input; height fog reconstructs world height from depth/projection and transparent transmission runs in display colour space. Per-fragment normal mapping, full PBR response, shadow maps, reflection/GI, sky radiance/irradiance/reflection maps, fog ramps/gradient textures, automatic mesh LOD generation (CPU distance-threshold selector helper implemented), linear-light 3D shading, shaders and full particle features remain incomplete or unsupported. CPU SSR, fog sun scattering, render-target FXAA, basic particles and immediate geometry are implemented in source. CPU blend shapes, approximate metallic shading, material next passes/overlays and approximate SSAO/DOF/glow are implemented in source. The current normal-map path samples tangents at vertices and is not fragment-level normal interpolation. Host validation passes for the current PR head. The pinned PowerPC template build and host editor/exporter validation are still in progress; no Xbox 360 hardware/runtime validation is claimed. A native Godot 3.5.3 editor Export Platform and Xbox 360 preset are now included in the overlay. It uses standard Godot export-template selection and emits an XEX plus a sidecar PCK; the editor-side exporter still needs a host-editor build and end-to-end export test.

## Contents

- `bootstrap/`: standalone xsdk display/controller smoke-test title.
- `godot-port/platform/xbox360/`: Godot 3.5 platform source overlay, including a native editor Export Platform.
- `godot-demo/`: desktop reference project with 2D input, a rotating basic 3D scene and a headless self-test showcase for 2D, 3D, particles, input and audio.
- `scripts/get_godot_source.sh`: clones the pinned Godot 3.5.3 source revision.
- `scripts/setup.sh`: one-command clean-checkout preflight/install/build entry point with dependency and pin checks.
- `scripts/ci_checks.sh`: CI syntax/format/pin/generated-file checks plus the host regression suite.
- `scripts/run_host_tests.sh`: runs the host-side unit and structural test suite.
- `scripts/package_release.py` and `scripts/install_editor_bundle.sh`: build and install a versioned no-`.tpz` editor/template bundle with manifests and checksums.
- `scripts/inspect_pck.py` and `scripts/xex_metadata.py`: inspect PCK entries and synthetic XEX metadata fixtures.
- `scripts/run_benchmarks.sh`: builds and runs the host CPU 2D/3D microbenchmarks.
- `scripts/install_godot_port.sh`: copies the platform folder into a Godot source checkout, checks its revision and applies the xsdk compatibility patch to Godot's driver selection, Unix services and desktop-only `OS_Unix` hooks.
- `scripts/build_godot_port.sh`: invokes SCons and packages the runtime ELF into XEX.
- `scripts/package_game.sh`: copies a Godot PCK beside the XEX using the runtime's default pack name.
- `scripts/export_and_package.sh`: exports a PCK with an existing Godot editor preset, then bundles it beside the Xbox 360 runtime.
- `.github/workflows/powerpc-build.yml`: pinned CI build of xsdk's PowerPC toolchain, xsdk runtime library and the Godot 3.5.3 Xbox 360 XEX.
- `.github/workflows/editor-export-validation.yml`: builds the custom Godot 3.5.3 host editor, checks the Xbox 360 exporter symbol and runs the export smoke test in a second job.
- `.github/workflows/nightly-editor.yml`: nightly builds of the custom editor for Windows, Linux and macOS, published to the `nightly` GitHub release.
- `tests/`: host-side checks, including C++ unit tests for audio conversion and software 2D/3D raster primitives, plus a host-only 720p software 3D microbenchmark.
- `docs/PORT_STATUS.md`: implementation status, supported features and remaining target-validation blockers.

Run the 720p host microbenchmarks with:

```sh
bash scripts/run_benchmarks.sh 10
```

Or build the original 3D benchmark directly: `c++ -std=c++11 -O3 -DNDEBUG -I godot-port/platform/xbox360 tests/bench_software_3d.cpp -o /tmp/bench_software_3d && /tmp/bench_software_3d 10`.

This measures only the standalone CPU triangle rasterizer; it does not exercise Godot scene traversal, the PowerPC compiler, Xenos upload/presentation or console hardware.

## Filesystem and directory browsing

FATX root-prefix comparisons in Godot's Unix directory layer are case-insensitive and normalize slash/backslash, matching the xsdk resolver. The Xbox directory browser enumerates mounted xsdk roots (`game:/`, `cache:/`, `save:/`, HDD, USB, DVD and memory unit) using `stat()` rather than exposing Unix `/` and `$HOME`. Absent media and an unmounted save are omitted; `game:/` remains the fallback. FATX still differs from a full POSIX filesystem: it has no symlinks, a 42-byte component limit, restricted permissions and 2-second timestamp granularity. The build-patched xsdk path resolver validates ordinary components and drive prefixes, rejecting overlong, non-ASCII/control and empty drive names before creating ANSI_STRING kernel paths; Godot's FileAccess and DirAccess map the resulting `ENAMETOOLONG`/`EILSEQ` failures to `ERR_FILE_BAD_PATH`, including failures reported after full path resolution during `fopen()`. Directory enumeration filters unsupported ANSI names before UTF-8 decoding. Use printable ASCII filenames.

## User data storage

When XAM successfully mounts the per-title content package, Godot's `user://` root is `save:/` and is flushed/unmounted during OS core finalization. `OS::is_userfs_persistent()` reports that actual mount state. If mounting fails, the root is explicitly `game:/` (the title-content drive); this fallback is not guaranteed to persist user data. The selection is covered by a host-side helper test. Host tests and a PowerPC cross-build do not validate actual XAM save read-back.

The pinned xsdk path layer accepts slash/backslash and drive-qualified paths, but FATX limits filename components to 42 characters and has no symbolic links. Godot's optional `.tmp` backup-save suffix is skipped when it would exceed the FATX limit; those longer valid filenames are written directly and do not get the temp-file atomicity guarantee. Open-file rename/removal may fail with `EBUSY`, permission bits are not full POSIX permissions, and file times have two-second granularity. The XAM save package is keyed by the XEX title ID; the template default is `0x474F4432`, so independently saved titles need distinct IDs. Set `XBOX360_TITLE_ID`, `XBOX360_TITLE_NAME` and `XBOX360_TITLE_VERSION` when building each project-specific XEX template. The build script validates the 8-digit hexadecimal ID and the version component widths used by the pinned xsdk packer. The native editor exporter also patches the copied XEX template with each preset's `xbox360/title_id`, `xbox360/title_name` and `xbox360/title_version`, rebuilds the title database and page/header digests, and isolates XAM save namespaces per project. Host fixture tests pass; a pinned host-editor export and console save test remain required.

## XAM dialogs

Godot message boxes and text input are bridged to xsdk's asynchronous XAM UI APIs. The OS keeps the overlapped state and UTF-16 buffers alive while the frame loop continues rendering, then dispatches the result to the original callback object using Godot's deferred-call mechanism. Exit requests are deferred while an XAM dialog is active, preventing the OS from releasing buffers still owned by XAM. Host tests cover UTF-16 conversion and source wiring; actual XAM UI behavior, cancellation and Guide interaction are not runtime-validated.

## Networking and TLS

The port includes Godot's POSIX TCP/UDP/DNS adapter with IPv4-only addressing. xsdk's zero-valued network-limit configuration selects XAM defaults (32 stream sockets, 8 datagram sockets, and 16 KiB send/receive buffers). The Godot mbedTLS module is enabled in the platform detector and its entropy source is adapted to xsdk's cryptographic `getentropy()` API, which accepts up to 256 bytes per call. The entropy helper chunks larger requests. The adapter has host source/fixture coverage, but the current pinned PowerPC TLS build and real TLS handshakes still require independent verification. IPv6, multicast groups and System Link remain unsupported; the inherited nonblocking socket adapter uses xsdk `O_NONBLOCK`/`FIONBIO`, while close-on-exec descriptor flags are harmless no-ops because the title has no child executables; datagram sends reject unsupported destination addresses before passing a sockaddr to xsdk. xsdk reserves 232 socket slots, but one `poll()` call is limited to 64 descriptors by XAM's fixed `WSA_FD_SET` capacity; `select()` reaches only the first 29 socket descriptors. Empty `poll()`/`select()` sets cannot be used for an infinite sleep (they return `EINVAL`). Mbed TLS per-socket waits use xsdk `poll()` rather than the library's `FD_SETSIZE`-limited `select()` path. Finite waits retain their monotonic deadline across interrupts and long poll intervals; net_poll and recv_timeout retain their distinct infinite-timeout values. Invalid socket descriptors reported through xsdk `POLLNVAL` become `EBADF` instead of false readiness.

## Supported source baseline

The overlay is written against **Godot 3.5.3-stable**, commit `6c814135b69d4e703956bacc2073b4b179ff5a00`. Godot 3.5 is end-of-life; it is retained here because the earlier scaffold selected the 3.5 platform architecture and Homebrodot has a 3.5 console-port reference. It is not a claim that Godot 3.5.3 has an Xbox 360 port upstream.

## Requirements

- Linux or WSL2 (Debian recommended).
- A Godot 3.5.3 source checkout and host-side SCons/Python build dependencies.
- xsdk and its GCC 15.3 `powerpc-xsdk-elf` toolchain installed separately as described by its upstream guide.
- A compatible Xbox 360 homebrew development setup to run unsigned XEX files.

This repository does not include Godot source, xsdk, the compiler toolchain, console firmware, keys or proprietary SDK components.

## Quick clean-checkout setup

```bash
export XSDK_ROOT="$HOME/xsdk"
export XSDK_TOOLCHAIN="$HOME/xsdk-gcc"
bash scripts/setup.sh --check   # check tools, pinned revisions and missing prerequisites
bash scripts/setup.sh --build   # clone/validate Godot, install overlay, build bootstrap + XEX
```

If Godot source already exists, pass `--source-dir /path/to/godot-3.5.3` or set `GODOT_SOURCE`. The script fails with an explicit message when SCons, make, the xsdk library/packager or the `powerpc-xsdk-elf` toolchain is missing.

## 1. Build xsdk first

Follow the upstream instructions exactly:

<https://github.com/xenosworks/xsdk/blob/main/docs/GETTING_STARTED.md>

Example environment paths used below:

```bash
export XSDK_ROOT="$HOME/xsdk"
export XSDK_TOOLCHAIN="$HOME/xsdk-gcc"
```

## 2. Build the standalone SDK bootstrap

```bash
bash scripts/build_bootstrap.sh
```

Expected output:

```text
bootstrap/build/godot_xbox360_bootstrap.xex
```

This smoke test clears the display and changes its solid color with A/B/X/Y. Back exits. It is not Godot.

## 3. Get the pinned Godot source

```bash
bash scripts/get_godot_source.sh "$PWD/godot-3.5.3"
```

## 4. Install the Godot platform overlay

```bash
export GODOT_SOURCE="$PWD/godot-3.5.3"
bash scripts/install_godot_port.sh
```

This adds `platform/xbox360` to that Godot checkout. It refuses to overwrite an existing folder.

## 5. Install-time xsdk compatibility patch

The installer runs `scripts/patch_godot_xbox360.py` against the pinned Godot 3.5.3 tree. The patch excludes GLES2/GLES3 and GL-context sources for the CPU renderer, selects required Unix filesystem/directory/OS/thread sources plus IPv4 TCP/UDP and DNS adapters (excluding syslog), enables the Godot mbedTLS module with an xsdk `getentropy()` entropy adapter, disables optional pthread thread naming, and provides Xbox-only stubs for desktop process/signal and dynamic-library services. The inherited process ID is xsdk's single-title `getpid()` value (1); child-process launch and kill stay unavailable so a Godot process API call cannot terminate the title. It guards socket cleanup under `NO_NETWORK` and avoids an xsdk newlib `<malloc.h>` C-linkage conflict. The version-checked patch does not add fake POSIX headers or modify upstream files outside the checked-out Godot tree. Re-running the patch is safe.

## 6. Attempt the Godot XEX build

```bash
export GODOT_SOURCE="$PWD/godot-3.5.3"
export XSDK_ROOT="$HOME/xsdk"
export XSDK_TOOLCHAIN="$HOME/xsdk-gcc"
JOBS=4 bash scripts/build_godot_port.sh
```

The output is `godot-3.5.3/bin/godot_xbox360.xex`. The overlay includes a native editor exporter that the Godot 3.5.3 SCons editor build discovers and registers. It uses Godot's PC resource export pipeline to place a sidecar PCK beside the selected XEX template and patches per-preset title metadata into the copied XEX. A host-editor build and reproducible export smoke run are still required before the editor workflow is marked verified.

The XEX title metadata can be set for each build through environment variables. `XBOX360_TITLE_ID` defaults to `474F4432`, `XBOX360_TITLE_NAME` to `Godot Xbox 360`, and `XBOX360_TITLE_VERSION` to `0.1.0.0`. For example:

```bash
XBOX360_TITLE_ID=474F4432 \
XBOX360_TITLE_NAME="My Game" \
XBOX360_TITLE_VERSION=1.0.0.0 \
JOBS=4 bash scripts/build_godot_port.sh
```

Use a title ID that is appropriate for your own homebrew title; this metadata does not sign, package, or grant console compatibility to the XEX.

## 7. Export a game from the Godot editor

The overlay includes a native **Xbox 360** export platform for Godot 3.5.3. After installing the overlay and building a host editor with `tools=yes`, Godot's SCons exporter discovery registers the Xbox 360 preset automatically.

Build the debug and release templates from the pinned Godot source with the xsdk toolchain:

```bash
GODOT_BUILD_TARGET=debug XBOX360_XEX_NAME=xbox360_debug.xex bash scripts/build_godot_port.sh
GODOT_BUILD_TARGET=release XBOX360_XEX_NAME=xbox360_release.xex bash scripts/build_godot_port.sh
```

The PowerPC CI workflow now runs both builds and uploads the two files as the `godot-xbox360-export-templates` artifact. The custom editor can use these binaries through the preset's **Custom Template / Debug** and **Custom Template / Release** fields, or from the standard versioned export-template directory. No `.tpz` is required when the custom editor is distributed with the matching templates already installed/configured.

Export the project to a filename such as `MyGame.xex`. Godot creates `MyGame.pck` beside it using the standard resource export pipeline. The runtime reads the XAM loaded-image path and changes its extension to `.pck`, so the pair must keep the same basename and reside in the same title directory.

The host-editor workflow builds the editor, verifies the exporter symbol, and runs `scripts/validate_editor_export.sh` in a separate job. The editor build job is green. The export smoke test is still open: each editor run has a 10-minute limit, so a stuck run stops with a named error instead of hanging until the job is cancelled. The validation script uses valid synthetic XEX2 templates, three presets, per-preset title metadata checks, include/exclude and script-mode checks, default template lookup and PCK entry/MD5 checks.

### Nightly editor builds

The **Nightly editor builds** workflow runs each day at 03:00 UTC and can be started by hand. It builds the modified Godot 3.5.3 editor for Linux x86_64, Windows x86_64, macOS x86_64 and macOS arm64, then uploads the ZIP files and `SHA256SUMS` to the `nightly` pre-release:

<https://github.com/radmanplays/Godot-xbox360/releases/tag/nightly>

These are unsigned test editors. Each one contains the Xbox 360 export preset, but the preset needs the XEX templates from the PowerPC workflow. Only the editor build is checked. Nobody has run the exports on a console.

### Editor and template release bundle

CI names template artifacts `godot-xbox360-export-templates-<VERSION>-<commit>` and release bundles `godot-xbox360-release-<VERSION>-<commit>`. Build a bundle locally with:

```bash
python3 scripts/package_release.py dist --version "$(cat VERSION)" --templates-dir godot-port --editor /path/to/custom-godot-editor
bash scripts/install_editor_bundle.sh dist/godot-xbox360-<VERSION>
```

The ZIP contains matching debug/release templates under `templates/3.5.3.stable/`, an optional custom editor, per-template manifests, `release-manifest.json` and `SHA256SUMS`. No `.tpz` package is required.

### Legacy manual PCK workflow

For an already-built runtime XEX, `scripts/export_and_package.sh` remains available to export a PCK with an existing desktop preset and manually copy the runtime/PCK pair. It is a fallback helper, not the native Xbox export preset.

## 3D reference scene

The desktop test project now starts in `godot-demo/scenes/Basic3D.tscn`: a rotating coloured cube and sphere lit by a directional light, with a colour background and ambient light. This scene exercises the first 3D path and is useful for desktop comparison, but it has not yet been rendered by a cross-built Xbox 360 XEX. Avoid treating desktop output as proof of hardware rendering.

`godot-demo/scenes/Showcase.tscn` is a self-test scene for 2D canvas items, 3D meshes, 2D/3D CPU particles, input actions, a runtime-built audio tone and the frame clock. It prints one `SHOWCASE PASS` or `SHOWCASE FAIL` line per check. With a Godot 3.5.3 binary and export templates installed, `GODOT_BIN=<godot> bash scripts/run_demo_showcase.sh` imports the project, runs the scene, exports `godot-demo/build/showcase.pck` and runs the scene again from the pack. The headless rendering server draws no pixels, so these checks cover scene setup, particles, input, audio and timing, not the 2D/3D image output.

To download the showcase title files, open the **Xbox 360 PowerPC build** workflow run on GitHub, and take the `godot-xbox360-showcase-<version>-<commit>` artifact. It holds `godot_xbox360.xex`, `godot_xbox360.pck` and `SHA256SUMS`. The PCK is made with the desktop `Linux/X11` preset.

### Status on real hardware

One retail-console run of this title is now recorded. The run started the default scene (`Basic3D.tscn`), not `Showcase.tscn`. What it showed:

- The screen stayed black for more than 15 seconds before the first frame. The Godot loading screen did not appear. The platform entry point now shows the xsdk logo for 1.5 seconds before the PCK loads, and the renderer now draws Godot's boot image until the first scene frame. Neither change has been seen on a console yet.
- A blue cube and an orange sphere were drawn. The right stick appeared to move the view.
- The frame rate was about 0.5 FPS, measured by eye and not with a timer.
- No particles and no sound were seen or heard from this scene.

The boot path now shows a loading image instead of a black screen. `Basic3D.tscn` and `Showcase.tscn` now print `FPS`, frame time and worst frame time in the top-left corner. All three demo scenes show a `Switch scene` button in the bottom-right corner; F1 on a keyboard or Y on a gamepad loads the next scene. The showcase scene no longer uses glow or tone mapping, because those full-screen CPU passes were the largest avoidable cost. No speedup is claimed until a new console run reports the new numbers.

The 3D backend is deliberately constrained. It supports ordinary `MeshInstance` triangle geometry and a small set of common material/light features, including mipmapped/anisotropic/sRGB-aware albedo sampling, alpha-scissor cutouts, emission, approximate specular/roughness, depth fog, tone mapping and colour adjustment. It has a stably tie-ordered average-depth triangle pass for common transparency, but this is not exact for intersecting surfaces. Custom shaders, per-fragment normal mapping, full PBR response, shadows, sky radiance/irradiance/reflection maps, particles, reflection probes and GI are not implemented. Equirectangular sky backgrounds from panorama or CPU-generated `ProceduralSky` textures are implemented with the limitations in `docs/PORT_STATUS.md`. Basic four-influence CPU 3D mesh skinning, CPU blend shapes, approximate metallic shading, material next passes/overlays and approximate SSAO/DOF/glow are wired into the CPU path. Only a plain opaque 3D scene has been run on a console so far; the other CPU effects remain unverified on hardware. See `docs/PORT_STATUS.md` for the precise boundary.

## Runtime controls

The platform adapter maps Xbox controller buttons and thumb/trigger axes into Godot `InputEventJoypadButton` and `InputEventJoypadMotion` events. Stick axes match Godot's Windows XInput 10-count center threshold and Y-axis inversion; trigger axes use the same threshold and Godot's conventional -1-at-rest / +1-fully-pressed range. Only XAM's explicit `ERROR_DEVICE_NOT_CONNECTED` result disconnects a controller; other polling errors preserve the last known state and are logged once per distinct code. Local date/time offsets come from XAM's time-zone API; the zone label is currently generic. Elapsed ticks use xsdk's monotonic CPU timebase and preserve monotonicity when the GPU clock resets or becomes unavailable. **Start + Back** is reserved as an exit chord; both button events are sent before the loop exits.

The xsdk audio adapter targets 48 kHz and uses the SDK's stereo/surround speaker configuration. The pinned Godot mixer and xsdk six-channel layout have been source-audited and host conversion fixtures cover channel-index preservation; physical speaker routing, clipping, latency, thread scheduling and audible output remain runtime-unvalidated. The software renderer's 1280×720 ARGB framebuffer is CPU-rasterized for both its supported 2D and basic 3D paths, then copied through xsdk texture upload helpers. The upload converts ARGB words to the byte order required by the PowerPC/Xenos scan-out buffer; it is not Xenos GPU accelerated.

## Tests available in this package

```bash
bash scripts/run_host_tests.sh
```

Run `bash scripts/run_host_tests.sh` from the repository root. The host suite passed locally and covers source/installer invariants, XEX metadata patching, PCK parsing, release packaging, setup preflight, OS/TLS/path helpers, shared texture sampler and material/environment features, deterministic 2D/3D reference digests, plus CPU 2D/3D benchmark smoke runs. `scripts/ci_checks.sh` also checks formatting, pins and generated files. These commands do not compile the complete Godot overlay against the PowerPC SDK, build an XEX, run the host editor exporter or validate Xbox hardware. Benchmark numbers are host-only.

Use `bash scripts/setup.sh --check` to check local prerequisites and `bash scripts/setup.sh --build` for the clean-checkout install/build path.

## Cross-build automation

Use `scripts/build_godot_port.sh` with the pinned Godot source, xsdk checkout and `powerpc-xsdk-elf` toolchain described above. The script rebuilds the patched xsdk archive, validates the compiler target and build metadata, runs SCons and checks that the requested XEX artifact exists. It can optionally package a PCK alongside the XEX. This procedure is independent of host regression tests; an XEX build does not replace emulator or physical-console runtime validation.

## Upstream references

- xsdk: <https://github.com/xenosworks/xsdk>
- xsdk getting started: <https://github.com/xenosworks/xsdk/blob/main/docs/GETTING_STARTED.md>
- Godot 3.5.3 source baseline: <https://github.com/godotengine/godot/tree/3.5.3-stable>
- Godot custom platform-port guide: <https://docs.godotengine.org/en/3.5/development/compiling/compiling_for_other_platforms.html>
- Godot 3.5.3 dummy rasterizer reference: <https://github.com/godotengine/godot/blob/3.5.3-stable/drivers/dummy/rasterizer_dummy.h>
- Homebrodot reference: <https://github.com/Homebrodot/Godot/tree/main/3.5>

## License

New files in this development kit are MIT-licensed; see `LICENSE`. Godot and xsdk remain separate projects under their respective licenses. See `THIRD_PARTY_NOTICES.md`.


## XEX build manifest

After producing and copying the XEX template, `scripts/build_godot_port.sh` invokes `scripts/write_build_manifest.py`. The resulting `<template>.manifest.json` sidecar records the actual Godot and xsdk commit hashes, whether each matches the pinned revision, build target, PowerPC architecture, title ID/name/version, XEX byte size and SHA-256 digest. The manifest is written atomically. An explicitly overridden source revision is recorded as unpinned rather than being misreported as the baseline.

The per-XEX manifest is combined into the versioned release bundle by `scripts/package_release.py`, which adds the editor (when supplied), `release-manifest.json` and `SHA256SUMS`. Neither the manifest nor the bundle proves that the target binary boots. Run `bash scripts/run_host_tests.sh` for host tests; perform the pinned PowerPC build and console checks separately.
