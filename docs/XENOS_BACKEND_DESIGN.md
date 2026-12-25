# Direct Xenos GPU backend design (experimental/reference path)

**Strategic renderer direction:** prototype Vulkan4xenon behind an API-neutral backend interface. The direct-xsdk backend described here remains a low-level hardware bring-up/reference path; see [GPU_RENDERER_BACKEND_DECISION.md](GPU_RENDERER_BACKEND_DECISION.md) for the comparison, constraints and next implementation gates.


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

The itemized implementation plan, dependency order and acceptance criteria now live in
[\`XENOS_GPU_RENDERER_ROADMAP.md\`](XENOS_GPU_RENDERER_ROADMAP.md). In summary:

1. Harden the bounded frame-recording contract and verify GPU/CPU fallback decisions.
2. Add whole-frame preflight and complete deferred CPU fallback before skipping CPU raster work.
3. Move mesh geometry into revisioned GPU vertex/index resources.
4. Add GPU texture uploads, samplers and a narrow material shader subset.
5. Add ordered CanvasItem draws and then GPU Viewport/eDRAM target composition.
6. Expand lighting, skinning, particles and shader support one verified feature at a time.
7. Prove image parity, lifetime safety and end-to-end performance on physical hardware.

Milestone 0 now has a host-testable \`Xbox360XenosFramePlan\` that tracks device readiness,
scene ordering, sticky rejection reasons, vertex capacity and triangle-list completeness.
The Xenos backend preflights capacity for the background quad and each triangle before
recording. This prevents a malformed or over-capacity partial list from being submitted.
It does **not** yet perform whole-frame preflight: the CPU renderer still rasterizes eligible
triangles, and a later CanvasItem or other unsupported operation can still force CPU
presentation. Do not remove that CPU work until Milestone 1 is complete.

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
