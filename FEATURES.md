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
| Toolchain | Pinned sources and platform overlay install | IMPLEMENTED | get_godot_source.sh, install_godot_port.sh, `setup.sh --check/--build`, `ci_checks.sh`; host preflight/clean-install fixtures pass, target build pending |
| Toolchain | PowerPC compiler selection, xsdk linking and XEX packager hook | IMPLEMENTED | platform/xbox360/detect.py, SCsub and build_godot_port.sh; current-head cross-build unverified |
| OS | Godot platform entry point, main-loop and renderer/audio lifecycle | IMPLEMENTED | godot_xbox360.cpp and os_xbox360.cpp; source review only |
| OS | XAM notifications, dialogs and virtual keyboard | IMPLEMENTED | OS adapter and XAM helpers; host state/UTF-16 fixtures exist, target runtime unverified |
| OS | Four-controller polling, disconnect cleanup, axis mapping and vibration | IMPLEMENTED | OS adapter and controller helpers; console hotplug/motor behavior unverified |
| OS | Monotonic ticks, date/time conversion, timezone and locale | IMPLEMENTED | OS adapter and timer/locale helpers; hardware timebase not verified |
| Storage | XAM save mount/flush/unmount and user:// mapping | IMPLEMENTED | OS adapter, save lifecycle and path helpers; persistent console read-back unverified |
| Storage | FATX roots, path checks, error mapping and unsupported link behavior | IMPLEMENTED | Godot/xsdk compatibility patch, FATX helpers and `resource_path_helpers.h` res/user/game root mapping; host helpers pass, FATX kernel behavior requires target testing |
| Storage | Full POSIX filesystem semantics and persistent fallback when save mount fails | BLOCKED | FATX lacks symlinks/full POSIX permissions/fine timestamps; game:/ fallback is explicitly non-persistent |
| OS | Desktop process creation, signals and dynamic library loading | BLOCKED | xsdk title runtime has a single-process model; pinned-source patch returns unavailable and disables POSIX signal/dlopen operations |
| OS | Shell links, screen/power queries, virtual keyboard, native video, cwd and desktop/mobile service overrides | IMPLEMENTED | `OS_Xbox360` overrides these explicitly: `shell_open`/`set_cwd`/`native_video_play` return `ERR_UNAVAILABLE`, screen query returns logical 1280x720/96 DPI/60 Hz, power is mains/no-battery unknown, virtual-keyboard APIs report none while XAM `dialog_input_text` is used, `is_userfs_persistent()` returns the XAM save-mount state, and mouse/window/IME/icon/attention/model/ID/keep-screen-on/vibration/orientation methods are explicit console behavior or safe no-ops; host source/helper checks pass, target build unverified |
| Network | IPv4 TCP/UDP/DNS adapter and Mbed TLS entropy integration | IMPLEMENTED | Patched Godot Unix sources, xsdk entropy helper and `tls_error_helpers.h` socket/Mbed TLS error classification; helper tests pass, target build and real TLS handshake need verification |
| Network | IPv6, multicast and System Link | BLOCKED | Not implemented by pinned adapter and not assumed available |
| Audio | 48 kHz stereo/surround output, channel conversion and queue worker lifecycle | IMPLEMENTED | audio_driver_xsdk.cpp and audio helpers; host fixtures exist, physical output unverified |
| 2D | CPU primitives, triangles, textured commands, nine-patches and 2D mesh/MultiMesh | IMPLEMENTED | rasterizer_xbox360.cpp, software_canvas.h and helpers; host fixtures |
| 2D/3D | MultiMesh physics interpolation for 2D/3D transforms, instance colors and custom data | IMPLEMENTED IN SOURCE | Uses Godot 3.5.3 `RasterizerStorage::MMInterpolator`; snapshot seeding/commit and RID cleanup wired; 2D transforms use linear interpolation; current-head target build/runtime validation pending |
| 2D | CanvasItemMaterial mix/add/sub/mul/premultiplied-alpha/disabled modes | IMPLEMENTED | Material render-mode parser and software compositor; host fixtures added, execution pending |
| 2D/3D | Shared texture sampler: mipmap generation/selection, triangle LOD, anisotropic LOD approximation, trilinear filtering and sRGB-aware linear-light filtering | IMPLEMENTED | `rendering_features.h` helpers wired into both 2D/3D texture caches in `rasterizer_xbox360.cpp` and software rasterizers; host sampler/sRGB/mip/LOD/cache-wiring tests pass; target rendering unverified |
| 2D | Light2D Add/Subtract/Mix lights, CanvasModulate, z/layer/item masks and CanvasItem `unshaded`/`light_only` metadata | IMPLEMENTED | Per-item GLES3-style CPU light passes; dynamically sized contexts handle all eligible lights rather than a fixed 16-light limit; light texture/colour/energy/transform/scale/offset, base-pass CanvasModulate and light-pass exclusion; host pixel/source tests pass, target rendering unverified. CanvasLightMode::MASK follows pinned VisualServer `light_masked` base-pass exclusion; light shadows/occluders and 2D normal maps remain open |
| 2D | Antialiased CanvasItem lines and polylines | IMPLEMENTED | Distance-based coverage in `rendering_features.h`, coverage-aware compositing in `software_canvas.h` and line/polyline dispatch in `rasterizer_xbox360.cpp`; host pixel tests pass, antialiased polygons/triangle-strip polylines remain reported unsupported; target rendering unverified |
| 2D | CanvasItem shader execution, custom params, particles, normal maps, light shadows and screen-copy effects | BLOCKED | Not implemented by CPU renderer; unsupported use is diagnosed and particles remain unimplemented |
| 2D | BitmapFont/DynamicFont glyph atlas rendering | IMPLEMENTED | Pinned Godot draws glyphs with canvas_item_add_texture_rect_region; Xbox TYPE_RECT caches/decompresses/converts texture data to RGBA8 and rasterizes textured quads; alpha glyph fixture added, execution pending |
| 2D | Full Control/UI theme, control and interaction parity | IN PROGRESS | Basic fill/texture/glyph/clip commands and line/polyline antialiasing exist; many control-specific effects, shader materials, polygon antialiasing and console interaction paths still need fixtures and validation |
| Viewports | Independent software color/depth targets and ViewportTexture publication | IMPLEMENTED | RasterizerStorageXbox360 render-target path; golden-scene and resize stress tests remain |
| Viewports | External XR, depth texture export, MSAA/FXAA and advanced target flags | BLOCKED | Unsupported flags are diagnosed; no matching Xenos/GLES backend |
| 3D | CPU triangle topology, clipping, depth, camera transforms and perspective interpolation | IMPLEMENTED | software_3d.h and rasterizer; host helper/pixel fixture coverage |
| 3D | Basic albedo, diffuse directional/omni/spot lights and CPU MultiMesh | IMPLEMENTED | Restricted SpatialMaterial/light path; not PBR |
| 3D | SpatialMaterial normal maps | PARTIAL — VERTEX-LIT | `texture_normal`/`normal_scale`, tangent handedness and GLES3 XY/Z reconstruction; per-vertex sampling at mip 0; host helper and wiring tests; not per-fragment shading; target rendering unverified |
| 2D/3D | MultiMesh physics interpolation | IMPLEMENTED IN SOURCE | Shared Godot 3.5.3 `MMInterpolator`; 2D/3D transforms, instance colors/custom data, reset/free handling; target rendering unverified |
| 3D | Four-influence skeletal mesh skinning | IMPLEMENTED IN SOURCE | CPU weighted four-bone transform for positions, inverse-transpose normals and tangent handedness; host source checks; target build/runtime validation pending |
| 3D | CPU blend shapes | IMPLEMENTED | `mesh_surface_get_blend_shape_arrays` and instance weights drive normalized/relative base weight plus additive shapes for positions, normals, tangents, colours and UVs before skinning/lighting; host helper/source checks pass, target build/runtime validation pending |
| 3D | Approximate metallic workflow, next passes and material overlays | IMPLEMENTED | `metallic` attenuates diffuse and blends specular tint between scalar specular and albedo; per-surface material chains are capped at four passes and `material_overlay` adds an extra geometry pass; host source checks pass, full PBR/material parity and target rendering remain open/unverified |
| 3D | Particles, LOD and immediate geometry | NOT STARTED | Requires particle simulation/rendering, LOD selection and immediate-geometry scene-instance integration; these scene instances remain diagnosed |
| 3D | Material and environment slice (emission add/multiply, Blinn-Phong specular/roughness approximation, metallic approximation, alpha scissor with opaque cutout colour/depth write, depth fog, exact Godot 3.5.3 linear/Reinhard/filmic/ACES/ACES-fitted tonemap, color adjustment, stable transparent tie order, approximate SSAO/DOF/glow) | IN PROGRESS | Wired into the CPU mesh/scene path with host helper, reference and source-wiring tests; full PBR, per-fragment normals, sky gradient, shadows/reflection/GI, auto exposure, advanced fog modes, SSR and shader execution remain open; target rendering unverified |
| 3D | Shadows, reflection/GI, sky, SSR, auto exposure and advanced fog/transmission | BLOCKED | No complete CPU or Xenos pass; unsupported requests are diagnosed; SSAO, near/far DOF and glow use documented CPU screen-space approximations |
| Rendering | Xenos GPU-accelerated backend and shader compiler | NOT STARTED | Design/staging plan in `docs/XENOS_BACKEND_DESIGN.md`; implementation requires GPU resource/fence/cache lifecycle and shader-subset probe |
| Export | Native Xbox 360 editor preset, 32-bit target and sidecar PCK contract | IMPLEMENTED | export/export.cpp; pinned host-editor export smoke test not executed |
| Export | Build-time XEX title ID/name/version metadata | IMPLEMENTED | SCsub and build_godot_port.sh validate and pass the pinned xsdk elf2xex inputs; host validation tests pass, target build unverified |
| Export | Per-preset title ID/name/version and isolated save namespace | IMPLEMENTED | `xex_metadata_patch.h` patches XEX2 execution/resource/title-database fields and rebuilds SHA-1 digests; exporter options and `modify_template()` wired; host fixture tests pass, console save-isolation unverified |
| Export | Editor/template distribution bundle, manifests and checksums | IMPLEMENTED | `package_release.py` and `install_editor_bundle.sh` produce/validate a versioned no-`.tpz` bundle with manifests and SHA256SUMS; host tests pass |
| Validation | Host static/source fixtures and portable C++ helper tests | IMPLEMENTED | `run_host_tests.sh` and `ci_checks.sh` pass locally, including SConscript path/no-`__file__`, C++/Python XEX version parity/overflow, `VERSION`/CHANGELOG sync, canvas lights, exact tonemap modes, XEX metadata, PCK, packaging, setup, OS/TLS, rendering sampler/material/environment, benchmark and structural tests; target and console behavior remain unverified |
| Validation | Current-head PowerPC compile/link/XEX and editor export | IN PROGRESS | CI updated with source caches, versioned artifacts and validation fixtures; requires pinned xsdk compiler plus host editor and has not run in this environment |
| Hardware | Xbox 360 runtime, audio, hotplug, persistence, XAM UI and display validation | NOT VERIFIED | Requires compatible console or validated emulator |

| Export | Source-pinned XEX build manifest and SHA-256 integrity record | IMPLEMENTED | `scripts/write_build_manifest.py` runs after XEX generation; manifest tests pass, and `package_release.py` verifies/copies manifests with checksums |
## Operational constraints

- The current renderer is CPU based and uploads its framebuffer for presentation. It is not a Xenos accelerated implementation or full GLES2/GLES3 renderer.
- Cross-compilation establishes source/ABI compatibility only; it is not runtime or hardware verification.
- Host fixtures validate deterministic helpers and selected source behavior. They do not model XAM kernel services, FATX storage, XAudio hardware, Xenos rendering or console lifecycle behavior.
- Never mark an item VERIFIED without running the corresponding test or target-level validation.

See docs/ROADMAP.md for the ordered plan, docs/IMPLEMENTATION_CHECKLIST.md for the execution ledger, docs/ARCHITECTURE.md for subsystem boundaries, docs/ENGINE_SERVICES_RENDERING_RESEARCH.md for technical research and docs/PORT_STATUS.md for implementation detail.
