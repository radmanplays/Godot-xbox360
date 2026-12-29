# Direct Xenos GPU backend design (experimental/reference path)

**Strategic renderer direction:** prototype Vulkan4xenon behind an API-neutral backend interface. The direct-xsdk backend described here remains a low-level hardware bring-up/reference path; see [GPU_RENDERER_BACKEND_DECISION.md](GPU_RENDERER_BACKEND_DECISION.md) for the comparison, constraints and next implementation gates.


The separate xsdk-only bootstrap contains a minimal Xenos triangle draw. The Godot
runtime now also has an experimental in-engine path in `xenos_gpu_backend.cpp`:
it loads the pinned vertex/pixel shader containers, patches the vertex layout,
deduplicates bit-identical CPU-prepared float4 position/colour vertices, writes a
big-endian 16-bit index stream, draws indexed opaque triangle lists with depth
testing, and resolves the eDRAM target into a presentation buffer. Each of three
fenced frame slots owns matching vertex and index buffers; a slot is reused only
after its fence completes. The frame-local hash uses exact five-word equality,
generation tags and collision-safe probing, not approximate position matching.
The Godot path currently accepts only opaque, untextured 3D triangles with a
simple clear/colour background and no unsupported environment effects. It does
not replace the software renderer: CPU transforms, clipping and vertex lighting
still run. Immediate and MultiMesh instances can be expanded into the same
supported triangle stream; textures, alpha, custom shaders, particles, CanvasItems,
post-processing, render targets and advanced environment features still use the
software presenter. This is a real hardware command path in source, not a full
Godot renderer replacement.
The CPU software renderer stays as the reference and fallback path. PR #32 defers
CPU rasterization for eligible opaque triangles and replays those triangles if a
later operation rejects the GPU frame. This is not yet a complete frame command
capture/replay implementation. No GPU performance advantage has been established
on physical hardware; target benchmarks must include CPU preparation, vertex/texture
uploads, queued GPU work, fence waits, display queueing, tiling and resolve costs.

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
2. Complete whole-frame preflight and replayable CPU fallback for every present-affecting operation before broadening CPU-raster skips.
3. Move large or reused mesh geometry into revisioned GPU vertex/index resources; leave small, frequently changing meshes on CPU unless uploads amortize.
4. Add resident GPU textures and samplers only for large/stable textures with enough sampled pixels to repay upload and cache costs.
5. Add ordered CanvasItem batches only for high-volume compatible 2D workloads; keep small UI and low draw counts on CPU. Add GPU Viewport/eDRAM composition only when no CPU readback is needed.
6. Add lighting only for high-pixel-coverage scenes and skinning only for high-vertex meshes. Keep particle simulation on CPU because the pinned Vulkan4xenon path has no compute stage; consider GPU particle drawing only for large batches with measured benefit.
7. Prove image parity, lifetime safety and end-to-end performance on physical hardware before treating any candidate as an optimization.

Milestone 0 has a host-testable Xbox360XenosFramePlan with a fixed-capacity 256-entry typed ledger for clear state, scene start, coalesced opaque-triangle ranges and unique rejection events. The backend also has bounded indexed vertex packing, three fenced presentation slots, eDRAM-clear reuse checks and explicit single-sample eligibility. PR #32 defers CPU triangle rasterization and the compatible screen clear/composite for accepted opaque/untextured frames; if a later CanvasItem, viewport, transparency or other unsupported operation rejects the frame, the deferred CPU clear is restored and saved triangles are replayed before software presentation. A submission without a usable fence is treated as untracked and its GPU allocations are retained until device close.

This remains a narrow, incremental fallback path rather than complete scene-command capture. The typed ledger does not yet record stable viewport/target identity, full material state or texture revisions, and the repository still lacks end-to-end Godot VisualServer fixtures for all late rejection and presentation combinations. Host helper/source tests verify local contracts, not all callback orderings or GPU pixels. Keep the milestone partial and do not broaden direct-xsdk rendering as the primary feature path: the repository's backend decision selects Vulkan4xenon for the primary adapter experiment, with direct-xsdk retained as a bring-up/reference backend.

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
