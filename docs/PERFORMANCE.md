# Performance and memory baseline

Host benchmark numbers on this page come from the CPU build; they are not console
numbers. The latest XEX result reported by the user was about 2 FPS (130–150 ms
per frame). That report has not been independently instrumented or reproduced.
The updated Basic3D hardware scene prints average and worst frame time once per
second; a physical-console run is still required to establish its result.

## Host frame cost

Measured with `bash scripts/run_benchmarks.sh 3` on the host CI machine, one
1280x720 frame per line:

| Path | Before the sRGB table | Current |
| --- | --- | --- |
| Textured 3D quad | 46.2 ms | 42.6 ms |
| Textured and blended 2D canvas | 91.7 ms | 79.8 ms |

The sRGB table in `rendering_features.h` removes a `powf` per colour channel per
texel. Every table value equals the previous `powf` result, so the reference
image digests do not change.

## Recent 3D CPU-path optimizations

The software triangle rasterizer now has a dedicated flat/opaque/untextured path.
It writes the constant vertex colour directly and advances the interpolated depth
with per-row/per-pixel gradients, avoiding colour interpolation, texture checks,
alpha tests and blending in the pixel loop. The host regression compares its
colour output exactly with the general path and bounds depth rounding error.

Unshaded 3D surfaces now skip normal-matrix construction, normal transforms,
normal-map sampling, and the per-vertex lighting cache. The normal matrix is
created lazily only when a lit surface actually has normals. These changes do
not alter the shaded path.

The host microbenchmark now reports a flat opaque 720p quad against the general
fragment path. Its results are host-only and should be treated as relative
algorithm evidence, not an Xbox 360 FPS prediction.

A short GitHub Actions host run on 2026-12-29 (Ubuntu 26.04, GCC 15.2,
3 frames) measured 3.86 ms/frame for the optimized flat opaque 720p quad and
5.17 ms/frame for the general fragment path (1.34x). The textured 3D fixture
measured 13.62 ms/frame. This is a small host sample, not a statistically
stable benchmark and not a console result.

Eligible Xenos frames also defer the CPU depth-buffer clear, which is not read
when the GPU presents successfully. If a later operation rejects the GPU frame,
the deferred CPU reference buffer is cleared before its saved triangles are
rasterized, preserving the fallback path. This avoids a full 720p float-depth
write on successful GPU-only frames.

The same GPU triangle stream now accepts Immediate geometry and MultiMesh
instances: the adapter expands their supported opaque/untextured surfaces into
the frame's existing vertex stream instead of rejecting the whole frame solely
because of the instance type. Textures, transparency, particles, unsupported
materials, and other rejected operations still trigger the software fallback.

## Memory on the console

The 360 has 512 MiB of shared memory for the CPU and the GPU.

| Buffer | Size at 1280x720 |
| --- | --- |
| Colour frame buffer | 3.52 MiB |
| Upload buffer for present | 3.52 MiB |
| Float depth buffer | 3.52 MiB |
| Render target budget cap | 16 MiB per target, colour and depth together |

The renderer allocates these buffers once. It does not allocate per frame. The
texture cache keeps an RGBA8 copy plus a full mip chain for each texture.

## Known costs that are not measured yet

- The CPU fallback shades visible pixels into the 1280x720 framebuffer, converts
  the complete image and uploads it to the display. This remains the path for
  unsupported scenes and operations.
- The project setting `rendering/xbox360/experimental_xenos_gpu` is on by default.
  The hardware `Basic3D.tscn` scene now contains only opaque, untextured 3D meshes,
  a supported clear/background and a non-rendering controller node. Its ambient
  sky contribution is explicitly zero. This removes the visible CanvasItems that
  previously rejected the entire frame. The GPU path defers CPU triangle raster
  work and resolves directly to the presentation buffer when the complete frame
  remains eligible.
- Three presentation buffers and three matching vertex buffers permit up to two
  queued frames. Resolve fences are waited only when a vertex-buffer slot is
  reused; `xsdk_present_end` owns the display-queue fence. This reduces forced
  synchronization but has not been measured on console hardware.
- Any visible CanvasItem, transparent draw, nested viewport, screen blit or
  unsupported environment/material feature still rejects the GPU frame and
  triggers the CPU fallback. The full `Showcase.tscn` intentionally exercises
  CanvasItems and CPU particles, so it is not the 30-FPS hardware benchmark.
- Glow and tone mapping remain full-screen CPU passes.

## Next steps, in order

1. Export the updated XEX/PCK and run `Basic3D.tscn` on a physical Xbox 360.
   Record average/worst frame time and confirm Y switches to `Showcase.tscn`.
2. The target is at least 30 FPS (33.3 ms average or better) over a sustained
   run. If it misses, profile CPU scene preparation, GPU submission, resolve and
   present-queue waits separately before changing resolution or quality.
3. Keep the full Showcase CPU fallback as a separate compatibility workload;
   do not infer its performance from the GPU-eligible Basic3D scene.
