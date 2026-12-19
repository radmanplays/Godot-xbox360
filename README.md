# Godot Xbox 360 + xsdk development kit

**Status: experimental Godot 3.5.3 Xbox 360 runtime port with restricted CPU-based 2D and basic 3D rendering. The source includes the native editor exporter, platform services and host regression fixtures. The current branch still requires a fresh pinned PowerPC build, a host-editor export smoke test and console validation; no hardware validation is claimed.**

The platform overlay includes a Godot entry point, `OS_Xbox360`, Xbox controller input, xsdk audio output, a CPU software 2D CanvasItem renderer, a first CPU 3D mesh renderer, and SCons-to-XEX packaging. The 3D path supports indexed and unindexed triangles/strips/fans, a depth buffer, near/far clipping, perspective-correct interpolation, vertex colours/normals, basic albedo colours/textures and directional/omni/spot diffuse lights. The software renderer uploads its CPU framebuffer to xsdk's 720p display surface.

This is a restricted compatibility slice, not a full Godot renderer. It is not a complete graphical export template. It does not provide GLES, Xenos-accelerated drawing, shader compilation/execution, PBR materials, shadows, skeletal animation, particles, reflection/GI probes, depth texture export, or all CanvasItem features. The CPU renderer retains Godot shader source for limited material metadata (including 3D cull mode) but does not compile or execute shader programs. The CPU canvas explicitly dispatches the supported CanvasItem drawing commands, including textured-rectangle glyph atlas output used by pinned BitmapFont/DynamicFont implementations. Particle commands are unsupported and logged. CanvasItemMaterial blend-mode metadata is dispatched for mix, add, subtract, multiply, premultiplied-alpha and disabled modes; CanvasItem shader pixel execution/custom parameters, Canvas lights, normal maps, antialiased edges and polygon skinning remain unsupported and are reported. Texture rectangles support per-fragment UV clipping, source regions, flips, transpose, tile sampling, repeat and mirrored-repeat addressing, and nearest/bilinear filtering. Mipmaps, anisotropic filtering and sRGB-to-linear texture conversion remain unsupported and are logged. Nine-patches honor Godot's default scaling mode and per-axis stretch/tile/tile-fit. CPU 2D/3D MultiMesh instances and independent software Viewport render targets are implemented, but remain limited by CPU rasterization and incomplete target/material flags. Transparency sorting and advanced texture filtering are limited. The current branch still requires a fresh host regression run and pinned PowerPC template build; no current-head build validation is claimed. A native Godot 3.5.3 editor Export Platform and Xbox 360 preset are now included in the overlay. It uses standard Godot export-template selection and emits an XEX plus a sidecar PCK; the editor-side exporter still needs a host-editor build and end-to-end export test.

## Contents

- `bootstrap/`: standalone xsdk display/controller smoke-test title.
- `godot-port/platform/xbox360/`: Godot 3.5 platform source overlay, including a native editor Export Platform.
- `godot-demo/`: desktop reference project with 2D input and a rotating basic 3D scene.
- `scripts/get_godot_source.sh`: clones the pinned Godot 3.5.3 source revision.
- `scripts/run_host_tests.sh`: runs the host-side unit and structural test suite.
- `scripts/install_godot_port.sh`: copies the platform folder into a Godot source checkout, checks its revision and applies the xsdk compatibility patch to Godot's driver selection, Unix services and desktop-only `OS_Unix` hooks.
- `scripts/build_godot_port.sh`: invokes SCons and packages the runtime ELF into XEX.
- `scripts/package_game.sh`: copies a Godot PCK beside the XEX using the runtime's default pack name.
- `scripts/export_and_package.sh`: exports a PCK with an existing Godot editor preset, then bundles it beside the Xbox 360 runtime.
- `.github/workflows/powerpc-build.yml`: pinned CI build of xsdk's PowerPC toolchain, xsdk runtime library and the Godot 3.5.3 Xbox 360 XEX.
- `tests/`: host-side checks, including C++ unit tests for audio conversion and software 2D/3D raster primitives, plus a host-only 720p software 3D microbenchmark.
- `docs/PORT_STATUS.md`: implementation status, supported features and remaining target-validation blockers.

Run the 720p host microbenchmark with:

```sh
c++ -std=c++11 -O3 -DNDEBUG -march=native -I godot-port/platform/xbox360 tests/bench_software_3d.cpp -o /tmp/bench_software_3d
/tmp/bench_software_3d
```

This measures only the standalone CPU triangle rasterizer; it does not exercise Godot scene traversal, the PowerPC compiler, Xenos upload/presentation or console hardware.

## Filesystem and directory browsing

FATX root-prefix comparisons in Godot's Unix directory layer are case-insensitive and normalize slash/backslash, matching the xsdk resolver. The Xbox directory browser enumerates mounted xsdk roots (`game:/`, `cache:/`, `save:/`, HDD, USB, DVD and memory unit) using `stat()` rather than exposing Unix `/` and `$HOME`. Absent media and an unmounted save are omitted; `game:/` remains the fallback. FATX still differs from a full POSIX filesystem: it has no symlinks, a 42-byte component limit, restricted permissions and 2-second timestamp granularity. The build-patched xsdk path resolver validates ordinary components and drive prefixes, rejecting overlong, non-ASCII/control and empty drive names before creating ANSI_STRING kernel paths; Godot's FileAccess and DirAccess map the resulting `ENAMETOOLONG`/`EILSEQ` failures to `ERR_FILE_BAD_PATH`, including failures reported after full path resolution during `fopen()`. Directory enumeration filters unsupported ANSI names before UTF-8 decoding. Use printable ASCII filenames.

## User data storage

When XAM successfully mounts the per-title content package, Godot's `user://` root is `save:/` and is flushed/unmounted during OS core finalization. If mounting fails, the root is explicitly `game:/` (the title-content drive); this fallback is not guaranteed to persist user data. The selection is covered by a host-side helper test. Host tests and a PowerPC cross-build do not validate actual XAM save read-back.

The pinned xsdk path layer accepts slash/backslash and drive-qualified paths, but FATX limits filename components to 42 characters and has no symbolic links. Godot's optional `.tmp` backup-save suffix is skipped when it would exceed the FATX limit; those longer valid filenames are written directly and do not get the temp-file atomicity guarantee. Open-file rename/removal may fail with `EBUSY`, permission bits are not full POSIX permissions, and file times have two-second granularity. The XAM save package is keyed by the XEX title ID; the template default is `0x474F4432`, so independently saved titles need distinct IDs. Set `XBOX360_TITLE_ID`, `XBOX360_TITLE_NAME` and `XBOX360_TITLE_VERSION` when building each project-specific XEX template. The build script validates the 8-digit hexadecimal ID and the version component widths used by the pinned xsdk packer. The native editor exporter copies an already-built XEX and cannot assign project-specific metadata at export time.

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

This ZIP does not include Godot source, xsdk, the compiler toolchain, console firmware, keys or proprietary SDK components.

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

The output is `godot-3.5.3/bin/godot_xbox360.xex`. The overlay includes a native editor exporter that the Godot 3.5.3 SCons editor build discovers and registers. It uses Godot's PC resource export pipeline to place a sidecar PCK beside the selected XEX template. The current branch still requires a host-editor build and a reproducible editor export smoke test before the editor workflow can be marked verified.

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

The host editor build has compiled the exporter and generated registration source. CI now verifies the editor binary and runs `scripts/validate_editor_export.sh` to exercise debug/release export with mock XEX templates and confirm sidecar PCK output. A green run of that smoke test and the newly added separate-template CI builds is still pending.

### Legacy manual PCK workflow

For an already-built runtime XEX, `scripts/export_and_package.sh` remains available to export a PCK with an existing desktop preset and manually copy the runtime/PCK pair. This is a fallback helper, not the native Xbox export preset.

## 3D reference scene

The desktop test project now starts in `godot-demo/scenes/Basic3D.tscn`: a rotating coloured cube and sphere lit by a directional light, with a colour background and ambient light. This scene exercises the first 3D path and is useful for desktop comparison, but it has not yet been rendered by a cross-built Xbox 360 XEX. Avoid treating desktop output as proof of hardware rendering.

The 3D backend is deliberately constrained. It supports ordinary `MeshInstance` triangle geometry and a small set of common material/light features; it has a back-to-front average-depth triangle pass for common transparency, but this is not exact for intersecting surfaces. Custom shaders, normal maps, PBR response, shadows, skinning, particles, reflection probes and GI are not implemented. See `docs/PORT_STATUS.md` for the precise boundary.

## Runtime controls

The platform adapter maps Xbox controller buttons and thumb/trigger axes into Godot `InputEventJoypadButton` and `InputEventJoypadMotion` events. Stick axes match Godot's Windows XInput 10-count center threshold and Y-axis inversion; trigger axes use the same threshold and Godot's conventional -1-at-rest / +1-fully-pressed range. Only XAM's explicit `ERROR_DEVICE_NOT_CONNECTED` result disconnects a controller; other polling errors preserve the last known state and are logged once per distinct code. Local date/time offsets come from XAM's time-zone API; the zone label is currently generic. Elapsed ticks use xsdk's monotonic CPU timebase and preserve monotonicity when the GPU clock resets or becomes unavailable. **Start + Back** is reserved as an exit chord; both button events are sent before the loop exits.

The xsdk audio adapter targets 48 kHz and uses the SDK's stereo/surround speaker configuration. The pinned Godot mixer and xsdk six-channel layout have been source-audited and host conversion fixtures cover channel-index preservation; physical speaker routing, clipping, latency, thread scheduling and audible output remain runtime-unvalidated. The software renderer's 1280×720 ARGB framebuffer is CPU-rasterized for both its supported 2D and basic 3D paths, then copied through xsdk texture upload helpers. The upload converts ARGB words to the byte order required by the PowerPC/Xenos scan-out buffer; it is not Xenos GPU accelerated.

## Tests available in this package

```bash
bash scripts/run_host_tests.sh
```

Run `bash scripts/run_host_tests.sh` from the repository root. The host suite checks source and installer invariants and compiles portable C++ helper fixtures, including software rasterization, audio conversion, filesystem paths, timing, input and XEX title metadata validation. It does not compile the complete Godot overlay against the PowerPC SDK, build an XEX, exercise the host editor exporter or validate Xbox hardware behavior. `tests/bench_software_3d.cpp` measures only the standalone CPU rasterizer on the host and is not a console-performance result.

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

The manifest describes one XEX. It is not a combined editor/template release bundle and does not prove that the target binary boots. Run `bash scripts/run_host_tests.sh` for the portable manifest and metadata unit tests; perform the pinned PowerPC build and console checks separately.
