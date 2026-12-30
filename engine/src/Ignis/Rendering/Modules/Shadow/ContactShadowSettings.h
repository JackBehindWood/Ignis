#pragma once

namespace Ignis
{

// What a scene says about contact shadows.
struct ContactShadowSettings
{
    float length = 0.2f; // of the march towards the sun; zero for none
};

} // namespace Ignis
