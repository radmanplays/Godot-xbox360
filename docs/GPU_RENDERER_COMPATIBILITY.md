# GPU renderer compatibility matrix

**Status:** Step 1 capability mapping, a standalone first-slice device smoke adapter and host-testable resource-lifetime bookkeeping. Neither is yet a Godot renderer integration or a claim of physical-console runtime support.
**Vulkan4xenon evaluation pin:** `xenosworks/vulkan4xenon@077b5e2a6e1d2944922e1402c712b5e50bcc3740`
**Source of upstream capability claims:** [the pinned SUPPORT.md](https://github.com/xenosworks/vulkan4xenon/blob/077b5e2a6e1d2944922e1402c712b5e50bcc3740/docs/SUPPORT.md).

This matrix separates what the pinned Vulkan layer documents from what the Godot 3.5 Xbox 360 renderer still has to implement. A Vulkan function existing is not enough: the reported feature bits, format properties, limits, shader compiler and documented deviations are the capability contract. Every feature remains experimental until a Godot integration test and physical-console result exist.

## 1. Candidate first renderer slice

| Godot-facing operation | Vulkan4xenon capability at the pin | Initial decision | Required proof in this port |
|---|---|---|---|
| Full-screen frame clear | Render passes and clear commands; one 1280x720 display surface | Candidate | Clear colour/depth, load/store behavior and repeated frames on console |
| Viewport and scissor | Dynamic viewport and scissor commands; one viewport | Candidate, one viewport only | Coordinate conversion, clipping and resize/letterbox behavior |
| Opaque indexed triangles | Vertex/index buffers, graphics pipelines, indexed draw commands | Candidate | Godot vertex layouts, index bounds, winding, clipping and depth parity |
| Opaque unindexed triangles | Vertex buffers and non-indexed draw commands | Candidate | Same image comparison as indexed path |
| Depth test/write | D24_UNORM_S8_UINT depth/stencil attachment | Candidate | Compare functions, clear values, depth range and ordering |
| Vertex and fragment shaders | SPIR-V modules lowered by xost to Xenos shader containers | Restricted candidate | Build a representative shader bundle and reject unsupported shader constructs before drawing |
| Affine vertex transforms | Pinned matrix-index vertex shader and one 3x4 row-major matrix selected at index 0 | Implemented in standalone adapter; affine/orthographic only | Verify row order, translation, handedness and pixel parity; perspective MVP/camera integration remains open |
| Uniform buffers and push constants | Uniform buffers; maximum range 4032 bytes; push constants up to 128 bytes | Candidate within limits | Godot constant packing, alignment, dynamic offsets and stage limits |
| RGBA8/BGRA8 textures | Sampled images; linear filtering; RGBA8/BGRA8 colour attachments and blending | Candidate | Upload layout, channel order, filtering, sRGB behavior and texture lifetime |
| BC textures | BC1–BC5 UNORM sampling is listed; this is not full BC-family support | Restricted candidate | Map only exact supported Godot formats; reject all others |
| Samplers | Nearest/linear filtering, mip selection and anisotropy are available with documented limits | Restricted candidate | Wrap modes, mip behavior and anisotropy parity |
| Alpha blending | Blend state and independent blend are implemented | Candidate for common modes | Source-over/additive fixtures; verify alpha channel and destination-alpha limitations |
| Synchronization | Fences, semaphores, events and queue submission | Candidate | Fence ownership, resource retirement and repeated acquire/submit/present |
| Presentation | Full-screen opaque 1280x720 surface, FIFO, one swapchain, 2–4 images | Candidate | Startup/shutdown, acquire/present ordering and lost-device behavior |

“Candidate” means the low-level primitive exists at the pinned revision. It does not mean Godot's semantics are already mapped or validated.

## 2. Godot 3.5 integration points

The Xbox 360 rasterizer currently splits the engine-facing work across these local classes. These are the boundaries the adapter must integrate with; they are not yet Vulkan-backed:

| Engine boundary | Current Xbox 360 implementation | GPU adapter responsibility |
|---|---|---|
| Frame lifecycle | `RasterizerXbox360::initialize`, `begin_frame`, `end_frame`, private `present_frame` | Own instance/device/queue/swapchain lifetime and submit/present only after frame acceptance |
| Target lifecycle | `set_current_render_target`, `restore_render_target`, `clear_render_target`, `blit_render_target_to_screen`, `output_lens_distorted_to_screen` | Track target identity, clear/load/store operations, transitions and screen composition; reject unsupported targets/effects |
| 3D scene | `RasterizerSceneXbox360::render_scene`; mesh preparation in `render_mesh_instance` | Record mesh draws and state without retaining transient Godot pointers; eventually move transforms and vertex processing to shaders |
| 2D scene | `RasterizerCanvasXbox360::canvas_render_items` | Preserve painter order, clip state, blend state, texture changes and mixed 2D/3D composition; first slice should reject the entire GPU frame when CanvasItems are present |
| Resource storage | `RasterizerStorageXbox360` texture, material, mesh, multimesh and render-target methods | Convert Godot RIDs into revisioned backend resources; defer updates/frees until the last referencing fence completes |
| Unsupported effects | Existing environment, material, render-target and CanvasItem rejection paths | Feed one frame-level rejection state; never silently omit an operation or submit only the accepted subset |

The first GPU slice should enter through the frame/scene boundaries and use only a known opaque mesh fixture. It must not bypass the existing render-target or CanvasItem paths: until those operations are recorded or explicitly rejected, the CPU framebuffer remains the complete fallback. The current direct-Xenos hook inside `render_mesh_instance` is a diagnostic/bring-up path, not the final resource model.

## 3. Explicit exclusions for the first slice

| Feature | Constraint at the Vulkan4xenon pin | Port behavior |
|---|---|---|
| Compute shaders | No compute stage or compute queue; dispatch entry points refuse work | Keep CPU implementation or reject the GPU frame |
| Multiple queues | One graphics queue in one queue family | Serialize through the single queue |
| Multiple viewports / layered rendering | One viewport; framebuffer layers limited to one | Keep CPU path until target transitions and composition are implemented |
| Storage images/buffers and texel buffers | Not part of the implemented feature set; buffer views are refused | Do not expose as GPU-supported |
| Sparse resources | Sparse binding is unavailable | Use ordinary bounded allocations or CPU fallback |
| Arbitrary texture formats | Only the formats and per-format features in SUPPORT.md are valid | Whitelist exact formats; query format properties and reject the rest |
| Full BC compression suite | `textureCompressionBC` is false; BC6H/BC7 and signed BC4/BC5 are not supported as a complete suite | Never treat “BC supported” as a blanket capability |
| Geometry/tessellation stages | The layer exposes graphics pipelines for its supported shader stages, not these Godot features | CPU fallback |
| Unsupported shader language constructs | xost rejects constructs including bitwise operations and several control-flow/helper patterns; shader register/resource limits apply | Compile offline, bundle known-good variants and fail closed on missing variants |
| Pipeline-statistics / precise occlusion queries | Pipeline-statistics queries and precise occlusion are refused; occlusion results have documented deviations | Do not use for renderer decisions or performance claims |
| Destination alpha and unusual blend behavior | Destination-alpha behavior is not a supported baseline | CPU fallback unless a tested multi-pass implementation is added |
| Non-full-screen or transformed display surfaces | Surface must be full-screen, opaque and untransformed | Keep the current platform presenter contract |

The upstream limits and deviations are revision-specific. Re-check the pinned SUPPORT.md before widening this table or updating the dependency pin.

## 4. Shader and asset pipeline gate

The dependency's documented path is:

1. Author a deliberately small GLSL shader variant.
2. Compile GLSL to SPIR-V with the pinned glslang toolchain.
3. Lower SPIR-V with the matching xost compiler into Xenos shader containers.
4. Bundle the SPIR-V and compiled container with the game; use runtime compilation only as the documented fallback for missing bundle entries.
5. Test shader creation and pipeline creation on the target toolchain, then verify the draw on physical hardware.

Godot's shader language is not GLSL by default. This port must not assume Godot-generated GLES shader source can be passed directly to this pipeline. The first implementation should use a small set of hand-authored, fixed-function-equivalent shaders for the initial opaque mesh slice. A later shader translator or material compiler is a separate project.

## 4.1 Implemented standalone Vulkan4xenon device slice

The separate `Xbox360Vulkan4xenonGpuDevice` implementation now covers the first display/triangle contract behind `Xbox360GpuDevice`. Its public header remains API-neutral; Vulkan handles are private to the adapter implementation.

| Implemented operation | Adapter behavior | Not yet provided |
|---|---|---|
| Device lifecycle | Creates one Vulkan instance, physical/logical device and graphics queue; owns teardown | Selection or lifecycle integration in `RasterizerXbox360` |
| Display | Selects a matching full-screen display mode, creates an opaque display surface and a three-image BGRA8 FIFO swapchain | Resize, hot-plug and swapchain recreation |
| Frame target | Creates BGRA8 colour attachments and one D24S8 depth attachment | Multiple render targets, Viewports and eDRAM-aware pass transitions |
| Pipeline | Bundled pinned triangle and sampled-texture SPIR-V/xost variants; opaque colour/depth and one combined-image-sampler pipeline | Godot shader translation, material variants, alpha blending and shader feature parity |
| Geometry | Transient triangle lists plus persistent revisioned vertex/index buffers; indexed and non-indexed triangle draws | Godot RID mapping, GPU transforms, staging rings and native resource sharing |
| Transform pipeline | 3x4 affine matrix rows in a 256-byte UBO; one transform and one opaque colour, matrix index 0 | Perspective projection, camera MVP, multiple transforms/material colours and Godot uniform packing |
| Textures | RGBA8 sampled 2D images; staged upload, one mip, nearest/linear filtering, clamp-to-edge, opaque alpha only | BC formats, mip generation, repeat/mirror wrap, transparent sampling, texture arrays and texture RID mapping |
| Submission | One graphics command buffer, acquire/render semaphores, a fence and FIFO presentation; one frame in flight, queue-idle serialized | Multi-frame resource ring and measured asynchronous overlap |

The adapter's runtime capability gate checks the selected display mode and presentation support, BGRA8 colour-attachment support, D24S8 depth-attachment support, graphics queue availability and the coherent vertex-upload memory type. It separately queries RGBA8 sampled-image format features, descriptor limits and image-format support before advertising textured triangles. It rejects configurations whose staging, depth and estimated swapchain allocation do not fit the configured budget; persistent vertex/index/image allocations are charged against the remaining registry budget.

The RGBA8 texture path accepts only opaque-alpha pixels because the initial pipeline has blending disabled. It exposes one mip level, clamp-to-edge addressing and nearest or linear filtering; upload uses a temporary coherent staging buffer and explicit UNDEFINED → TRANSFER_DST → SHADER_READ_ONLY transitions. Texture revision updates create a new image/view/sampler/descriptor set; a recorded frame pins the exact old revision until its submission serial completes. The first implementation intentionally serializes one frame at a time and waits for queue idle after presentation, and texture upload also waits for its queue copy to complete. This is a conservative correctness-first slice, not an asynchronous renderer.

The pinned GLSL/SPIR-V/xost fixture is copied from the upstream triangle test at the exact Vulkan4xenon pin. Host tests validate its SPIR-V sizes and FNV keys. The PowerPC workflow builds and packages `xbox360_vulkan4xenon_smoke.xex` against the pinned static library.

**Important boundary:** this XEX is a standalone adapter smoke test. It exercises transient opaque triangles, persistent vertex/index buffer revisions, indexed draws, RGBA8 sampled-texture revisions, and one 3x4 affine transform. The adapter is not yet included in the Godot platform `SCsub`, selected by a project setting, or called by the Godot rasterizer. The XEX build proves compile/link/package only. Visible output, texture sampling, affine transform correctness, device ownership coexistence, repeated startup/shutdown and hardware performance still require a physical Xbox 360 run.

## 5. Resource and lifetime rules

- Keep Vulkan4xenon types out of the public, API-neutral renderer interface.
- Give every GPU resource an owner, size, format, revision and last-use fence.
- Do not update, recycle or free a resource while an in-flight submission can reference it.
- Treat the documented device-local memory heap as a budget, not as memory guaranteed to this renderer. The upstream document describes a 256 MB heap budget on a console with shared CPU/GPU memory.
- Keep upload staging and GPU-readable memory distinct. The documented cached CPU memory type is not GPU-readable for ordinary vertex/index/uniform use.
- Make all allocation, descriptor, command-list and vertex/index capacity failures reject the complete GPU frame.

### 5.1 Host-testable resource registry groundwork

`xbox360_gpu_resource_registry.h` provides API-neutral metadata for resource handles and revisions. It currently supports vertex/index buffers, textures, samplers, pipelines and render targets, with fixed host-side limits of 128 logical resources and 256 simultaneously retained revisions.

A frame resolves a stable `Reference` and pins it while recording. A successful submission converts that pin into a monotonically increasing last-use fence; an aborted frame cancels the pin. Updating or destroying a resource retires its previous revision without reusing its byte budget until all recording pins are released and its last-use fence is complete. `collect()` returns the exact resource handle, generation, revision, kind and byte count for each version that the backend may now destroy. Handle generations do not wrap and alias stale handles.

Host tests cover update while recorded/in flight, fence ordering, aborted recording, destroy while in flight, stale-handle reuse, memory-budget failure and registry capacity. The standalone adapter now connects this bookkeeping to native vertex, index and texture allocations; its host source tests cover typed resource checks and fence-retired native cleanup. The registry still does not map Godot RIDs or receive storage callback updates; that integration remains Step 3 work.


## 6. Whole-frame fallback contract

The current direct-Xenos path still CPU-rasterizes its eligible triangles. That is intentional: if a later CanvasItem, transparent draw, viewport operation or unsupported material rejects the GPU frame, the CPU framebuffer remains complete.

The Vulkan-backed renderer must preserve that property:

1. Record or preflight every present-affecting operation for the frame.
2. Do not present a partially accepted GPU command list.
3. Keep the CPU reference result available until the entire frame is known to be supported.
4. Only skip CPU raster work after the full-frame acceptance and fallback tests pass.
5. Reject malformed commands, missing resources, shader/pipeline failures and budget overflow deterministically.

### 6.1 Host-testable frame preflight groundwork

`xbox360_gpu_frame_preflight.h` implements a host-testable state machine for clear, transient opaque triangles, persistent vertex/index buffers and sampled-texture triangle lists. It tracks operation count, vertices and upload bytes; requires exactly one clear before the draw sequence; remembers the first unsupported or malformed operation; and refuses submission until preflight succeeds. A late CanvasItem, target change, blit, transparent draw, viewport composite or post-process still rejects the entire frame. The Vulkan adapter uses this state machine and marks a frame submitted only after queue submission, presentation and queue-idle completion. Failure and abort paths keep CPU fallback authoritative and release recording pins.

The module records operation metadata/accounting only: it does not preserve draw payloads or CPU replay commands, and it is not wired into the Godot rasterizer callbacks. Engine-wide operation capture and the Step 4 exit gate remain open.


## 7. Required test gates

### Host tests
- Capability whitelist tests for image formats, shader variants, descriptor counts and device limits.
- Vertex/index packing and bounds tests, including non-zero offsets and invalid indices.
- Uniform/push-constant size, alignment and stage-limit tests.
- Resource revision and fence-deferred destruction tests.
- Whole-frame rejection tests where an unsupported operation appears after valid opaque draws.
- Command, descriptor, memory and upload-budget exhaustion tests.

### Target tests
- Clear + coloured triangle, then indexed mesh.
- Depth overlap and depth-clear behavior.
- RGBA8 texture, sampler modes and alpha blend.
- Repeated frame submission, swapchain acquire/present and clean shutdown.
- CPU/GPU image comparisons for every supported fixture.

### Performance gate
No speedup claim until physical-console measurements show CPU frame time, GPU time, frame latency, upload traffic, resolve cost and memory use for the same scenes. A successful dependency build or XEX link is not a rendering or performance result.
