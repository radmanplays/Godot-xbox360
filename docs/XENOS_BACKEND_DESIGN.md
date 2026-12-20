# Xenos GPU backend design (staged, not integrated into Godot)

The xsdk-only bootstrap now contains a minimal Xenos triangle draw: it loads the
pinned SDK's precompiled vertex/pixel shader containers, patches a vertex layout,
submits three vertices, resolves the eDRAM target to the present buffer and waits
on a fence. This is a GPU smoke path, not a Godot rendering backend; the Godot
runtime remains CPU-rendered.

The CPU software renderer stays as the reference and fallback path. No GPU
performance advantage has been established on physical hardware. Godot must not
select the GPU path until target benchmarks show a repeatable end-to-end win
after vertex/texture uploads, synchronization, tiling and resolve costs.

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

- Stage A: a fixed-function-equivalent pipeline for features the CPU path
  supports today (albedo texture/color, vertex color, directional/omni/spot
  diffuse light, fog/tonemap/color-adjust post step, alpha scissor).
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
2. **CanvasItem**: submit solid/textured quads and triangles with the existing
   blend equations, using the same geometry preparation as `software_canvas.h`.
3. **Basic mesh**: upload indexed/unindexed vertex/index buffers, reuse the
   matrix/normal/light preparation, and draw opaque then depth-sorted
   transparent passes.
4. **Environment**: add fog, sky/background gradient, tonemap and color-adjust
   as post-processing passes using the host helper formulas as reference.
5. **Target parity**: compare deterministic reference scenes against CPU
   digests and record console frame timings. Do not claim parity until the
   target comparison passes.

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
