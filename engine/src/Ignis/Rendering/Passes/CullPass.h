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

// Appends every instance in the view to its group's range of `draws.indices` and counts it in `draws.args`.
void add_cull_pass(ViewState& state, RGBuilder& builder, const DrawHandles& draws, uint32_t instance_count,
                   const CullView& view);

} // namespace Ignis
