# Xbox 360 platform port — implementation boundary

This folder adds an experimental Godot 3.5.3 platform target for xsdk. It includes a restricted **CPU-based 2D software canvas renderer** and a first **CPU-based 3D mesh scene renderer**. It is not a finished production renderer. The pinned PowerPC cross-build and XEX packaging now pass in GitHub Actions; runtime behavior on emulator/console remains unverified.

## Implemented in source

- Godot `main()` entry point and `Main::setup / start / iteration / cleanup` loop.
- `OS_Xbox360` OS singleton and Unix-style resource file/directory access registration.
- Xbox controller polling with reconnect handling and conversion to Godot joypad events.
- Correct signed trigger-axis range: -1 released and +1 fully pressed.
- xsdk 48 kHz audio output driver with stereo/surround selection, planar float conversion and guarded teardown.
- SCons compiler configuration for `powerpc-xsdk-elf`, static linking against `libxsdk.a`, and XEX packaging through xsdk's `elf2xex.py`.
- Bounded sidecar PCK path derivation from XAM's loaded XEX image name; the `.xex` suffix is replaced by `.pck`, matching Godot's standard PC exporter output basename.
- Native Godot 3.5.3 `EditorExportPlatformPC`-based Xbox 360 preset, auto-discovered by SCons; it fixes the architecture to 32-bit PowerPC, disables desktop block-compression options and exports an XEX template plus sidecar PCK.
- `RasterizerXbox360`, a restricted `RasterizerDummy`-derived platform rasterizer that initializes xsdk GPU/display ownership, renders into a 1280×720 CPU framebuffer and presents via `xsdk_texture_upload_rows` / `xsdk_present_*`.
- `RasterizerCanvasXbox360`, which handles rectangles, lines, circles, Godot-triangulated polygons, indexed or sequential triangle arrays, triangle-strip polylines and basic textured rectangles (nearest-neighbour sampling, basic flips/regions/tiled rectangles, and per-vertex colour interpolation for supported triangle/line commands).
- `RasterizerSceneXbox360`, wired through `Rasterizer::get_scene()`, which handles mesh instances with triangle, triangle-strip and triangle-fan surfaces; vertex positions, normals, colours and UV0; indexed and unindexed arrays; camera/model transforms; near/far clipping; perspective-correct interpolation; z-buffering; and basic solid-colour world backgrounds.
- A restricted material/light path: instance-wide material overrides and per-instance surface materials, then mesh-surface fallback; `SpatialMaterial` albedo colour and albedo texture; nearest-neighbour RGBA8 CPU sampling cached for one scene render; directional/omni/spot diffuse light with colour, energy, range, attenuation, spot cone and cull masks; environment ambient colour/energy.
- `software_3d.h`, a testable CPU triangle rasterizer with top-left edge coverage, depth testing, perspective-correct attribute interpolation, source-over blending, RGBA8 nearest sampling and repeat/clamp support.
- A bridged monotonic tick source: system-time ticks before GPU startup, then the xsdk GPU clock rebased to the same elapsed-time epoch.
- Host-unit-tested software primitives for clipping, straight-alpha blending, gradient lines, interpolated triangles, circles and textured sampling.

## Renderer limitations

The renderer is deliberately a small compatibility slice, not a port of GLES2/GLES3 or a Xenos shader compiler. The basic 3D code is implemented in source but has not been target-built or hardware-validated. It currently does not implement:

- Xenos GPU-accelerated drawing, GLES, shader translation or custom spatial/canvas shaders.
- PBR/material response, specular/metallic/roughness, normal maps, emission, UV2/lightmaps, detail/triplanar textures, mipmaps, bilinear/anisotropic sampling or full texture flags.
- Shadow maps, shadow receiving, reflection probes, GI probes, sky rendering, fog, SSAO/SSR/DOF/glow or post-processing.
- Skeleton deformation, blend shapes, multimeshes, particles, immediate geometry, LOD or shadow geometry passes.
- Properly sorted 3D transparency, alpha-scissor, material overlays and next passes. Alpha-zero fragments do not write depth; partial alpha blends without depth writes, but full transparent ordering is not implemented.
- Independent viewport/render-target buffers or ViewportTexture correctness; the path still draws into one main screen framebuffer.
- CanvasItem material shaders, custom shader code, canvas lights, nine-patches, meshes, multimeshes, particles, copy-back-buffer effects or all texture flags/filtering modes.
- Polygon triangulation is supplied by Godot's `Geometry::triangulate_polygon`; the renderer consumes that index list. Triangle-array commands without an index vector are interpreted as sequential groups of three vertices.
- Advanced blending modes, anti-aliasing, mipmapping, linear filtering, sRGB correctness or GPU-side texture management.

Textured rectangles are sampled from Godot image data using a CPU nearest-neighbor path. This can make basic sprites and bitmap-font atlases visible, but it is not yet optimized and must be profiled on actual hardware.

## Platform services still needing validation

- Execute the generated XEX on Xbox 360 hardware or a compatible emulator and inspect startup/SDK logs. The full pinned Godot 3.5.3 PowerPC cross-build and XEX packaging now pass in CI.
- Verify memory usage and allocation failures, frame pacing, image formats, texture uploads and display orientation on hardware.
- Verify `game:` path semantics and loaded-image-derived sidecar PCK resource discovery on console.
- Validate the bridged timer on hardware. The platform uses `KeQuerySystemTime` before renderer startup and the documented xsdk GPU clock afterwards, preserving the elapsed-time epoch; the XSDK clock's rate and monotonic behaviour still need target verification.
- Mount per-user XAM save packages and map `user://` to persistent storage.
- Validate channel layout, audio underruns, audio teardown and controller reconnect/vibration.
- Build a host Godot editor with the new exporter and validate preset creation, template selection, resource export and XEX/PCK output end to end; package and install official debug/release XEX templates.

## Build and test

Install this folder as `GODOT_SOURCE/platform/xbox360`, then run `scripts/build_godot_port.sh` from the kit. The desktop demo project starts with `scenes/Basic3D.tscn`, a rotating cube/sphere scene that exercises basic mesh geometry, albedo materials, a directional light, ambient light and a solid world background. It provides a desktop reference, not proof of Xbox hardware support.

Host tests can be run with:

```bash
python3 tests/test_scaffold.py
python3 tests/test_port.py
```

The host tests do not compile the Godot platform overlay, verify SDK ABI compatibility, create an XEX, or test a console. The separate PowerPC GitHub Actions workflow now compiles and packages the XEX successfully; neither CI nor host tests validate runtime behavior. Do not treat a successful build as complete port validation.
