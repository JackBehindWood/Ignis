#pragma once

#include "Ignis/Math/Frustum.h"
#include "Ignis/Rendering/Passes/PassCommon.h"

namespace Ignis
{
class RGBuilder;

// What one view culls against, and where its draw arguments start: one per group of the scene.
struct CullView
{
    Math::Frustum frustum;
    uint32_t      first_argument = 0;
};

// For each view, appends every instance in it to its group's range of `draws.indices` and counts it in
// `draws.args`. One pass for all of them: a storage buffer has one writer in the graph.
void add_cull_pass(ViewState& state, RGBuilder& builder, const DrawHandles& draws, uint32_t instance_count,
                   const Vector<CullView>& views);

// A page map the paged cull tests casters against, and its slot among the maps.
struct PagedCullView
{
    Math::Frustum frustum;
    uint32_t      map = 0;
};

struct PagedCullPipelines
{
    SharedPtr<ComputePipelineEntry> reset, count, place, fill;
};

// One draw per group for every map together: each instance it draws is one caster in one dirty page.
struct PagedDraws
{
    RGBufferHandle instances; // the caster of each pair
    RGBufferHandle pages;     // its physical page
    RGBufferHandle args;      // DrawIndexedArguments per group, instance_count and base_instance zero
    RGBufferHandle groups;    // two words per group, scratch
    RGBufferHandle counts;    // [8]: pairs that did not fit
    RGBufferHandle maps;
    RGBufferHandle mask;  // a bit per page to draw
    RGBufferHandle table; // the physical page of each
};

void add_paged_cull_pass(ViewState& state, RGBuilder& builder, const PagedCullPipelines& pipelines,
                         const PagedDraws& draws, uint32_t instance_count, uint32_t group_count, uint32_t capacity,
                         const Vector<PagedCullView>& views);

} // namespace Ignis
