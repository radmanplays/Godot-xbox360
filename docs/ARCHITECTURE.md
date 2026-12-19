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

The custom rasterizer is derived from Godot's dummy rasterizer to reuse retained CPU image data and the broad Godot API surface. It replaces the no-op CanvasItem renderer and 3D scene renderer with restricted CPU implementations. The 2D path handles selected CanvasItem commands; the 3D path consumes Godot mesh surface arrays, transforms and cull lists, then rasterizes triangles into the same 1280×720 framebuffer with a floating-point depth buffer. Mesh transforms/normals/lighting are cached per used vertex within a surface. Converted textures use revision-aware caches (16 MiB per renderer, with LRU pruning). Transparent triangles are queued and sorted by mean camera depth after opaque geometry. The completed framebuffer is converted into the tiled display surface using xsdk's texture-upload helper.

## Rendering boundary

Both rendering paths are CPU-only. The 3D slice supports triangle/strip/fan MeshInstance geometry, camera projection and depth, vertex attributes, a basic `SpatialMaterial` albedo colour/texture and directional/omni/spot diffuse lighting. The 2D path supports a limited CanvasItem command subset, BitmapFont/DynamicFont glyph atlases through textured rectangles, six `CanvasItemMaterial` blend modes, and independent software Viewport color/depth targets with texture publication/compositing. Neither path compiles Godot shader bodies or submits Xenos draws. Advanced render-target flags, a broad material pipeline, PBR, shadow maps, skinning, particles, reflection/GI and exact transparent ordering for intersecting geometry remain unsupported. The renderer is not Xenos-accelerated, and console performance has not been measured. See `PORT_STATUS.md` for the detailed contract.

## Why a CPU renderer first?

xsdk provides low-level Xenos GPU command submission, render targets, texture/shader helpers and display presentation. Godot 3.5 expects a broad Rasterizer/VisualServer API. CPU rendering isolates platform runtime and display bring-up, lets host tests verify geometry and pixel behaviour, and makes simple 2D/3D scenes possible before a full Xenos command/shader backend is attempted.


## Engine tick source

`OS_Xbox360::get_ticks_usec()` uses `KeQuerySystemTime` before the xsdk GPU/display is ready. Once the renderer has opened the GPU, it samples `xsdk_gpu_clock()` and rebases that counter onto the already-running elapsed-time epoch. The xsdk header documents 498.75 GPU-clock ticks per microsecond; `timer_helpers.h` converts this rate without multiplying the full 64-bit value first. A mutex protects first-use/rebase across the main and audio threads. Target hardware testing is still required to confirm the timing behaviour under suspend, dashboard/Guide transitions and GPU teardown.
