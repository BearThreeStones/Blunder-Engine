---
title: "Frame graph Slice 5a: .rendergraph asset format, node registry, custom passes, and atomic hot reload"
status: Accepted
date: 2026-12-26
---

# 0084 — Frame graph Slice 5a: `.rendergraph` asset format, node registry, custom passes, and atomic hot reload

## Context

Slices 1–4 ([ADR 0061](0061-frame-graph-cpu-setup.md)–[ADR 0069](0069-frame-graph-deferred-split.md), [ADR 0077](0077-frame-graph-completion.md), [ADR 0080](0080-frame-graph-async-compute-timeline-qfot.md), [ADR 0082](0082-frame-graph-parallel-recording-worker-pools.md)) established a device-free CPU `FrameGraph` with transient memory aliasing, dual per-queue Timeline Semaphores with QFOT, and parallel wave command recording. However, the main viewport graph topology remained hard-coded inside `MainRenderGraphBuilder::build()`, making it impossible to author, validate, hot-reload, or extend the render pipeline with user-defined Slang compute/fullscreen passes as required for the upcoming interactive Render Graph node editor (Slice 5b).

Note: ADR **0083** is reserved for the parallel ECS DOD Slice 5 workstream; this record takes **0084**.

## Decision

1. **Versioned `.rendergraph` asset format (`render_graph_asset.{h,cpp}`):**
   - Uses existing `yaml-cpp` 0.8.0 (zero new dependencies). YAML 1.2 is a superset of JSON, so `parseRenderGraphAsset()` accepts both YAML and JSON payloads, while `serializeRenderGraphYaml()` and `serializeRenderGraphJson()` emit deterministic canonical output suitable for version control and node editor round-trips (including `editor_pos`).
   - Defines `k_render_graph_schema_version = 1` with structured non-fatal `RenderGraphDiagnostic` entries (`code`, `severity`, `node_id`, `port_name`, `resource_id`, `line`, `column`, `message`).
   - `validateRenderGraphAsset()` reports all errors in a single pass without asserting: schema/header checks, duplicate IDs, resource descriptors, node types & queue affinity, custom port uniqueness/legality, parameter schemas & ranges, push-constant byte limit (`<= 128` bytes), edge endpoint/direction/shape/format/usage compatibility, required ports, sink presence, and deterministic Kahn cycle detection.

2. **Extensible `FrameGraphNodeRegistry` (`frame_graph_node_registry.{h,cpp}`):**
   - Registers all 32 built-in `MainRenderGraphBuilder` pass descriptors (`viewport.*`) with exact queue affinity, `default_allow_parallel_record` flags (`viewport.depth_post` and `viewport.lighting` remain `false`), and port/parameter schemas.
   - Adds generic `CustomComputePass` (Graphics or AsyncCompute) and `CustomFullscreenPass` (Graphics covering-triangle VS+FS, 1..4 `ColorAttachment` outputs) with user-declared ports and typed push constants.
   - Provides `buildDefaultMainRenderGraphAsset(MainRenderGraphConfig)` to synthesize a canonical `.rendergraph` equivalent for any Deferred/Forward configuration.

3. **Strict device-free boundary & custom pass runtime (`render_graph_compiler.{h,cpp}`, `vulkan_custom_pass_runtime.{h,cpp}`):**
   - Every file under `engine/src/runtime/function/render/frame_graph/` enforces a compile-time `#error` guard against `<vulkan/vulkan.h>`.
   - `RenderGraphCompiler::buildAndCompile()` bridges `.rendergraph` assets into `FrameGraph`, builds topological ordering over both direct node-to-node and resource-mediated writer→reader edges, propagates resource/in-place RMW handles bidirectionally, packs push constants with explicit `std430` alignment (4B scalar, 8B `Vec2`, 16B `Vec3`/`Vec4`, 12B `Vec3` size, total rounded to a 4B multiple, max 128B), binds `MainRenderGraphCallbacks` in a second pass after all `MainRenderGraphHandles` are populated, and interacts with GPU shader/pipeline state solely through the device-free `ICustomPassRuntime` interface.
   - `VulkanCustomPassRuntime` lives under `vulkan_backend/` and uses non-fatal `SlangCompiler::tryCompileComputeProgram()` / `tryCompileGraphicsProgram()` plus `VulkanContext::createComputePipelines()` / `createGraphicsPipelines()`. It validates Slang-reflected `PushConstantBuffer` size against declared push constants, rejects `UniformBuffer` on custom passes (use `StructuredBuffer`/`RWStructuredBuffer` + push constants), and aborts recording on unmatched descriptors or mismatched MRT extents.
   - Custom passes disallow `allow_parallel_record: true` (validated in `validateRenderGraphAsset()` and enforced in `RenderGraphCompiler::buildAndCompile()`) so Slice 4 parallel waves never contend on descriptor pools or the framebuffer cache.
   - Growable per-FIF `VkDescriptorPool` chunks reset after `VulkanSync::waitSlot(slot)`, cached `VkFramebuffer`s are keyed by monotonic `IVulkanGpuTexture::allocationId()` with idle-frame eviction for transient targets and handle-reuse invalidation, and superseded `VkPipeline` / `VkPipelineLayout` / `VkDescriptorSetLayout` / `VkRenderPass` / `VkFramebuffer` handles retire through monotonic timeline-gated garbage collection (`m_last_completed_gfx` / `m_last_completed_comp`, paired with `VulkanSync::completedValue()` / `completedComputeValue()`).
   - `CustomFullscreenPass` render passes use `initialLayout = finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL`. Because `FrameGraph::planBarriers()` emits initial `Undefined → first_usage` barriers only for **Transient** resources (not **External** resources), `RenderGraphCompiler` reports external keys whose first live pass access is a custom pass so callers (such as `RenderSystem::recordAndSubmitViewportGraph()`) emit the initial transition barrier in the graphics prologue.

4. **Atomic hot reload (`render_graph_hot_reload.{h,cpp}`):**
   - `RenderGraphHotReloadManager` monitors both the `.rendergraph` file and the unique parent directories of all referenced `.slang` shader paths (via optional `efsw` watch with 150 ms debounce, atomic nanosecond timestamp tracking, UTF-8 directory paths, and `weakly_canonical`/normalized path matching for delete/atomic-save events, plus deterministic mtime/size polling).
   - Relative `shader_path` values are resolved against `RenderGraphBuildInputs::asset_base_dir` (populated from the `.rendergraph` parent directory) in both the watcher and `RenderGraphCompiler`.
   - Every reload parses, validates, compiles into a staging `FrameGraph`, and prepares custom pass pipelines in a staged generation before committing. Any failure (parse, validation, cycle, `ShaderCompileError`, `PipelineBindError`, or missing file) discards staged GPU objects and retains the last known-good asset and active pipelines intact.

5. **Opt-in `RenderSystem` integration:**
   - `RenderSystem` exposes `setActiveRenderGraphAsset()`, `clearActiveRenderGraphAsset()`, and `BLUNDER_RENDER_GRAPH` env opt-in.
   - When no asset is bound, `recordAndSubmitViewportGraph()` executes `MainRenderGraphBuilder::build()` verbatim with zero regression. Camera Preview, Mesh Preview, and Scene Thumbnail pipelines remain untouched.

## Consequences

- Slice 5b's interactive node editor can read, edit, validate, save, and live-reload `.rendergraph` assets with deterministic diffs and structured diagnostics tied to `node_id` / `port_name` / `resource_id` / `line` / `column`.
- Bad YAML/JSON or broken `.slang` edits never crash the engine or disrupt GPU frames; validation and Synchronization Validation remain clean (`0` errors) across reloads and queue fallbacks.
- All built-in `MainRenderGraphBuilder` callbacks continue working unchanged through `RenderGraphBuildInputs::populateExternalsFromMain()` and `populateCallbacksFromMain()`.
