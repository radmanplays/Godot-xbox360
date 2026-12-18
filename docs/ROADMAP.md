# Roadmap — code and CI scope

This roadmap tracks work that can be implemented or validated through source changes, host-side tests, reproducible builds and GitHub Actions. It intentionally excludes console/emulator execution and hardware-only validation.

Status is based on the source currently in this branch. A checked item means the code or automated build exists; it does not imply full Godot feature parity.

## Stage 0 — reproducible toolchain and source integration

- [x] Pin the Godot 3.5.3 source revision and xsdk revision.
- [x] Add an idempotent installer for the Xbox 360 platform overlay.
- [x] Add version-checked Godot compatibility patches for the offline xsdk target.
- [x] Detect the PowerPC xsdk toolchain and configure the SCons compiler/linker.
- [x] Build the xsdk runtime library and ELF-to-XEX packaging tool in CI.
- [x] Cross-compile and link the Godot Xbox 360 runtime and generate an XEX in GitHub Actions.
- [ ] Make clean-checkout setup a single documented command with explicit dependency/version checks and useful failure messages.
- [ ] Add CI caching and artifact naming/version metadata so debug/release outputs are reproducible and easy to consume.

## Stage 1 — Godot engine platform and operating-system services

- [x] Add the Godot platform entry point, SCons platform detector and build target.
- [x] Add the `OS_Xbox360` singleton using supported Unix core services.
- [x] Add system/GPU clock bridging and overflow-safe tick conversion helpers.
- [x] Translate XAM controller state into Godot joypad events.
- [x] Add the xsdk 48 kHz audio output driver and host-side sample conversion tests.
- [x] Derive the sidecar PCK filename from the loaded XEX path.
- [ ] Implement a persistent per-title user-data backend and map Godot `user://` paths to it.
- [ ] Complete filesystem semantics: path normalization, directory creation/removal, metadata, access errors, and consistent `res://`, `user://` and `game:` behavior.
- [ ] Implement controller connection-state handling, dead-zone policy, vibration API mapping and safe teardown.
- [ ] Complete audio queue lifecycle, channel-layout conversion, underrun handling and deterministic shutdown.
- [ ] Define and implement the supported networking surface, or explicitly disable unsupported Godot networking classes/features at registration/build time rather than leaving ambiguous partial support.
- [ ] Audit every registered OS service and replace accidental desktop/POSIX assumptions with an Xbox implementation or an explicit unsupported result.

## Stage 2 — 2D rendering

- [x] Add the 1280×720 CPU framebuffer and xsdk presentation path.
- [x] Implement the current CanvasItem subset: transformed rectangles, lines, circles, polygon/triangle commands and textured primitives.
- [x] Add supported vertex-colour interpolation, gradient lines, clipping and straight-alpha blending.
- [x] Add host-side unit tests for the implemented raster operations and pixel conversion.
- [ ] Implement the remaining common CanvasItem commands and draw modes, including nine-patches, texture regions/flags, modulation, blend modes and consistent filtering.
- [ ] Add CanvasItem material/shader handling or clearly reject unsupported shader materials.
- [ ] Add independent Viewport/render-target storage and ViewportTexture support.
- [ ] Expand font, text, clipping and transform behavior to cover the common Godot 3.5 UI/control use cases.
- [ ] Add deterministic host image tests for representative 2D scenes and rendering edge cases.
- [ ] Evaluate and implement a Xenos-accelerated 2D path if the CPU renderer cannot meet the documented performance budget.

## Stage 3 — 3D rendering

- [x] Wire a custom `RasterizerSceneXbox360` into Godot's scene-render callback.
- [x] Rasterize indexed/unindexed triangles, strips and fans with clipping and a depth buffer.
- [x] Support camera transforms, perspective/orthographic projection, vertex colours/normals and perspective-correct UV interpolation.
- [x] Add basic SpatialMaterial albedo colour/texture support and directional, omni and spot diffuse lighting.
- [x] Add ambient environment colour, solid backgrounds and an approximate transparent-triangle pass.
- [x] Add host-side tests for depth, interpolation, alpha and texture sampling.
- [ ] Complete material state: texture filtering/mipmaps, normal maps, specular/metallic/roughness, emission, alpha modes, overlays and next passes.
- [ ] Implement skeleton deformation, blend shapes, multimeshes, particles, LOD and immediate geometry.
- [ ] Implement shadow maps, reflection probes, GI probes, sky/environment effects and post-processing, or expose clear feature exclusions.
- [ ] Add independent render targets/Viewports and ViewportTexture integration.
- [ ] Improve transparent ordering beyond average triangle depth and cover intersecting/cyclic geometry.
- [ ] Add host reference-image tests for the supported 3D feature matrix.
- [ ] Design and implement a Xenos GPU backend, shader translation/compilation and GPU resource lifecycle; retain the CPU renderer as a fallback/reference path.

## Stage 4 — native editor exporter and templates

- [x] Add a native Godot 3.5.3 `EditorExportPlatform` for Xbox 360.
- [x] Use SCons' platform-exporter discovery to compile the exporter and generate its registration call in the custom editor.
- [x] Compile the host editor and exporter source in CI; the build log includes `platform/xbox360/export/export.cpp` and generated exporter registration.
- [x] Define the Xbox 360 preset as 32-bit PowerPC and hide desktop-only texture compression options.
- [x] Inherit Godot's resource export pipeline to create a sidecar PCK beside the XEX template.
- [ ] Finish the editor CI smoke test: correct the output binary path and verify both debug/release exports using mock XEX templates plus generated PCK files.
- [ ] Verify preset persistence, include/exclude filters, script export modes and custom template selection in automated project fixtures.
- [x] Parameterize the runtime build script and SCons packaging target for distinct debug/release XEX filenames; add CI steps to build and upload both named templates (the new workflow run must still pass before the artifacts are considered validated).
- [ ] Validate both template artifacts and their title metadata in a successful CI run.
- [ ] Add a no-`.tpz` custom editor bundle that includes/configures the matching templates; keep a `.tpz` as an optional convenience package only.
- [ ] Wire export-preset title metadata into the XEX packaging step, with validated title ID/name/version fields.
- [ ] Add CI artifact manifests, checksums and a release packaging script for the editor plus templates.

## Stage 5 — compatibility, diagnostics and maintainability

- [x] Add host regression tests for platform helpers, software raster primitives, audio conversion and sidecar path handling.
- [x] Add host validation and PowerPC build workflows.
- [ ] Build a feature-compatibility matrix mapping Godot 3.5 classes/properties to implemented, partial and unsupported behavior.
- [ ] Add CI checks for formatting, patch idempotence, clean installation, source revision pinning and generated-file cleanliness.
- [ ] Add headless project-import/export fixtures for 2D, basic 3D, audio, input mappings, resource loading and script modes.
- [ ] Add host-side performance/memory regression benchmarks for the CPU rasterizers and texture caches.
- [ ] Remove stale scaffolding and duplicate packaging paths once the native editor workflow fully replaces the manual PCK helper.
- [ ] Document supported project settings, renderer limits, unsupported APIs and reproducible editor/runtime build commands.

## Completion criteria for this repository

The port's code/CI milestone is complete when a clean CI job can install the pinned sources, build the PowerPC runtime, build the host editor with the Xbox 360 exporter, build debug/release templates, export a representative Godot project to a matching XEX/PCK pair, and run the host regression/compatibility suite. Unsupported Godot features must be documented and rejected predictably rather than silently pretending to work.
