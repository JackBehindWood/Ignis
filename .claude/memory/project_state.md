# Project State

## Current Focus
**Renderer V2.** IHT 2.0 (sessions A, B, C) is merged into local dev; editor interaction for B and C not checked by hand. Step 1 (GPU foundations) done and checked in the editor on renderer-v2; panel registration cleaned up. Step 2 (folder moves, shader compile test, rendering layer rule) done; editor checked by hand and working; step 3 (renderer API: colour target arrays, binding by name, SceneView, graph handles and histories) implemented on renderer-v2 and covered by tests; editor checked with Metal validation and working. Step 4 (editor structure: actions, rebindable keys, menus, asset kinds, thumbnails, build without ImGui) implemented on renderer-v2 and covered by tests (`design.md` 4); editor not yet checked by hand. Step 5 (editor folder layout, large files split and tested, redesigned console, asset browser and property panel; `design.md` 5) implemented on renderer-v2 and covered by tests; panels not yet checked by hand. Step 6 (single `GPULightData` buffer, `Shading.hlsl`, `ForwardPipeline` and `Passes/`; `design.md` 6) implemented on renderer-v2 with golden frames unchanged; not yet checked by hand. Step 7 (lighting gizmos; `design.md` 7) implemented on renderer-v2 and covered by tests; editor looked at in screenshots, drags and clicks not yet checked by hand. Step 7b (sky atmosphere; `design.md` 8 heading "step 7b") implemented on renderer-v2, covered by tests and checked by hand. Step 8 (clustered forward; `design.md` "step 8") implemented on renderer-v2 and covered by tests; checked by hand. Step 8b (rectangle area lights, LTC; `design.md` "step 8b") implemented on renderer-v2 and covered by tests; not yet checked by hand. Step 9 (deferred path beside Forward+; `design.md` "step 9") implemented on renderer-v2 and covered by tests; not yet checked by hand. Step 10 (TAA, viewport rendering and view dropdowns; `design.md` "step 10") implemented on renderer-v2 and covered by tests; TAA checked by hand 2026-12-28 (no ghosting, shimmer or softness seen). Step 11 (HDR post stack, physical light units, Material Editor workspace; `design.md` "step 11") implemented on renderer-v2 and covered by tests; editor looked at in screenshots; motion, bloom, adaptation, wheels and the material editor not yet checked by hand. Step 12 (GTAO, SSR, screen-space GI; `design.md` "step 12") implemented on renderer-v2 and covered by tests, both paths, Metal validation clean; lit view, inspector, popup and menus looked at in screenshots 2026-12-29. Step 12b (`design.md` "step 12b", "Built") brought all High from 41.3 to 28.4 ms extra at 2560x1440 on the M3 and Ultra from about 170 to 72.7, and fixed rough reflections coming out too bright and history restarting at edges; covered by tests (410 pass), not checked by hand. Still open: about 18 ms is the next cost target, motion not checked by hand, the remaining step 12 tests, and the items under "Deferred to the end of Renderer V2" in `design.md`. Step 13 (shadows; `design.md` "step 13", "Built") implemented on renderer-v2: PCSS, cached tile atlas, cascade blend, rect shadows, contact shadows, quality setting, debug views; 423 tests pass; over the 6 ms budget with sun and 8 local lights (8.1 forward+); View menu, popup, debug views, inspector and tile counts looked at in screenshots 2026-12-30 (grid and gizmos draw over the atlas view; "Source Radius" label clips), nothing checked by hand. Step 14 (aerial perspective, height and volumetric fog, per scene sky, sun from HDR, sky tint; `design.md` "Renderer V2 step 14") implemented on renderer-v2 and covered by tests; fog +1.3 ms forward+ and +1.1 ms deferred of its 2.5 ms budget (M3, Debug, 2560x1440); inspector not looked at in a screenshot, nothing checked by hand. Open: baked HDR irradiance reads about 14% low (0.431 for an even sky of 0.5, older than step 14). Next: the step 13 and 14 hand checks, then step 14b (renderer modules). Renderer features are checked by hand in `TestProject/assets/scenes/lighting_lab.igscene`; extend it with each new feature (`test_lab_scene.cpp` keeps it loading). Step 15 (probes: reflection probes, ray traced irradiance volumes, fog from volumes, live update with quality levels and sleeping probes) implemented on renderer-v2 and covered by targeted tests; live update 0.55 ms GPU; open items in `design.md` step 17. Step 16 (GPU driven culling, retained scene, GPU shadow casters; `design.md` "Renderer V2 step 16") implemented on renderer-v2 and covered by tests; not checked by hand, no GPU timings taken, `k_max_instances` 65536. Next: the owed hand checks, then step 17 (virtual shadow maps, design first).

**Rendering restored on PBR-Material branch. Compute Phase 4 (GPU frustum culling + indirect draws) complete.**

Critical rendering regression fixed: SPIRV-Cross `argument_buffers = true` without a discrete mask wrapped every descriptor set in argument buffer indirection. CPU code passed raw buffer data at slot 1; shader tried to dereference that as a FrameUniforms pointer → invalid GPU address → nothing rendered (including grid and thumbnails). Fix: `opts.argument_buffer_discrete_mask = ~(1u << 0u)` (MslSpirvCompiler.cpp) + `k_version` bumped 3→4 (ShaderCache.cpp) to purge stale .igsh blobs. Only sets with unbounded image arrays (space0) use argument buffers; space0 holds textures only, and samplers are constexpr in MSL.

Phase 1: `engine/shaders/include/BRDF.hlsl` (Cook-Torrance BRDF), `engine/shaders/pbr.hlsl` (full VS/PS with bindless material indexing + direct lighting + IBL stub), `GRITexture2DDesc` extended with `is_cubemap`/`array_layers`, `MetalGRI::create_texture2d_cubemap`, `RGBA16Float` pixel format added. MslSpirvCompiler UBO binding fixed (`msl_buffer = desc_set` — eliminates space1/space3 collision). `bind_frame_data` now binds at both slot 0 (legacy) and slot 1 (Ignis.hlsl shaders).

Phase 2: `DirectionalLightComponent`, `PointLightComponent`, `SpotLightComponent` added to Components.h. `Bindings.hlsl` FrameUniforms extended with `DirectionalLight[4]` + `PointLight[64]` + counts. `GPUFrameData` extended to match. `SceneRenderer` now owns frame data upload (lights harvested from ECS every frame). `m_color_rt` is RGBA16Float (HDR); `m_ldr_rt` BGRA8 LDR. Tonemap pass (ACES + γ2.2) added after ForwardScene; `get_ldr_rt()` returns the LDR result, but ViewportPanel still shows `get_color_rt()` (HDR). ViewportPanel no longer calls `upload_frame_data`. `engine/shaders/tonemap.hlsl` written.

GRI compute infrastructure (Phase 1 of compute-design.md): `GRIComputeShader`, `GRIComputePipelineState`, `GRIAccessFlags`, `StorageBuffer`/`IndirectBuffer` usage flags, 6 new deferred commands (`set_compute_pipeline_state`, `set_storage_buffer`, `set_storage_texture`, `dispatch`, `draw_indexed_primitives_indirect`, `memory_barrier`), `MetalComputeShader`/`MetalComputePipelineState` backends, `MetalCommandContext` encoder exclusivity state machine, `ShaderReflection::storage_textures`/`threadgroup_size_x/y/z`, IGSH cache v3, `MslSpirvCompiler` storage_images bindings.

RenderGraph Phase 2 (compute-design.md §2) complete: `RGPassType` enum, `pass_type` on `RGPassNode`, 4 storage dependency vectors (`storage_buffer_reads/writes`, `storage_texture_reads/writes`), `add_compute_pass`/`add_graphics_pass` explicit registration, reset-on-seal accumulator contract, `VirtualBuffer::allow_aliasing` (false for `IndirectBuffer`), `RGPool::acquire_buffer` aliasing gate, `GRICommandContext::begin_compute_pass`/`end_compute_pass` virtual + Metal impl + deferred command types, compile Phases 1/2/4/5/6 updated for storage resources.

Phase 4 (GPU frustum culling & indirect draws) complete: `m_visible`/`m_instance_data` removed. 5 persistent GPU cull buffers (`m_cull_input_buffer`, `m_visible_indices_buffer`, `m_atomic_counter_buffer`, `m_draw_args_buffer`, `m_cull_cb`) + `m_entity_data_buffer` (all-entity world matrices) + `m_gpu_cull_visible_buffer` (scratch for GPU output). `GPUCullInstance`/`GPUCullConstants`/`FrustumPlane` structs. `engine/shaders/cull.hlsl` compute kernel. Cull PSO compiled in `prepare()`. `build_cull_proxies` uploads entity data + cull instances. `build_commands(frustum)` CPU-culls, builds batches, uploads visible_indices and DrawIndexedArguments CPU-side. DepthPrePass/ForwardScene use `draw_indexed_primitives_indirect`. Shaders updated: slot27=GPUInstanceData all-entities, slot28=uint visible_indices. `begin_render_pass` extended with resource list parameter; `RGBuilder::execute` assembles storage+IndirectBuffer resources per graphics pass; `MetalCommandContext::begin_render_pass` calls `useResource` on all supplied buffers/textures (fixes black-screen metal hazard).

Phase 3 (hazard resolution / memory barriers) complete: `RGBarrier` struct + `m_sorted_barriers` (indexed by sorted-pass position) in `RenderGraph`. `compile()` Phase 3.5 walks adjacent non-culled sorted pairs — detects RAW/WAR/WAW for shared buffers and textures via `get_buffer_access`/`get_texture_access`/`is_hazard` helpers; aliased transient transitions handled separately (Phase 3.5b). `RGBuilder::execute()` rewritten with compute-chain fusion: a single `begin_compute_pass` covers all consecutive WAW-chained compute passes (union resource sweep); WAW barriers fire intra-encoder; non-WAW barriers emit after `end_compute_pass` (no-op for encoder management, coherence from `endEncoding`). `MetalCommandContext::memory_barrier` unchanged — already correct from Phase 1.

## Standing Systems

### Scene System (Phases 1–4 complete)
- IHT 2.0: `tools/iht/` generates reflection tables into `engine/generated/Ignis/Reflection/`; `Ignis/Reflection/` `TypeRegistry` + `TypeOf<T>`
- `SceneSerializer` — walks `TypeRegistry`; keeps unknown data; format pinned by `tests/data/golden.igscene`
- `SceneCamera` + `CameraComponent` — projection state machine, IHT custom codec path
- Project scripts: C++ files anywhere in `editor/projects/<name>/` → `Scripts_<name>` library, `Scripting/ScriptModule`, editor `ScriptManager`
- `FlyCamera` — engine-side free-look controller (no editor dep)
- `SceneRenderer` — Phase 1 production arch: DrawBatch/DrawIndexedArguments, dense uint16_t IDs (ResourceCache), async PSO path in prepare(), MeshRendererComponent+MaterialComponent ECS views, MeshSlot-driven draw args, VB/IB bind-on-change in emit loops; GRI API Extension complete (GRIDepthStencilDesc/GRIRasterDesc/GRIBlendDesc, multi-pass PSO state, disjoint depth PSO IDs)
- `Scene::update` — script dispatch; `get_primary_camera_data()` — optional CameraData query

### Project & Settings (editor-only, in-memory phase complete)
Observer-pattern project dispatch (`IProjectObserver`/`ProjectContext`), mode-aware validate, `EditorAssetManager` as sole engine gateway + project observer, `EditorSettingsManager`, `EngineSettingsManager`, settings-agnostic `Application`, deterministic bootstrap in `Editor::Editor()`.

### Renderer
- Pass-agnostic GRI API with `RenderResourceCache`, `FrameUniformAllocator`, bind helpers, uniform slots
- `RenderGraph` + `RGBuilder` integration — declarative pass graph, barrier inference
- `RenderMesh` pipeline: vertex layout, upload, `MetalGRI` backend
- `RenderShader` / `ShaderCache` / SPIR-V→MSL compilation via SPIRV-Cross
- `MetalCommandContext`, metal-cpp ownership discipline
- **Depth buffer Phase 1 complete**: `GRIViewport::get_depth_texture()` virtual, `MetalViewport` override, `Renderer::get_depth_texture()`/`get_config()`, `RGBuilder::import_viewport_depth()`, `SceneRenderer` now declares depth to RG + PSO formats from `RendererConfig`

### Math & Scene
- Foundation math library (Vec2/3/4, Mat4, Quat)
- ECS scene renderer integration — entity → draw call path

### Asset System V2 *(completed, stable baseline)*
- `AssetManager` v2: binary `.igasset` format, cook pipeline, `AssetHandle<T>`, `AssetType` registry
- `RuntimePathId`: interned 64-bit hash of virtual path string; zero heap per frame after warm-up
- FSEvents watcher (macOS): physical file change → virtual path invalidation via `RuntimePathId`
- `EditorAssetManager` isolation: cook + import tooling stays editor-only, engine sees handle/stream API only

## Completed but Pre-Baseline
- Initial renderer scaffolding (pass 1 – pre-RenderGraph)
- Initial scene system and scene renderer
- Step 14b (modules): Atmosphere, Bounce, Shadow, Resolve, Post on a module registry and role slots; conformance tests; docs `renderer/modules.md`. GPU cost matches sub-step 0. Open: module toggles not clicked in the live editor; SMAA 1x done, not timed or seen in the editor.

## Upcoming
- Order (Jack, 2026-12-31): finish step 16 parts A and B, then step 17 virtual shadow maps, then step 18 material system overhaul (per shader parameters, instances, a renderer owned table), step 19 threads, job system and performance
- Multithreading, after Renderer V2: dedicated render thread, possibly a separate editor/GUI thread; own design
- Virtual shadow maps: after step 16 (GPU driven culling), own design (`design.md` "step 13")
- PBR: status and known limits in `design.md` (PBR completion)
- IHT 2.0: Windows/Linux script libraries untested (Windows needs a host import library); `forge compile <target>` in pyforge not done, the editor builds the whole workspace
- With the IHT rework: pyforge dependency entries gain source lists, excludes, C/C++ standard and per-platform files, replacing `engine/vendor/premake/{glfw,imgui}.lua` and the SPIRV-Cross callback in `premake5.lua`
- SPIR-V audit: verify HLSL→SPIR-V→MSL round-trip for PBR shader permutations

## Key Invariants
- Engine TUs: no Metal headers, no `EditorSettings`, no heavy YAML dependency in hot paths
- `IgnisBackend/Metal/`: only TUs here include `<Metal/Metal.hpp>`
- Foundation aliases always; never raw `std::` in TUs
- All new public types: alias in `Foundation/X.h`, added to `igpch.h`
- **Editor invariant**: only `EditorAssetManager.cpp` may include/call `AssetManager` directly
- **Project invariant**: `IProjectObserver` and all project system types are editor-module-only
