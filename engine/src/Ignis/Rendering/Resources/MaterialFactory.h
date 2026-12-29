#pragma once

#include "Ignis/Rendering/Resources/Material.h"
#include "Ignis/Rendering/Resources/PBRMaterialParams.h"
#include "Ignis/Rendering/Shaders/RenderShader.h"
#include "Ignis/Rendering/GRI/GRIDefinitions.h"
#include "Ignis/Rendering/Core/PipelineEntry.h"

namespace Ignis
{
// The attachments a pipeline draws into.
struct RenderTargetLayout
{
    GRIPixelFormat colors[max_simultaneous_render_targets] = {};
    uint32_t       num_colors                              = 0;
    GRIPixelFormat depth                                   = GRIPixelFormat::Unknown;
    uint32_t       samples                                 = 1;

    // Unknown colour gives a depth-only layout.
    static RenderTargetLayout single(GRIPixelFormat color, GRIPixelFormat depth, uint32_t samples = 1)
    {
        RenderTargetLayout layout;
        layout.colors[0]  = color;
        layout.num_colors = color == GRIPixelFormat::Unknown ? 0 : 1;
        layout.depth      = depth;
        layout.samples    = samples;
        return layout;
    }
};

class MaterialFactory
{
public:
    // Returns a shared, params-free Material cached by (vs, ps, layout, targets, depth_stencil, raster, blend).
    SharedPtr<Material> get_or_create(SharedPtr<RenderShader> vs, SharedPtr<RenderShader> ps, const String& layout,
                                      const RenderTargetLayout& targets, const GRIDepthStencilDesc& depth_stencil = {},
                                      const GRIRasterDesc& raster = {}, const GRIBlendDesc& blend = {});

    // Reuses cached PSO, attaches caller-supplied params buffer. Result is not cached.
    SharedPtr<Material> create_with_params(SharedPtr<RenderShader> vs, SharedPtr<RenderShader> ps, const String& layout,
                                           const RenderTargetLayout& targets, const GRIDepthStencilDesc& depth_stencil,
                                           const GRIRasterDesc& raster, const GRIBlendDesc& blend, bool casts_shadows,
                                           GRIBufferPtr params, PBRMaterialParams pbr_params = {},
                                           SharedPtr<RenderShader> depth_ps   = nullptr,
                                           SharedPtr<RenderShader> gbuffer_ps = nullptr,
                                           SharedPtr<RenderShader> prepass_ps = nullptr);

    SharedPtr<ComputePipelineEntry> get_or_create_compute(SharedPtr<RenderShader> cs);

    // Rebuilds every pipeline using one of these shaders. If any fails, all keep their old pipeline.
    bool rebuild(const Vector<const RenderShader*>& changed);

    // Invalidates all PSO and Material entries referencing these shaders.
    void evict(RenderShader* vs, RenderShader* ps);

    void clear();

private:
    struct CacheKey
    {
        const RenderShader* vs;
        const RenderShader* ps; // nullptr for depth-only PSOs
        String              layout;
        RenderTargetLayout  targets;
        GRIDepthStencilDesc depth_stencil;
        GRIRasterDesc       raster;
        GRIBlendDesc        blend;

        bool operator==(const CacheKey& o) const
        {
            return targets.samples == o.targets.samples && targets.num_colors == o.targets.num_colors &&
                   std::equal(targets.colors, targets.colors + max_simultaneous_render_targets, o.targets.colors) &&
                   targets.depth == o.targets.depth && vs == o.vs && ps == o.ps && layout == o.layout &&
                   depth_stencil.depth_test == o.depth_stencil.depth_test &&
                   depth_stencil.depth_write == o.depth_stencil.depth_write &&
                   depth_stencil.depth_func == o.depth_stencil.depth_func && raster.cull_mode == o.raster.cull_mode &&
                   raster.fill_mode == o.raster.fill_mode && raster.front_face_ccw == o.raster.front_face_ccw &&
                   blend.enable == o.blend.enable && blend.src_factor == o.blend.src_factor &&
                   blend.dst_factor == o.blend.dst_factor && blend.blend_op == o.blend.blend_op &&
                   blend.src_alpha == o.blend.src_alpha && blend.dst_alpha == o.blend.dst_alpha &&
                   blend.alpha_op == o.blend.alpha_op;
        }
    };

    struct CacheKeyHash
    {
        size_t operator()(const CacheKey& k) const
        {
            size_t h = std::hash<const void*>{}(k.vs) ^ (size_t(k.targets.samples) << 1);
            h ^= std::hash<const void*>{}(k.ps) + 0x9e3779b9 + (h << 6) + (h >> 2);
            h ^= std::hash<std::string>{}(k.layout) + 0x9e3779b9 + (h << 6) + (h >> 2);
            for (uint32_t i = 0; i < k.targets.num_colors; ++i)
            {
                h ^= std::hash<uint32_t>{}(static_cast<uint32_t>(k.targets.colors[i])) + 0x9e3779b9 + (h << 6) +
                     (h >> 2);
            }
            h ^= std::hash<uint32_t>{}(static_cast<uint32_t>(k.targets.depth)) + 0x9e3779b9 + (h << 6) + (h >> 2);
            const uint32_t ds = (uint32_t(k.depth_stencil.depth_test) << 0) |
                                (uint32_t(k.depth_stencil.depth_write) << 1) |
                                (uint32_t(k.depth_stencil.depth_func) << 2);
            h ^= std::hash<uint32_t>{}(ds) + 0x9e3779b9 + (h << 6) + (h >> 2);
            const uint32_t rs = (uint32_t(k.raster.cull_mode) << 0) | (uint32_t(k.raster.fill_mode) << 3) |
                                (uint32_t(k.raster.front_face_ccw) << 5);
            h ^= std::hash<uint32_t>{}(rs) + 0x9e3779b9 + (h << 6) + (h >> 2);
            const uint64_t bl = (uint64_t(k.blend.enable) << 0) | (uint64_t(k.blend.src_factor) << 1) |
                                (uint64_t(k.blend.dst_factor) << 5) | (uint64_t(k.blend.blend_op) << 9) |
                                (uint64_t(k.blend.src_alpha) << 13) | (uint64_t(k.blend.dst_alpha) << 17) |
                                (uint64_t(k.blend.alpha_op) << 21);
            h ^= std::hash<uint64_t>{}(bl) + 0x9e3779b9 + (h << 6) + (h >> 2);
            return h;
        }
    };

    static GRIPipelineStatePtr        build_pso(const CacheKey& key);
    static GRIComputePipelineStatePtr build_compute_pso(const RenderShader& cs);
    SharedPtr<PipelineEntry>          get_entry(const CacheKey& key, const SharedPtr<RenderShader>& vs,
                                                const SharedPtr<RenderShader>& ps);
    SharedPtr<PipelineEntry>          get_depth_entry(const CacheKey& forward_key, const SharedPtr<RenderShader>& vs,
                                                      const SharedPtr<RenderShader>& ps = nullptr,
                                                      GRICompareFunc                 compare = GRICompareFunc::GreaterEqual,
                                                      GRIPixelFormat                 format = GRIPixelFormat::Depth32Float);

    UnorderedMap<CacheKey, SharedPtr<PipelineEntry>, CacheKeyHash>     m_pso_cache;
    UnorderedMap<CacheKey, SharedPtr<Material>, CacheKeyHash>          m_mat_cache;
    UnorderedMap<const RenderShader*, SharedPtr<ComputePipelineEntry>> m_compute_cache;
};
} // namespace Ignis
