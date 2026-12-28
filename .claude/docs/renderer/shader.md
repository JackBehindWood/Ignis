# Shader Pipeline

## Two-layer binary split

| File | Magic | Role |
|---|---|---|
| `<name>_<hash>.igasset` | `IGAS` v2 | Asset recipe — source path + entry points. No bytecode. |
| `<name>_<hash>.igsh`    | `IGSH` v8 | Compiled cache blob — bytecode + reflection + content hash. One file per stage. |


## Layer types

Asset-layer shader (`AssetShader`) is documented in `asset-system.md`.

```
RenderShader  (Ignis/Rendering/Shaders/RenderShader.h)
  Per-stage. Holds GRIShaderPtr + GRIShaderStage + ShaderReflection.
  get_shader()     → GRIShader*
  get_stage()      → GRIShaderStage
  get_reflection() → const ShaderReflection&

ShaderTarget  (Ignis/Rendering/Shaders/ShaderTarget.h)
  { Vulkan_SPIRV=0, Metal_MSL=1, DX12_DXIL=2, OpenGL_GLSL=3, HLSL=4 }
  HLSL=4 is a SpirvCompiler::create() factory selector, not a cook-time output.

ShaderReflection  (Ignis/Rendering/Shaders/ShaderReflection.h)
  ShaderResourceBinding { name, set, binding, is_unbounded }
  ShaderStageInput      { name, location }
  ShaderPushConstant    { name, size }
  Fields: uniform_buffers, storage_buffers, separate_images, separate_samplers,
          stage_inputs, stage_outputs, push_constants
```

`SpirvReflection` is backend-private. `ShaderCompiler` translates it to `ShaderReflection`.

`AssetShaderCompiler` (in `Ignis/Asset/`) is asset-layer — see `asset-system.md`.


## .igasset format (IGAS v2)

One file per stage.

```
[magic 'IGAS'][version u8=2]
source_path  : str
stage        : u8              // GRIShaderStage cast to uint8
entry_point  : str             // "VSMain" / "PSMain" / "CSMain"
num_defines  : u32             // 0 for now; reserved for [key(str) value(str)] × N
num_deps     : u32
per dep:
  dep_path   : str
  mtime_ns   : u64
```

Written by `AssetShaderCompiler::compile()`. `dep_path` includes the source file and all `#include "..."` files. `ShaderLoader` checks each dep's mtime against the recorded value; any newer → recompile.


## Shader cache blob format (IGSH v7)

One file per stage; filename: `<stem>_<stage_hash_hex8>.igsh`.

```
[magic 'IGSH'][version u8=8]
source_hash_lo  u32
source_hash_hi  u32             // FNV-1a 64-bit hash of source content, split lo/hi
target          u8
source_path(str)  is_inline(u8)  defines: count(u32) + entries: name(str) value(str)

stage_type(u8)  entry_point(str)  bytecode_size(u32)  bytecode
reflection:
  uniform_buffers, storage_buffers, separate_images, separate_samplers
    — each as count(u32) + entries: name(str) set(u32) binding(u32) is_unbounded(u8)
  stage_inputs  — count(u32) + entries: name(str) location(u32)
  stage_outputs — count(u32) + entries: name(str) location(u32)
  push_constants — count(u32) + entries: name(str) size(u32)
dependencies — every file the compiler included: path + content hash
```

Written and read exclusively by `ShaderCache`. Lives in `ShaderCache::m_cache_root`.


## ShaderCache  (Ignis/Rendering/Shaders/ShaderCache.h)

```
ShaderCache::get()
  set_engine_cache_root(Path)                       — Application, before the first compile
  add_engine_source_dir(Path)                       — Renderer::init (engine), EditorShaderCache::init (editor)
  set_cache_root(Path)                              — project cache; editor calls on project open/close
  get_or_compile(source_path, GRIShaderStage)       → SharedPtr<RenderShader>
  get_or_compile(source_text, virtual_name, stage)  → SharedPtr<RenderShader>
```

Full source compiles both stages in one pass; CacheEntry stores { vs, ps } internally.
Callers request one stage at a time — second call for same source is a free memory hit.

Lookup order: memory cache → disk (`.igsh`) → compile. Content hash drives invalidation:
if the HLSL source or any included file changed (memory or disk) → recompile.

Cache filename: `<stem>_<path_hash_hex8>.igsh` — stable name, invalidated by embedded hash.

Internal renderer shaders call `get_or_compile()` directly — no `AssetID`, no registry.

### Cache roots
The source decides where a blob lives, not the current root: inline sources and files under an engine source dir go to the engine cache, everything else to `m_cache_root`. The editor's engine cache is `resources/cache/shaders` (`ApplicationSpecification::shader_cache_root`).

## Surface normals
`include/SurfaceNormal.hlsl`: `transform_normal` (cofactor matrix) and `surface_normal` (tangent frame from screen derivatives; glTF/OpenGL normal maps on top-left UVs; back faces flipped). Covered by `tests/src/rendering/test_surface_normal.cpp`.


## Data flows

**Asset shader (cook + load):**
```
EditorAssetManager::import_shader("triangle.hlsl") → {vs_id, ps_id}
  AssetManager::import(source, Shader, true, GRIShaderStage::Vertex) → vs_id
  AssetManager::import(source, Shader, true, GRIShaderStage::Pixel)  → ps_id

AssetManager::load_as<AssetShader>(vs_id)
  ShaderLoader::load(vs_metadata)          // user_data = GRIShaderStage::Vertex
    open IGAS v2 (cook if missing/stale)
    dep staleness check
    ShaderCache::get_or_compile(source, Vertex, opts) → SharedPtr<RenderShader>
    → AssetShader(vs_id, render_shader)    // single stage

AssetManager::load_as<AssetShader>(ps_id)  // same flow, stage = Pixel
```

**Internal renderer shader:**
```
ShaderCache::get().get_or_compile("engine/shaders/geometry/pbr.hlsl") → SharedPtr<RenderShader>
```


## Caching layers

| Layer | Key | Eviction |
|---|---|---|
| `AssetManager::m_loaded_assets` | `AssetID` | `reload()` / `reload_all()` |
| `ShaderCache::m_memory` | path hash | source content hash mismatch |
| `.igsh` disk blob | filename (path hash) | embedded content hash mismatch → recompile |


## MSL Metal Buffer Index Convention

`MslSpirvCompiler::apply_bindings_and_compile` maps both UBOs and SBOs using `msl_buffer = desc_set`.
The HLSL register space IS the Metal buffer index:

| HLSL declaration | set | Metal buffer |
|---|---|---|
| `register(b0, space1)` | 1 | 1 (`g_frame`) |
| `register(b0, space3)` | 3 | 3 (`g_material`) |
| `register(t0, space28)` | 28 | 28 (`g_visible_indices`) |

C++ does not repeat these numbers: it binds by the declared name (`ShaderBinder`). Reflection reports instance names, not type names.


## MSL bindings and samplers

One binding override per `(set, binding)`: buffers use `msl_buffer = set`, images `msl_texture = binding`, samplers `msl_sampler = binding`.
Only sets holding an unbounded image array become argument buffers (textures only); every other set is discrete.

`g_material_sampler` (linear, repeat) and `g_ibl_sampler` (linear, clamp, linear mip) are emitted as `constexpr` samplers, so no CPU sampler binding exists.
Covered by `tests/src/rendering/test_binding_layout.cpp`.

## SPIRV compiler stack (IgnisBackend/spirv/)

```
SpirvCompiler                    — abstract base; factory via create(ShaderTarget)
HlslSpirvCompiler                — DXC: HLSL → SPIR-V
MslSpirvCompiler                 — SPIRV-Cross: SPIR-V → MSL → xcrun metallib

ShaderCompiler  (Ignis/Rendering/)
  explicit ShaderCompiler(ShaderTarget)
  compile(hlsl_source) → Vector<ShaderStageOutput>   empty on failure

ShaderStageOutput { stage, entry_point, bytecode, reflection }
```

## Records and recompile
`records()` returns one `ShaderRecord` per loaded stage and variant, per failed compile, and per blob that is only on disk (origin, state `Ready/Compiling/Failed/Stale`, bytecode hash, includes, size, last error). It hashes files; `generation()` says when to call it again.

`Renderer::recompile_shader(source)` (main thread, between frames):

1. `ShaderCache::prepare_recompile` compiles every loaded variant. A compile error or a binding not present when the shader was first loaded fails the whole source.
2. `PendingRecompile::exchange` swaps the code inside the existing `RenderShader` objects.
3. `MaterialFactory::rebuild` builds new PSOs into the shared `PipelineEntry` objects, all or nothing.
4. `commit`, or `exchange` again plus `reject`.

While a source is broken, `get_or_compile*` returns the last good shader. CPU struct layouts (`FrameUniforms`, `MaterialIndices`) are not checked: changing them needs an engine rebuild. `clear_disk_cache()` only deletes a project cache, never the engine cache.

## Failed shaders
A material whose shader is null and `ShaderCache::has_error(source)` draws `geometry/error.hlsl` (magenta, `Material::is_placeholder()`) until every stage compiles. A shader that compiled before keeps its last good version; one still compiling uses the fallback material.

`include/Shading.hlsl` is the only surface shading (`SurfaceData`, `material_debug_view`, `shade_surface`). `Bindings.hlsl` has an include guard, since both it and `Ignis.hlsl` pull it in.

`include/AlphaClip.hlsl` is the only opacity test: `pbr.hlsl` depth and colour, and `selection_mask.hlsl`.
