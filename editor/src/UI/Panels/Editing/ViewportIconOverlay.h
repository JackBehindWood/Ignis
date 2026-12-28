#pragma once

#include "Editing/LightHandles.h"
#include "Editing/SceneIcons.h"
#include <Ignis/Scene/SceneCamera.h>

namespace Ignis
{

void draw_scene_icons(const Vector<SceneIcon>& icons, Entity selected, const CameraData& camera, ImVec2 vp_min,
                      ImVec2 vp_size);
void draw_entity_shapes(Entity entity, float arrow_length, float aspect, const CameraData& camera, ImVec2 vp_min,
                        ImVec2 vp_size);
// `hot` is the handle under the mouse or being dragged.
void draw_light_handles(const Scene& scene, Entity entity, const Vector<LightHandle>& handles,
                        const Optional<LightHandle>& hot, const CameraData& camera, ImVec2 vp_min, ImVec2 vp_size);

} // namespace Ignis
