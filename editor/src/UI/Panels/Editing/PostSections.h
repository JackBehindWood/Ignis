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

} // namespace Ignis::InspectorUI
