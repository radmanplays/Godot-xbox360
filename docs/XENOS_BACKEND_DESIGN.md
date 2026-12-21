# Xenos GPU backend design (partially integrated; staged work remains)

The separate xsdk-only bootstrap contains a minimal Xenos triangle draw. The Godot
runtime now also has an experimental in-engine path in `xenos_gpu_backend.cpp`:
it loads the same pinned vertex/pixel shader containers, patches the vertex layout,
submits CPU-prepared float4 position/colour vertices, draws an opaque triangle list
with depth testing, resolves the eDRAM target to the present buffer and waits on a
fence. The Godot path currently accepts only opaque, untextured 3D triangles with a
simple clear/colour background and no unsupported environment effects. It does not
replace the software renderer; CPU transforms, clipping, vertex lighting and the
reference raster draw still run. Textures, alpha, custom shaders, non-mesh instances,
CanvasItems, post-processing, render targets and advanced environment features use
the software presenter. This is a real hardware command path in source, not a full
Godot renderer replacement.

The CPU software renderer stays as the reference and fallback path, and currently
still rasterizes eligible scene geometry. No GPU performance advantage has been
established on physical hardware; the in-engine path is an integration milestone,
not a speedup claim. A whole-frame preflight/command-list design is required before
CPU rasterization can be skipped safely, followed by target benchmarks that include
vertex/texture uploads, synchronization, tiling and resolve costs.

## Goals and non-goals

- Goal: draw the supported CanvasItem command subset and basic textured 3D
  meshes through xsdk's Xenos command/display APIs.
- Goal: keep the CPU rasterizer usable for bring-up, host reference images and
  unsupported-feature fallback.
- Non-goal: complete GLES2/GLES3 or Godot shader-language parity in the first
  stage. Unsupported shader constructs and texture modes must be rejected and
  reported, not silently executed.

## Resource and lifetime model

1. **Resources**: wrap Godot texture/image/buffer RIDs in ref-counted Xenos
   allocations. Track format, dimensions, mip count, filter/wrap/sRGB flags and
   a revision number. No allocation happens inside a command buffer build.
2. **Command recording**: emit draw state (framebuffer, viewport, shaders,
   textures, blend/depth, vertex/index buffers) into a per-frame command list.
3. **Fences**: one frame fence per submitted frame. Deferred updates (texture
   uploads, render-target reuse, buffer renames) wait on the oldest relevant
   fence; never block the main thread on the newest frame.
4. **Display**: reuse the existing 1280x720 presentation contract and fall back
   to the CPU presenter if GPU initialization or a required feature check
   fails.
5. **Memory budget**: maintain explicit byte budgets for textures, vertex/index
   buffers and render targets. On pressure, evict least-recently-used textures
   with revision invalidation, matching the CPU cache approach.

## Shader subset and translation

- Stage A (partially integrated): the current fixed-function-equivalent GPU
  path supports CPU-lit vertex colours and opaque, untextured triangles with
  depth testing. Texture sampling, alpha scissor, additional lights and post
  effects are not part of this in-engine GPU subset yet.
- Stage B: recognize a small, documented spatial/canvas shader subset
  (albedo/emission/roughness inputs, common built-ins) and translate it into
  Xenos microcode/shader helpers from xsdk. Anything else is rejected once per
  material and rendered by the CPU fallback or reported as unsupported.
- Every translation has a host test for token/shader parsing and a compile
  fixture in CI when the xsdk headers are available. Compilation success is
  not a correctness claim.

## Staging plan

1. **Probe**: the bootstrap source now compiles a minimal xsdk GPU draw path
   using the pinned xsdk triangle shader containers. Host source tests assert the
   shader load, vertex-layout patch, draw, resolve and fence calls. A
   `powerpc-xsdk-elf` build and compatible-target run are still required to
   verify ABI assumptions and actual hardware output.
2. **Safe frame preflight and command recording**: determine support for the
   entire frame before submission, record a bounded command list, and only then
   skip duplicate CPU rasterization. Preserve deterministic software fallback.
3. **Basic mesh expansion**: add indexed vertex/index buffers, GPU texture
   sampling and material state, then depth-sorted transparent passes with
   correct blending and lifetime tracking.
4. **CanvasItem**: submit solid/textured quads and triangles with the existing
   blend equations, using the same geometry preparation as `software_canvas.h`.
5. **Environment and targets**: add fog, sky/background, tonemap/color-adjust
   and render-target composition passes using CPU helper formulas as reference.
6. **Target parity and profiling**: compare deterministic reference scenes
   against CPU digests, test console teardown/resource pressure, and record CPU
   time, GPU time, frame latency and memory traffic. Do not claim parity or a
   performance win until target comparisons and measurements pass.

## Verification gates

- Host: CPU helper/reference tests and deterministic scene digests; source-level
  checks cover the bootstrap's shader-load/layout/draw/resolve/fence sequence.
- PowerPC: compile/link the bootstrap and Godot overlay against the pinned xsdk.
  No current-host result is inferred from source inspection.
- Hardware: run the triangle smoke title on a physical Xbox 360, verify visible
  output and clean teardown, then stress resource lifetime under frame pressure.
- Godot backend: compare identical CPU/GPU reference scenes and measure CPU time,
  GPU time, frame latency and memory traffic on target. GPU mode remains disabled
  until it is both correct for the supported subset and faster end-to-end.
