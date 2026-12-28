#pragma once

#include "Editing/LightHandles.h"
#include <Ignis/Scene/Entity.h>
#include <Ignis/Scene/Scene.h>
#include <Ignis/Scene/SceneCamera.h>

namespace Ignis
{

// An icon on every light of the three kinds.
void draw_light_icons(Scene& scene, const CameraData& camera, ImVec2 vp_min, ImVec2 vp_size);
void draw_light_shapes(Entity entity, float arrow_length, const CameraData& camera, ImVec2 vp_min, ImVec2 vp_size);
// `hot` is the handle under the mouse or being dragged.
void draw_light_handles(const Vector<LightHandle>& handles, const Optional<LightHandle>& hot, const CameraData& camera,
                        ImVec2 vp_min, ImVec2 vp_size);

} // namespace Ignis
