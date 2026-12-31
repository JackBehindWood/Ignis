#pragma once

#include "Ignis/Rendering/GRI/GRIResource.h"
#include "Ignis/Rendering/GRI/GRIDefinitions.h"
#include "Ignis/Rendering/Shaders/RenderShader.h"
#include "Ignis/Rendering/Shaders/MergedPipelineReflection.h"
#include "Ignis/Rendering/Materials/PBRMaterialParams.h"
#include "Ignis/Rendering/Core/PipelineEntry.h"

namespace Ignis
{

class Material : public RefCounted
{
public:
    Material(SharedPtr<PipelineEntry> pipeline, SharedPtr<PipelineEntry> depth, const GRIVertexDeclaration* vd,
             GRIRasterDesc raster_desc = {}, GRIBlendDesc blend_desc = {}, PBRMaterialParams pbr_params = {})
        : m_pipeline(std::move(pipeline)),
          m_depth_pipeline(std::move(depth)),
          m_vertex_decl(vd),
          m_raster_desc(raster_desc),
          m_blend_desc(blend_desc),
          m_pbr_params(pbr_params)
    {
    }

    GRIPipelineState* get_pipeline_state() const
    {
        return m_pipeline->pso.get();
    }
    GRIPipelineState* get_depth_pso() const
    {
        return m_depth_pipeline ? m_depth_pipeline->pso.get() : nullptr;
    }
    // Depth only and single-sampled, for shadow atlases.
    GRIPipelineState* get_shadow_pso() const
    {
        return m_shadow_pipeline ? m_shadow_pipeline->pso.get() : nullptr;
    }
    const PipelineEntry* get_pipeline_entry() const
    {
        return m_pipeline.get();
    }
    const PipelineEntry* get_depth_entry() const
    {
        return m_depth_pipeline.get();
    }
    // The sun's cascades keep 16 bit depth, so they have their own pipeline.
    const PipelineEntry* get_shadow_entry(bool cascade = false) const
    {
        return cascade ? m_cascade_pipeline.get() : m_shadow_pipeline.get();
    }
    void set_shadow_pipelines(SharedPtr<PipelineEntry> local, SharedPtr<PipelineEntry> cascade)
    {
        m_shadow_pipeline  = std::move(local);
        m_cascade_pipeline = std::move(cascade);
    }
    // Draws the caster into the pages of a shadow page pool; null when it cannot.
    const PipelineEntry* get_paged_shadow_entry() const
    {
        return m_paged_pipeline.get();
    }
    void set_paged_shadow_pipeline(SharedPtr<PipelineEntry> paged)
    {
        m_paged_pipeline = std::move(paged);
    }
    // Writes the G-buffer; null for materials the deferred path draws forward.
    const PipelineEntry* get_gbuffer_entry() const
    {
        return m_gbuffer_pipeline.get();
    }
    void set_gbuffer_pipeline(SharedPtr<PipelineEntry> gbuffer)
    {
        m_gbuffer_pipeline = std::move(gbuffer);
    }
    // Writes depth, normal and roughness; null for materials screen effects only see the depth of.
    const PipelineEntry* get_prepass_entry() const
    {
        return m_prepass_pipeline.get();
    }
    void set_prepass_pipeline(SharedPtr<PipelineEntry> prepass)
    {
        m_prepass_pipeline = std::move(prepass);
    }
    RenderShader* get_vertex_shader() const
    {
        return m_pipeline->vs.get();
    }
    RenderShader* get_pixel_shader() const
    {
        return m_pipeline->ps.get();
    }
    const GRIVertexDeclaration* get_vertex_declaration() const
    {
        return m_vertex_decl;
    }
    const MergedPipelineReflection& get_pipeline_layout() const
    {
        return m_pipeline->layout;
    }
    // Masked materials discard in the depth pass too.
    bool is_masked() const
    {
        return m_depth_pipeline && m_depth_pipeline->ps;
    }
    // Draws magenta until the real shaders compile.
    bool is_placeholder() const
    {
        return m_placeholder;
    }
    void mark_placeholder()
    {
        m_placeholder = true;
    }
    bool is_transparent() const
    {
        return m_blend_desc.enable;
    }
    const GRIRasterDesc& get_raster_desc() const
    {
        return m_raster_desc;
    }
    const GRIBlendDesc& get_blend_desc() const
    {
        return m_blend_desc;
    }
    const PBRMaterialParams& get_pbr_params() const
    {
        return m_pbr_params;
    }
    void update_pbr_params(const PBRMaterialParams& p)
    {
        m_pbr_params = p;
    }

private:
    SharedPtr<PipelineEntry>    m_pipeline;
    SharedPtr<PipelineEntry>    m_depth_pipeline;
    SharedPtr<PipelineEntry>    m_shadow_pipeline;
    SharedPtr<PipelineEntry>    m_cascade_pipeline;
    SharedPtr<PipelineEntry>    m_paged_pipeline;
    SharedPtr<PipelineEntry>    m_gbuffer_pipeline;
    SharedPtr<PipelineEntry>    m_prepass_pipeline;
    const GRIVertexDeclaration* m_vertex_decl = nullptr; // borrowed from VertexDeclarationRegistry
    GRIRasterDesc               m_raster_desc;
    GRIBlendDesc                m_blend_desc;
    PBRMaterialParams           m_pbr_params;
    bool                        m_placeholder = false;
};

} // namespace Ignis
