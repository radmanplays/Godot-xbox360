# Architecture

## Current stack

```text
Godot project scripts / scenes / resources
                |
       Godot 3.5.3 runtime
                |
           OS_Xbox360
    |            |            |
 files/time   XAM gamepad   xsdk audio
    |            |            |
 FileAccessUnix InputDefault  xsdk_audio_* queue
                |
        VisualServerRaster
                |
       RasterizerXbox360
        |                       |
 CanvasItem subset       Scene / mesh subset
        |                       |
       CPU ARGB framebuffer + z-buffer
                       |
      xsdk texture upload / present
                      |
                 xsdk_present
                      |
                Xbox 360 display
                      |
           PowerPC GCC / xsdk -> XEX
```

The separate `bootstrap/` title now performs an actual Xenos triangle draw through xsdk (shader load, vertex fetch, draw, eDRAM resolve and fence). It is only a hardware bring-up probe; it does not share the Godot rasterizer or enable GPU rendering in the game runtime.

The custom rasterizer is derived from Godot's dummy rasterizer to reuse retained CPU image data and the broad Godot API surface. It replaces the no-op CanvasItem renderer and 3D scene renderer with restricted CPU implementations. The 2D path handles selected CanvasItem commands; the 3D path consumes Godot mesh surface arrays, transforms and cull lists, then rasterizes triangles into the same 1280×720 framebuffer with a floating-point depth buffer. Mesh transforms/normals/lighting are cached per used vertex within a surface. Converted texture caches (16 MiB per renderer, with LRU pruning) hold optional mip chains and feed a shared CPU sampler with triangle-footprint LOD, anisotropic LOD approximation, trilinear filtering and sRGB-aware filtering. Transparent triangles are queued after opaque geometry and stably sorted by mean camera depth. The scene pass then applies CPU post-process approximations (SSR, SSAO, near/far DOF blur) with reusable scratch buffers, depth/height fog with transparent transmission and sun scattering, an HDR-linear tonemap/color-adjust post-process (exact Godot 3.5.3 GLES3 linear/Reinhard/filmic/ACES/ACES-fitted paths, approximate 60 Hz RGBA8 auto exposure) and in-place thresholded box-blur glow before presentation; render-target textures pass through a compact FXAA publication filter. These effects are screen-space approximations, not GLES3 multi-pass kernels. Basic CPU particle simulation and immediate-geometry synthetic meshes feed the same scene path. The completed framebuffer is converted into the tiled display surface using xsdk's texture-upload helper.

## Rendering boundary

Both rendering paths are CPU-only. The 3D slice supports triangle/strip/fan MeshInstance geometry, camera projection and depth, vertex attributes, CPU skeletal skinning and blend shapes, `SpatialMaterial` albedo colour/texture, alpha-scissor cutouts, `flags_unshaded`, emission add/multiply, approximate Blinn-Phong specular/roughness, approximate metallic shading, bounded material next passes/overlays, directional/omni/spot diffuse lighting, panorama/ProceduralSky equirectangular `ENV_BG_SKY` backgrounds (custom FOV/orientation/energy, RGBA8-clamped), constant-average ambient sky contribution, depth/height fog, transparent fog transmission, tone mapping, auto exposure, colour adjustment, approximate SSAO/DOF/glow and a CPU directional shadow map (frustum-fitted 512×512 depth map sampled per vertex with 2×2 PCF for the first shadow-enabled directional light, cached until camera/light/mesh-revision/caster transforms change; projected surface vertices are cached across partial rebuilds). CPU 2D light shadows/occluders use light-local occluder segment ray tests with `shadow_color` mixing and gradient falloff; PCF filters are approximated by the gradient and `shadow_smooth` is unused. The 2D path supports a limited CanvasItem command subset, BitmapFont/DynamicFont glyph atlases through textured rectangles, six `CanvasItemMaterial` blend modes, CanvasModulate, CPU Light2D Add/Subtract/Mix passes with dynamically sized light contexts (light texture/colour/energy/transform/z-range/item mask), antialiased lines, connected/closed polylines with nearest-segment join ownership, filled antialiased polygons (including textured/skinned vertices) with vertex-colour coverage outlines, CPU 2D skeleton storage/polygon skinning and independent software Viewport color/depth targets with texture publication/compositing. Basic CPU particles (2D/3D), immediate geometry, fog sun scattering, approximate SSR and render-target FXAA are implemented in source. Both paths use the shared nearest/bilinear/trilinear mip sampler with anisotropic LOD and sRGB-aware filtering. Neither path compiles Godot shader bodies or submits Xenos draws. Advanced render-target flags (MSAA, depth export, external XR), 2D light shadows, normal maps without a base texture UV, full particle features (curves/ramps, turbulence, collisions, trails, sub-emitters), full PBR, omni/spot shadow maps and shadow atlases, sky radiance/irradiance/reflection maps, reflection/GI probes, fog ramps/gradient textures, automatic mesh LOD generation remains unsupported (a CPU distance-threshold selector helper is implemented), linear-light 3D shading (a linear-light channel scaling helper is implemented) and exact transparent ordering for intersecting geometry remain unsupported. The renderer is not Xenos-accelerated, and console performance has not been measured. See `PORT_STATUS.md` for the detailed contract.

## Build, CI and release flow

Pinned Godot/xsdk checkouts and toolchain caches feed the PowerPC workflow. After debug/release XEX builds, `write_build_manifest.py` records revisions, title metadata, size and SHA-256; `package_release.py` verifies those manifests and creates a versioned bundle with `release-manifest.json` and `SHA256SUMS`. The custom host editor is built in a separate workflow; `validate_editor_export.sh` exercises the Xbox 360 export platform against valid synthetic XEX fixtures, PCK entry checks and per-preset metadata. `scripts/ci_checks.sh` checks pins, syntax/formatting, generated-file cleanliness, the host regression suite and a host syntax check of `rasterizer_xbox360.cpp` against the pinned Godot 3.5.3 headers with minimal xsdk stubs. None of these jobs replaces a target build or console run.

## Xenos backend preparation

The CPU renderer remains the fallback/reference path. `docs/XENOS_BACKEND_DESIGN.md` records the staged Xenos plan: resource/fence lifetimes, a small shader-input/translation subset, CanvasItem first, then textured meshes and environment passes, with deterministic host reference images and ABI compile probes before target execution.

## Why a CPU renderer first?

xsdk provides low-level Xenos GPU command submission, render targets, texture/shader helpers and display presentation. The bootstrap's triangle path confirms the intended low-level API sequence in source, but target execution remains unverified. Godot 3.5 expects a broad Rasterizer/VisualServer API. CPU rendering isolates platform runtime and display bring-up, lets host tests verify geometry and pixel behaviour, and makes simple 2D/3D scenes possible before a full Xenos command/shader backend is attempted. A future backend must be benchmarked end-to-end and selected only when it beats the CPU implementation for the workload; a GPU copy of an already CPU-rendered framebuffer is not acceleration.


## Engine tick source

`OS_Xbox360::get_ticks_usec()` uses `KeQuerySystemTime` before the xsdk GPU/display is ready. Once the renderer has opened the GPU, it samples `xsdk_gpu_clock()` and rebases that counter onto the already-running elapsed-time epoch. The xsdk header documents 498.75 GPU-clock ticks per microsecond; `timer_helpers.h` converts this rate without multiplying the full 64-bit value first. A mutex protects first-use/rebase across the main and audio threads. Target hardware testing is still required to confirm the timing behaviour under suspend, dashboard/Guide transitions and GPU teardown.
