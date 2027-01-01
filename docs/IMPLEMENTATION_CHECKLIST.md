# Implementation checklist

Persistent execution ledger for docs/ROADMAP.md. Update it when implementation or validation status changes. IMPLEMENTED is not VERIFIED; host tests cannot verify XAM, XAudio, FATX, GPU or console behavior.

## Stage 0 — toolchain and source integration

| Item | Status | Evidence / next action |
|---|---|---|
| Preserve Godot 3.5.3 and xsdk pins | IMPLEMENTED | Versions recorded in README.md, FEATURES.md and build scripts |
| Idempotent overlay installer and source patchers | IMPLEMENTED | install_godot_port.sh, patch_godot_xbox360.py and xsdk patchers; repeat clean-checkout fixtures |
| PowerPC compiler selection, xsdk link and XEX packager | VERIFIED | detect.py, platform SCsub and build_godot_port.sh; PR #26 current-main-equivalent PowerPC Debug/Release build and XEX packaging passed in [run 52347459894](https://github.com/radmanplays/Godot-xbox360/actions/runs/52347459894); console execution remains unverified |
| One-command clean setup with prerequisite diagnostics | IMPLEMENTED | `scripts/setup.sh` supports `--check`/`--build`, validates Python/Godot/xsdk pins and reports missing build tools; `tests/test_release_tools.py` covers preflight cases. Target build remains separate. |
| Reproducible template metadata and artifact manifest | IMPLEMENTED | `write_build_manifest.py`, `verify_build_manifest.py`, CI artifact names with `VERSION`/commit, and `package_release.py` checksums/manifests. `VERSION` now matches `0.7.0-experimental`; `ci_checks.sh` and `test_release_tools.py` guard the version/CHANGELOG match. The pinned PowerPC workflow passes in CI. |
| SCons overlay path resolution without Python `__file__` | IMPLEMENTED | `platform/xbox360/SCsub` uses `env.Dir("#platform/xbox360")` and `env.File("#platform/xbox360/title_metadata.py")`; `test_scaffold.py` executes the SConscript with a mock env and no `__file__`. The pinned PowerPC workflow passes in CI. |
| Overflow-safe C++/Python XEX version validation | IMPLEMENTED | `parse_version` and both Python validators accumulate bounded ASCII components with 4/4/16/8-bit limits before overflow; `test_xex_metadata_patch.py` compares C++ and Python accept/reject/value results for boundaries, malformed and 4096-digit inputs. |

## Stage 1 — OS and engine services

| Item | Status | Evidence / next action |
|---|---|---|
| OS entry point, OS_Unix integration and lifecycle | IMPLEMENTED | godot_xbox360.cpp and os_xbox360.cpp; target build required |
| XAM save mount/flush/unmount and user:// mapping | IMPLEMENTED | Save lifecycle/path helpers; physical save read-back required |
| FATX paths, mounted roots, error mapping and unsupported links | IMPLEMENTED | FATX helper and installer patch; SDK runtime edge cases need target fixtures |
| Four-controller input, reconnect and vibration | IMPLEMENTED | Controller helper and OS adapter; console hotplug/motor test required |
| Audio conversion and queue callback close/reopen barrier | IMPLEMENTED | Audio helper/driver and pinned xsdk patch; physical output unverified |
| IPv4 TCP/UDP/DNS and Mbed TLS entropy adapter | IMPLEMENTED | Unix source patch and entropy helper; current pinned build and TLS handshake required |
| Audit remaining inherited OS services | IMPLEMENTED | `OS_Xbox360` explicitly overrides `shell_open`, `set_cwd`, screen/display queries, power state, virtual keyboard, native video, mouse/window state, IME, icons, attention, model/unique ID, keep-screen-on, handheld vibration and screen orientation; `is_userfs_persistent()` returns the XAM mount state. `test_os_helpers.py` checks declarations and mount-state wiring. Target build/validation pending. |
| Full POSIX filesystem, IPv6/multicast/System Link | BLOCKED | FATX/xsdk limitations documented in FEATURES.md and PORT_STATUS.md; `resource_path_helpers.h` audits res/user/game roots without claiming kernel validation |

## Stage 2 — 2D and Viewport rendering

| Item | Status | Evidence / next action |
|---|---|---|
| CPU framebuffer, CanvasItem primitives and textured drawing | IMPLEMENTED | software_canvas.h and rasterizer; host pixel fixtures |
| Nine-patches, 2D mesh/MultiMesh and sampler subset | IMPLEMENTED | Helper fixtures and software canvas dispatch |
| CanvasItemMaterial blend-mode dispatch | IMPLEMENTED | Six blend tokens and CPU equations; parser/pixel cases in commit 9ee79be |
| Shared mipmap, anisotropic-LOD and sRGB-aware texture sampler | IMPLEMENTED | `rendering_features.h` sampler/LOD/downsample helpers wired into `software_canvas.h`, `software_3d.h` and both `rasterizer_xbox360.cpp` texture caches; `test_rendering_features.cpp` and source checks pass; target rendering unverified |
| CanvasModulate and 2D Light2D Add/Subtract/Mix passes | IMPLEMENTED | Per-item GLES3-style light passes in `rasterizer_xbox360.cpp` with light texture/colour/energy/transform/scale/offset, z range, item mask, dynamically sized light contexts and `unshaded`/`light_only` metadata; `xbox360_canvas_light_blend` and software-canvas pixel tests cover ADD/SUB/MIX/MASK/energy/outside UV; `light_masked` base-pass exclusion and source-wiring checks pass. Target rendering unverified; shadows, normal maps and distinct MASK behavior remain open. |
| Antialiased 2D lines, polylines and polygons | IMPLEMENTED | `xbox360_line_coverage` plus coverage-aware `put_pixel_coverage` and AA dispatch; connected and closed polylines assign each pixel to the nearest segment so joins draw one union coverage value. Polygons (including textured and skinned vertices) fill then draw a vertex-colour coverage-based outline using point order or `antialiasing_use_indices`, with closed-loop seam ownership; the outline does not sample the polygon texture. Triangle-strip polyline fills submit their strip geometry like pinned non-overlay GLES3. Host pixel/helper tests cover partial coverage, multiply blending, translucent joins, outlines and 2D skinning; target rendering unverified. |
| CPU 2D and 3D particles | IMPLEMENTED IN SOURCE | Basic CPU particle storage/simulation with point/sphere/box/ring and point-texture/directed-point emission (position, optional normal and color textures), gravity, velocity/direction/spread, damping, scale/lifetime randomness, colour, explosiveness, fixed FPS, pre-process, one-shot, speed scale and LocalCoords; scene draw-pass meshes and CanvasItem textured quads render active particles. Point/directed-point texture emission reads source texels, applies optional normals and per-point colors; unsupported custom ShaderMaterial and trail_divisor requests are explicitly diagnosed. Turbulence, attractors, collisions, trails, sub-emitters and shader process materials remain open. Host helper/source tests pass; target rendering unverified. |
| CanvasItem shader programs, custom params, light shadows and normal maps | BLOCKED | Requires shader/shadow architecture; current path reports unsupported. Basic particle rendering is implemented separately. |
| 2D draw batching/ordering and compressed texture-format coverage | IN PROGRESS | BC1-BC5 S3TC/RGTC, ETC1, ETC2 RGB8/RGB8A1/RGBA8, unsigned/signed EAC R11/RG11 and BPTC BC7 decoders are implemented and host-tested. The renderer texture caches try these decoders before Godot decompression. BPTC BC6H float and PVRTC formats are rejected with a named host-tested diagnostic. Whole-frame host fixtures now pin painter order, clip bounds, blend transitions and mixed 2D/3D composition; draw batching itself remains open. |
| Independent software Viewport color/depth targets | IMPLEMENTED | Viewport helpers and rasterizer; golden-scene fixtures remain |
| CPU 2x/4x multisample Viewport targets | IMPLEMENTED IN SOURCE | `software_3d.h` holds per-sample colour/depth planes, rasterizes 3D triangles into them and resolves average colour with nearest depth before post-processing and publication. The sample planes reseed from the base surfaces at each 3D pass start. Host tests pin the sample layout, resolve math, depth and an antialiased edge. The 2D canvas and main screen stay single-sampled, 8x/16x stay unsupported, and target rendering is unverified. |
| BitmapFont/DynamicFont glyph atlas path | IMPLEMENTED | Pinned DynamicFont/BitmapFont emit textured-rect regions; Xbox TYPE_RECT texture cache converts source images to RGBA8; alpha/modulation pixel fixture added |
| Full Control/UI theme, control and interaction semantics | IN PROGRESS | Basic geometry, texture, glyph and clipping paths exist; broader UI scene fixtures and unsupported effect coverage remain |
| Golden-image fixtures, complete target flags and Xenos acceleration | IN PROGRESS | Fixed FNV-1a reference digests for small 2D/3D software scenes and rendering helper tests are added; software depth export and FXAA publication are implemented. The experimental direct-Xenos path submits indexed opaque/untextured triangle streams; eligible frames defer CPU triangle rasterization and restore/replay those triangles if a later unsupported operation rejects the frame. The bounded frame ledger is not complete scene-command capture. PR #35 extracts deferred colour/depth clear restoration into a host-testable helper and adds a compiled fixture plus rejection-order checks (CI pending); this does not yet provide full-scene fallback fixtures. Persistent RID/revision GPU mesh resources, GPU textures/materials, CanvasItems, target parity/performance and external XR remain open. The global GPU setting defaults off. |

## Stage 3 — 3D rendering

| Item | Status | Evidence / next action |
|---|---|---|
| CPU triangle rasterizer, clipping, depth and perspective interpolation | IMPLEMENTED | software_3d.h and existing fixtures |
| Basic SpatialMaterial albedo and diffuse lights | IMPLEMENTED | rasterizer_xbox360.cpp; not PBR parity |
| CPU MultiMesh expansion | IMPLEMENTED | MultiMesh helper tests and scene path |
| Four-influence CPU skeletal skinning and blend shapes | IMPLEMENTED IN SOURCE | Skeleton transforms and four bone weights with inverse-transpose normals/tangent handedness; blend-shape arrays and instance weights blend positions, normals, tangents, colours and UVs with normalized/relative weights. Host helper/source checks pass; target build/runtime validation pending. |
| 3D particles and immediate geometry | IMPLEMENTED IN SOURCE | CPU particle simulation/draw passes and ImmediateGeometry storage/synthetic mesh rendering are wired into scene instances. Curves/ramps/turbulence/collisions/sub-emitters and tangent/UV2 immediate attributes remain open. Host helper/source tests pass; target rendering unverified. |
| LOD selection | IN PROGRESS | CPU distance-threshold LOD selector helper (`xbox360_select_lod_level`) is implemented and host-tested. The decision is recorded in `docs/MESH_LOD_DECISION.md`: Godot 3.5 does not expose per-surface LOD arrays or visibility ranges to this rasterizer, so every visible surface draws at full detail and the port does not fake LOD by dropping geometry. Immediate geometry and basic particles are implemented separately. |
| Approximate metallic shading, unshaded, material next passes and overlays | IMPLEMENTED IN SOURCE | `metallic` diffuse attenuation and specular tint (specular scalar applied once); `flags_unshaded` albedo plus emission; each next-pass chain allows four total passes with cycle detection; `material_overlay` starts a separate chain. Host source checks pass; full PBR parity and target rendering pending. Batch 6 adds per-channel Schlick Fresnel and an energy-conserving diffuse weight to this path. |
| Basic emission, GGX specular/roughness, alpha scissor, linear-light vertex shading, depth fog, exact linear/Reinhard/filmic/ACES/ACES-fitted tonemap and color adjustment | IMPLEMENTED | Material and environment states wired into `rasterizer_xbox360.cpp`; `software_3d.h` depth-writes cutout alpha-scissor fragments; `rendering_features.h` holds the linear-light accumulator (`xbox360_linear_light_*`) that decodes sRGB inputs, mixes diffuse and specular in linear and re-encodes to sRGB, and matches GLES3 tonemap.glsl; host tests distinguish ACES from matrix-based ACES-fitted and pin the lighting math; target rendering unverified |
| Approximate SSAO, depth of field and glow | IMPLEMENTED IN SOURCE | Two-ring 8-sample depth SSAO, near/far box-blur DOF mixed by depth and thresholded box-blur glow with additive/screen/softlight/replace modes; two scratch buffers are reused across frames and glow blurs in place; host helper/source checks pass; documented screen-space approximations, target rendering unverified. |
| PBR, shadows, reflection/GI, sky, SSR, auto-exposure, remaining fog modes | IN PROGRESS | Panorama/ProceduralSky equirectangular background, sky storage, custom FOV/orientation, linear RGBE9995-to-sRGB conversion, linear-light energy, constant-average ambient sky contribution, RGBA8/60 Hz-approximate auto exposure, depth/height fog with display-space transmission, fog sun scattering, CPU screen-space reflections (depth-gradient normal, projected ray march, fade/fresnel/roughness weighting) and render-target FXAA are implemented in source with host helper/source tests. Sky radiance/irradiance/reflection maps, fog ramps/gradient textures, shadow/reflection/GI probes and full PBR parity remain open; CPU vertex lighting now mixes ambient, diffuse and specular in linear light and re-encodes to sRGB, while texture decode, fog transmission and post-processing stay in their existing colour spaces. Per-channel Schlick Fresnel, an energy-conserving diffuse weight and a constant-ambient reflection term are implemented for the vertex-lit path, but reflection probes and image-based lighting remain open. CPU 2x/4x multisample Viewport targets are implemented separately; unsupported requests are diagnosed; target rendering unverified. |
| Reference-image comparisons and transparency stress scenes | IN PROGRESS | Deterministic 3D reference digests are tested. Transparent draw ordering now starts from the farthest-vertex key and then compares screen-space depth planes where triangles share screen area; host helper tests cover the corrected pair order, coplanar ties, disjoint triangles and degenerate screen triangles, and a reference scene draws an overlapping translucent pair in the new order with pinned pixels and a digest. Geometry is not split, so intersecting/cyclic transparency golden scenes remain open. |
| CanvasItem shader subset | IMPLEMENTED IN SOURCE | `xbox360_canvas_shader_constant_tint` accepts a `canvas_item` shader with no uniforms whose fragment function is exactly `COLOR = COLOR * vec4(r, g, b, a);` or `COLOR *= vec4(...)`, and the canvas renderer multiplies the item colour by those values. Host parser and pixel tests pass; every other body keeps the unsupported diagnostic and target rendering is unverified. |
| Xenos GPU resources/shaders/backend | PARTIAL — INTEGRATED IN SOURCE | `xenos_gpu_backend.cpp` loads the pinned bootstrap shaders, configures a position/packed-colour layout and allocates three per-frame GPU vertex/index buffers. A bounded per-frame indexer deduplicates identical CPU-prepared vertices; three presentation slots queue opaque, untextured triangle draws, with each slot fence checked before reuse. Eligible frames defer CPU triangle rasterization and replay saved triangles after late rejection. MSAA targets are excluded from this backend, and untracked submissions retain GPU allocations until device close. The global setting defaults off; Basic3D explicitly opts in for hardware bring-up. Host helper/source tests and cross-build CI are not console pixel/performance proof. Persistent RID/revision mesh resources, GPU textures/materials, CanvasItems, complete scene-command capture and target parity remain open. |

## Stage 4 — exporter and templates

| Item | Status | Evidence / next action |
|---|---|---|
| Native Xbox 360 editor export platform and sidecar PCK contract | IMPLEMENTED | export/export.cpp; `validate_editor_export.sh` fixtures updated; host-editor CI export passes |
| Debug/release template parameterization | IMPLEMENTED | platform SCsub and build script; current artifacts not built here |
| Per-XEX source/revision/title/size/SHA-256 manifest | IMPLEMENTED | `write_build_manifest.py` invoked after packaging; `tests/test_build_manifest.py` passed in local host suite |
| Preset persistence, include/exclude and script-mode export tests | IMPLEMENTED | `validate_editor_export.sh` has three presets, include/exclude, text/binary scripts, default bundle templates and repeat-export assertions; `inspect_pck.py` host tests pass; Godot CI run pending |
| Build-time XEX title ID/name/version validation | IMPLEMENTED | title_metadata.py mirrors the pinned elf2xex 4/4/16/8-bit version parser with overflow-safe bounded accumulation; C++/Python parity and boundary/overflow tests pass |
| Per-preset XEX metadata and isolated save IDs | IMPLEMENTED | `xex_metadata_patch.h` patches XEX2 execution/resource/title-database metadata and rebuilds digests; exporter options and `modify_template()` wired; `test_xex_metadata_patch.py` passes. Target save-isolation test pending. |
| Combined editor/template bundle, checksums and release packaging | IMPLEMENTED | `package_release.py`, `install_editor_bundle.sh` and CI bundle artifact; host tests pass |

## Stage 5 — compatibility and maintainability

| Item | Status | Evidence / next action |
|---|---|---|
| Feature compatibility matrix | IMPLEMENTED | FEATURES.md; update with each capability |
| Persistent ordered implementation ledger | IMPLEMENTED | This file |
| Host helper/structural test infrastructure | IMPLEMENTED | tests/test_port.py, tests/test_export_workflow.py and portable C++ fixtures |
| Clean-checkout install, patch idempotence and generated-file cleanliness | IMPLEMENTED | `scripts/ci_checks.sh` runs syntax/format/pin/generated-file checks and host tests; the final local run passed before commit |
| Headless import/export fixtures using real projects/resources | IMPLEMENTED | `validate_editor_export.sh` creates input-map/2D/script/resource/include-exclude fixtures and runs headless import+exports; passes in CI with synthetic templates |
| CPU renderer performance and memory regression benchmarks | IMPLEMENTED | `run_benchmarks.sh` plus 3D and 2D canvas benchmarks; smoke tests pass; no console performance claim |
| Remove duplicate manual packaging paths | NOT STARTED | Retain legacy helper until native exporter is validated |

## Validation record — CanvasItem blend modes

- Inspected the CanvasItem dispatcher, material/shader RID storage, pinned Godot 3.5.3 GLES3 blend-state selection and CPU pixel compositor.
- Added parser fixtures for six render modes, comments/strings, shader type rejection and token boundaries.
- Added pixel fixtures for add/subtract/multiply/premultiplied-alpha/disabled on opaque and transparent targets, including disabled-mode fallback.
- Source changes are in commit 9ee79be3253f0ecdf46a818ccc5ce8a9b371843a.
- Execution status: NOT RUN in this environment. No local working tree or local compiler/build toolchain is available. Run bash scripts/run_host_tests.sh and then the pinned PowerPC build before any new implementation/build item is marked VERIFIED.
- Hardware status: NOT TESTED. Xbox 360 hardware or a validated emulator is required for XAM, XAudio, FATX, display and controller validation.
