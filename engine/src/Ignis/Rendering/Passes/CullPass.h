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

} // namespace Ignis
