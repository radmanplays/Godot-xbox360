# Godot Xbox 360 feature compatibility

Baseline: Godot 3.5.3 commit 6c814135b69d4e703956bacc2073b4b179ff5a00 and xsdk commit 9e6de98f6b5d737bce0fecd2864edae94bdd2637. Do not change these revisions without a documented technical requirement.

Status meanings:
- NOT STARTED — no implementation is present.
- IN PROGRESS — work exists but has material missing behavior.
- IMPLEMENTED — source implementation and relevant regression coverage exist; this is not a claim of target compilation or hardware correctness.
- VERIFIED — the exact verification boundary in the final column has been executed successfully.
- BLOCKED — an external SDK, hardware, runtime, or architectural limitation prevents completion.

| Subsystem | Capability | Status | Implementation and verification boundary |
|---|---|---|---|
| Toolchain | Pinned sources and platform overlay install | IMPLEMENTED | get_godot_source.sh, install_godot_port.sh and version-specific patchers; clean-checkout reproduction remains |
| Toolchain | PowerPC compiler selection, xsdk linking and XEX packager hook | IMPLEMENTED | platform/xbox360/detect.py, SCsub and build_godot_port.sh; current-head cross-build unverified |
| OS | Godot platform entry point, main-loop and renderer/audio lifecycle | IMPLEMENTED | godot_xbox360.cpp and os_xbox360.cpp; source review only |
| OS | XAM notifications, dialogs and virtual keyboard | IMPLEMENTED | OS adapter and XAM helpers; host state/UTF-16 fixtures exist, target runtime unverified |
| OS | Four-controller polling, disconnect cleanup, axis mapping and vibration | IMPLEMENTED | OS adapter and controller helpers; console hotplug/motor behavior unverified |
| OS | Monotonic ticks, date/time conversion, timezone and locale | IMPLEMENTED | OS adapter and timer/locale helpers; hardware timebase not verified |
| Storage | XAM save mount/flush/unmount and user:// mapping | IMPLEMENTED | OS adapter, save lifecycle and path helpers; persistent console read-back unverified |
| Storage | FATX roots, path checks, error mapping and unsupported link behavior | IMPLEMENTED | Godot/xsdk compatibility patch and FATX helpers; FATX kernel behavior requires target testing |
| Storage | Full POSIX filesystem semantics and persistent fallback when save mount fails | BLOCKED | FATX lacks symlinks/full POSIX permissions/fine timestamps; game:/ fallback is explicitly non-persistent |
| OS | Desktop process creation, signals and dynamic library loading | BLOCKED | xsdk title runtime has a single-process model; pinned-source patch returns unavailable and disables POSIX signal/dlopen operations |
| OS | Native OS video playback | BLOCKED | No native XAM video service is integrated; OS methods explicitly return ERR_UNAVAILABLE/not-playing (engine video-stream decoders are a separate feature) |
| OS | Current working directory and relative paths | IMPLEMENTED | Inherited OS_Unix::set_cwd() uses pinned xsdk chdir/getcwd in src/path.c; xsdk tracks the current directory under a mutex |
| Network | IPv4 TCP/UDP/DNS adapter and Mbed TLS entropy integration | IMPLEMENTED | Patched Godot Unix sources and xsdk entropy helper; target build and real TLS handshake need verification |
| Network | IPv6, multicast and System Link | BLOCKED | Not implemented by pinned adapter and not assumed available |
| Audio | 48 kHz stereo/surround output, channel conversion and queue worker lifecycle | IMPLEMENTED | audio_driver_xsdk.cpp and audio helpers; host fixtures exist, physical output unverified |
| 2D | CPU primitives, triangles, textured commands, nine-patches and 2D mesh/MultiMesh | IMPLEMENTED | rasterizer_xbox360.cpp, software_canvas.h and helpers; host fixtures |
| 2D | CanvasItemMaterial mix/add/sub/mul/premultiplied-alpha/disabled modes | IMPLEMENTED | Material render-mode parser and software compositor; host fixtures added, execution pending |
| 2D | CanvasItem shader execution, custom params, Canvas lights, particles, normal maps and screen-copy effects | BLOCKED | Not implemented by CPU renderer; unsupported use is diagnosed |
| 2D | BitmapFont/DynamicFont glyph atlas rendering | IMPLEMENTED | Pinned Godot draws glyphs with canvas_item_add_texture_rect_region; Xbox TYPE_RECT caches/decompresses/converts texture data to RGBA8 and rasterizes textured quads; alpha glyph fixture added, execution pending |
| 2D | Full Control/UI theme, control and interaction parity | IN PROGRESS | Basic fill/texture/glyph/clip commands exist; many control-specific effects, shader materials, antialiasing and console interaction paths still need fixtures and validation |
| Viewports | Independent software color/depth targets and ViewportTexture publication | IMPLEMENTED | RasterizerStorageXbox360 render-target path; golden-scene and resize stress tests remain |
| Viewports | External XR, depth texture export, MSAA/FXAA and advanced target flags | BLOCKED | Unsupported flags are diagnosed; no matching Xenos/GLES backend |
| 3D | CPU triangle topology, clipping, depth, camera transforms and perspective interpolation | IMPLEMENTED | software_3d.h and rasterizer; host helper/pixel fixture coverage |
| 3D | Basic albedo, diffuse directional/omni/spot lights and CPU MultiMesh | IMPLEMENTED | Restricted SpatialMaterial/light path; not PBR |
| 3D | Skeletons, blend shapes, physics interpolation, particles, LOD and immediate geometry | NOT STARTED | Requires geometry/deformation and scene-instance integration |
| 3D | PBR, shadows, reflection/GI, sky/fog and post-processing | BLOCKED | No implemented CPU or Xenos pass; requests are diagnosed |
| Rendering | Xenos GPU-accelerated backend and shader compiler | NOT STARTED | Requires GPU resource/fence/cache lifecycle, a shader-subset probe and staged Canvas/3D backend |
| Export | Native Xbox 360 editor preset, 32-bit target and sidecar PCK contract | IMPLEMENTED | export/export.cpp; pinned host-editor export smoke test not executed |
| Export | Build-time XEX title ID/name/version metadata | IMPLEMENTED | SCsub and build_godot_port.sh validate and pass the pinned xsdk elf2xex inputs; host validation tests added, not run here |
| Export | Per-preset title ID/name/version and isolated save namespace | BLOCKED | elf2xex embeds metadata while converting the linked ELF to XEX; the editor exporter only copies a prebuilt XEX template and has no ELF to repackage |
| Export | Editor/template distribution bundle, manifests and checksums | NOT STARTED | Not implemented |
| Validation | Host static/source fixtures and portable C++ helper tests | IMPLEMENTED | run_host_tests.sh and tests; current run not executed in this session |
| Validation | Current-head PowerPC compile/link/XEX and editor export | IN PROGRESS | Requires pinned xsdk compiler plus host editor; no target build claimed here |
| Hardware | Xbox 360 runtime, audio, hotplug, persistence, XAM UI and display validation | NOT VERIFIED | Requires compatible console or validated emulator |

| Export | Source-pinned XEX build manifest and SHA-256 integrity record | IMPLEMENTED | `scripts/write_build_manifest.py` runs after XEX generation; manifest unit fixtures added, execution pending |
## Operational constraints

- The current renderer is CPU based and uploads its framebuffer for presentation. It is not a Xenos accelerated implementation or full GLES2/GLES3 renderer.
- Cross-compilation establishes source/ABI compatibility only; it is not runtime or hardware verification.
- Host fixtures validate deterministic helpers and selected source behavior. They do not model XAM kernel services, FATX storage, XAudio hardware, Xenos rendering or console lifecycle behavior.
- Never mark an item VERIFIED without running the corresponding test or target-level validation.

See docs/ROADMAP.md for the ordered plan, docs/IMPLEMENTATION_CHECKLIST.md for the execution ledger, docs/ARCHITECTURE.md for subsystem boundaries, docs/ENGINE_SERVICES_RENDERING_RESEARCH.md for technical research and docs/PORT_STATUS.md for implementation detail.
