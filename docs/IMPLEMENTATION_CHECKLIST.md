# Implementation checklist

Persistent execution ledger for docs/ROADMAP.md. Update it when implementation or validation status changes. IMPLEMENTED is not VERIFIED; host tests cannot verify XAM, XAudio, FATX, GPU or console behavior.

## Stage 0 — toolchain and source integration

| Item | Status | Evidence / next action |
|---|---|---|
| Preserve Godot 3.5.3 and xsdk pins | IMPLEMENTED | Versions recorded in README.md, FEATURES.md and build scripts |
| Idempotent overlay installer and source patchers | IMPLEMENTED | install_godot_port.sh, patch_godot_xbox360.py and xsdk patchers; repeat clean-checkout fixtures |
| PowerPC compiler selection, xsdk link and XEX packager | IMPLEMENTED | detect.py, platform SCsub and build_godot_port.sh; rebuild current head |
| One-command clean setup with prerequisite diagnostics | NOT STARTED | Compose clone/install/build preflight without distributing proprietary SDK files |
| Reproducible template metadata and artifact manifest | NOT STARTED | Define debug/release template identity, hashes and manifest |

## Stage 1 — OS and engine services

| Item | Status | Evidence / next action |
|---|---|---|
| OS entry point, OS_Unix integration and lifecycle | IMPLEMENTED | godot_xbox360.cpp and os_xbox360.cpp; target build required |
| XAM save mount/flush/unmount and user:// mapping | IMPLEMENTED | Save lifecycle/path helpers; physical save read-back required |
| FATX paths, mounted roots, error mapping and unsupported links | IMPLEMENTED | FATX helper and installer patch; SDK runtime edge cases need target fixtures |
| Four-controller input, reconnect and vibration | IMPLEMENTED | Controller helper and OS adapter; console hotplug/motor test required |
| Audio conversion and queue callback close/reopen barrier | IMPLEMENTED | Audio helper/driver and pinned xsdk patch; physical output unverified |
| IPv4 TCP/UDP/DNS and Mbed TLS entropy adapter | IMPLEMENTED | Unix source patch and entropy helper; current pinned build and TLS handshake required |
| Audit remaining inherited OS services | IN PROGRESS | Checked shell_open (base ERR_UNAVAILABLE), clipboard (in-process OS store only), native-video (explicit ERR_UNAVAILABLE), power (unknown), stdin (empty/nonblocking) and cwd (xsdk chdir/getcwd); continue auditing screen/display defaults |
| Full POSIX filesystem, IPv6/multicast/System Link | BLOCKED | FATX/xsdk limitations documented in FEATURES.md and PORT_STATUS.md |

## Stage 2 — 2D and Viewport rendering

| Item | Status | Evidence / next action |
|---|---|---|
| CPU framebuffer, CanvasItem primitives and textured drawing | IMPLEMENTED | software_canvas.h and rasterizer; host pixel fixtures |
| Nine-patches, 2D mesh/MultiMesh and sampler subset | IMPLEMENTED | Helper fixtures and software canvas dispatch |
| CanvasItemMaterial blend-mode dispatch | IMPLEMENTED | Six blend tokens and CPU equations; parser/pixel cases in commit 9ee79be |
| CanvasItem shader programs, custom params, Canvas lights and particles | BLOCKED | Requires shader/light/particle architecture; current path reports unsupported |
| Independent software Viewport color/depth targets | IMPLEMENTED | Viewport helpers and rasterizer; golden-scene fixtures remain |
| BitmapFont/DynamicFont glyph atlas path | IMPLEMENTED | Pinned DynamicFont/BitmapFont emit textured-rect regions; Xbox TYPE_RECT texture cache converts source images to RGBA8; alpha/modulation pixel fixture added |
| Full Control/UI theme, control and interaction semantics | IN PROGRESS | Basic geometry, texture, glyph and clipping paths exist; broader UI scene fixtures and unsupported effect coverage remain |
| Golden-image fixtures, complete target flags and Xenos acceleration | NOT STARTED | Add deterministic fixtures; prototype GPU backend separately |

## Stage 3 — 3D rendering

| Item | Status | Evidence / next action |
|---|---|---|
| CPU triangle rasterizer, clipping, depth and perspective interpolation | IMPLEMENTED | software_3d.h and existing fixtures |
| Basic SpatialMaterial albedo and diffuse lights | IMPLEMENTED | rasterizer_xbox360.cpp; not PBR parity |
| CPU MultiMesh expansion | IMPLEMENTED | MultiMesh helper tests and scene path |
| Skeletons, blend shapes, particles, LOD and immediate geometry | NOT STARTED | Add deformation and scene-instance paths |
| PBR, shadows, reflection/GI, sky/fog and post-processing | BLOCKED | No CPU pass currently; unsupported requests diagnosed |
| Reference-image comparisons and transparency stress scenes | NOT STARTED | Needs deterministic fixtures and intersecting-geometry cases |
| Xenos GPU resources/shaders/backend | NOT STARTED | Prove GPU API lifetime and shader-subset support first |

## Stage 4 — exporter and templates

| Item | Status | Evidence / next action |
|---|---|---|
| Native Xbox 360 editor export platform and sidecar PCK contract | IMPLEMENTED | export/export.cpp; host editor export smoke test remains |
| Debug/release template parameterization | IMPLEMENTED | platform SCsub and build script; current artifacts not built here |
| Per-XEX source/revision/title/size/SHA-256 manifest | IMPLEMENTED | scripts/write_build_manifest.py is invoked after XEX packaging; tests/test_build_manifest.py is wired into the host suite, execution pending |
| Preset persistence, include/exclude and script-mode export tests | NOT STARTED | Add pinned host-editor fixture |
| Build-time XEX title ID/name/version validation | IMPLEMENTED | title_metadata.py mirrors the pinned elf2xex 4/4/16/8-bit version parser; host tests added |
| Per-preset XEX metadata and isolated save IDs | BLOCKED | elf2xex consumes an ELF and writes the XEX; the current editor exporter only has a prebuilt XEX and cannot repackage its metadata |
| Combined editor/template bundle, checksums and release packaging | NOT STARTED | Implement after export path is validated |

## Stage 5 — compatibility and maintainability

| Item | Status | Evidence / next action |
|---|---|---|
| Feature compatibility matrix | IMPLEMENTED | FEATURES.md; update with each capability |
| Persistent ordered implementation ledger | IMPLEMENTED | This file |
| Host helper/structural test infrastructure | IMPLEMENTED | tests/test_port.py, tests/test_export_workflow.py and portable C++ fixtures |
| Clean-checkout install, patch idempotence and generated-file cleanliness | IN PROGRESS | Installer fixtures exist; add explicit version/pin and clean-diff checks |
| Headless import/export fixtures using real projects/resources | NOT STARTED | Build pinned host editor and exercise resource types |
| CPU renderer performance and memory regression benchmarks | IN PROGRESS | Existing 3D microbenchmark; add memory/2D/cache measurements |
| Remove duplicate manual packaging paths | NOT STARTED | Retain legacy helper until native exporter is validated |

## Validation record — CanvasItem blend modes

- Inspected the CanvasItem dispatcher, material/shader RID storage, pinned Godot 3.5.3 GLES3 blend-state selection and CPU pixel compositor.
- Added parser fixtures for six render modes, comments/strings, shader type rejection and token boundaries.
- Added pixel fixtures for add/subtract/multiply/premultiplied-alpha/disabled on opaque and transparent targets, including disabled-mode fallback.
- Source changes are in commit 9ee79be3253f0ecdf46a818ccc5ce8a9b371843a.
- Execution status: NOT RUN in this environment. No local working tree or local compiler/build toolchain is available. Run bash scripts/run_host_tests.sh and then the pinned PowerPC build before any new implementation/build item is marked VERIFIED.
- Hardware status: NOT TESTED. Xbox 360 hardware or a validated emulator is required for XAM, XAudio, FATX, display and controller validation.
