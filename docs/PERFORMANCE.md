# Performance and memory baseline

All numbers on this page come from the host CPU build. They are not console
numbers. No console measurement exists yet; the FPS counter in the demo scenes
supplies it on the next hardware run.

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

- The CPU rasterizer shades every visible pixel. The 3D scene and the 2D canvas
  both write 32-bit pixels, then `present_frame` converts and uploads the whole
  frame.
- The Xenos path is unreachable by default: Godot renders the main viewport into
  an off-screen target and the backend rejects those frames. Set the project
  setting `rendering/xbox360/experimental_xenos_gpu` to allow the full-screen
  one. It has never been checked on a console, and it is not faster yet because
  the CPU draw still runs. Next: test `Basic3D.tscn` with it on hardware, then
  skip the CPU draw.
- Any visible CanvasItem, including the FPS label, rejects the Xenos fast path
  for the frame. The CPU draw still runs.
- Glow and tone mapping are full-screen CPU passes. The showcase scene keeps
  them off for this reason.

## Next steps, in order

1. Read the FPS counter on a console for `Basic3D.tscn`.
2. If the frame cost is above 33 ms, render the 3D scene at half resolution and
   scale it up in `present_frame`. That removes three of every four shaded
   pixels and one 0.9 MiB buffer, at the cost of soft edges.
3. Only then tune the triangle inner loop, because the exact-image tests guard
   its output.
