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
void bind_no_virtual_shadows(ShaderBinder& binder, const VirtualShadowPipelines& pipelines);

} // namespace Ignis
