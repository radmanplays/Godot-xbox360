# GPU renderer backend decision

**Decision:** prototype a Vulkan4xenon-backed renderer behind an API-neutral Xbox 360 GPU interface. Keep the existing CPU renderer as the reference/fallback and retain the direct-Xenos path as a low-level bring-up reference. Do not extend the direct-Xenos renderer as the primary feature path until the Vulkan4xenon integration spike is evaluated.

**Pinned evaluation source:** [xenosworks/vulkan4xenon](https://github.com/xenosworks/vulkan4xenon) at `077b5e2a6e1d2944922e1402c712b5e50bcc3740` (2026-12-05). This is an evaluation pin. The new standalone adapter smoke target links this revision in CI; the Godot runtime does not link it yet.

## Why this is the preferred experiment

Godot 3.5's built-in 3D backends are GLES2 and GLES3, both OpenGL-based. Godot 3.5 does not have the Godot 4 RenderingDevice/Vulkan renderer to select for this platform. Therefore, the task is not to enable an existing Godot Vulkan renderer; it is to implement a new Xbox 360 renderer against Godot 3.5's rendering interface.

Vulkan4xenon has already implemented much of the low-level GPU machinery that the current direct-Xenos experiment would otherwise need to grow: graphics pipelines, vertex/index buffers, sampled images, samplers, descriptor sets, render passes, command buffers, fences, swapchains and presentation. It is built on xsdk's Xenos GPU layer, not a separate hardware driver. Its README reports that its console test title passed 523/523 checks and its benchmark passed 17/17 checks on 2026-10-21; it also reports a game built on it running on console hardware.

It is nevertheless a deliberately limited Vulkan 1.0 subset and does not claim Vulkan conformance. Its support document records deviations and unsupported cases, including no compute stage, one graphics queue, no sparse binding, restricted descriptor types and constrained shader/format support. It also documents Xenos-specific memory behavior and shader lowering through xost. We must treat `docs/SUPPORT.md` as a capability contract, not infer support from the presence of a Vulkan function.

## Workload and performance selection rule

The Vulkan4xenon adapter is a means to accelerate selected workloads, not a goal to move every renderer feature to GPU. A candidate is eligible only when its expected saved CPU raster/shading or per-vertex work exceeds resource upload, command recording, synchronization, eDRAM transition, resolve and presentation overhead.

The initial candidates are therefore large/reused opaque meshes, stable large textures sampled over many pixels, high-volume order-preserving 2D batches, GPU-resident full-screen passes and off-screen Viewports that never require CPU readback. Small UI, low-poly scenes, small dynamic meshes, infrequently updated textures, CPU particle simulation and low draw counts remain CPU-side unless measurements show a break-even win. The pinned layer has no compute stage, so GPU particle simulation is not an initial candidate.

Every feature must state its break-even workload and be benchmarked end to end on the console. If it is not faster after uploads, waits and resolve, it stays on CPU even if the GPU implementation is technically possible.

## Options weighed

| Option | Benefits | Costs and risks | Decision |
|---|---|---|---|
| Vulkan4xenon | Reuses a substantial, console-tested resource/pipeline/command/synchronization layer; Vulkan-shaped API is a useful boundary between Godot and Xenos. | Not full Vulkan; shader language, formats, limits, render-pass behavior and memory types have restrictions. Godot 3.5 still needs a new renderer implementation and shader translation/asset pipeline. | **Primary prototype.** |
| Direct xsdk/Xenos | Small dependency surface and direct control of Xenos/eDRAM; useful for debugging the hardware and validating display/fence behavior. | The current Godot path only submits a narrow opaque/untextured triangle list. Growing it means independently implementing resource lifetime, pipelines, textures, render targets, shader tooling, command recording and synchronization. | Keep as bring-up/reference; do not make it the main expansion path yet. |
| OpenGL/GLES | Godot 3.5 already contains GLES2/GLES3 renderer implementations for other platforms. | Xbox 360 has no OpenGL driver in this port. A GL-to-Vulkan shim would add another large compatibility layer and still would not make Vulkan4xenon a full GL driver. | Do not target as the native Xbox 360 backend. |
| CPU software renderer | Works without a GPU API and gives a deterministic reference/fallback for unsupported frames. | CPU-bound and not the desired final performance path. | Keep throughout development. |

## Proposed architecture

Keep Godot-facing resource and draw semantics separate from either graphics API:

1. **Godot 3.5 renderer front-end:** implements the engine's rasterizer/visual-server contract and owns Godot RIDs, state changes and feature compatibility.
2. **API-neutral Xbox 360 GPU layer:** owns resource handles/revisions, pipeline descriptions, frame command recording, render-target tracking, memory budgets and fence-aware lifetime. Do not expose `Vk*` or xsdk types in this layer's public interface.
3. **Backend adapters:** implement the neutral operations using Vulkan4xenon first. Keep a direct-xsdk adapter only for low-level bring-up or for a feature Vulkan4xenon cannot express.
4. **CPU executor/presenter:** remains an independent complete fallback. Reject a GPU frame as a whole if any present-affecting operation is unsupported.

Do not try to call Godot 3.5's GLES renderer through a pretend GL implementation. Translate Godot render operations into the neutral layer, then into Vulkan4xenon commands. Likewise, do not assume that compiling Vulkan4xenon means Godot's shaders are compatible: Godot shader-language output needs a controlled conversion or a small supported shader set compiled to SPIR-V and lowered by xost. Generated Xenos shader containers must be bundled and versioned with the exported game.

## Staged roadmap and gates

### Step 0 — prove the dependency builds with the pinned xsdk

- Pin the Vulkan4xenon revision above.
- Compile its static library and standalone test/benchmark XEX files with the same xsdk PowerPC toolchain used by this port.
- Archive the resulting XEX files and build log as CI artifacts.
- Do not link the library into Godot yet.

**Exit gate:** clean CI compilation/linking of the library, test title and benchmark against the exact xsdk pin used by this port.

### Step 1 — create the capability/compatibility matrix

- [x] Record the pinned Vulkan4xenon's documented device, command, format, shader, synchronization and presentation limits in [GPU_RENDERER_COMPATIBILITY.md](GPU_RENDERER_COMPATIBILITY.md).
- [x] Separate low-level Vulkan capabilities from features that are not yet implemented in Godot's renderer; explicitly list first-slice candidates and exclusions.
- [x] Map the first-slice candidates to the Xbox 360 rasterizer's frame, scene, canvas, storage and render-target callback boundaries in `GPU_RENDERER_COMPATIBILITY.md`.
- [x] Bundle a known-good opaque triangle GLSL/SPIR-V/xost fixture from this exact pin; host validation checks byte sizes and the SPIR-V FNV-1a keys in the bundle.
- [x] Add host-testable vertex staging-budget validation and an adapter capability gate for display mode, FIFO, BGRA8 colour attachment, D24S8 depth, graphics queue and coherent GPU-visible memory.

**Exit gate:** every operation in the initial renderer scope has a known Vulkan4xenon support path, a Godot callback mapping, a tested shader path and a CPU fallback behavior.

### Step 2 — implement a minimum Vulkan4xenon device adapter

- [x] Add `xbox360_gpu_device.h`, an API-neutral lifecycle/frame interface with no Vulkan or xsdk types in its public contract.
- [x] Add a host fake-device test for capability reporting, clear + triangle recording, capacity rejection, whole-frame non-submission and shutdown state.
- [x] Implement the first `Xbox360Vulkan4xenonGpuDevice` adapter slice against the pinned headers/library. It owns instance/device/queue, full-screen display surface, FIFO swapchain, colour/depth targets, command pool/buffer, semaphores, fence, mapped vertex buffer and graphics pipeline behind the API-neutral interface.
- [x] Route frame clear + opaque coloured triangle-list submission through that adapter using the pinned SPIR-V/xost shader bundle.
- [x] Build and link a standalone adapter smoke XEX in the pinned PowerPC workflow and publish it as a CI artifact.
- [ ] Run the smoke XEX on physical hardware (it shows the triangle for about 3 s, three times over, and logs PASS/FAIL), verify visible output and repeated clean startup/shutdown, then compare with CPU/direct-Xenos output.
- [ ] Integrate adapter selection into the Godot rasterizer behind a new experimental setting without changing the default CPU fallback. Do this only after the standalone ownership/presentation path passes the hardware gate; the current adapter is not yet a Godot game renderer.

**Exit gate:** the same smoke scene renders correctly on physical hardware with clean repeated startup/shutdown and no fence/resource reuse errors. Host fake-device tests are contract tests only; they do not prove Vulkan4xenon device operation.

### Step 3 — implement GPU resources and basic 3D

- [x] Add an API-neutral, host-tested resource-version registry with generation-safe handles, byte-budget accounting, frame-recording pins, fence-tagged submissions and deferred-retirement identities.
- [x] Connect revisioned native Vulkan4xenon vertex and index buffers to create/update/draw/destroy operations. Same-sized content changes create new immutable revisions; recorded and in-flight references retire only after their queue fence.
- [x] Add a restricted RGBA8 sampled-texture path with staged upload, image-layout transitions, image view, sampler, descriptor set and a pinned SPIR-V/xost textured-triangle pipeline.
- [x] Account native vertex/index/image allocations in the adapter's resource budget and reject resource-kind mismatches, unsupported formats/filtering, invalid indices and non-opaque texture pixels.
- [ ] Connect Godot mesh/texture RIDs and resource revisions to these native objects and preserve their lifetime across storage callbacks.
- [ ] Move model/view/projection transforms to vertex shaders and add Godot transform/uniform packing for the supported mesh subset.
- [ ] Add BC texture variants, mip chains, repeat/mirror wrap, material variants and tested blend modes.
- Keep unsupported resources and operations on the CPU path.

**Exit gate:** a documented set of meshes/materials renders with CPU/GPU image parity within a stated tolerance.

### Step 4 — whole-frame preflight and fallback

- [x] Add a host-testable API-neutral preflight state machine for clear, transient opaque triangles, persistent vertex/index buffers and sampled-texture triangles. It accounts operations, vertices and upload bytes; preserves the first rejection; and blocks submission after a late unsupported operation.
- [x] Use that state machine inside the standalone Vulkan4xenon adapter. Adapter submission reaches the submitted state only after queue submission, presentation and queue-idle completion; all error/abort paths retain the CPU fallback requirement and cancel recording pins safely.
- [ ] Wire preflight into `RasterizerXbox360` and record every draw, clear, target change, CanvasItem, blit and viewport-composition operation before selecting a renderer.
- [ ] Preserve the CPU path until engine-wide preflight has completed; only skip CPU raster work for a fully accepted and successfully submitted frame.
- [ ] Test late unsupported operations, nested Viewports, transparent ordering, clears, and command/resource overflow through the actual Godot callback paths.

**Exit gate:** no partially rendered GPU frame can replace a complete CPU frame.

### Step 5 — expand 2D, Viewports and engine features

- Add CanvasItem ordering and supported blend modes.
- Add off-screen render targets and eDRAM-aware pass transitions.
- Add skinning, particles, lighting and post effects one feature at a time, subject to shader and format limits.
- Keep a feature matrix synchronized with code and tests.

**Exit gate:** each feature has automated host coverage, a pinned PowerPC build and physical-console visual validation.

### Step 6 — parity, profiling and backend decision

- Compare representative 2D/3D scenes against CPU reference images.
- Measure CPU time, GPU time, frame latency, upload/readback traffic, resolve costs and peak memory on console.
- Enable GPU rendering by default only when correctness, stability and end-to-end performance are demonstrated.
- Retain direct xsdk only where it materially improves a feature or diagnostic path; otherwise remove duplicated renderer logic.

## Current state and honesty boundary

The in-engine direct-Xenos backend remains a narrow opaque/untextured 3D bring-up path. Godot prepares candidate geometry on the CPU, but accepted frames defer CPU triangle rasterization and replay saved triangles after wired late rejection. No end-to-end speedup has been measured on a physical console.

A standalone `Xbox360Vulkan4xenonGpuDevice` now implements a first-slice Vulkan4xenon adapter for one full-screen BGRA8/D24S8 pass. It owns the display surface/swapchain, depth target, pipelines, command resources and synchronization objects. It supports transient opaque triangles, revisioned persistent vertex/index buffers (including indexed draws), and a restricted sampled RGBA8 opaque-texture path with nearest/linear clamp sampling and one mip level. The API-neutral resource registry is connected to these native buffer and image allocations: updates create immutable revisions, command recording pins exact revisions, and native objects are destroyed only after their last-use queue serial completes. The pinned triangle and textured-triangle SPIR-V/xost fixtures are bundled and host-validated. The adapter's preflight state machine is used by its own frame operations and rejects unsupported/malformed operations or over-budget commands before submit. CI builds a dedicated `xbox360_vulkan4xenon_smoke.xex` that exercises transient, persistent, indexed and textured draws plus buffer/texture revision updates. This is still a standalone device smoke target, **not the Godot renderer**: Godot mesh/texture RIDs and all `RasterizerXbox360` operations do not yet feed it, and it does not capture CPU replay payloads. Showcase and Basic3D remain on their existing render paths. PowerPC compile/link is not physical-console rendering proof; visible output, ownership coexistence, repeated teardown, pixel parity and performance still need real-hardware validation.

The next gate is to run the adapter XEX on real hardware, verify pixels and repeated device teardown, then integrate the adapter behind an experimental setting while retaining whole-frame CPU fallback. No console visual correctness or performance result is claimed.
