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
- [ ] 2 Module interface, roles, registry, virtual includes, boundary rules
- [ ] 3 Shadow; measure, compare, report
- [ ] 4 Bounce
- [ ] 5 Sky: 5a atmosphere and environment, 5b aerial and fog
- [ ] 6 Resolve
- [ ] 7 Post
- [ ] 8 Editor UI, conformance suite, docs, validation, cost, screenshot
