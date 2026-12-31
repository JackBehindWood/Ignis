#pragma once

#include "Ignis/Rendering/Modules/Lux/VolumeBake.h"
#include "SceneExtractor.h"

namespace Ignis
{

// Bakes every irradiance volume of a scene, and hands the scene the result.
class VolumeBaker
{
public:
    // Between frames only, and it waits for the GPU. Without volumes, or a GPU that traces, the scene has no bake.
    void bake(Scene& scene);

private:
    SceneExtractor m_extractor;
    VolumeBake     m_bake;
};

} // namespace Ignis
