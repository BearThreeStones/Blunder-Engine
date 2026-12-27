---
title: "DogWalk rendering architecture evolution roadmap (M1–M5)"
status: Accepted
date: 2026-12-27
---

# DogWalk rendering architecture evolution roadmap (M1–M5)

## Context

Blunder Engine renders DogWalk through a Vulkan RHI and the existing Frame Graph ([ADR 0061](0061-frame-graph-cpu-setup.md)–[ADR 0085](0085-frame-graph-node-editor-live-inspector.md)). The current priority is completing DogWalk 2K end-to-end acceptance and reaching 60 fps. This record captures the phased rendering architecture evolution confirmed through Grill, informed by the minimal graphics architecture discussed in [No Graphics API](https://www.sebastianaaltonen.com/blog/no-graphics-api/).

Acceptance of this ADR approves the roadmap only. It does not implement any milestone or change current engine behavior. Each milestone from M2 through M5 requires its own ADR and OpenSpec change under the [default change path](../agents/workflow.md) before implementation.

## Decisions

### 1. Global constraints

#### 1.1 Phased gates

- **M1 strictly freezes the rendering architecture.** Work stays focused on eliminating the current DogWalk 2K 60 fps bottlenecks (`composite-phases`, `viewport.lighting`, and `recordPackMs`) and locking the regression baseline.
- **M2–M5 merge sequentially, one milestone at a time**, in the order M2 → M3 → M4 → M5. Each milestone proceeds through its own ADR and OpenSpec change. The next milestone starts only after the previous milestone has met its gate.

#### 1.2 Performance redline

- The default pipeline must sustain **60 fps at 2K (2560×1440) on an RTX 3050 8GB**.
- High-cost, cutting-edge modes must be provided as **Experimental / Showcase** tiers that can be switched through `.rendergraph` or at runtime.

#### 1.3 Cross-platform and CI fallback

- Every new hardware feature requires runtime **Capability Gate** detection and a standard Vulkan fallback.
- Windows and Linux builds, as well as the CI end-to-end tests on `CHINAMI-KJ1F27S`, must continue to work.

#### 1.4 Unified Definition of Done

Before each milestone is merged, it must deliver all three of the following:

1. A frame-time and VRAM comparison table captured at fixed DogWalk 2K camera poses, compared against the M1 baseline.
2. Visual regression acceptance using Image Diff / PSNR.
3. A one-click RenderGraph A/B toggle switch.

M1 establishes the baseline against which later milestones are compared. Specific camera poses and visual acceptance thresholds are to be recorded in the milestone-specific ADR and OpenSpec change; this roadmap does not invent measurements or thresholds.

### 2. Milestones

| Milestone | Scope | Order |
|-----------|-------|-------|
| M1 | DogWalk 2K 60 fps baseline acceptance (current) | Current |
| M2 | RHI modernization | After M1 |
| M3 | Visibility Buffer | After M2 |
| M4 | Neural Texture Compression (NTC) | After M3 |
| M5 | Hybrid ray tracing and ReSTIR (M5a, then M5b) | After M4 |

#### M1 · DogWalk 2K 60 fps baseline acceptance (current)

- Introduce no architectural changes.
- Complete the current 2K end-to-end acceptance and the 60 fps performance optimization, targeting `composite-phases`, `viewport.lighting`, and `recordPackMs`.
- Lock the M1 performance, VRAM, and visual regression baseline.

#### M2 · RHI modernization

- Adopt **Vulkan 1.3 Dynamic Rendering + Extended Dynamic State** to replace the `VkRenderPass` / `VkFramebuffer` scaffolding associated with [ADR 0059](0059-secondary-command-buffers.md). First verify extension compatibility on the `VkDevice` shared with Slint/Skia. The M2 design must also account for secondary command buffers and parallel recording ([ADR 0082](0082-frame-graph-parallel-recording-worker-pools.md)); this roadmap does not remove those mechanisms.
- Adopt **`VK_KHR_buffer_device_address` + Slang `Ptr<T>`**, incrementally migrating high-frequency large buffers (Meshlet geometry, Instance data, and Material / global SSBOs) to Push Constant pointers.
- Keep the existing Descriptor Indexing Bindless texture table ([ADR 0056](0056-bindless-texture-table.md)).
- Keep Slang shader resource layout reflection ([ADR 0054](0054-slang-shader-resource-layout.md)) and exact-match validation ([render pipeline](../agents/render-pipeline.md)).
- Keep the entire existing Frame Graph ([ADR 0061](0061-frame-graph-cpu-setup.md)–[ADR 0085](0085-frame-graph-node-editor-live-inspector.md)), including Transient Pool aliasing ([ADR 0064](0064-frame-graph-allocate.md)), fine-grained Barriers ([ADR 0065](0065-frame-graph-barrier-plan.md), [ADR 0066](0066-frame-graph-gpu-execute.md)), Dedicated Async Compute with Timeline Semaphores and QFOT ([ADR 0080](0080-frame-graph-async-compute-timeline-qfot.md)), `.rendergraph` hot reload ([ADR 0084](0084-frame-graph-asset-registry-hot-reload.md)), and the Node Editor ([ADR 0085](0085-frame-graph-node-editor-live-inspector.md)). Do not revert to coarse-grained synchronization.

#### M3 · Visibility Buffer

- Insert the Visibility Buffer path directly after Meshlet + Compute Cull ([ADR 0070](0070-gpu-driven-rendering.md)).
- Cover only **Opaque + Alpha-Clip** main-scene geometry, using a **64-bit VisID** and **Material Binning Compute Shading**.
- Keep transparent objects, volumetric fog, post-processing, and Slint Skia compositing as separate passes.
- Retain an A/B toggle switch in `.rendergraph` against the legacy G-Buffer path ([ADR 0062](0062-deferred-render-path.md), [ADR 0069](0069-frame-graph-deferred-split.md)).
- ADR 0070 left Visibility Buffer outside its own scope. M3 plans a separate Visibility Buffer path without changing the existing GPU-driven submission decisions before that milestone.

#### M4 · Neural Texture Compression (NTC)

- Integrate the **NVIDIA RTXNTC SDK** first: offline compression with `ntc-cli`, and decoding in Vulkan/Slang.
- Reserve a **`VK_EXT_cooperative_vector`** abstraction, with standard Compute / BCn fallback.
- **Default tier:** use **load-time decompression / BCn transcode**, adding no per-frame decoding overhead, to protect 60 fps.
- **Showcase tier:** enable **Inference-on-Sample** using `VK_NV_cooperative_vector` to demonstrate VRAM savings.
- Keep the decoder interface swappable so a self-built Slang `CoopVec` decoder can replace the SDK decoder later.

#### M5 · Hybrid ray tracing and ReSTIR

- Build on **`VK_KHR_ray_query`** (Inline RT), integrating ray queries directly into existing Compute/Slang Shading passes.
- Proceed in two sub-milestones:
  - **M5a:** ray-traced shadows + ReSTIR DI.
  - **M5b (Showcase tier):** add ReSTIR GI with 1-bounce lighting and a lightweight spatiotemporal denoiser.
- Share persistent BLAS for the static scene. Perform per-frame incremental updates only for characters and a small number of dynamic meshes.
- Both sub-milestones remain subject to the global constraints and the unified Definition of Done. Any M5 path enabled in the default pipeline must meet the performance redline.

## Consequences

- The current M1 work remains stable while future rendering changes are planned against a locked baseline.
- Each architectural milestone can be measured, visually checked, and switched back through RenderGraph.
- Maintaining fallback paths and A/B switches increases the number of rendering paths that must be tested, in exchange for cross-platform compatibility and reversible rollout.
- Existing ADRs remain in force until the corresponding milestone is implemented and merged. Milestone-specific ADRs will record exactly which earlier decisions they amend.

## Non-goals

- Changing engine or game code as part of recording this roadmap.
- Starting M2–M5 architectural work before M1 is complete.
- Replacing the existing Frame Graph, its fine-grained synchronization, or its authoring tools.
- Requiring optional hardware features on every Windows or Linux device.
