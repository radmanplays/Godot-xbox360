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
 software CPU canvas    CPU transforms / clipping / lighting
        |                       |
        |               +-------+-------------------+
        |               |                           |
        |        CPU reference raster       eligible opaque triangles
        |               |                           |
        |        CPU ARGB framebuffer         xSDK Xenos draw/depth
        |               |                           |
        +-- software texture upload          eDRAM resolve
                         \                         /
                          +------ xsdk_present ----+
                      |
                Xbox 360 display
                      |
           PowerPC GCC / xsdk -> XEX
```

The separate `bootstrap/` title performs an actual Xenos triangle draw through xsdk (shader load, vertex fetch, draw, eDRAM resolve and fence) as an independent hardware bring-up probe. The Godot runtime now also contains a separate, deliberately narrow `Xbox360XenosGpuBackend`: it accepts CPU-prepared opaque/untextured triangle vertices, issues Xenos triangle-list draws with depth testing, resolves into the presentation buffer through a three-slot vertex-buffer ring; it waits on each slot fence only when that slot is reused. The bootstrap remains independent of the Godot rasterizer.

The custom rasterizer is derived from Godot's dummy rasterizer to reuse retained CPU image data and the broad Godot API surface. It replaces the no-op CanvasItem renderer and 3D scene renderer with restricted implementations. The 2D path handles selected CanvasItem commands in software; the 3D path consumes Godot mesh surface arrays, transforms and cull lists, then prepares and clips geometry on the CPU. `Xbox360XenosGpuBackend` additionally submits eligible opaque, untextured triangles using the CPU-prepared screen-space position/depth and vertex colour, with Xenos handling triangle rasterization, depth testing and resolve. Textures, transparent geometry, alpha-scissor, custom shaders/material passes, non-mesh instances, post-processing, render targets/viewports and visible CanvasItems invalidate the GPU frame and retain software presentation. Mesh transforms/normals/lighting are cached per used vertex within a surface. Converted texture caches (16 MiB per renderer, with LRU pruning) hold optional mip chains and feed a shared CPU sampler with triangle-footprint LOD, anisotropic LOD approximation, trilinear filtering and sRGB-aware filtering. Transparent triangles are queued after opaque geometry and stably sorted by mean camera depth. The scene pass applies CPU post-process approximations (SSR, SSAO, near/far DOF blur), depth/height fog, tonemap/color adjustment and glow before software presentation when required. Basic CPU particle simulation and immediate-geometry synthetic meshes feed the same scene path. CPU triangle rasterization is skipped on frames the Xenos path presents, and done late if a frame falls back; no console speedup has been measured.

## Rendering boundary

The in-engine renderer is hybrid, but its hardware subset is intentionally narrow. The 3D CPU slice supports triangle/strip/fan MeshInstance geometry, camera projection and depth, vertex attributes, CPU skeletal skinning and blend shapes, `SpatialMaterial` albedo colour/texture, alpha-scissor cutouts, `flags_unshaded`, emission add/multiply, GGX specular with Smith visibility (vertex-lit), approximate metallic shading, bounded material next passes/overlays and directional/omni/spot diffuse lighting. The Xenos path only accepts opaque, untextured triangles after CPU transforms, clipping and vertex lighting; it does not yet support GPU texture sampling, custom materials/shaders, transparent passes, shadows, render targets or post-processing. The 2D path remains software-only and supports a limited CanvasItem command subset, BitmapFont/DynamicFont glyph atlases through textured rectangles, six `CanvasItemMaterial` blend modes, CanvasModulate, CPU Light2D Add/Subtract/Mix passes, antialiased lines/polylines/polygons, CPU skeleton storage/polygon skinning and independent software Viewport color/depth targets. CPU particles, immediate geometry, fog, SSR, SSAO, DOF, glow and render-target FXAA are also implemented as software approximations. CPU triangle rasterization is skipped on frames the Xenos path presents, and done late if a frame falls back; no console speedup has been measured. Full GLES2/GLES3 parity, GPU texture/material/CanvasItem pipelines, shader compilation, advanced render targets and hardware correctness remain unverified. See `PORT_STATUS.md` for the detailed contract.

## Build, CI and release flow

Pinned Godot/xsdk checkouts and toolchain caches feed the PowerPC workflow. After debug/release XEX builds, `write_build_manifest.py` records revisions, title metadata, size and SHA-256; `package_release.py` verifies those manifests and creates a versioned bundle with `release-manifest.json` and `SHA256SUMS`. The custom host editor is built in a separate workflow; `validate_editor_export.sh` exercises the Xbox 360 export platform against valid synthetic XEX fixtures, PCK entry checks and per-preset metadata. `scripts/ci_checks.sh` checks pins, syntax/formatting, generated-file cleanliness and the host regression suite. None of these jobs replaces a target build or console run.

## Xenos backend status

The CPU renderer remains the reference and correctness fallback. The experimental direct-Xenos path submits a narrow opaque, untextured 3D triangle subset using CPU-prepared vertices and indexed buffers; accepted frames defer CPU triangle rasterization and replay saved triangles when a wired late operation rejects the frame. The bounded ledger and replay path do not constitute complete scene-command capture, and no console speedup or pixel parity has been measured. The global Xenos setting defaults off; the Basic3D demo explicitly opts in for hardware bring-up. `docs/GPU_RENDERER_BACKEND_DECISION.md` makes Vulkan4xenon the primary adapter experiment; a standalone `Xbox360Vulkan4xenonGpuDevice` now builds a pinned clear+triangle smoke XEX, but it is not selected by or linked into the Godot rasterizer. Keep the direct-xsdk path as a reference and the CPU renderer as the live game fallback until the Vulkan4xenon smoke XEX passes on physical hardware and the API adapter is integrated behind the neutral interface.

## Vulkan4xenon adapter prototype

The Vulkan4xenon work currently lives beside the live Godot renderer, not inside it. `Xbox360GpuDevice` is the API-neutral lifecycle/frame boundary; `Xbox360Vulkan4xenonGpuDevice` privately owns the Vulkan4xenon instance, device, display surface/swapchain, render resources and submission objects for a standalone smoke title. It supports transient opaque triangles, revisioned persistent vertex/index buffers (including indexed draws), a restricted RGBA8 sampled-texture path with one mip/opaque alpha/nearest-or-linear clamp sampling, and one pinned-shader 3x4 affine transform (matrix index 0). That affine transform is not perspective MVP. The pinned triangle, textured-triangle and matrix-index SPIR-V/xost fixtures are bundled with the executable, and CI builds a separate `xbox360_vulkan4xenon_smoke.xex`.

Two API-neutral building blocks describe the renderer contract without exposing Vulkan types to Godot:
- `Xbox360GpuResourceRegistry` tracks typed handles/revisions, byte budgets, recording pins and fence-deferred retirement. The standalone adapter connects this bookkeeping to native vertex, index and image allocations and destroys exact retired revisions after their last-use serial completes.
- `Xbox360GpuFramePreflight` accepts the supported clear/triangle operations, accounts command/vertex/upload budgets, rejects late unsupported operations and reaches its submitted state only after adapter submission, presentation and queue-idle completion.

Neither component is wired into all `RasterizerXbox360` callbacks. The registry does not map Godot RIDs/storage callbacks, and preflight does not retain draw payloads or CPU replay commands. The adapter is not compiled into the Godot platform target or selected at runtime. Physical-console smoke, ownership coexistence with the current xSDK presenter, visible texture sampling, repeated clean teardown, pixel parity and performance remain prerequisites before integration. See `GPU_RENDERER_BACKEND_DECISION.md` and `GPU_RENDERER_COMPATIBILITY.md`.

## Why a CPU renderer first?

xsdk provides low-level Xenos GPU command submission, render targets, texture/shader helpers and display presentation. The in-engine triangle subset now proves the command path is wired into the Godot scene renderer at source level, but target execution remains unverified. Godot 3.5 expects a broad Rasterizer/VisualServer API. The software renderer keeps platform bring-up and unsupported scenes working while GPU coverage grows. CPU triangle rasterization is skipped on frames the Xenos path presents, and done late if a frame falls back; no console speedup has been measured. Future work must benchmark end-to-end and retain GPU mode only when it wins for the actual workload.


## Engine tick source

`OS_Xbox360::get_ticks_usec()` uses `KeQuerySystemTime` before the xsdk GPU/display is ready. Once the renderer has opened the GPU, it samples `xsdk_gpu_clock()` and rebases that counter onto the already-running elapsed-time epoch. The xsdk header documents 498.75 GPU-clock ticks per microsecond; `timer_helpers.h` converts this rate without multiplying the full 64-bit value first. A mutex protects first-use/rebase across the main and audio threads. Target hardware testing is still required to confirm the timing behaviour under suspend, dashboard/Guide transitions and GPU teardown.
