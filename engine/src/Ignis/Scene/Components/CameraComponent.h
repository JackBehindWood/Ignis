#pragma once

#include "Ignis/Scene/SceneCamera.h"

namespace Ignis
{

IG_CLASS(Component)
struct CameraComponent
{
    IG_PROPERTY(Edit, Save)
    SceneCamera camera;

    IG_PROPERTY(Edit, Save)
    bool is_primary = true;
};

} // namespace Ignis
