#pragma once

#include "Commands/ComponentStateCmd.h"
#include <Ignis/Rendering/Pipeline/CameraData.h>

namespace Ignis
{

// Moves an entity to the viewer: a camera then sees what the viewer saw, a spot or sun aims where it looked.
void align_with_view(Scene& scene, Entity entity, const CameraData& view, CommandDispatcher& dispatcher);

// Where the viewer stands and looks to see from an entity. Pitch stays short of straight up and down, as the fly
// camera does.
struct ViewPose
{
    Math::Vec3f position;
    float       yaw   = 0.0f; // degrees
    float       pitch = 0.0f;
};
ViewPose view_of(Entity entity);

} // namespace Ignis
