# Xenos GPU renderer roadmap

**Status:** legacy direct-Xenos bring-up plan; retained as a reference and test target
**Strategic renderer direction:** prototype Vulkan4xenon behind the API-neutral backend described in [GPU_RENDERER_BACKEND_DECISION.md](GPU_RENDERER_BACKEND_DECISION.md)
**Role of this code:** keep the existing direct-xsdk triangle path for hardware bring-up and diagnostics; do not extend it as the primary renderer until the Vulkan4xenon feasibility gates have been evaluated
**Compatibility policy:** retain the CPU renderer as the reference and fallback until a complete frame can be accepted by the GPU backend.

This document records the staged work for the existing direct-Xenos path. It does not supersede the strategic backend decision in [GPU_RENDERER_BACKEND_DECISION.md](GPU_RENDERER_BACKEND_DECISION.md). It is intentionally incremental: every milestone has a concrete code deliverable, host tests, a pinned PowerPC build gate and, where visual behavior is involved, a physical-console verification gate.

## Current baseline

The Godot renderer has an experimental in-engine Xenos path for a narrow 3D subset:

- xsdk opens the Xenos GPU and display.
- The backend loads the bootstrap's precompiled vertex and pixel shaders and patches a float4 position plus normalized RGBA8 colour layout (`XSDK_VERTEX_UBYTE4N`, big-endian `W,Z,Y,X` component remap). The packed 20-byte vertex format reduces the three-slot stream from 4.5 MiB to about 2.81 MiB.
- Godot still performs scene traversal, transforms, near/far clipping, vertex lighting and triangle preparation on the CPU.
- Eligible opaque, untextured triangles are copied to a bounded GPU vertex buffer, rasterized with Xenos depth testing, resolved to the current present buffer and fenced. The current branch uses three display buffers and three matching vertex-buffer slots; the GPU resolve is queued, and a slot fence is waited only when that slot is reused.
- After a successful resolve, the backend may reuse the resulting eDRAM colour/depth clear on the next frame when xSDK's `system_draws` counter is unchanged and both clear colours match. Otherwise it emits the original six-vertex full-screen background quad. A 300-frame `XENOS PERF` line reports `bg_drawn` and `bg_reused` counts. Host tests validate the reuse predicate and zero-background frame plan; physical Xenos rendering/performance remains unverified.
- Textures, transparent geometry, CanvasItems, custom material passes, nested viewports, post-processing, shadow/reflection requests and particle instances reject the GPU path; supported opaque/untextured Immediate and MultiMesh surfaces can be expanded into the same triangle stream.
- PR #32 defers CPU triangle rasterization, CPU depth/colour clears, CPU ViewportTexture publication and the CPU full-screen composite for a fully accepted GPU frame. If an operation rejects the frame, the deferred CPU clear is restored and saved triangles are replayed; a late submit failure also reconstructs the display framebuffer before software presentation.
- The CPU fallback avoids a duplicate depth clear when Godot has already cleared the target, uses a direct full-screen copy for opaque non-flipped targets, and skips per-triangle near/far clipping when the triangle is already within both planes. These changes have host tests/build checks, but no console FPS gain has yet been measured.
- On-console presenter diagnostics report GPU/CPU presented-frame counts, monotonic CPU presenter time, front-buffer wait, pixel conversion/upload time and xSDK missed/late-vblank statistics.

The baseline does not claim GPU feature parity, GPU scene transforms, GPU texture sampling or runtime validation on physical hardware.

## Implementation rules

1. **Fail closed.** Any unsupported command, state change, resource lifetime ambiguity, overflow or invalid draw order rejects the entire GPU frame. A partial GPU frame must never replace a complete CPU frame.
2. **Do not skip the CPU path until fallback is complete.** The renderer may stop doing CPU raster work only after it can either replay all required CPU draws or prove, before rendering, that the whole presented frame is supported.
3. **Own every GPU resource.** Each GPU allocation must have a clear owner, size/format, generation/revision, last-use fence and teardown path. Do not free memory while a submitted frame can still reference it.
4. **Preserve Godot order.** Canvas painter order, transparent ordering, viewport boundaries, clear semantics, clipping and blend operations are observable API behavior.
5. **No unsupported silent success.** Unsupported shaders, texture formats and viewport flags must be reported and routed to CPU fallback.
6. **Keep measurements honest.** A passing host test or PowerPC compile is not proof of correct pixels or faster rendering on console.

## Performance eligibility filter

A GPU feature belongs on the implementation path only when its workload is expected to amortize CPU preparation, uploads, command recording, synchronization, eDRAM transitions and resolve/presentation. Compare complete frame costs, not isolated raster throughput:

- CPU path: scene preparation + CPU raster/shading + framebuffer conversion/upload.
- GPU path: scene preparation + resource/geometry upload + command submission + GPU execution + fence/wait + resolve/presentation.

Prioritize only these workload classes, and keep each conditional until measured on console:

1. **Large or frequently reused opaque 3D meshes:** GPU vertex/index buffers and vertex-shader transforms can remove repeated per-vertex CPU transforms and per-pixel CPU rasterization. Prioritize static/reused meshes or large vertex counts; do not upload small, fully dynamic meshes every frame.
2. **Large textured 3D surfaces with stable textures:** GPU sampling can replace CPU texel filtering and avoid per-frame texture copies when the texture stays resident and covers enough pixels to repay upload and cache costs.
3. **High-volume 2D batches:** GPU CanvasItem draws are candidates only when many compatible quads/primitives can be batched while preserving painter order. Small UI overlays and a few rectangles should stay on the CPU path.
4. **Large full-screen post-process passes:** consider GPU effects only when intermediate surfaces remain GPU-resident and avoid CPU readback/re-upload. Small targets or multi-pass effects whose eDRAM/resolve traffic dominates remain CPU candidates.
5. **Off-screen Viewports:** accelerate only when render, resolve and subsequent sampling stay on the GPU. A Viewport that must be copied back to CPU pixels for composition is not a GPU win by default.
6. **High-vertex skinning or dense lighting:** move these to vertex/fragment shaders only when representative mesh size or shaded pixel count is high enough to beat uniform uploads, shader cost and synchronization.

Do not prioritize GPU compute particle simulation: the pinned Vulkan4xenon capability contract has no compute stage. Keep particle simulation, physics, small draw lists, infrequent texture updates and CPU-only gameplay work on the CPU. Do not expand transparency, complex shader, shadow or reflection support merely for feature count; add them only after a workload-specific performance case and parity path exist.

Every candidate must include a break-even workload description and report CPU preparation, bytes uploaded, GPU time, fence wait, resolve time, frame latency and peak memory. If the measured GPU path is not faster end to end, keep that workload on CPU and do not count it as a renderer optimization.

## Milestone 0 — establish a safe GPU submission contract

**Goal:** make the currently narrow draw path bounded, deterministic and testable before adding features.

- [x] Keep the existing CPU renderer and software presenter available as fallback.
- [x] Keep Xenos device/shader/vertex-buffer initialization optional; failure leaves CPU rendering available.
- [x] Bound the current GPU vertex list and reject unsupported frames before submission.
- [x] Add a host-testable frame-plan helper that tracks GPU readiness, scene ordering, sticky rejection reasons, vertex capacity and triangle-list completeness.
- [x] Add a bounded indexed stream with exact vertex deduplication, packed 20-byte position/colour records, three independently fenced upload slots, single-sample eligibility and device-close retention for submissions without a usable fence.
- [x] Preflight the complete background clear and each triangle's three vertices before recording them.
- [x] Require an explicit Godot clear before accepting the GPU scene; `clear_mode=NEVER`/keep-previous frames fall back rather than being overwritten by a synthetic full-screen clear.
- [x] Run the frame-plan unit tests through the normal host CI suite.
- [x] Add host tests for the fence guard's CPU-fallback and GPU-buffer-write blocking behavior while a fence is outstanding, plus backend source-wiring checks. Host validation passed for current PR head `dca0ddf34e26ae51687bd446fc3b37fe346c8c31`.
- [x] Verify the backend and current renderer changes in a completed PowerPC build: run [52278746984](https://github.com/radmanplays/Godot-xbox360/actions/runs/52278746984) on `aa87ab7`.
- [ ] Run the Xenos smoke scene on physical hardware and verify clear, colour, depth, fence completion and clean teardown.

**Exit criteria:** host tests and current-head PowerPC build pass; console smoke rendering is visible and teardown is clean. Until the hardware gate passes, keep the GPU option experimental.

## Milestone 1 — true whole-frame preflight and deferred fallback

**Goal:** decide whether a complete presented frame is GPU-supported before omitting any CPU raster work.

- [ ] Introduce a complete typed, bounded per-frame command list. A first fixed-capacity preflight ledger is present in `xenos_frame_plan.h`: it records the final clear, scene begin, coalesced opaque-triangle ranges and named rejection events, and is sealed at presentation. PR #32 adds a limited deferred fallback for the current accepted subset: it delays CPU triangle rasterization and restores the deferred clear/replays saved triangles when a wired late rejection occurs. The ledger still lacks viewport/target identity, complete material/texture state and replayable payloads for all operations; the fallback is not yet demonstrated across all Godot callback combinations.
- [ ] Extend the ledger with stable viewport/target identifiers, material/texture revision snapshots and draw-order metadata; never retain transient pointers into Godot-owned arrays.
- [ ] Collect the full frame, including scene, CanvasItems, screen blits and viewport composition, before deciding the execution path.
- [ ] Reject a frame if any draw or state transition is unsupported; keep a reason mask and once-per-feature diagnostics.
- [ ] Provide complete CPU fallback for every present-affecting operation. The current narrow path restores the deferred clear and saved opaque triangles on its wired rejection callbacks, but it does not yet capture/replay every scene, CanvasItem, viewport and presentation operation; add end-to-end VisualServer fixtures before broadening CPU-raster skips.
- [ ] Replace source-only coverage for deferred clear reconstruction with host behavior tests. PR #35 extracts the colour/depth clear into `xenos_fallback.h`, adds a compiled C++ fixture for valid and invalid snapshots, and checks rejection callback ordering in `tests/test_xenos_backend.py`. CI is pending; this does not yet prove complete scene/CanvasItem/Viewport replay or pixel parity.
- [ ] Make command-list overflow, malformed primitives and missing resources reject deterministically without partial submission.
- [ ] Add tests for late unsupported CanvasItems, transparent objects after opaque meshes, nested viewports, repeated clears, overflow and zero-draw frames.
- [ ] Add a host model proving that no frame is presented by GPU unless every present-affecting operation was accepted.

**Exit criteria:** for tested scenes, GPU submission and CPU fallback produce deterministic, complete frames. The current direct-Xenos skip remains experimental and opt-in; do not broaden it or change the default path until callback-order and late-rejection coverage is complete and physical-console parity/lifetime checks pass.

## Milestone 2 — native mesh buffers and indexed geometry

**Goal:** stop expanding every mesh into screen-space CPU triangles.

- [ ] Add reusable GPU vertex and index resources for Godot mesh surfaces, keyed by RID plus storage revision.
- [ ] Support the first stable vertex formats: position, colour and UV0, then normals/tangents.
- [ ] Support indexed and unindexed triangle lists first; convert strips and fans to validated triangle lists until native strip/fan parity is verified.
- [ ] Move model/view/projection transforms and depth clipping into GPU vertex shaders for the supported mesh path.
- [ ] Retain CPU-prepared geometry for unsupported formats and use source revision checks to invalidate stale GPU resources.
- [ ] Defer buffer updates/frees behind the last fence that can reference the allocation.
- [ ] Add host tests for index validation, vertex layout packing, resource revision invalidation, bounds and deferred-free state.
- [ ] Add target fixtures for winding, near/far clipping, perspective depth, viewport mapping and vertex-colour interpolation.

**Exit criteria:** supported opaque mesh scenes do not require per-frame CPU vertex transformation or triangle expansion; CPU/GPU images match the documented tolerance.

## Milestone 3 — GPU texture and material resources

**Goal:** sample Godot textures on Xenos instead of forcing textured geometry to CPU fallback.

- [ ] Create GPU texture resources with explicit format, width, height, pitch, mip count, tiling/layout and byte size.
- [ ] Convert/upload the supported Godot RGBA8 and BC formats using pinned xsdk texture APIs; reject unsupported compressed formats explicitly.
- [ ] Map nearest/linear filtering, clamp/repeat/mirrored repeat and mip selection to xsdk sampler state.
- [ ] Track texture RID revisions and rebuild GPU copies after data, proxy, partial update or flag changes.
- [ ] Add per-frame GPU texture binding and avoid uploads when the source revision is unchanged.
- [ ] Add basic albedo texture and vertex-colour material shaders; add opaque/cutout state only after alpha-scissor parity is demonstrated.
- [ ] Add GPU texture memory budgeting and LRU eviction that is safe with in-flight fences.
- [ ] Add host tests for texture layout, source conversion, sampler mapping, revision and lifetime transitions.
- [ ] Add target tests for UV orientation, filtering, mip selection, sRGB conversion and texture alpha.

**Exit criteria:** opaque textured meshes use GPU sampling with correct lifetime, filtering and image parity.

## Milestone 4 — GPU CanvasItem renderer

**Goal:** accelerate common 2D scenes without violating Godot's painter order.

- [ ] Add a GPU overlay pass with explicit ordering relative to the 3D scene.
- [ ] Support solid rectangles, triangles and polygon fills first.
- [ ] Support lines and polylines with the same coverage/antialiasing semantics as the CPU reference.
- [ ] Add textured rectangles, texture regions, nine-patches and glyph-atlas quads.
- [ ] Map source-over, additive, subtractive, multiply and custom supported blend modes.
- [ ] Add clip/scissor stacks and transform/modulation handling.
- [ ] Add CanvasModulate and simple Light2D passes only after per-item ordering and blending fixtures pass.
- [ ] Preserve CPU fallback for CanvasItem shaders, screen-copy effects, unsupported lights, skeletons and particles until those paths are implemented.
- [ ] Add reference scenes for overlap order, alpha, clipping, atlas regions, nine-patches and mixed 2D/3D composition.

**Exit criteria:** representative 2D UI scenes and mixed 2D/3D scenes pass pixel comparisons, and no canvas draw is silently omitted.

## Milestone 5 — GPU viewports, eDRAM targets and composition

**Goal:** render Godot Viewports on Xenos rather than only resolving the main display surface.

- [ ] Add per-viewport GPU colour/depth target allocations with explicit eDRAM tile accounting.
- [ ] Implement target switching, full/partial clear, transparent targets and viewport scaling.
- [ ] Resolve GPU targets into sampled GPU textures for ViewportTexture use.
- [ ] Handle target dimensions beyond a single eDRAM allocation using xsdk's tiled-pass APIs, or reject them predictably.
- [ ] Add depth texture export and MSAA only after resolve semantics and memory use are validated.
- [ ] Preserve CPU rendering for XR/external targets and unsupported flag combinations.
- [ ] Add target tests for nested viewports, vertical flip, resize, target reuse, read-after-write and resolve lifetime.

**Exit criteria:** supported independent Viewports can render, resolve and be sampled without CPU framebuffer copies.

## Milestone 6 — lighting, shaders and advanced 3D features

**Goal:** expand beyond the bootstrap's simple vertex-colour pipeline.

- [ ] Add GPU directional and then omni/spot lighting only for high-pixel-coverage scenes where fragment work exceeds CPU setup and state costs.
- [ ] Add alpha scissor and transparent blend/depth policy only for scenes whose transparent pixel coverage justifies the extra sorting/state cost; preserve CPU fallback for small or complex transparent lists.
- [ ] Add skinning and MultiMesh instancing only for high-vertex/high-instance workloads where persistent buffers amortize uploads; small meshes remain CPU-side.
- [ ] Keep particle simulation on CPU (no compute stage at the pinned Vulkan4xenon revision); consider GPU particle drawing only for large batches with a measured vertex/fragment workload win. Add environment passes only when they remain GPU-resident and avoid CPU readback.
- [ ] Establish an offline shader toolchain for the supported shader subset using xsdk/xost shader compilation; version generated shader containers and their source.
- [ ] Add material/shader source parsing and diagnostics; never silently treat arbitrary Godot shader code as supported.
- [ ] Treat shadows, reflections, GI, arbitrary CanvasItem shaders and advanced post-processing as separate opt-in milestones.

**Exit criteria:** each feature has a testable shader/resource contract, fallback behavior and a target reference scene.

## Milestone 7 — parity, profiling and default-path decision

**Goal:** prove correctness and end-to-end benefit before making GPU rendering the default.

- [ ] Build repeatable CPU/GPU reference scenes covering every supported feature combination.
- [ ] Compare captured console output to CPU reference images; set and document per-channel tolerances.
- [ ] Measure CPU preparation time, GPU time, frame latency, command bytes, vertex/texture upload bytes, cache misses, waits and resolve cost.
- [ ] Benchmark representative 2D UI, opaque 3D, textured 3D, mixed scenes and worst-case fallback scenes.
- [ ] Verify memory pressure, scene changes, repeated resource updates, device errors and clean shutdown.
- [ ] Enable GPU rendering by default only for feature combinations that pass parity and show a repeatable end-to-end improvement; otherwise retain opt-in GPU mode and CPU fallback.

**Exit criteria:** correctness, stability and measurable end-to-end improvement on physical Xbox 360 hardware. Emulator-only results do not satisfy this gate.

## Current implementation boundary

The current Xenos path is a bring-up milestone, not a complete hardware renderer. It issues actual xsdk GPU commands for a restricted 3D triangle path and avoids CPU rasterization and full-screen CPU publication/composition only when the entire frame remains eligible. Scene traversal, transforms, near/far clipping when needed, vertex lighting and triangle preparation still run on the CPU; precompiled bootstrap shaders remain in use. Unsupported frames reconstruct the CPU target and replay deferred triangles. Host checks and cross-builds do not establish physical-console correctness or a performance result. Milestones 0–7 remain open until their individual acceptance criteria are met.
