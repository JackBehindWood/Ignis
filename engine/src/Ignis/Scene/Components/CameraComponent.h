#pragma once

#include "Ignis/Scene/SceneCamera.h"

namespace Ignis
{

IG_CLASS(Component, Category = "Scene")
struct CameraComponent
{
    IG_PROPERTY(Edit, Save)
    SceneCamera camera;

    IG_PROPERTY(Edit, Save, DisplayName = "Primary")
    bool is_primary = true;
};

} // namespace Ignis
