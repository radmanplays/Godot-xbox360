# Roadmap

## Stage 0 — xsdk bring-up
- [x] CMake title using xsdk toolchain and ELF-to-XEX conversion.
- [x] GPU/display startup, controller polling and frame presentation smoke test.
- [ ] Physical-console test and log/capture.

## Stage 1 — Godot platform runtime
- [x] Godot 3.5.3 platform folder layout, `detect.py`, `SCsub` and process entry point.
- [x] `OS_Xbox360` main loop and core file/directory access registration.
- [x] XAM controller input translation to Godot joypad events.
- [x] xsdk 48 kHz audio output driver and host-side sample conversion tests.
- [x] SCons compiler/linker configuration and XEX packaging action.
- [x] Default exported-PCK boot argument and sidecar title packaging helper.
- [x] Clean cross-build against the pinned source with the real toolchain (automated in `.github/workflows/powerpc-build.yml`; successful XEX artifact uploaded).
- [ ] Run a simple `.pck` project on console and validate resource discovery.

## Stage 2 — platform services
- [ ] Validate the bridged system-time/xsdk-GPU timer on hardware, including the GPU-open transition and long-duration precision.
- [ ] Mount a per-user XAM save package and map `user://` to it.
- [ ] Verify `game:` paths and packaged resource access.
- [ ] Validate audio timing, channel layout, underrun behaviour and teardown.
- [ ] Verify controller reconnection, dead zones, Y-axis direction and vibration.

## Stage 3 — graphical 2D engine
- [x] Add an experimental CPU framebuffer and xsdk display presentation path.
- [x] Implement a restricted CanvasItem subset: rectangles, lines, circles, triangle strips, indexed polygons and textured rectangles/primitives.
- [x] Add interpolated vertex colours and gradient line segments to supported commands.
- [x] Add host-side unit tests for clipping, straight-alpha blend, gradient lines, interpolated triangle fill and texture sampling.
- [ ] Implement independent viewport/render-target surfaces and ViewportTexture support.
- [ ] Add nine-patches, full texture flags/filtering, more blend modes, custom shaders/materials and complete font coverage.
- [ ] Replace the CPU Canvas implementation with or supplement it by a Xenos GPU-accelerated backend.
- [ ] Verify frame pacing, memory use, display orientation and Guide behaviour on hardware.

## Stage 3b — basic 3D scene renderer
- [x] Wire a custom `RasterizerSceneXbox360` into Godot's render-scene callback.
- [x] Rasterize indexed/unindexed triangles, triangle strips and fans with a software z-buffer.
- [x] Transform positions/normals, clip near/far planes and interpolate colour/UV/depth for perspective and orthographic cameras.
- [x] Add vertex colours/normals, a basic `SpatialMaterial` albedo colour/texture path and CPU RGBA8 texture sampling.
- [x] Add directional, omni and spot diffuse lights, cull masks, environment ambient light and solid colour backgrounds.
- [x] Add a rotating cube/sphere reference scene and host tests for depth, interpolation, alpha and texture sampling.
- [ ] Add independent render targets/Viewports and ViewportTexture support.
- [x] Add an approximate back-to-front transparent triangle pass for common non-intersecting geometry.
- [ ] Implement exact sorting for intersecting/cyclic geometry, material overlays/next passes and alpha-scissor behaviour.
- [ ] Implement texture filtering/mipmaps, normal maps, broader SpatialMaterial features and custom shaders.
- [ ] Add skeletons, blend shapes, multimeshes, particles, shadows, reflection probes, GI and environment effects.
- [ ] Evaluate Xenos GPU acceleration after the CPU pipeline is cross-built and validated.
- [ ] Cross-build and run 2D/3D smoke scenes on hardware; profile CPU cost and memory.

## Stage 4 — export workflow
- [x] Automate PCK export through an existing Godot editor preset and place the PCK beside the built runtime XEX.
- [ ] Verify `game:` sidecar-PCK lookup on an Xbox 360 or compatible test environment.
- [x] Add a native Godot Editor `EditorExportPlatform` and Xbox 360 export preset to the overlay; SCons discovers it from `platform/xbox360/export/export.cpp` when building an editor.\n- [ ] Build a host Godot editor with the exporter and test preset persistence, custom XEX templates, resource filtering and XEX/PCK output end to end.
- [ ] Generate stable title IDs and configurable dashboard metadata in the XEX build/template workflow; editor preset metadata is not yet wired to `elf2xex.py`.
- [ ] Add one-click deployment only if the homebrew setup supports it safely/reliably.

## Stage 5 — compatibility and optimization
- [ ] Profile memory and frame times on Xbox 360 hardware.
- [ ] Decide whether the restricted software 2D/3D profile is viable before investing in a full Xenos backend. The target XEX currently uses only the restricted CPU renderer.
- [ ] Test saves, audio, input, resource loading, exit and Guide interactions.
- [x] Document unsupported engine features and runtime limits.
