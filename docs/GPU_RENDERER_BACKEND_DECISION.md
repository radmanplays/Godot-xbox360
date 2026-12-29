# GPU renderer backend decision

**Decision:** prototype a Vulkan4xenon-backed renderer behind an API-neutral Xbox 360 GPU interface. Keep the existing CPU renderer as the reference/fallback and retain the direct-Xenos path as a low-level bring-up reference. Do not extend the direct-Xenos renderer as the primary feature path until the Vulkan4xenon integration spike is evaluated.

**Pinned evaluation source:** [xenosworks/vulkan4xenon](https://github.com/xenosworks/vulkan4xenon) at `077b5e2a6e1d2944922e1402c712b5e50bcc3740` (2026-12-05). This is an evaluation pin, not yet a runtime dependency of Godot.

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
- [ ] Build representative GLSL/SPIR-V/xost shader fixtures and verify them with the pinned toolchain.
- [ ] Add host-testable capability and resource-limit checks before writing the device adapter.

**Exit gate:** every operation in the initial renderer scope has a known Vulkan4xenon support path, a Godot callback mapping, a tested shader path and a CPU fallback behavior.

### Step 2 — implement a minimum Vulkan4xenon device adapter

- [x] Add `xbox360_gpu_device.h`, an API-neutral lifecycle/frame interface with no Vulkan or xsdk types in its public contract.
- [x] Add a host fake-device test for capability reporting, clear + triangle recording, capacity rejection, whole-frame non-submission and shutdown state.
- [ ] Implement the Vulkan4xenon adapter against the pinned headers/library; own instance, device, queue, display surface, swapchain, command pool and fences.
- [ ] Route clear + coloured triangle through the adapter using a pinned SPIR-V/xost shader bundle.
- [ ] Build and link the adapter in the PowerPC workflow; run the smoke XEX on physical hardware and compare with CPU/direct-Xenos output.
- [ ] Wire adapter selection behind an experimental setting without changing the default CPU fallback.

**Exit gate:** the same smoke scene renders correctly on physical hardware with clean repeated startup/shutdown and no fence/resource reuse errors. Host fake-device tests are contract tests only; they do not prove Vulkan4xenon device operation.

### Step 3 — implement GPU resources and basic 3D

- Add revisioned vertex/index buffers and defer updates/frees until the last referencing fence completes.
- Move model/view/projection transforms to vertex shaders for the supported mesh subset.
- Add RGBA8/BC texture upload, filtering/wrap, basic materials, depth and blend state.
- Keep unsupported resources on the CPU path.

**Exit gate:** a documented set of meshes/materials renders with CPU/GPU image parity within a stated tolerance.

### Step 4 — whole-frame preflight and fallback

- Record all draws, clears, target changes, CanvasItems, blits and viewport composition before selecting the renderer.
- Reject the whole GPU frame if any operation is unsupported, malformed or over budget.
- Preserve the CPU path until preflight has completed; only skip CPU raster work for a fully accepted frame.
- Test late unsupported operations, nested Viewports, transparent ordering, clears, and command/resource overflow.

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

The in-engine direct-Xenos backend remains a narrow opaque/untextured 3D bring-up path. Godot prepares candidate geometry on the CPU, but accepted frames now defer CPU triangle rasterization and replay the saved triangles when a later operation rejects the frame. This removes that CPU raster work in the supported source path, but no end-to-end CPU-time reduction or speedup has been established on physical hardware. The current PowerPC build validates the Godot Xbox 360 runtime/templates, not Vulkan4xenon integration. The editor exporter workflow validates exporter compilation and its smoke fixture, not runtime console export correctness.

The compatibility matrix is now documented, but no Vulkan4xenon code is linked into Godot at this decision point. No Xbox 360 hardware is available in this environment, so visual correctness, boot behavior and performance must be confirmed by a physical-console test.
