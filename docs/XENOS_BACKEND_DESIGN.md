# Xenos GPU backend design (staged, not implemented)

This document records the design boundary for a future Xbox 360 Xenos-accelerated
backend. No GPU backend code exists in this repository yet. The CPU software
renderer stays as the reference and fallback path.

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

1. **Probe**: compile/link a minimal xsdk GPU draw in CI for `powerpc-xsdk-elf`
   and verify header ABI assumptions; run only on a compatible target.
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

- Host: helper/reference tests (present), deterministic scene digests (present
  for the CPU subset), shader parser fixtures.
- CI: PowerPC compile/link of the GPU path, no target execution claimed.
- Hardware/emulator: boot, present, resource lifetime under frame pressure,
  fallback behavior and frame timing. These remain open and are tracked in
  `docs/ROADMAP.md` and `docs/IMPLEMENTATION_CHECKLIST.md`.
