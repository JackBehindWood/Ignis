## PBR fixes (audit 2026-12-27; background in design.md "Audit results")

Line numbers are as of the audit. Tick items in place.

### Rules for this work
- Ask before any scripted GUI input; editor-window screenshots only; don't commit; leave `.claude/settings.json` alone.
- Verify with `forge compile`, `forge test`, `forge run`. `MTL_DEBUG_LAYER=1` must stay free of assertions.
- Editor runs rewrite the tracked `editor/resources/.ignis/imgui.ini`; restore it afterwards.

### 0. AssetManager swap (waivers expire 2027-03-27)
- [x] `MaterialEditorPanel.cpp:84`, `SceneCommands.h:376` → `EditorAssetManager::get().import`, include `Asset/EditorAssetManager.h`
- [x] Same, not flagged by the rule (arrives via `Ignis.h`): `ComponentInspector.cpp:91,345`, `ViewportPanel.cpp:430,442`, `AssetBrowserPanel.cpp:849,1029`
- [x] Delete the waivers in `tools/forge_plugin/boundaries.py`; check `stale_waivers` in `tests/python/test_boundaries.py`

### 1. Binding correctness
- [x] A7 pulled into this step: inline materials resync texture indices; Material Editor drop only sets the `AssetID`
- [x] Found: IBL textures unbound until baked; `create_cubemap` ignores `initial_data`
- [x] Found: `EditorAssetManager::import` is private, step 0 uses `import_asset_at`
- [ ] Note only: bindless slots are never freed
- [x] Found: tonemap/outline bindings overlapped; argument buffers now only for unbounded-array sets
- [x] Found: selecting a scene mesh asserted in `ThumbnailRenderer` (shared mesh cache key)
- [x] Found: stale v2 texture cache made textures never load (`TextureHandler.cpp`)
- [x] A1: all bindless samples return 0 (PBR meshes and thumbnails black)
  - MSL: `g_material_textures` and `g_material_samplers` both `[[id(0)]]` (`MslSpirvCompiler.cpp`, `pbr.hlsl:44-58`)
  - `MetalBindlessArray.cpp:11-12,126` writes the sampler at id 1: "index (1) is outside of the valid index range [0, 0]"
  - Sampler states lack `supportArgumentBuffers`
  - Two unbounded arrays in one struct likely can't be encoded per element (inference): separate spaces or explicit id offsets. A sandbox using only `g_ibl_sampler` was still black, so CPU encoding is wrong too
  - Validation also reports: missing Sampler binding at index 0 for `g_ibl_sampler[0]`
- [x] A12: `UUID()` is random, so default `AssetID` / `AssetID{}` is never 0 (`UUID.h`)
  - New `MaterialComponent` takes the file-backed branch (`SceneExtractor.cpp:192`) with a nonexistent id; no inline material
  - "Clear" writes a random id: `ComponentInspector.cpp:377,381`, `MaterialEditorPanel.cpp:131`
  - Saved scenes already hold random ids for unset slots; check entity ids still get generated
- [x] A2: `SceneRenderer.cpp:459` binds `TextureComponent` texture at slot 0, over `g_irradiance_cube`
- [x] Binding-layout test (HLSL → SPIR-V → MSL); verify vertex SBO bindings 27/28
- [x] `ShaderCache` tracks no includes, so editing an include does not recompile; asset deps scan one folder, non-recursive
- [x] `register_virtual_include` is never called for `Ignis.hlsl` / `Bindings.hlsl`

### 2. Output correctness
- [x] A3: `ViewportPanel.cpp:365` shows `get_color_rt()` (HDR), needs `get_ldr_rt()`
- [x] A11: `BRDF.hlsl:6` clamp `1e-4` dims highlights about 12x at roughness 0.2; add roughness floor ~0.045
- [x] sRGB for colour maps; mipmaps for material textures
- [x] Height-correlated Smith matching the LUT (LUT uses the direct-light `k`)

### 3. Materials
- [x] `PBRMaterialParams` has no roughness/metallic factor (glTF factor × texture); no emissive colour control
- [x] A7: a texture not loaded when the material is created stays default
- [x] A8: clearing a slot writes index 0 (white), wrong for normal/metallic
- [x] A10: Create-menu primitives invisible (not in `StaticGeometryBatcher`) (fixed: primitives were not in the batcher, plus sphere winding)
- [ ] Masked variant never selected; depth pass does not discard; transparency unreachable

### 4. IBL
- [x] A4: `IBLBaker.cpp` uploads 32-bit floats into RGBA16Float; `.exr` offered but unloadable
- [x] Env cube has no mips; IBL sampler already clamps and mip filters
- [ ] BRDF LUT written, never loaded (re-baked each launch); nothing baked or loaded at startup
- [ ] IBL Studio has no output preview

### 5. File-backed materials and persistence
- [ ] A6: `.mat` gets no params buffer; two-sided/transparent not stored; `test_mesh.mat` holds an absolute path
- [ ] A9: `AssetBrowserPanel.cpp:850,1030` pass an asset id to `OpenMaterialEditorCmd` (expects entity UUID)
- [ ] Asset registry not persisted; ids are path hashes resolved only after browsing (code reading, not reproduced)

### 6. Rest
- [x] Disk-loaded shaders have bytecode hash 0, so `invalidate` misses the Metal library (`ShaderCache.cpp` `get_or_compile`, both overloads store `0u`)
- [x] `ShaderCache::remove` ignores defines, so `pbr.hlsl` variants survive "Evict All"; eviction does not rebuild live PSOs (code reading) (eviction still does not rebuild live PSOs: see Part B)
- [x] Shader Diagnostics lists one row per variant and stage with neither shown, so rows look duplicated
- [x] Shader cache manager panel (replaces Shader Diagnostics)
- [x] Streaming loader accepts any `.igasset` version >= 2; only the texture handler now recooks
- [x] Lights without `TransformComponent` are silently ignored
- [ ] `get_or_compile_async`: thread per compile (failed compiles are no longer retried until an include or the source changes)
- [ ] `MergedPipelineReflection` checks only the unbounded mismatch; rebuilt per material, not cached
- [ ] Vulkan layout stub does not exist
- [ ] Phase 7: inspector has no undo and covers inline materials only; no AO debug view; diagnostics lacks hit rates and `InterfaceMap`
- [ ] Spot lights not harvested; shader hot reload (entity order on save fixed)
- [ ] No tests for materials on screen; no shadows (not on the roadmap). Shader cache, asset version and scene round-trip tests exist

### Verify on screen (not yet seen)
- [ ] Material Editor, `.mat` in the viewport, normal/emissive maps, AO/emissive views (tonemap and IBL bake seen 2026-12-27; bake was run from code, not the panel button)
- [ ] GUI paths not exercised: viewport texture drop, Material Editor slot drop/clear, Add Component menu
- [ ] File > Save / Load Scene in the editor (round trip so far checked headlessly only)

## Session 2026-12-27 (plan: step 2, small fixes, Part B design)
- [x] Batch 1: viewport LDR + overlays + thumbnails; BRDF; colour space; mips; shader cache fixes
- [x] Batch 2: factors, A8, asset version gate, A4, env mips, lights without transform, entity order
- [x] Batch 3: Part B design only, then stop for approval

### Found 2026-12-27 (step 2 session)
- [x] IBL bake asserted under Metal validation: face 0 bound the whole cube as a 2D output (`k_all_array_slices`)
- [x] `ThumbnailRenderer::make_sphere_mesh` wound inward, so thumbnails showed the far wall
- [ ] `GRIRasterDesc::front_face_ccw` is never passed to Metal (no `setFrontFacingWinding`); current meshes rely on the default
- [ ] Scenes saved before the factors existed load roughness 0.5 / metallic 0, which scales their metallic maps to zero
- [ ] `EditorPrimitives` materials use the BGRA8 viewport format in the RGBA16Float scene pass (that registered material is unused by scene draws)
- [x] No sky is drawn: the environment lights surfaces but the background stays black
- [ ] Follow-ups: geometric specular anti-aliasing, multiscatter compensation, exposure, BC/ASTC compression, per-asset colour space override


## Part B implementation (approved 2026-12-27)
- [x] B1: compiler diagnostics, `.igsh` v7, `ShaderCache` records
- [x] B2: recompile: `RenderShader` swap, pipeline/material rebuild, clear disk
- [x] B3: editor panel replaces Shader Diagnostics; layout table moves to Material Editor
- [x] B4: tests, validation run, docs

### Found 2026-12-27 (Part B and mesh report)
- [x] Primitives drawn from batcher buffers they were never added to; sphere wound inward; flat shapes invisible from behind
- [x] A reload evicted a RenderMesh and the extractor never re-added it
- [x] Thumbnails had no depth buffer and left half of each preview black
- [x] Reloading a changed mesh keeps the old geometry in the batcher (slots are never replaced)
- [ ] Panel clicks untested (Recompile buttons, Clear Disk Cache, Open); file watcher and compile worker pool not built
- [ ] No magenta placeholder for a shader that never compiled
- [x] With no environment and no light, meshes are black on black: consider a default editor light or sky

## Session 2026-12-27 (materials, registry, environment; plan approved)
- [x] Baseline: boundaries, compile, 87+32 tests pass
- [x] S1 A6 `.mat` YAML, resolve_material, Material Editor save
- [x] S2 A9 material editor target
- [x] S3 Asset registry (reproduce first), stale-source recook
- [x] S4 BRDF LUT load, procedural sky, IBL cache, sky pass
- [x] S4c Thumbnails draw the default sky
- [x] S4b Test sky (generated HDR) and test scene in TestProject; keep on restore
- [x] S5 Masked variant and depth discard
- [x] S6 Mesh replace in batcher (RangeAllocator)
- [x] S7 Bindless slot free list
- [x] S8 IBL Studio preview
- [x] Verify (boundaries, compile, test, MTL_DEBUG_LAYER run, on screen), restore imgui.ini/TestProject, docs

### Found 2026-12-27 (materials session)
- [ ] Unchecked by hand: Material Editor Save, Asset Browser double-click, IBL bake button, preview sliders
- [ ] `MeshHandler` packs OBJ indices into 16 bits (breaks past 65,535 positions)
- [ ] Selection outline and thumbnails do not alpha-clip
