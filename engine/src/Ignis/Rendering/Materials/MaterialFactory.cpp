#include "igpch.h"
#include "MaterialFactory.h"
#include "Ignis/Rendering/Shaders/ShaderCache.h"

#include "Ignis/Rendering/Materials/PBRMaterialParams.h"
#include "Ignis/Rendering/Resources/VertexDeclarationRegistry.h"
#include "Ignis/Rendering/Core/RenderSystem.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/GRI/GRI.h"
#include "Ignis/Rendering/Shaders/MergedPipelineReflection.h"

namespace Ignis
{
static MergedPipelineReflection merge_layout(const RenderShader* vs, const RenderShader* ps);

// Samplers have defaults and bindless arrays are filled by the backend, so neither is checked.
static Vector<GRIRequiredBinding> required_bindings(const MergedPipelineReflection& layout)
{
    constexpr Pair<uint8_t, GRIShaderStage> k_stages[] = {{kStageBit_Vertex, GRIShaderStage::Vertex},
                                                          {kStageBit_Pixel, GRIShaderStage::Pixel},
                                                          {kStageBit_Compute, GRIShaderStage::Compute}};
    Vector<GRIRequiredBinding>              required;
    for (const MergedResourceBinding& resource : layout.bindings)
    {
        if (resource.is_unbounded || resource.type == MergedResourceType::SeparateSampler)
        {
            continue;
        }
        const bool buffer =
            resource.type == MergedResourceType::UniformBuffer || resource.type == MergedResourceType::StorageBuffer;
        for (const auto& [bit, stage] : k_stages)
        {
            if (resource.stage_mask & bit)
            {
                required.push_back({{resource.set, resource.binding},
                                    buffer ? GRIBindingKind::Buffer : GRIBindingKind::Texture,
                                    stage,
                                    resource.name});
            }
        }
    }
    return required;
}

GRIPipelineStatePtr MaterialFactory::build_pso(const CacheKey& key)
{
    const GRIVertexDeclaration* vd = key.layout.empty() ? nullptr : VertexDeclarationRegistry::get().find(key.layout);
    IG_CORE_ASSERT(vd || key.layout.empty(), "MaterialFactory: vertex layout not registered");

    GRIPipelineStateDesc desc;
    desc.vertex_shader      = key.vs->get_shader();
    desc.pixel_shader       = key.ps ? key.ps->get_shader() : nullptr;
    desc.vertex_declaration = const_cast<GRIVertexDeclaration*>(vd);
    desc.num_color_targets  = key.targets.num_colors;
    for (uint32_t i = 0; i < key.targets.num_colors; ++i)
    {
        desc.color_targets[i] = {key.targets.colors[i], key.blend};
    }
    desc.depth_stencil_format = key.targets.depth;
    desc.primitive_topology   = GRIPrimitiveTopology::TriangleList;
    desc.depth_stencil        = key.depth_stencil;
    desc.raster               = key.raster;
    desc.sample_count         = key.targets.samples;

    desc.required_bindings = required_bindings(merge_layout(key.vs, key.ps));

    return RenderSystem::get_gri()->create_graphics_pipeline_state(desc);
}

static MergedPipelineReflection merge_layout(const RenderShader* vs, const RenderShader* ps)
{
    return MergedPipelineReflection::merge(vs ? &vs->get_reflection() : nullptr, ps ? &ps->get_reflection() : nullptr);
}

SharedPtr<PipelineEntry> MaterialFactory::get_entry(const CacheKey& key, const SharedPtr<RenderShader>& vs,
                                                    const SharedPtr<RenderShader>& ps)
{
    auto it = m_pso_cache.find(key);
    if (it == m_pso_cache.end())
    {
        auto entry    = create_shared<PipelineEntry>();
        entry->pso    = build_pso(key);
        entry->layout = merge_layout(vs.get(), ps.get());
        entry->vs     = vs;
        entry->ps     = ps;
        it            = m_pso_cache.emplace(key, std::move(entry)).first;
    }
    return it->second;
}

SharedPtr<PipelineEntry> MaterialFactory::get_depth_entry(const CacheKey&                forward_key,
                                                          const SharedPtr<RenderShader>& vs,
                                                          const SharedPtr<RenderShader>& ps, GRICompareFunc compare,
                                                          GRIPixelFormat format)
{
    GRIDepthStencilDesc ds;
    ds.depth_test  = true;
    ds.depth_write = true;
    ds.depth_func  = compare;

    const RenderTargetLayout depth_only =
        RenderTargetLayout::single(GRIPixelFormat::Unknown, format, forward_key.targets.samples);
    CacheKey depth_key{forward_key.vs,     ps.get(),      forward_key.layout, depth_only, ds,
                       forward_key.raster, GRIBlendDesc{}};
    return get_entry(depth_key, vs, ps);
}

GRIComputePipelineStatePtr MaterialFactory::build_compute_pso(const RenderShader& cs)
{
    const ShaderReflection&     refl = cs.get_reflection();
    GRIComputePipelineStateDesc desc;
    desc.compute_shader     = cs.get_shader();
    desc.threadgroup_size_x = refl.threadgroup_size_x ? refl.threadgroup_size_x : 64;
    desc.threadgroup_size_y = refl.threadgroup_size_y ? refl.threadgroup_size_y : 1;
    desc.threadgroup_size_z = refl.threadgroup_size_z ? refl.threadgroup_size_z : 1;
    desc.required_bindings  = required_bindings(MergedPipelineReflection::merge_compute(refl));
    return RenderSystem::get_gri()->create_compute_pipeline_state(desc);
}

SharedPtr<ComputePipelineEntry> MaterialFactory::get_or_create_compute(SharedPtr<RenderShader> cs)
{
    auto it = m_compute_cache.find(cs.get());
    if (it == m_compute_cache.end())
    {
        auto entry    = create_shared<ComputePipelineEntry>();
        entry->pso    = build_compute_pso(*cs);
        entry->layout = MergedPipelineReflection::merge_compute(cs->get_reflection());
        entry->cs     = cs;
        it            = m_compute_cache.emplace(cs.get(), std::move(entry)).first;
    }
    return it->second;
}

bool MaterialFactory::rebuild(const Vector<const RenderShader*>& changed)
{
    const auto uses = [&](const RenderShader* shader)
    { return std::find(changed.begin(), changed.end(), shader) != changed.end(); };

    Vector<Pair<PipelineEntry*, GRIPipelineStatePtr>> graphics;
    for (const auto& [key, entry] : m_pso_cache)
    {
        if (uses(key.vs) || uses(key.ps))
        {
            GRIPipelineStatePtr pso = build_pso(key);
            if (!pso)
            {
                return false;
            }
            graphics.push_back({entry.get(), std::move(pso)});
        }
    }
    Vector<Pair<ComputePipelineEntry*, GRIComputePipelineStatePtr>> compute;
    for (const auto& [shader, entry] : m_compute_cache)
    {
        if (uses(shader))
        {
            GRIComputePipelineStatePtr pso = build_compute_pso(*shader);
            if (!pso)
            {
                return false;
            }
            compute.push_back({entry.get(), std::move(pso)});
        }
    }

    for (auto& [entry, pso] : graphics)
    {
        entry->pso    = std::move(pso);
        entry->layout = merge_layout(entry->vs.get(), entry->ps.get());
    }
    for (auto& [entry, pso] : compute)
    {
        entry->pso    = std::move(pso);
        entry->layout = MergedPipelineReflection::merge_compute(entry->cs->get_reflection());
    }
    return true;
}

SharedPtr<Material> MaterialFactory::get_or_create(SharedPtr<RenderShader> vs, SharedPtr<RenderShader> ps,
                                                   const String& layout, const RenderTargetLayout& targets,
                                                   const GRIDepthStencilDesc& depth_stencil,
                                                   const GRIRasterDesc& raster, const GRIBlendDesc& blend)
{
    CacheKey key{vs.get(), ps.get(), layout, targets, depth_stencil, raster, blend};

    auto mat_it = m_mat_cache.find(key);
    if (mat_it != m_mat_cache.end())
    {
        return mat_it->second;
    }

    const GRIVertexDeclaration* vd = key.layout.empty() ? nullptr : VertexDeclarationRegistry::get().find(key.layout);
    auto mat = create_shared<Material>(get_entry(key, vs, ps), get_depth_entry(key, vs), vd, raster, blend);
    m_mat_cache.emplace(key, mat);
    return mat;
}

SharedPtr<Material>
MaterialFactory::create_with_params(SharedPtr<RenderShader> vs, SharedPtr<RenderShader> ps, const String& layout,
                                    const RenderTargetLayout& targets, const GRIDepthStencilDesc& depth_stencil,
                                    const GRIRasterDesc& raster, const GRIBlendDesc& blend, bool casts_shadows,
                                    PBRMaterialParams pbr_params, SharedPtr<RenderShader> depth_ps,
                                    SharedPtr<RenderShader> gbuffer_ps, SharedPtr<RenderShader> prepass_ps)
{
    auto& gc = Renderer::get_global_cache();
    if (!pbr_params.albedo_tex)
    {
        pbr_params.albedo_tex = gc.get_default_white_idx();
    }
    if (!pbr_params.normal_tex)
    {
        pbr_params.normal_tex = gc.get_default_normal_idx();
    }
    if (!pbr_params.roughness_tex)
    {
        pbr_params.roughness_tex = gc.get_default_white_idx();
    }
    if (!pbr_params.metallic_tex)
    {
        pbr_params.metallic_tex = gc.get_default_white_idx();
    }
    if (!pbr_params.ao_tex)
    {
        pbr_params.ao_tex = gc.get_default_white_idx();
    }
    CacheKey key{vs.get(), ps.get(), layout, targets, depth_stencil, raster, blend};

    const GRIVertexDeclaration* vd = key.layout.empty() ? nullptr : VertexDeclarationRegistry::get().find(key.layout);
    auto material = create_shared<Material>(get_entry(key, vs, ps), get_depth_entry(key, vs, depth_ps), vd, raster,
                                            blend, pbr_params);
    // A shader that does not know IG_GBUFFER writes one target.
    if (gbuffer_ps && !blend.enable && Renderer::get_config().shading_path == ShadingPath::Deferred &&
        gbuffer_ps->get_reflection().stage_outputs.size() == Renderer::get_gbuffer_layout().num_colors)
    {
        CacheKey gbuffer_key{vs.get(),      gbuffer_ps.get(), layout, Renderer::get_gbuffer_layout(),
                             depth_stencil, raster,           {}};
        material->set_gbuffer_pipeline(get_entry(gbuffer_key, vs, gbuffer_ps));
    }
    if (prepass_ps && !blend.enable)
    {
        GRIDepthStencilDesc closer;
        closer.depth_func = GRICompareFunc::GreaterEqual;
        const CacheKey prepass_key{
            vs.get(), prepass_ps.get(),
            layout,   RenderTargetLayout::single(GRIPixelFormat::RGB10A2Unorm, targets.depth, targets.samples),
            closer,   raster,
            {}};
        material->set_prepass_pipeline(get_entry(prepass_key, vs, prepass_ps));
    }
    if (casts_shadows)
    {
        CacheKey shadow_key        = key;
        shadow_key.targets.samples = 1;
        material->set_shadow_pipelines(
            get_depth_entry(shadow_key, vs, depth_ps, GRICompareFunc::LessEqual),
            get_depth_entry(shadow_key, vs, depth_ps, GRICompareFunc::LessEqual, GRIPixelFormat::Depth16Unorm));
        if (SharedPtr<RenderShader> paged = ShaderCache::get().get_paged_shadow_variant(*vs))
        {
            CacheKey paged_key = shadow_key;
            paged_key.vs       = paged.get();
            material->set_paged_shadow_pipeline(get_depth_entry(paged_key, paged, depth_ps, GRICompareFunc::LessEqual));
        }
    }
    return material;
}

void MaterialFactory::clear()
{
    m_mat_cache.clear();
    m_pso_cache.clear();
    m_compute_cache.clear();
}

void MaterialFactory::evict(RenderShader* vs, RenderShader* ps)
{
    for (auto it = m_pso_cache.begin(); it != m_pso_cache.end();)
    {
        if (it->first.vs == vs || it->first.ps == ps)
        {
            it = m_pso_cache.erase(it);
        }
        else
        {
            ++it;
        }
    }
    for (auto it = m_mat_cache.begin(); it != m_mat_cache.end();)
    {
        if (it->first.vs == vs || it->first.ps == ps)
        {
            it = m_mat_cache.erase(it);
        }
        else
        {
            ++it;
        }
    }
}
} // namespace Ignis
