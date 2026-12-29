#pragma once

#include "UI/Panels/Editing/PropertyWidgets.h"
#include <Ignis/Rendering/Pipeline/ViewState.h>
#include <Ignis/Scene/Components/Components.h>

namespace Ignis::InspectorUI
{

// Only what the chosen mode reads, and under it the histogram the viewport's meter saw.
void draw_exposure(const PropertyView& view, const Reflect::TypeInfo& type, ExposureComponent& exposure,
                   const ExposureStats& stats);
// A wheel each for lift, gamma and gain above the rest of the grade.
void draw_grading(const PropertyView& view, const Reflect::TypeInfo& type, ColourGradingComponent& grading);

// `bounce`: the scene has bounced light, whose distance takes the radius's place.
void draw_occlusion(const PropertyView& view, const Reflect::TypeInfo& type, AmbientOcclusionComponent& occlusion,
                    bool bounce);
void draw_reflections(const PropertyView& view, const Reflect::TypeInfo& type,
                      ScreenSpaceReflectionsComponent& reflections);

} // namespace Ignis::InspectorUI
