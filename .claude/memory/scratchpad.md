## Step 12: GTAO, SSR, screen-space GI (design.md "step 12")
Each sub-step: tests first and seen to fail, `forge boundaries check`, `forge compile`, `forge test`, commit. Do not commit Jack's editor changes or settings files.

- [x] 0 Baseline: suite repeatedly (flaky Energy / MSAA golden), lab additions, "before" screenshot
- [x] 1 History flag and noise index, debug view ranges (Motion move goes with 2, shared reprojection with 5)
- [x] 2 Normal pre-pass, deferred forward pre-pass, screen inputs, MSAA resolve
- [x] 3 R32Float, depth pyramid, colour history and mips
- [x] 4 CPU reference, AO with bent normal, shade_surface hookup (Look)
- [x] 5 Denoiser
- [x] 6 GI bounce (Look)
- [x] 7 Reflections (Look)
- [x] 8 Components, inspector, menus, debug views, screenshot
- [ ] 9 Tuning, parity, cost, Metal validation, docs, hand check

## Steadying the denoiser (approved plan, 2026-12-29)
- [x] 1 Scorecard (IG_SCORECARD=1)
- [x] 2 Settings in denoise.hlsl, one column per change
- [x] 3 Sequence length matches history
- [x] 4 Auto exposure rescale of denoiser histories (test seen to fail)
- [x] 5 Screen tests, commit, rebuild, capture before/after

## Step 13: shadows (design.md "step 13")
Each: test seen to fail, `forge boundaries check`, `forge compile`, targeted tests, commit, compile again. 3 build jobs. Ask before GPU timing. Never commit Jack's editor changes.

- [x] 0 Shadow benchmark rows + before numbers; shadow passes mip bias 0
- [x] 1 View buffer, light keys, variable tiles, allocator, fade
- [x] 2 Caching, persistent atlases, D16 cascades
- [x] 3 PCSS, bias, source sizes (re-record goldens once)
- [x] 4 Cascade blend, fade, pull back
- [x] 5 Rect shadows
- [x] 6 Contact shadows
- [x] 7 Quality levels, editor UI, debug views, lab, parity, cost, validation, docs

## Step 14: atmosphere, fog and sky (design.md "step 14")
Each: test seen to fail, `forge boundaries check`, `forge compile`, targeted tests -j 1, commit. Ask before GPU timing. Never commit Jack's editor changes.

- [x] 0 Benchmark rows and before numbers (M3 Debug 1440p 1x+TAA, pass ms: ForwardScene 4.32, DeferredLighting 3.17, ForwardOverlay 0.29, GBuffer 0.73, SkyView 0.056)
- [x] 1 Writable 3D textures in GRI and graph
- [x] 2 Aerial volume and apply_media, both paths, emissive; measured +0.21 ms forward+, +0.17 deferred (volume 0.016)
- [x] 3 Scale field, inspector, debug view, lab (checkpoint A; 433 tests pass 2026-12-30; hand check owed by Jack)
- [x] 4 Environment registry
- [x] 5 Tint, sun extraction, sunless bake (checkpoint B)
- [x] 6 FogComponent, analytic height fog on surfaces and sky
- [x] 7 Froxels: sun and ambient, integrate; measure
- [x] 8 Local and rect lights, volumetric_intensity
- [x] 9 Temporal reprojection
- [x] 10 SSR and GI unfog, quality levels
- [ ] 11 UI, lab, validation, cost, docs, screenshot (checkpoint C)

## Step 14b: renderer modules (design.md "step 14b")
Each: failing test first, `forge boundaries check`, `forge compile`, targeted tests -j 1, commit by file name. Builds in the background, no waiting. Ask before GPU timing.

- [x] 0 Baseline: timings, MSL of pbr and deferred, sorted pass lists, goldens
- [x] 1 Graph: RGEvent, blackboard, binding set, hazards per resource, pass merging; measure
- [x] 2 Module interface, roles, registry, virtual includes, boundary rules
- [x] 3 Shadow (473 pass, pass lists same, no cost; quality setting and view state still core)
  - first slice: move Shadows/ to Lighting/; slots/Shadow.hlsl (filter_shadow, directional_shadow) with stand-in fixed 3x3, no blend; shaders/shadow/Shadow.hlsl = PCSS + blend; DefaultModules.cpp + Renderer owns the registry, sets the composition before warm-up
  - then: pipeline rebuild on toggle, contact and atlas view into the module, Shadow boundary rules
- [ ] 4 Bounce (indirect slot and recording committed; passes, pipelines, view state still to move)
  - asked by the probes planning session: indirect_light(SurfaceData) with weighted diffuse and specular; indirect_in_air; shadow slot per light from shadow_index (local, point, air tap behind it); ShadowRole 4 buffer spaces; module shader defines; publish pass independent bindings in prepare; record point order in modules.md
- [ ] 5 Sky (media slot committed): 5a atmosphere and environment, 5b aerial and fog
  - Jack (mid build): HDRI sky and its sky light stay core; the module is atmosphere, aerial, fog, later clouds. sky.hlsl fog over the HDRI goes through the media slot.
- [ ] 6 Resolve (toggle committed; passes still in core)
- [ ] 7 Post (toggle committed; passes still in core)
- [ ] 8 Editor UI, conformance suite, docs, validation, cost, screenshot

## 14b: what core still holds for a module (audit, Jack wants these moved without asking)
- [ ] Bounce: ScreenInputs (+ inputs.hlsl), ScreenEffectSettings, screen_* frame fields, denoise history; needs module asking core for motion/depth
- [ ] Sky: FogPass, shaders/fog, Fog.h, fog history and frame constants; HDRI sky stays core
- [ ] Sky: Atmosphere.{h,cpp} and settings in RenderScene (SceneSettings); then rename Rendering/Sky to Environment
- [ ] Shadow: quality, contact length; debug view numbers in SceneView registered by module
- [ ] include/Atmosphere.hlsl, Fog.hlsl, Reprojection.hlsl, ScreenNoise.hlsl, Shadows.hlsl: check owners

## Sub-step 8
- [x] include probe log level
- [x] modules declare debug views
- [x] engine.cfg disabled modules + View > Modules
- [x] greyed debug views, Add Component marks, inspector note
- [x] docs, screenshot, conformance suite
- [x] Metal validation, GPU timing (editor closed)

## Step 15 / P0: shadow filtering cost (design.md "virtual shadow maps", P0 first)
- [x] 1 Fewer taps under TAA on High (9fda7b9): sun+local forward+ 8.33 -> 7.06, deferred 6.68 -> 5.61
- [ ] 2 Min/max depth per tile, only if 1 is not enough (rebuild cost while moving may cancel it)
- [ ] 3 16 bit maths

## Step 15 / A1: reflection probes (design.md "Renderer V2 step 15")
P0 stopped after change 1: 16 bit skipped (filter is 32 bit work), forward+ 1.1 ms over. P1 parts are built with their first user (W5 in A1.5; W3 at P3; W6, W7, W11 at B).
- [x] 1 cube arrays in GRI
- [x] 2 capture service (W2): Ignis/Scene/SceneCapture
- [x] 3 component, serialise, gizmo
- [x] 4 capture, prefilter
- [x] 5 lookup and blend in Lux module (per pixel loop, no cluster lists yet)
- [ ] 6 debug views (probe reflections done), bake command (done), lab, cost, docs

## Step 15 / P2: material and instance table
- [x] 1 RenderScene::materials, instance rows with material and geometry offsets (GPU upload comes with P3, its first reader)

## Step 15 / P3: ray tracing scene (design.md "Renderer V2 step 15", P3)
- [x] 1 GRI: mesh and scene acceleration structures, Metal build
- [x] 2 GRI: trace_rays with an MSL kernel; test against known hits
- [x] 3 ray scene kept from RenderScene, debug view, parity with raster
- [x] 4 measure

## Step 15 / A2: irradiance volumes (design.md "Renderer V2 step 15")
- [x] 1 component, extraction, uncut light list
- [x] 2 bake: rays, hit shading with shadow rays, blend, classify
- [x] 3 sampling in the lit shader (WorldLight slot), test
- [x] 4 editor: create, gizmo, bake button, cooked file
- [ ] 5 probe debug view, docs, cost

## A2 fixes: leak, capture light, probe view
- [x] 1 fade a volume where no probe is in front of and sees the surface
- [x] 2 captures lit by volumes, volumes bake first, lab probe box inside walls
- [x] 3 probe sphere view (mode 32), check shots, commit

## A2 rest
- [x] 1 GPU cost of volumes and reflection probes, bake time
- [x] 2 relocate probes stuck in geometry
- [ ] 3 fog and see-through surfaces lit by volumes
- [ ] 4 docs

## A2 half size gather
- [x] gather.hlsl, upsample in WorldLight slot, module pass, measure

## Ray tracing into the core
- [x] ray/hit/surface include, one core ray scene, ray view to core, VolumeBaker into Lux

## Fog from volumes, .igbake
- [x] volume_in_air, slot, Lux publishes before geometry, Atmosphere after WorldLight, test
- [x] cooked bakes are .igbake

## A3 live volume update (test at the end)
- [x] 1 ray scene builds without waiting
- [x] 2 probe update as render graph passes, shared by bake and live
- [x] 3 live_update on the component, a probe budget a frame in Lux
- [x] 4 tests, cost (live 0.55 ms GPU); quality levels, sleeping probes. Open items: design.md step 17

## Step 16: GPU driven culling (design.md "step 16")
- [x] 0 before numbers (CPU ms, draws at 100 and 2000 objects)
- [x] 1 dispatch_indirect
- [x] 2 material table
- [x] 3 groups, DrawBatch::argument, buffers sized to need
- [x] 4 cull pass, GPU batches, toggle
- [x] 5 tests
- [x] 6 counter
- [x] 7a move Material, MaterialFactory, PBRMaterialParams to Rendering/Materials/ (own commit; full material system later, own design)
- [x] 7 docs (end of part A)
- [x] 8 retained scene
- [x] 9 SceneChanges, shadow invalidation
- [x] 10 shadow culling on the GPU
- [ ] 11 cap raise (ask), docs
