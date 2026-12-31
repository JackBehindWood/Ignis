#pragma once

#include "Ignis/Rendering/Modules/RenderModule.h"
#include "Ignis/Rendering/Modules/Shadow/Virtual/VirtualShadowMaps.h"
#include "Ignis/Rendering/Passes/CullPass.h"
#include "Ignis/Rendering/Materials/Material.h"
#include "Ignis/Rendering/GRI/GRIResource.h"

namespace Ignis
{

class RGBindingSet;
struct RecordContext;
struct PipelineContext;
class ShaderBinder;

struct VirtualShadowPipelines
{
    SharedPtr<ComputePipelineEntry> reset, update, mark, candidates, allocate, clean;
    PagedCullPipelines              cull;
    SharedPtr<Material>             clear;
    GRIBufferPtr                    off; // zeros: what a view without page maps binds
};

// What the last frame the GPU finished did with the pages.
struct VirtualShadowStats
{
    uint32_t requested = 0, drawn = 0, cached = 0, overflowed = 0, dropped_pairs = 0;
};

// The page pool and tables of one view.
struct VirtualShadowState final : ModuleViewState
{
    struct FrameBuffers
    {
        GRIBufferPtr maps, header, spheres, args;
    };

    VirtualShadowMaps maps;
    FrameBuffers      frames[k_frames_in_flight];
    GRITexture2DPtr   pool;
    GRIBufferPtr      pages, table, request, free, counts, mask, dirty, instances, instance_pages, groups;
    uint32_t          page_count = 0, across = 0, down = 0, group_capacity = 0;
    uint32_t          frame = 0;

    // Between the two halves of a frame.
    RGTextureHandle pool_handle;
    RGBufferHandle  pages_handle, table_handle, maps_handle, header_handle;
    bool            active = false;
};

VirtualShadowPipelines create_virtual_shadow_pipelines(PipelineContext& context);
// Before the geometry: the maps of this frame, published for whoever samples shadows.
void prepare_virtual_shadows(RecordContext& context, VirtualShadowState& state, const VirtualShadowPipelines& pipelines,
                             RGBindingSet& published);
// After the geometry: marks what the depth needs, and draws the pages that are out of date.
void add_virtual_shadow_passes(RecordContext& context, VirtualShadowState& state,
                               const VirtualShadowPipelines& pipelines);
// The pages under each pixel, over the image dimmed to grey.
RGTextureHandle add_shadow_page_debug_pass(RecordContext& context, const VirtualShadowState& state,
                                           const ComputePipelineEntry& pipeline, RGTextureHandle depth,
                                           RGTextureHandle color);
void            bind_no_virtual_shadows(ShaderBinder& binder, const VirtualShadowPipelines& pipelines);

} // namespace Ignis
