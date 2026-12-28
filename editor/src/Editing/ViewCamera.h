#pragma once

#include <Ignis/Scene/Scene.h>

namespace Ignis
{

struct ViewChoice
{
    CameraData camera;
    bool       game_view = false; // the scene's camera, without editor tools
    bool       no_camera = false; // playing, with no camera that can be played
};

ViewChoice choose_view(const Scene& scene, bool playing, bool ejected, const CameraData& editor_camera, float aspect);

} // namespace Ignis
