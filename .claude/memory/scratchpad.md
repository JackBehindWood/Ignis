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
