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

Eligible Xenos frames also defer the CPU colour/depth clear, which is not read
when the GPU presents successfully. If a later operation rejects the GPU frame,
the deferred CPU reference buffer is cleared before its saved triangles are
rasterized, preserving the fallback path. This avoids a full 720p float-depth
write on successful GPU-only frames.

The same GPU triangle stream now accepts Immediate geometry and MultiMesh
instances: the adapter expands their supported opaque/untextured surfaces into
the frame's existing vertex stream instead of rejecting the whole frame solely
because of the instance type. Textures, transparency, particles, unsupported
materials, and other rejected operations still trigger the software fallback.

Accepted full-screen Xenos frames now skip both the CPU ViewportTexture publish
and the CPU full-screen source-over blit: the GPU resolve already writes that
frame directly to the presentation buffer. The CPU colour/depth clear is also
deferred for the eligible opaque, non-MSAA screen target; if a later command
rejects the GPU frame, the deferred clear is applied before the saved triangles
are replayed. A late submission failure after the blit is skipped also copies
the reconstructed software target to the CPU framebuffer before software
presentation. The software path retains a direct row/frame copy for opaque,
same-size, non-flipped full-screen targets, and non-matching targets keep the
general alpha-composited path.

The mesh adapter now bypasses the near/far polygon clipper for triangles wholly
inside the camera depth interval and calls only the plane(s) crossed by a
triangle. Non-finite depths retain the original two-plane clipping path.
This reduces per-triangle CPU work without changing the clipping equations.

Static indexed 3D meshes also cache view-space positions before lighting and
projected positions when reused by multiple triangles. For triangles fully
inside the depth interval, the renderer can calculate their actual projected
screen-space winding first and reject back-faces before running per-vertex
normal transforms, normal-map sampling and lighting. Skinned, blend-shaped and
near/far-clipped geometry retains the established preparation and culling path.
The projection cache uses separate prepared/projected state bits so an early
cull can cache projection without incorrectly treating vertex attributes as
prepared; clipped intersection vertices carry an explicit invalid source ID
and are projected independently.

The 2D software canvas now clips circle fill work to one scanline span and tests
only its boundary pixels with the original squared-distance equation. Flat-colour
2D triangles skip unnecessary colour interpolation; transparent-source fast
paths preserve the exact source-over result, including canonical transparent
black when both input alphas are zero. The row-fill and circle paths retain the
general per-pixel renderer for blend/light cases they cannot safely replace.

The XBOX360 SCENE log is emitted once per second and reports the time spent
before geometry, in scene/mesh iteration and vertex preparation, in transparent
sorting/rasterization, in MSAA resolve, and in post-processing. It includes
average and worst total scene-call time, worst geometry time, cull-list size,
transparent triangle count, and whether the render-scene call remained GPU
eligible. Pair it with XBOX360 PRESENT and Basic3D's whole-frame average/worst
delta: these are stage timings, not console FPS claims.

On-console diagnostics emit one `XBOX360 PRESENT` line per second. It separates
GPU-presented and CPU-fallback frames and reports average/worst presenter call
time, time blocked in `xsdk_present_begin`, CPU pixel conversion time, upload
call time, missed/late vblanks, flips and the longest front-buffer wait. These
are presenter-stage numbers; compare them with Basic3D's whole-frame average
and worst frame time to identify whether remaining cost is scene work or
presentation. The CPU timer uses the pinned xSDK monotonic time base, not its
1 ms-quantized realtime clock.


## Recent 2D CPU-path optimizations

The software canvas now clips coloured and textured triangle scanlines to their
covered horizontal span before entering the pixel loop. The original top-left
edge test remains the final coverage rule. Constant white texture modulation
skips redundant channel interpolation and multiplies, and flat-colour triangles
write their colour directly. The host pixel-digest and randomized differential
coverage fixtures check that the resulting pixels stay unchanged.

Circle fills now compute one horizontal span per scanline, using one square root
per row and exact squared-distance checks only at the two span boundaries.
Randomized host comparisons cover clipped and off-screen circles, fractional
centres/radii, and opaque/translucent writes.

Common opaque MIX writes and some rectangle fills use direct replacement or
contiguous row writes. The full-screen rectangle microbenchmark showed no
repeatable benefit on the host runner, so that path is retained for code-path
simplicity but is not counted as a measured performance win.

## Larger Xenos opaque-scene budget and packed vertices

The GPU backend now builds a bounded indexed stream instead of uploading
three independent vertices for every triangle. Each unique vertex is still
four screen-space position floats plus one packed RGBA8 colour word (20 bytes);
the matching 16-bit index stream is written as big-endian pairs using aligned
32-bit stores. The three fenced frame slots each hold up to 49,152 unique
vertices (960 KiB) and 49,152 index entries (96 KiB), for about 3.09 MiB of
GPU memory total. The index count remains below xSDK's 65,535-entry per-draw
limit: a frame with the six-index background quad admits 16,382 opaque
triangles; a frame that safely reuses eDRAM's clear can admit 16,384.

Deduplication uses exact five-word vertex identity, including clip-space
position/depth and packed colour. Hash collisions are resolved by comparing all
five words, so two vertices with different depth or colour are never merged.
A 131,072-slot generation-tagged table avoids clearing its 512 KiB of hash
slots every frame; it is zeroed on initialization and only cleared again when
the 16-bit frame generation wraps. The CPU keeps a 960 KiB key shadow for
collision-safe equality, plus the 512 KiB slot table. These allocations are
made once and reused; the three GPU index buffers add 288 KiB over the
previous vertex-only slots.

A host fixture models a 32x32 quad grid: 6,144 triangle index entries refer to
1,089 unique vertices. At 20 bytes per vertex and 2 bytes per index, that is
34,068 bytes instead of 122,880 bytes for the prior expanded vertex stream
(about 72.3% fewer vertex/index upload bytes). This is a geometry fixture,
not a measured game mesh or an Xbox 360 speedup; the CPU hash lookups themselves
also cost time, so representative-console profiling is still required.

The packed colour format was checked against the pinned xSDK implementation
and its own `tests/test_vertex.c`: `XSDK_VERTEX_UBYTE4N` reads normalized
unsigned bytes, while `W,Z,Y,X` component picks restore the intended RGBA
channel order from big-endian PowerPC memory. Godot's `0xAARRGGBB` is packed
as `0xRRGGBBAA` in the PPC word; the shader's float4 RGBA input is unchanged.
The index path invalidates both vertex and index ranges after CPU writes, and
its 16-bit index packing is covered by host tests. PowerPC CI compiles the
actual draw calls; a console pixel test is still required to verify indexed
fetch and displayed colour.

## Reusing resolved Xenos eDRAM clears

The pinned xSDK resolve path copies the frame and clears both eDRAM colour and
depth. The SDK's `XsdkGpuStats.system_draws` counter records when XAM submits
Guide/system draws that overwrite eDRAM between title frames. At the start of
each frame, the backend snapshots this counter without waiting for GPU
completion. It omits the six-vertex full-screen background quad only when the
previous frame successfully queued a resolve, the system-draw counter is
unchanged, and both the scene background and next resolve clear colours match
the clear colour left by that resolve. Any XAM draw, changed background or
changed resolve colour retains the original full-screen clear.
The frame-plan supports zero background vertices and still validates that the
remaining scene stream is a complete triangle list.

The 300-frame `XENOS PERF` summary reports how many background quads were
submitted versus how many clears were reused (`bg_drawn` / `bg_reused`), in
addition to xSDK ring waits, wait time, dwords, kicks, swaps and system draws.
This is a full-screen GPU fill-rate and command-stream optimization, but its
console benefit has not yet been measured. The fail-closed fallback continues
to restore the CPU clear and replay all saved triangles if a later operation
rejects the GPU frame.

## Unshaded mesh preparation

The software scene renderer now avoids reading normal and tangent arrays for
materials explicitly marked unshaded. It also avoids inverse-transpose normal
transforms, skinning normal/tangent transforms and determinant calculations
unless the surface actually needs lit or normal-mapped attributes. Position,
colour, UV, blend-shape and required skinning work remain intact. A normal map
assigned to an unshaded material is inactive under Godot's material semantics,
so it no longer forces an otherwise eligible Xenos frame to fall back. The
lit and active normal-mapped material path keeps its existing inputs and
calculations.

The Basic3D hardware performance scene uses unshaded opaque materials and no
directional light. This intentionally removes lighting as a CPU variable from
the Xenos raster/presentation benchmark; it is not representative of Showcase
or lit spatial materials. Showcase and all other lit materials retain the CPU
lighting fallback until the GPU supports those features.

## Indexed-mesh and 2D scanline work

For static indexed meshes, the early near/far culling pass and the later
triangle-emission pass now share the same per-surface projected-vertex cache.
Before this change the pre-cull could project each referenced vertex for every
triangle, then the raster/GPU path projected the same vertex again. The
pre-cull marks its cached projection as ready; the later path reuses it. The
normal and position caches retain their separate readiness bits, so a vertex
can be projected before its lighting attributes are prepared without causing
the preparation callback to return early.

The 2D canvas uses scanline spans for coloured and textured triangles and
circles. The top-left triangle edge predicate and the exact squared-distance
circle boundary remain the final coverage checks; the span calculation only
narrows the range tested. The circle benchmark compares the scanline path with
the previous bounding-box loop using the same centres, radii, colours and
clipping. It is intentionally a host microbenchmark, not a console prediction.

## Nearest RGBA8 texture sampling

The shared CPU sampler has a specialized path for nearest-filtered, non-sRGB
RGBA8 textures. After applying the same wrap mode and mip-level choice as the
general sampler, it reads the texel's four bytes and packs ARGB directly,
avoiding float decode and re-encode for each colour channel. Bilinear,
trilinear and sRGB sampling retain the general float path, so this optimization
does not change filtering semantics.

The host regression compares the direct path against the general sampler over
repeat, mirrored-repeat and clamp modes; negative, edge and out-of-range UVs;
and multiple LOD choices. The host benchmark also compares checksums before
reporting direct versus generic sampling time. Results are CPU-host only and
must not be treated as Xbox 360 texture-fetch performance.

## Xenos runtime performance counters

The Xenos backend samples `XsdkGpuStats` once per backend frame and
emits one `XENOS PERF` summary every 300 frames. It reports SDK command
dwords/kicks, ring waits and time spent waiting, presentation swaps, XAM system
draws, the most recent swap-fence state, and the number of background quads
drawn versus eDRAM clears reused. The pinned xSDK implementation confirms that
`xsdk_gpu_stats` only closes/reopens the CPU command-write window to snapshot
counters; it does not wait for GPU completion. This is diagnostic
instrumentation, not a performance result. It is intended to show whether the
GPU command ring is stalling, whether presentation is progressing, and whether
XAM is drawing into eDRAM between frames.

A 20-frame GitHub Actions host run on 2026-12-29 measured the following
CPU microbenchmarks ([run 52571849157](https://github.com/radmanplays/Godot-xbox360/actions/runs/52571849157)):

| Workload | Optimized path | Reference path | Relative result |
| --- | ---: | ---: | ---: |
| 720p textured software 3D quad | 18.73 ms/frame | — | 53.4 host fixture FPS |
| 720p flat opaque 3D quad | 5.80 ms/frame | 8.07 ms/frame | 1.39x |
| 720p textured/blended 2D canvas | 28.58 ms/frame | — | 35.0 host fixture FPS |
| 720p opaque rectangle fill | 0.05 ms/frame | 2.28 ms/frame | 44.76x |
| 720p 64 opaque circles | 0.56 ms/frame | 5.57 ms/frame | 10.01x |
| 720p nearest RGBA8 sampling | 3.97 ms/frame | 8.94 ms/frame | 2.25x; 232M samples/s |

The sampler and rasterizer comparisons use matching checksums/pixel output.
These are host-only CPU microbenchmarks, not complete Godot frame times and not
Xbox 360 FPS. Runner conditions vary between invocations; do not compare
absolute timings across different CI machines/runs.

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
- The global project setting `rendering/xbox360/experimental_xenos_gpu` defaults off; `godot-demo/project.godot` explicitly enables it for the Basic3D hardware bring-up scene.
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
  CanvasItems and CPU particles, so it is not the 20-FPS hardware benchmark.
- Glow and tone mapping remain full-screen CPU passes.

## Next steps, in order

1. Export the updated XEX/PCK and run `Basic3D.tscn` on a physical Xbox 360.
   Record average/worst frame time and confirm Y switches to `Showcase.tscn`.
2. The target is at least 20 FPS (50 ms average or better) over a sustained
   run. If it misses, profile CPU scene preparation, GPU submission, resolve and
   present-queue waits separately before changing resolution or quality.
3. Keep the full Showcase CPU fallback as a separate compatibility workload;
   do not infer its performance from the GPU-eligible Basic3D scene.
