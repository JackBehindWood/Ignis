## PBR fixes (audit 2026-12-27; background in design.md "Audit results")

Line numbers are as of the audit. Tick items in place.

### Rules for this work
- Ask before any scripted GUI input; editor-window screenshots only; don't commit; leave `.claude/settings.json` alone.
- Verify with `forge compile`, `forge test`, `forge run`. `MTL_DEBUG_LAYER=1` currently aborts on A1.
- Editor runs rewrite the tracked `editor/resources/.ignis/imgui.ini`; restore it afterwards.

### 0. AssetManager swap (waivers expire 2027-03-27)
- [ ] `MaterialEditorPanel.cpp:84`, `SceneCommands.h:376` → `EditorAssetManager::get().import`, include `Asset/EditorAssetManager.h`
- [ ] Same, not flagged by the rule (arrives via `Ignis.h`): `ComponentInspector.cpp:91,345`, `ViewportPanel.cpp:430,442`, `AssetBrowserPanel.cpp:849,1029`
- [ ] Delete the waivers in `tools/forge_plugin/boundaries.py`; check `stale_waivers` in `tests/python/test_boundaries.py`

### 1. Binding correctness
- [ ] A1: all bindless samples return 0 (PBR meshes and thumbnails black)
  - MSL: `g_material_textures` and `g_material_samplers` both `[[id(0)]]` (`MslSpirvCompiler.cpp`, `pbr.hlsl:44-58`)
  - `MetalBindlessArray.cpp:11-12,126` writes the sampler at id 1: "index (1) is outside of the valid index range [0, 0]"
  - Sampler states lack `supportArgumentBuffers`
  - Two unbounded arrays in one struct likely can't be encoded per element (inference): separate spaces or explicit id offsets. A sandbox using only `g_ibl_sampler` was still black, so CPU encoding is wrong too
  - Validation also reports: missing Sampler binding at index 0 for `g_ibl_sampler[0]`
- [ ] A12: `UUID()` is random, so default `AssetID` / `AssetID{}` is never 0 (`UUID.h`)
  - New `MaterialComponent` takes the file-backed branch (`SceneExtractor.cpp:192`) with a nonexistent id; no inline material
  - "Clear" writes a random id: `ComponentInspector.cpp:377,381`, `MaterialEditorPanel.cpp:131`
  - Saved scenes already hold random ids for unset slots; check entity ids still get generated
- [ ] A2: `SceneRenderer.cpp:459` binds `TextureComponent` texture at slot 0, over `g_irradiance_cube`
- [ ] Binding-layout test (HLSL → SPIR-V → MSL); verify vertex SBO bindings 27/28
- [ ] `ShaderCache` tracks no includes, so editing an include does not recompile; asset deps scan one folder, non-recursive
- [ ] `register_virtual_include` is never called for `Ignis.hlsl` / `Bindings.hlsl`

### 2. Output correctness
- [ ] A3: `ViewportPanel.cpp:365` shows `get_color_rt()` (HDR), needs `get_ldr_rt()`
- [ ] A11: `BRDF.hlsl:6` clamp `1e-4` dims highlights about 12x at roughness 0.2; add roughness floor ~0.045
- [ ] sRGB for colour maps; mipmaps for material textures
- [ ] Height-correlated Smith matching the LUT (LUT uses the direct-light `k`)

### 3. Materials
- [ ] `PBRMaterialParams` has no roughness/metallic factor (glTF factor × texture); no emissive colour control
- [ ] A7: a texture not loaded when the material is created stays default
- [ ] A8: clearing a slot writes index 0 (white), wrong for normal/metallic
- [ ] A10: Create-menu primitives invisible (not in `StaticGeometryBatcher`)
- [ ] Masked variant never selected; depth pass does not discard; transparency unreachable

### 4. IBL
- [ ] A4: `IBLBaker.cpp` uploads 32-bit floats into RGBA16Float; `.exr` offered but unloadable
- [ ] Env cube has no mips; IBL sampler has no clamp or mip filter
- [ ] BRDF LUT written, never loaded (re-baked each launch); nothing baked or loaded at startup
- [ ] IBL Studio has no output preview

### 5. File-backed materials and persistence
- [ ] A6: `.mat` gets no params buffer; two-sided/transparent not stored; `test_mesh.mat` holds an absolute path
- [ ] A9: `AssetBrowserPanel.cpp:850,1030` pass an asset id to `OpenMaterialEditorCmd` (expects entity UUID)
- [ ] Asset registry not persisted; ids are path hashes resolved only after browsing (code reading, not reproduced)

### 6. Rest
- [ ] Disk-loaded shaders have bytecode hash 0, so `invalidate` misses the Metal library (seen in Shader Diagnostics)
- [ ] `get_or_compile_async`: thread per compile; a failing shader retries forever
- [ ] `MergedPipelineReflection` checks only the unbounded mismatch; rebuilt per material, not cached
- [ ] Vulkan layout stub does not exist
- [ ] Phase 7: inspector has no undo and covers inline materials only; no AO debug view; diagnostics lacks hit rates and `InterfaceMap`
- [ ] Spot lights not harvested; shader hot reload; entity order reverses on each save
- [ ] No tests for shaders, materials or scene round-trip; no shadows (not on the roadmap)

### Verify on screen (not yet seen)
- [ ] Lights shading a mesh, tonemap, IBL bake, Material Editor, `.mat`, normal/emissive, debug views
- [ ] File > Save / Load Scene in the editor (round trip so far checked headlessly only)
