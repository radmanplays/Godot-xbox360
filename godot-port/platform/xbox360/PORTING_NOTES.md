# Xbox 360 platform port — implementation boundary

This folder adds an experimental Godot 3.5.3 platform target for xsdk. It includes a restricted **CPU-based 2D software canvas renderer** and a first **CPU-based 3D mesh scene renderer**. It is not a finished production renderer. A fresh pinned PowerPC cross-build and XEX packaging run is required for the current branch; runtime behavior on emulator/console remains unverified.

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
- RasterizerCanvasXbox360 handles rectangles, lines, circles, Godot-triangulated polygons, indexed/sequential triangle arrays, triangle-strip polylines, textured rectangles, nine-patches, 2D mesh/MultiMesh commands, UV clipping, repeat/mirrored repeat and nearest/bilinear sampling.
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
- Skeleton deformation, blend shapes, MultiMesh physics interpolation, particles, immediate geometry, LOD or shadow geometry passes remain unsupported. Basic CPU MultiMesh rendering is implemented.
- Properly sorted 3D transparency, alpha-scissor, material overlays and next passes. Alpha-zero fragments do not write depth; partial alpha blends without depth writes, but full transparent ordering is not implemented.
- Advanced render-target behavior such as external XR surfaces, depth texture export, MSAA/FXAA and every update/flag combination remains unsupported. Independent software Viewport color/depth buffers and ViewportTexture publication are implemented.
- CanvasItem shader pixel execution, custom material parameters, Canvas lights, particles, copy-back-buffer effects and several texture flags remain unsupported. Nine-patches, 2D meshes/MultiMeshes, BitmapFont/DynamicFont glyph atlas rectangles and CanvasItemMaterial blend modes are implemented. Text rendering uses the texture-region path; full Control/theme parity is not claimed.
- Polygon triangulation is supplied by Godot's `Geometry::triangulate_polygon`; the renderer consumes that index list. Triangle-array commands without an index vector are interpreted as sequential groups of three vertices.
- CanvasItemMaterial mix/add/sub/mul/premultiplied-alpha/disabled blend-mode dispatch is implemented and host-fixtured; antialiasing, mipmapping, anisotropic filtering, sRGB conversion and GPU-side texture management remain unsupported.

Textured rectangles are sampled from Godot image data using CPU nearest or bilinear filtering according to the texture filter flag. The path is not yet optimized and must be profiled on actual hardware.

## Platform services still needing validation

- Rebuild the current commit using the pinned PowerPC toolchain, then execute the generated XEX on Xbox 360 hardware or a compatible emulator and inspect startup/SDK logs.
- Verify memory usage and allocation failures, frame pacing, image formats, texture uploads and display orientation on hardware.
- Verify `game:` path semantics and loaded-image-derived sidecar PCK resource discovery on console.
- Validate the bridged timer on hardware. The platform uses `KeQuerySystemTime` before renderer startup and the documented xsdk GPU clock afterwards, preserving the elapsed-time epoch; the XSDK clock's rate and monotonic behaviour still need target verification.
- Mount per-user XAM save packages and map `user://` to persistent storage.
- Validate channel layout, audio underruns, audio teardown and controller reconnect/vibration.
- Build a host Godot editor with the new exporter and validate preset creation, template selection, resource export and XEX/PCK output end to end; package and install official debug/release XEX templates.

## Build and test

Install this folder as `GODOT_SOURCE/platform/xbox360`, then run `scripts/build_godot_port.sh` from the kit. XBOX360_TITLE_ID must contain eight hexadecimal digits, XBOX360_TITLE_NAME must be non-empty and printable, and XBOX360_TITLE_VERSION must use major.minor.build.fix with 4/4/16/8-bit components. These build-time metadata fields are not per-project editor preset settings. The desktop demo project starts with `scenes/Basic3D.tscn`, a rotating cube/sphere scene that exercises basic mesh geometry, albedo materials, a directional light, ambient light and a solid world background. It provides a desktop reference, not proof of Xbox hardware support. OS-native video playback and shell URL opening are unavailable; clipboard storage is process-local and power-state queries remain unknown. Relative/current-directory changes are supported by the pinned xsdk path layer.

Host tests can be run with:

```bash
python3 tests/test_scaffold.py
python3 tests/test_port.py
```

The host tests do not compile the Godot platform overlay, verify SDK ABI compatibility, create an XEX, or test a console. A host helper test run does not compile the whole Godot overlay against the PowerPC toolchain, produce a target-verified XEX, execute the project on a console, or validate XAM/XAudio/Xenos runtime behavior. A fresh target build and hardware run remain separate validation gates. Do not treat a successful helper test as complete port validation.


## XEX artifact manifest

The repository build script creates an atomic `<XEX filename>.manifest.json` beside the copied template. It contains the actual Git revisions of the Godot source and xsdk checkout, explicit booleans for whether each equals the pinned revision, the debug/release target, PowerPC architecture, validated XEX title fields, file size and SHA-256. The script refuses to create a manifest for a missing or empty XEX. The manifest can be checked with standard JSON and SHA-256 tools. It is per-template metadata, not a combined editor/template distribution bundle.
